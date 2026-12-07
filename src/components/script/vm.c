#include "components/script/vm.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VM_MAX_DEPTH 16U

static int equal_folded(const char *left, const char *right)
{
    if (!left) left = "";
    if (!right) right = "";
    while (*left && *right) {
        if (tolower((unsigned char)*left++) != tolower((unsigned char)*right++))
            return 0;
    }
    return *left == *right;
}

static mw_script_instance *find_instance(mw_script_vm *vm,
                                         uint32_t script_index,
                                         const char *instance_name)
{
    uint32_t i;
    for (i = 0; i < vm->instance_count; ++i) {
        mw_script_instance *instance = &vm->instances[i];
        if (instance->script_index == script_index
            && strcmp(instance->instance_name, instance_name) == 0)
            return instance;
    }
    return NULL;
}

static const mw_script_instance *find_const_instance(
    const mw_script_vm *vm, uint32_t script_index, const char *instance_name)
{
    uint32_t i;
    for (i = 0; i < vm->instance_count; ++i) {
        const mw_script_instance *instance = &vm->instances[i];
        if (instance->script_index == script_index
            && strcmp(instance->instance_name, instance_name) == 0)
            return instance;
    }
    return NULL;
}

static int charge(uint32_t *budget, uint32_t depth)
{
    if (*budget == 0 || depth > VM_MAX_DEPTH)
        return 0;
    --*budget;
    return 1;
}

static enum mw_script_vm_result child_at(const mw_mws1_file *file,
                                         const mw_mws1_node *parent,
                                         uint32_t index,
                                         uint32_t *child)
{
    if (index >= parent->child_count)
        return MW_SCRIPT_VM_INVALID;
    return mw_mws1_read_child(file, parent->first_child + index, child) == MW_MWS1_OK
        ? MW_SCRIPT_VM_OK : MW_SCRIPT_VM_INVALID;
}

static enum mw_script_vm_result read_node_child(const mw_mws1_file *file,
                                                const mw_mws1_node *parent,
                                                uint32_t index,
                                                mw_mws1_node *child)
{
    uint32_t child_index;
    if (child_at(file, parent, index, &child_index) != MW_SCRIPT_VM_OK)
        return MW_SCRIPT_VM_INVALID;
    return mw_mws1_read_node(file, child_index, child) == MW_MWS1_OK
        ? MW_SCRIPT_VM_OK : MW_SCRIPT_VM_INVALID;
}

static enum mw_script_vm_result read_text_node(const mw_mws1_file *file,
                                                uint32_t index,
                                                char *text,
                                                uint32_t capacity)
{
    mw_mws1_node node;
    enum mw_mws1_result result;
    if (mw_mws1_read_node(file, index, &node) != MW_MWS1_OK || node.kind != 2)
        return MW_SCRIPT_VM_INVALID;
    result = mw_mws1_read_string(file, node.text_offset, text, capacity);
    return result == MW_MWS1_OK || result == MW_MWS1_TRUNCATED
        ? MW_SCRIPT_VM_OK : MW_SCRIPT_VM_INVALID;
}

static enum mw_script_vm_result read_tag(const mw_mws1_file *file,
                                          const mw_mws1_node *node,
                                          char *tag,
                                          uint32_t capacity)
{
    uint32_t tag_index;
    if (child_at(file, node, 0, &tag_index) != MW_SCRIPT_VM_OK)
        return MW_SCRIPT_VM_INVALID;
    return read_text_node(file, tag_index, tag, capacity);
}

static enum mw_script_vm_result global_index(const mw_script_vm *vm,
                                              const char *name,
                                              uint32_t *index)
{
    uint32_t low = 0, high = vm->package->global_count;
    char candidate[128];
    mw_mws1_global global;
    while (low < high) {
        uint32_t middle = low + (high - low) / 2;
        if (mw_mws1_read_global(vm->package, middle, &global) != MW_MWS1_OK)
            return MW_SCRIPT_VM_INVALID;
        if (mw_mws1_read_string(vm->package, global.name_offset,
                                candidate, sizeof(candidate)) < MW_MWS1_OK)
            return MW_SCRIPT_VM_INVALID;
        if (equal_folded(candidate, name)) {
            *index = middle;
            return MW_SCRIPT_VM_OK;
        }
        /* Package globals are ID-sorted, so compare lexical ordering. */
        {
            const unsigned char *a = (const unsigned char *)candidate;
            const unsigned char *b = (const unsigned char *)name;
            int order = 0;
            while (*a && *b) {
                int ca = tolower(*a++), cb = tolower(*b++);
                if (ca != cb) { order = ca - cb; break; }
            }
            if (order == 0) order = (int)*a - (int)*b;
            if (order < 0) low = middle + 1;
            else high = middle;
        }
    }
    return MW_SCRIPT_VM_INVALID;
}

