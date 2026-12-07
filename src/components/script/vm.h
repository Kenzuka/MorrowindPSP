#ifndef MWPSP_SCRIPT_VM_H
#define MWPSP_SCRIPT_VM_H

#include "components/script/mws1.h"

#define MW_SCRIPT_VALUE_TEXT_CAPACITY 96
#define MW_SCRIPT_INSTANCE_NAME_CAPACITY 256
#define MW_SCRIPT_INSTANCE_LIMIT 512
#define MW_SCRIPT_LOCAL_LIMIT 64
#define MW_SCRIPT_ARGUMENT_LIMIT 16

typedef struct mw_script_value {
    float number;
    char text[MW_SCRIPT_VALUE_TEXT_CAPACITY];
    int is_string;
} mw_script_value;

typedef int (*mw_script_native_fn)(void *userdata,
                                   const char *reference,
                                   const char *function,
                                   const mw_script_value *arguments,
                                   uint32_t argument_count,
                                   mw_script_value *result);

typedef struct mw_script_instance {
    uint32_t script_index;
    uint32_t root_node;
    uint32_t local_count;
    char instance_name[MW_SCRIPT_INSTANCE_NAME_CAPACITY];
    float locals[MW_SCRIPT_LOCAL_LIMIT];
    int active;
    int executing;
} mw_script_instance;

typedef struct mw_script_vm {
    const mw_mws1_file *package;
    mw_script_native_fn native_function;
    void *userdata;
    float *globals;
    mw_script_instance instances[MW_SCRIPT_INSTANCE_LIMIT];
    uint32_t instance_count;
    uint32_t instruction_budget;
} mw_script_vm;

enum mw_script_vm_result {
    MW_SCRIPT_VM_OK = 0,
    MW_SCRIPT_VM_INVALID = -1,
    MW_SCRIPT_VM_LIMIT = -2,
    MW_SCRIPT_VM_UNSUPPORTED = -3,
    MW_SCRIPT_VM_MEMORY = -4,
    MW_SCRIPT_VM_NOT_FOUND = -5,
    MW_SCRIPT_VM_RETURN = 1
};

enum mw_script_vm_result mw_script_vm_init(mw_script_vm *vm,
                                            const mw_mws1_file *package,
                                            mw_script_native_fn native_function,
                                            void *userdata);
void mw_script_vm_shutdown(mw_script_vm *vm);
enum mw_script_vm_result mw_script_vm_start(mw_script_vm *vm,
                                             const char *script_name);
/* Start or resume a separate local-script instance, identified by instance_name. */
enum mw_script_vm_result mw_script_vm_start_instance(
    mw_script_vm *vm, const char *script_name, const char *instance_name);
enum mw_script_vm_result mw_script_vm_run_once(mw_script_vm *vm,
                                                const char *script_name,
                                                uint32_t instruction_budget);
/* Execute a one-shot result script in a compatible actor instance so its
   local reads/writes and implicit native reference use that actor's state. */
enum mw_script_vm_result mw_script_vm_run_once_for_instance(
    mw_script_vm *vm, const char *script_name,
    const char *instance_script_name, uint32_t instruction_budget);
enum mw_script_vm_result mw_script_vm_run_once_for_named_instance(
    mw_script_vm *vm, const char *script_name,
    const char *instance_script_name, const char *instance_name,
    uint32_t instruction_budget);
int mw_script_vm_is_running(const mw_script_vm *vm, const char *script_name);
void mw_script_vm_stop(mw_script_vm *vm, const char *script_name);
void mw_script_vm_stop_instance(mw_script_vm *vm, const char *script_name,
                                const char *instance_name);
void mw_script_vm_stop_all(mw_script_vm *vm);
void mw_script_vm_reset_instances(mw_script_vm *vm);
enum mw_script_vm_result mw_script_vm_restore_instance(
    mw_script_vm *vm, const char *script_name, const float *locals,
    uint32_t local_count, int active);
enum mw_script_vm_result mw_script_vm_restore_named_instance(
    mw_script_vm *vm, const char *script_name, const char *instance_name,
    const float *locals, uint32_t local_count, int active);
enum mw_script_vm_result mw_script_vm_tick(mw_script_vm *vm,
                                            uint32_t instruction_budget);
enum mw_script_vm_result mw_script_vm_get_global(const mw_script_vm *vm,
                                                  const char *name,
                                                  float *value);
/* Read an actor script local by runtime instance name and declared local name.
   A defined local with no started instance has Morrowind's initial value 0. */
enum mw_script_vm_result mw_script_vm_get_local(const mw_script_vm *vm,
                                                 const char *script_name,
                                                 const char *local_name,
                                                 float *value);
enum mw_script_vm_result mw_script_vm_get_local_instance(
    const mw_script_vm *vm, const char *script_name,
    const char *instance_name, const char *local_name, float *value);
enum mw_script_vm_result mw_script_vm_set_global(mw_script_vm *vm,
                                                  const char *name,
                                                  float value);

#endif