static int local_index(const mw_script_vm *vm,
                       const mw_script_instance *instance,
                       const char *name,
                       uint32_t *index)
{
    mw_mws1_script script;
    uint32_t i;
    if (mw_mws1_read_script(vm->package, instance->script_index, &script) != MW_MWS1_OK)
        return 0;
    for (i = 0; i < instance->local_count; ++i) {
        mw_mws1_local local;
        char candidate[128];
        if (mw_mws1_read_local(vm->package, script.first_local + i, &local) != MW_MWS1_OK ||
            mw_mws1_read_string(vm->package, local.name_offset,
                                candidate, sizeof(candidate)) < MW_MWS1_OK)
            return 0;
        if (equal_folded(candidate, name)) {
            *index = i;
            return 1;
        }
    }
    return 0;
}

static int local_layout_matches(const mw_mws1_file *package,
                                const mw_mws1_script *left,
                                const mw_mws1_script *right)
{
    uint32_t i;
    if (left->local_count != right->local_count)
        return 0;
    for (i = 0; i < left->local_count; ++i) {
        mw_mws1_local left_local, right_local;
        char left_name[128], right_name[128];
        if (mw_mws1_read_local(package, left->first_local + i, &left_local) != MW_MWS1_OK
            || mw_mws1_read_local(package, right->first_local + i, &right_local) != MW_MWS1_OK
            || left_local.type != right_local.type
            || mw_mws1_read_string(package, left_local.name_offset,
                                   left_name, sizeof(left_name)) != MW_MWS1_OK
            || mw_mws1_read_string(package, right_local.name_offset,
                                   right_name, sizeof(right_name)) != MW_MWS1_OK
            || !equal_folded(left_name, right_name))
            return 0;
    }
    return 1;
}

static float store_global_type(const mw_script_vm *vm, uint32_t index, float value)
{
    mw_mws1_global global;
    if (mw_mws1_read_global(vm->package, index, &global) != MW_MWS1_OK || global.type == 3)
        return value;
    if (!isfinite(value) || value < -2147483648.0f || value > 2147483520.0f)
        value = -2147483648.0f;
    value = truncf(value);
    if (global.type == 1) {
        uint32_t integer = (uint32_t)(int32_t)value & 0xFFFFu;
        if (integer >= 0x8000u)
            return (float)((int32_t)integer - 0x10000);
        return (float)integer;
    }
    return value;
}

static float store_local_type(const mw_script_vm *vm,
                              const mw_script_instance *instance,
                              uint32_t local_index_value,
                              float value)
{
    mw_mws1_script script;
    mw_mws1_local local;
    if (mw_mws1_read_script(vm->package, instance->script_index, &script) != MW_MWS1_OK ||
        mw_mws1_read_local(vm->package, script.first_local + local_index_value,
                           &local) != MW_MWS1_OK || local.type == 0 || local.type == 3)
        return value;
    if (!isfinite(value) || value < -2147483648.0f || value > 2147483520.0f)
        value = -2147483648.0f;
    value = truncf(value);
    if (local.type == 1) {
        uint32_t integer = (uint32_t)(int32_t)value & 0xFFFFu;
        if (integer >= 0x8000u)
            return (float)((int32_t)integer - 0x10000);
        return (float)integer;
    }
    return value;
}

static enum mw_script_vm_result eval_expression(mw_script_vm *vm,
                                                 mw_script_instance *instance,
                                                 uint32_t node_index,
                                                 mw_script_value *value,
                                                 uint32_t *budget,
                                                 uint32_t depth);

static enum mw_script_vm_result call_native(mw_script_vm *vm,
                                             mw_script_instance *instance,
                                             const mw_mws1_node *call,
                                             mw_script_value *result,
                                             uint32_t *budget,
                                             uint32_t depth)
{
    mw_mws1_node reference_node, function_node, arguments_node;
    uint32_t reference_index, function_index, arguments_index, i;
    char reference[MW_SCRIPT_VALUE_TEXT_CAPACITY] = "";
    char function[MW_SCRIPT_VALUE_TEXT_CAPACITY];
    mw_script_value arguments[MW_SCRIPT_ARGUMENT_LIMIT];
    if (call->child_count != 4 ||
        child_at(vm->package, call, 1, &reference_index) != MW_SCRIPT_VM_OK ||
        child_at(vm->package, call, 2, &function_index) != MW_SCRIPT_VM_OK ||
        child_at(vm->package, call, 3, &arguments_index) != MW_SCRIPT_VM_OK ||
        mw_mws1_read_node(vm->package, reference_index, &reference_node) != MW_MWS1_OK ||
        mw_mws1_read_node(vm->package, function_index, &function_node) != MW_MWS1_OK ||
        mw_mws1_read_node(vm->package, arguments_index, &arguments_node) != MW_MWS1_OK ||
        arguments_node.kind != 3 || arguments_node.child_count > MW_SCRIPT_ARGUMENT_LIMIT)
        return MW_SCRIPT_VM_INVALID;
    if (reference_node.kind == 2) {
        enum mw_script_vm_result read_result = read_text_node(vm->package, reference_index,
                                                               reference, sizeof(reference));
        if (read_result != MW_SCRIPT_VM_OK) return read_result;
    } else if (reference_node.kind != 0) {
        return MW_SCRIPT_VM_INVALID;
    }
    if (function_node.kind != 2 ||
        read_text_node(vm->package, function_index, function, sizeof(function)) != MW_SCRIPT_VM_OK)
        return MW_SCRIPT_VM_INVALID;
    for (i = 0; i < arguments_node.child_count; ++i) {
        uint32_t argument_index;
        if (child_at(vm->package, &arguments_node, i, &argument_index) != MW_SCRIPT_VM_OK ||
            eval_expression(vm, instance, argument_index, &arguments[i], budget,
                            depth + 1) != MW_SCRIPT_VM_OK)
            return MW_SCRIPT_VM_INVALID;
    }
    memset(result, 0, sizeof(*result));
    if (equal_folded(function, "startscript")) {
        if (arguments_node.child_count != 1 || !arguments[0].is_string)
            return MW_SCRIPT_VM_INVALID;
        return mw_script_vm_start(vm, arguments[0].text);
    }
    if (equal_folded(function, "stopscript")) {
        if (arguments_node.child_count == 0) {
            instance->active = 0;
            return MW_SCRIPT_VM_OK;
        }
        if (arguments_node.child_count == 1 && arguments[0].is_string)
            mw_script_vm_stop(vm, arguments[0].text);
        return MW_SCRIPT_VM_OK;
    }
    if (reference[0] == '\0') {
        mw_mws1_script script;
        char script_name[MW_SCRIPT_VALUE_TEXT_CAPACITY];
        if (mw_mws1_read_script(vm->package, instance->script_index, &script) == MW_MWS1_OK
            && mw_mws1_read_string(vm->package, script.name_offset,
                                   script_name, sizeof(script_name)) >= MW_MWS1_OK
            && strncmp(script_name, "@actor/", 7) == 0)
            snprintf(reference, sizeof(reference), "%s", script_name + 7);
    }
    if (!vm->native_function ||
        !vm->native_function(vm->userdata, reference, function,
                             arguments, arguments_node.child_count, result))
        return MW_SCRIPT_VM_UNSUPPORTED;
    return MW_SCRIPT_VM_OK;
}

static enum mw_script_vm_result eval_expression(mw_script_vm *vm,
                                                 mw_script_instance *instance,
                                                 uint32_t node_index,
                                                 mw_script_value *value,
                                                 uint32_t *budget,
                                                 uint32_t depth)
{
    mw_mws1_node node;
    enum mw_script_vm_result result;
    char tag[16];
    uint32_t first_index, second_index;
    mw_script_value left, right;
    if (!charge(budget, depth) || mw_mws1_read_node(vm->package, node_index, &node) != MW_MWS1_OK)
        return MW_SCRIPT_VM_LIMIT;
    memset(value, 0, sizeof(*value));
    if (node.kind == 1) {
        value->number = node.number;
        return MW_SCRIPT_VM_OK;
    }
    if (node.kind == 2) {
        value->is_string = 1;
        return read_text_node(vm->package, node_index, value->text, sizeof(value->text));
    }
    if (node.kind != 3 || read_tag(vm->package, &node, tag, sizeof(tag)) != MW_SCRIPT_VM_OK)
        return MW_SCRIPT_VM_INVALID;
    if (equal_folded(tag, "s") || equal_folded(tag, "l") || equal_folded(tag, "g")) {
        char name[MW_SCRIPT_VALUE_TEXT_CAPACITY];
        uint32_t variable_node, index;
        if (node.child_count != 2 || child_at(vm->package, &node, 1, &variable_node) != MW_SCRIPT_VM_OK ||
            read_text_node(vm->package, variable_node, name, sizeof(name)) != MW_SCRIPT_VM_OK)
            return MW_SCRIPT_VM_INVALID;
        if (equal_folded(tag, "s")) {
            value->is_string = 1;
            strcpy(value->text, name);
            return MW_SCRIPT_VM_OK;
        }
        if (equal_folded(tag, "l")) {
            if (!local_index(vm, instance, name, &index) || index >= MW_SCRIPT_LOCAL_LIMIT)
                return MW_SCRIPT_VM_INVALID;
            value->number = instance->locals[index];
            return MW_SCRIPT_VM_OK;
        }
        if (global_index(vm, name, &index) != MW_SCRIPT_VM_OK)
            return MW_SCRIPT_VM_INVALID;
        value->number = vm->globals[index];
        return MW_SCRIPT_VM_OK;
    }
    if (equal_folded(tag, "c"))
        return call_native(vm, instance, &node, value, budget, depth);
    if (equal_folded(tag, "neg")) {
        if (node.child_count != 2 || child_at(vm->package, &node, 1, &first_index) != MW_SCRIPT_VM_OK ||
            eval_expression(vm, instance, first_index, value, budget, depth + 1) != MW_SCRIPT_VM_OK ||
            value->is_string)
            return MW_SCRIPT_VM_INVALID;
        value->number = -value->number;
        return MW_SCRIPT_VM_OK;
    }
    if (node.child_count != 3 ||
        child_at(vm->package, &node, 1, &first_index) != MW_SCRIPT_VM_OK ||
        child_at(vm->package, &node, 2, &second_index) != MW_SCRIPT_VM_OK ||
        eval_expression(vm, instance, first_index, &left, budget, depth + 1) != MW_SCRIPT_VM_OK ||
        eval_expression(vm, instance, second_index, &right, budget, depth + 1) != MW_SCRIPT_VM_OK ||
        left.is_string || right.is_string)
        return MW_SCRIPT_VM_INVALID;
    if (equal_folded(tag, "+")) value->number = left.number + right.number;
    else if (equal_folded(tag, "-")) value->number = left.number - right.number;
    else if (equal_folded(tag, "*")) value->number = left.number * right.number;
    else if (equal_folded(tag, "/")) value->number = right.number == 0.0f ? 0.0f : left.number / right.number;
    else if (equal_folded(tag, "//")) value->number = right.number == 0.0f ? 0.0f : truncf(left.number / right.number);
    else if (equal_folded(tag, "==")) value->number = left.number == right.number;
    else if (equal_folded(tag, "!=")) value->number = left.number != right.number;
    else if (equal_folded(tag, "<")) value->number = left.number < right.number;
    else if (equal_folded(tag, "<=")) value->number = left.number <= right.number;
    else if (equal_folded(tag, ">")) value->number = left.number > right.number;
    else if (equal_folded(tag, ">=")) value->number = left.number >= right.number;
    else return MW_SCRIPT_VM_UNSUPPORTED;
    result = isfinite(value->number) ? MW_SCRIPT_VM_OK : MW_SCRIPT_VM_INVALID;
    return result;
}

static enum mw_script_vm_result execute_block(mw_script_vm *vm,
                                               mw_script_instance *instance,
                                               uint32_t block_index,
                                               uint32_t *budget,
                                               uint32_t depth);

static enum mw_script_vm_result execute_statement(mw_script_vm *vm,
                                                  mw_script_instance *instance,
                                                  uint32_t node_index,
                                                  uint32_t *budget,
                                                  uint32_t depth)
{
    mw_mws1_node node;
    char tag[16];
    uint32_t first_index, second_index, i;
    if (!charge(budget, depth) || mw_mws1_read_node(vm->package, node_index, &node) != MW_MWS1_OK ||
        node.kind != 3 || read_tag(vm->package, &node, tag, sizeof(tag)) != MW_SCRIPT_VM_OK)
        return MW_SCRIPT_VM_INVALID;
    if (equal_folded(tag, "ret"))
        return MW_SCRIPT_VM_RETURN;
    if (equal_folded(tag, "set")) {
        mw_mws1_node target;
        char target_tag[16], name[MW_SCRIPT_VALUE_TEXT_CAPACITY];
        mw_script_value new_value;
        uint32_t name_index, variable_index;
        if (node.child_count != 3 || child_at(vm->package, &node, 1, &first_index) != MW_SCRIPT_VM_OK ||
            child_at(vm->package, &node, 2, &second_index) != MW_SCRIPT_VM_OK ||
            mw_mws1_read_node(vm->package, first_index, &target) != MW_MWS1_OK ||
            target.kind != 3 || read_tag(vm->package, &target, target_tag, sizeof(target_tag)) != MW_SCRIPT_VM_OK ||
            target.child_count != 2 || child_at(vm->package, &target, 1, &name_index) != MW_SCRIPT_VM_OK ||
            read_text_node(vm->package, name_index, name, sizeof(name)) != MW_SCRIPT_VM_OK ||
            eval_expression(vm, instance, second_index, &new_value, budget, depth + 1) != MW_SCRIPT_VM_OK ||
            new_value.is_string)
            return MW_SCRIPT_VM_INVALID;
        if (equal_folded(target_tag, "l")) {
            if (!local_index(vm, instance, name, &variable_index) || variable_index >= MW_SCRIPT_LOCAL_LIMIT)
                return MW_SCRIPT_VM_INVALID;
            instance->locals[variable_index] = store_local_type(vm, instance, variable_index,
                                                                 new_value.number);
            return MW_SCRIPT_VM_OK;
        }
        if (equal_folded(target_tag, "g")) {
            if (global_index(vm, name, &variable_index) != MW_SCRIPT_VM_OK)
                return MW_SCRIPT_VM_INVALID;
            vm->globals[variable_index] = store_global_type(vm, variable_index, new_value.number);
            return MW_SCRIPT_VM_OK;
        }
        return MW_SCRIPT_VM_UNSUPPORTED;
    }
    if (equal_folded(tag, "c")) {
        mw_script_value ignored;
        enum mw_script_vm_result result = call_native(vm, instance, &node, &ignored,
                                                       budget, depth + 1);
        return result;
    }
    if (equal_folded(tag, "if")) {
        mw_mws1_node branches;
        if (node.child_count != 3 || read_node_child(vm->package, &node, 1, &branches) != MW_SCRIPT_VM_OK ||
            branches.kind != 3)
            return MW_SCRIPT_VM_INVALID;
        for (i = 0; i < branches.child_count; ++i) {
            mw_mws1_node branch;
            mw_script_value condition;
            uint32_t branch_index, condition_index, body_index;
            if (child_at(vm->package, &branches, i, &branch_index) != MW_SCRIPT_VM_OK ||
                mw_mws1_read_node(vm->package, branch_index, &branch) != MW_MWS1_OK ||
                branch.kind != 3 || branch.child_count != 2 ||
                child_at(vm->package, &branch, 0, &condition_index) != MW_SCRIPT_VM_OK ||
                child_at(vm->package, &branch, 1, &body_index) != MW_SCRIPT_VM_OK ||
                eval_expression(vm, instance, condition_index, &condition, budget, depth + 1) != MW_SCRIPT_VM_OK ||
                condition.is_string)
                return MW_SCRIPT_VM_INVALID;
            if (condition.number != 0.0f)
                return execute_block(vm, instance, body_index, budget, depth + 1);
        }
        {
            mw_mws1_node else_node;
            uint32_t else_index;
            if (child_at(vm->package, &node, 2, &else_index) != MW_SCRIPT_VM_OK)
                return MW_SCRIPT_VM_INVALID;
            if (read_node_child(vm->package, &node, 2, &else_node) != MW_SCRIPT_VM_OK)
                return MW_SCRIPT_VM_INVALID;
            if (else_node.kind == 3)
                return execute_block(vm, instance, else_index, budget, depth + 1);
        }
        return MW_SCRIPT_VM_OK;
    }
    if (equal_folded(tag, "while")) {
        uint32_t condition_index, body_index;
        if (node.child_count != 3 || child_at(vm->package, &node, 1, &condition_index) != MW_SCRIPT_VM_OK ||
            child_at(vm->package, &node, 2, &body_index) != MW_SCRIPT_VM_OK)
            return MW_SCRIPT_VM_INVALID;
        while (*budget > 0) {
            mw_script_value condition;
            enum mw_script_vm_result result = eval_expression(vm, instance, condition_index,
                                                               &condition, budget, depth + 1);
            if (result != MW_SCRIPT_VM_OK || condition.is_string)
                return result == MW_SCRIPT_VM_OK ? MW_SCRIPT_VM_INVALID : result;
            if (condition.number == 0.0f)
                return MW_SCRIPT_VM_OK;
            result = execute_block(vm, instance, body_index, budget, depth + 1);
            if (result != MW_SCRIPT_VM_OK)
                return result;
        }
        return MW_SCRIPT_VM_LIMIT;
    }
    return MW_SCRIPT_VM_UNSUPPORTED;
}

static enum mw_script_vm_result execute_block(mw_script_vm *vm,
                                               mw_script_instance *instance,
                                               uint32_t block_index,
                                               uint32_t *budget,
                                               uint32_t depth)
{
    mw_mws1_node block;
    uint32_t i;
    if (depth > VM_MAX_DEPTH || mw_mws1_read_node(vm->package, block_index, &block) != MW_MWS1_OK ||
        block.kind != 3)
        return MW_SCRIPT_VM_INVALID;
    for (i = 0; i < block.child_count; ++i) {
        uint32_t statement_index;
        enum mw_script_vm_result result;
        if (!instance->active)
            return MW_SCRIPT_VM_OK;
        if (child_at(vm->package, &block, i, &statement_index) != MW_SCRIPT_VM_OK)
            return MW_SCRIPT_VM_INVALID;
        result = execute_statement(vm, instance, statement_index, budget, depth + 1);
        if (result == MW_SCRIPT_VM_RETURN)
            return MW_SCRIPT_VM_RETURN;
        if (result != MW_SCRIPT_VM_OK)
            return result;
    }
    return MW_SCRIPT_VM_OK;
}

enum mw_script_vm_result mw_script_vm_init(mw_script_vm *vm,
                                            const mw_mws1_file *package,
                                            mw_script_native_fn native_function,
                                            void *userdata)
{
    uint32_t i;
    if (!vm || !package || !package->stream)
        return MW_SCRIPT_VM_INVALID;
    memset(vm, 0, sizeof(*vm));
    vm->package = package;
    vm->native_function = native_function;
    vm->userdata = userdata;
    vm->globals = (float *)calloc(package->global_count, sizeof(float));
    if (package->global_count != 0 && !vm->globals)
        return MW_SCRIPT_VM_MEMORY;
    for (i = 0; i < package->global_count; ++i) {
        mw_mws1_global global;
        if (mw_mws1_read_global(package, i, &global) != MW_MWS1_OK) {
            mw_script_vm_shutdown(vm);
            return MW_SCRIPT_VM_INVALID;
        }
        vm->globals[i] = global.value;
    }
    return MW_SCRIPT_VM_OK;
}

void mw_script_vm_shutdown(mw_script_vm *vm)
{
    if (!vm) return;
    free(vm->globals);
    memset(vm, 0, sizeof(*vm));
}

enum mw_script_vm_result mw_script_vm_start(mw_script_vm *vm,
                                             const char *script_name)
{
    return mw_script_vm_start_instance(vm, script_name, script_name);
}

enum mw_script_vm_result mw_script_vm_start_instance(
    mw_script_vm *vm, const char *script_name, const char *instance_name)
{
    uint32_t script_index;
    mw_script_instance *instance;
    mw_mws1_script script;
    if (!vm || !script_name || !instance_name || !vm->package
        || instance_name[0] == '\0'
        || strlen(instance_name) >= MW_SCRIPT_INSTANCE_NAME_CAPACITY)
        return MW_SCRIPT_VM_INVALID;
    if (mw_mws1_find_script_index(vm->package, script_name,
                                  &script_index, &script) != MW_MWS1_OK)
        return MW_SCRIPT_VM_UNSUPPORTED;
    if (script.local_count > MW_SCRIPT_LOCAL_LIMIT)
        return MW_SCRIPT_VM_LIMIT;
    instance = find_instance(vm, script_index, instance_name);
    if (instance != NULL) {
        instance->active = 1;
        return MW_SCRIPT_VM_OK;
    }
    if (vm->instance_count >= MW_SCRIPT_INSTANCE_LIMIT)
        return MW_SCRIPT_VM_LIMIT;
    instance = &vm->instances[vm->instance_count++];
    memset(instance, 0, sizeof(*instance));
    instance->script_index = script_index;
    instance->root_node = script.root_node;
    instance->local_count = script.local_count;
    snprintf(instance->instance_name, sizeof(instance->instance_name), "%s",
             instance_name);
    instance->active = 1;
    return MW_SCRIPT_VM_OK;
}

enum mw_script_vm_result mw_script_vm_run_once(mw_script_vm *vm,
                                                const char *script_name,
                                                uint32_t instruction_budget)
{
    uint32_t script_index, budget = instruction_budget;
    mw_mws1_script script;
    mw_script_instance instance;
    enum mw_script_vm_result result;
    if (!vm || !vm->package || !script_name || instruction_budget == 0)
        return MW_SCRIPT_VM_INVALID;
    if (mw_mws1_find_script_index(vm->package, script_name,
                                  &script_index, &script) != MW_MWS1_OK)
        return MW_SCRIPT_VM_UNSUPPORTED;
    if (script.local_count > MW_SCRIPT_LOCAL_LIMIT)
        return MW_SCRIPT_VM_LIMIT;
    memset(&instance, 0, sizeof(instance));
    instance.script_index = script_index;
    instance.root_node = script.root_node;
    instance.local_count = script.local_count;
    instance.active = 1;
    instance.executing = 1;
    result = execute_block(vm, &instance, instance.root_node, &budget, 0);
    return result == MW_SCRIPT_VM_RETURN ? MW_SCRIPT_VM_OK : result;
}

static mw_script_instance *find_or_start_instance(mw_script_vm *vm,
                                                  const char *script_name,
                                                  const char *instance_name)
{
    uint32_t script_index;
    mw_mws1_script script;
    mw_script_instance *instance;
    if (mw_mws1_find_script_index(vm->package, script_name,
                                  &script_index, &script) != MW_MWS1_OK)
        return NULL;
    instance = find_instance(vm, script_index, instance_name);
    if (instance != NULL)
        return instance;
    if (mw_script_vm_start_instance(vm, script_name, instance_name) != MW_SCRIPT_VM_OK)
        return NULL;
    return find_instance(vm, script_index, instance_name);
}

enum mw_script_vm_result mw_script_vm_run_once_for_named_instance(
    mw_script_vm *vm, const char *script_name,
    const char *instance_script_name, const char *instance_name,
    uint32_t instruction_budget)
{
    uint32_t budget;
    mw_mws1_script result_script, instance_script;
    uint32_t instance_script_index;
    mw_script_instance *instance;
    enum mw_script_vm_result result;
    int was_active, was_executing;
    if (!vm || !vm->package || !script_name || !instance_script_name
        || !instance_name || instruction_budget == 0)
        return MW_SCRIPT_VM_INVALID;
    if (mw_mws1_find_script(vm->package, script_name, &result_script) != MW_MWS1_OK
        || mw_mws1_find_script_index(vm->package, instance_script_name,
                                     &instance_script_index, &instance_script) != MW_MWS1_OK)
        return MW_SCRIPT_VM_UNSUPPORTED;
    if (!local_layout_matches(vm->package, &result_script, &instance_script))
        return MW_SCRIPT_VM_UNSUPPORTED;
    instance = find_or_start_instance(vm, instance_script_name, instance_name);
    if (instance == NULL)
        return MW_SCRIPT_VM_INVALID;
    was_active = instance->active;
    was_executing = instance->executing;
    instance->active = 1;
    instance->executing = 1;
    budget = instruction_budget;
    result = execute_block(vm, instance, result_script.root_node, &budget, 0);
    instance->executing = was_executing;
    if (!was_active && instance->active)
        instance->active = 0;
    return result == MW_SCRIPT_VM_RETURN ? MW_SCRIPT_VM_OK : result;
}

enum mw_script_vm_result mw_script_vm_run_once_for_instance(
    mw_script_vm *vm, const char *script_name,
    const char *instance_script_name, uint32_t instruction_budget)
{
    if (!instance_script_name)
        return MW_SCRIPT_VM_INVALID;
    return mw_script_vm_run_once_for_named_instance(vm, script_name,
        instance_script_name, instance_script_name, instruction_budget);
}

int mw_script_vm_is_running(const mw_script_vm *vm, const char *script_name)
{
    uint32_t i, script_index;
    mw_mws1_script script;
    if (!vm || !script_name ||
        mw_mws1_find_script_index(vm->package, script_name,
                                  &script_index, &script) != MW_MWS1_OK)
        return 0;
    for (i = 0; i < vm->instance_count; ++i)
        if (vm->instances[i].script_index == script_index &&
            (vm->instances[i].active || vm->instances[i].executing))
            return 1;
    return 0;
}

void mw_script_vm_stop(mw_script_vm *vm, const char *script_name)
{
    uint32_t i, script_index;
    mw_mws1_script script;
    if (!vm || !script_name ||
        mw_mws1_find_script_index(vm->package, script_name,
                                  &script_index, &script) != MW_MWS1_OK)
        return;
    for (i = 0; i < vm->instance_count; ++i)
        if (vm->instances[i].script_index == script_index)
            vm->instances[i].active = 0;
}

void mw_script_vm_stop_instance(mw_script_vm *vm, const char *script_name,
                                const char *instance_name)
{
    uint32_t script_index;
    mw_script_instance *instance;
    mw_mws1_script script;
    if (!vm || !script_name || !instance_name ||
        mw_mws1_find_script_index(vm->package, script_name,
                                  &script_index, &script) != MW_MWS1_OK)
        return;
    instance = find_instance(vm, script_index, instance_name);
    if (instance != NULL)
        instance->active = 0;
}

void mw_script_vm_stop_all(mw_script_vm *vm)
{
    uint32_t i;
    if (!vm) return;
    for (i = 0; i < vm->instance_count; ++i)
        vm->instances[i].active = 0;
}

void mw_script_vm_reset_instances(mw_script_vm *vm)
{
    if (vm == NULL) return;
    memset(vm->instances, 0, sizeof(vm->instances));
    vm->instance_count = 0;
}

enum mw_script_vm_result mw_script_vm_restore_named_instance(
    mw_script_vm *vm, const char *script_name, const char *instance_name,
    const float *locals, uint32_t local_count, int active)
{
    uint32_t script_index;
    mw_mws1_script script;
    mw_script_instance *instance;
    if (vm == NULL || script_name == NULL || instance_name == NULL
        || (local_count != 0 && locals == NULL)
        || (active != 0 && active != 1)
        || local_count > MW_SCRIPT_LOCAL_LIMIT
        || mw_mws1_find_script_index(vm->package, script_name,
                                     &script_index, &script) != MW_MWS1_OK
        || script.local_count != local_count)
        return MW_SCRIPT_VM_INVALID;
    instance = find_or_start_instance(vm, script_name, instance_name);
    if (instance == NULL)
        return MW_SCRIPT_VM_INVALID;
    if (local_count != 0)
        memcpy(instance->locals, locals, local_count * sizeof(*locals));
    instance->active = active;
    instance->executing = 0;
    return MW_SCRIPT_VM_OK;
}

enum mw_script_vm_result mw_script_vm_restore_instance(
    mw_script_vm *vm, const char *script_name, const float *locals,
    uint32_t local_count, int active)
{
    if (script_name == NULL)
        return MW_SCRIPT_VM_INVALID;
    return mw_script_vm_restore_named_instance(vm, script_name, script_name,
                                               locals, local_count, active);
}

enum mw_script_vm_result mw_script_vm_tick(mw_script_vm *vm,
                                            uint32_t instruction_budget)
{
    uint32_t i, count;
    enum mw_script_vm_result overall = MW_SCRIPT_VM_OK;
    if (!vm || !vm->package)
        return MW_SCRIPT_VM_INVALID;
    count = vm->instance_count;
    for (i = 0; i < count; ++i) {
        mw_script_instance *instance = &vm->instances[i];
        uint32_t budget = instruction_budget;
        enum mw_script_vm_result result;
        if (!instance->active) continue;
        instance->executing = 1;
        result = execute_block(vm, instance, instance->root_node, &budget, 0);
        instance->executing = 0;
        if (result != MW_SCRIPT_VM_OK && result != MW_SCRIPT_VM_RETURN && overall == MW_SCRIPT_VM_OK)
            overall = result;
    }
    return overall;
}

enum mw_script_vm_result mw_script_vm_get_global(const mw_script_vm *vm,
                                                  const char *name,
                                                  float *value)
{
    uint32_t index;
    if (!vm || !value || global_index(vm, name, &index) != MW_SCRIPT_VM_OK)
        return MW_SCRIPT_VM_INVALID;
    *value = vm->globals[index];
    return MW_SCRIPT_VM_OK;
}

enum mw_script_vm_result mw_script_vm_get_local_instance(
    const mw_script_vm *vm, const char *script_name,
    const char *instance_name, const char *local_name, float *value)
{
    uint32_t script_index, local_value_index;
    mw_mws1_script script;
    mw_script_instance definition;
    const mw_script_instance *instance;
    if (!vm || !vm->package || !script_name || !instance_name
        || !local_name || !value)
        return MW_SCRIPT_VM_INVALID;
    if (mw_mws1_find_script_index(vm->package, script_name,
                                  &script_index, &script) != MW_MWS1_OK)
        return MW_SCRIPT_VM_UNSUPPORTED;
    if (script.local_count > MW_SCRIPT_LOCAL_LIMIT)
        return MW_SCRIPT_VM_LIMIT;
    memset(&definition, 0, sizeof(definition));
    definition.script_index = script_index;
    definition.local_count = script.local_count;
    if (!local_index(vm, &definition, local_name, &local_value_index))
        return MW_SCRIPT_VM_NOT_FOUND;
    instance = find_const_instance(vm, script_index, instance_name);
    if (instance == NULL) {
        *value = 0.0f;
        return MW_SCRIPT_VM_OK;
    }
    if (local_value_index >= instance->local_count)
        return MW_SCRIPT_VM_INVALID;
    *value = instance->locals[local_value_index];
    return MW_SCRIPT_VM_OK;
}

enum mw_script_vm_result mw_script_vm_get_local(const mw_script_vm *vm,
                                                 const char *script_name,
                                                 const char *local_name,
                                                 float *value)
{
    if (!script_name)
        return MW_SCRIPT_VM_INVALID;
    return mw_script_vm_get_local_instance(vm, script_name, script_name,
                                           local_name, value);
}

enum mw_script_vm_result mw_script_vm_set_global(mw_script_vm *vm,
                                                  const char *name,
                                                  float value)
{
    uint32_t index;
    if (!vm || !isfinite(value) || global_index(vm, name, &index) != MW_SCRIPT_VM_OK)
        return MW_SCRIPT_VM_INVALID;
    vm->globals[index] = store_global_type(vm, index, value);
    return MW_SCRIPT_VM_OK;
}
