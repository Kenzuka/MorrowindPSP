#include "components/script/vm.h"

#include <stdio.h>
#include <string.h>

static void put_u16(FILE *file, uint16_t value)
{
    fputc((int)(value & 0xffu), file);
    fputc((int)((value >> 8) & 0xffu), file);
}

static void put_u32(FILE *file, uint32_t value)
{
    fputc((int)(value & 0xffu), file);
    fputc((int)((value >> 8) & 0xffu), file);
    fputc((int)((value >> 16) & 0xffu), file);
    fputc((int)((value >> 24) & 0xffu), file);
}

static void put_node(FILE *file, uint8_t kind, uint16_t child_count,
                     float number, uint32_t text_offset, uint32_t first_child)
{
    uint32_t number_bits;
    memcpy(&number_bits, &number, sizeof(number_bits));
    fputc(kind, file);
    fputc(0, file);
    put_u16(file, child_count);
    put_u32(file, number_bits);
    put_u32(file, text_offset);
    put_u32(file, first_child);
}

static int write_package(const char *path)
{
    FILE *file = fopen(path, "wb");
    unsigned i;
    if (!file)
        return 0;
    fwrite("MWS1", 1, 4, file);
    put_u32(file, 2);
    put_u32(file, 2);   /* scripts */
    put_u32(file, 2);   /* locals */
    put_u32(file, 8);   /* nodes */
    put_u32(file, 6);   /* child links */
    put_u32(file, 0);   /* globals */
    put_u32(file, 48);  /* script table */
    put_u32(file, 80);  /* local table */
    put_u32(file, 96);  /* global table */
    put_u32(file, 96);  /* node table */
    put_u32(file, 224); /* child links */

    put_u32(file, 248); /* actor script name */
    put_u32(file, 0);
    put_u32(file, 1);
    put_u32(file, 0);   /* empty actor block */
    put_u32(file, 260); /* dialogue script name */
    put_u32(file, 1);
    put_u32(file, 1);
    put_u32(file, 1);   /* dialogue result block */

    put_u32(file, 269); /* actor local name */
    fputc(1, file);
    fputc(0, file); fputc(0, file); fputc(0, file);
    put_u32(file, 269); /* dialogue result has the same local layout */
    fputc(1, file);
    fputc(0, file); fputc(0, file); fputc(0, file);

    put_node(file, 3, 0, 0.0f, 0, 0);     /* actor block */
    put_node(file, 3, 1, 0.0f, 0, 0);     /* dialogue block -> set */
    put_node(file, 3, 3, 0.0f, 0, 1);     /* set local to number */
    put_node(file, 2, 0, 0.0f, 275, 0);   /* "set" */
    put_node(file, 3, 2, 0.0f, 0, 4);     /* local expression */
    put_node(file, 2, 0, 0.0f, 279, 0);   /* "l" */
    put_node(file, 2, 0, 0.0f, 269, 0);   /* "state" */
    put_node(file, 1, 0, 42.0f, 0, 0);    /* assigned value */
    put_u32(file, 2); put_u32(file, 3); put_u32(file, 4);
    put_u32(file, 7); put_u32(file, 5); put_u32(file, 6);
    fwrite("actorscript\0dialogue\0state\0set\0l\0", 1, 33, file);
    fclose(file);
    (void)i;
    return 1;
}

static const mw_script_instance *find_named(const mw_script_vm *vm,
                                            const char *instance_name)
{
    uint32_t i;
    for (i = 0; i < vm->instance_count; ++i)
        if (strcmp(vm->instances[i].instance_name, instance_name) == 0)
            return &vm->instances[i];
    return NULL;
}

int main(void)
{
    const char *path = "/tmp/mwpsp-mws1-named-instances.mws";
    mw_mws1_file package;
    mw_script_vm vm;
    float value = -1.0f;
    const float saved_local = 7.0f;
    char long_name[MW_SCRIPT_INSTANCE_NAME_CAPACITY + 1];
    int ok = 0;

    memset(long_name, 'x', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    if (!write_package(path) || mw_mws1_open(&package, path) != MW_MWS1_OK)
        return 1;
    if (mw_script_vm_init(&vm, &package, NULL, NULL) != MW_SCRIPT_VM_OK) {
        mw_mws1_close(&package);
        remove(path);
        return 1;
    }

    ok = mw_script_vm_start_instance(&vm, "ActorScript", "cell#1#a") == MW_SCRIPT_VM_OK
        && mw_script_vm_start_instance(&vm, "ActorScript", "cell#2#a") == MW_SCRIPT_VM_OK
        && mw_script_vm_start_instance(&vm, "ActorScript", "") == MW_SCRIPT_VM_INVALID
        && mw_script_vm_start_instance(&vm, "ActorScript", long_name) == MW_SCRIPT_VM_INVALID
        && mw_script_vm_start_instance(&vm, "MissingScript", "cell#3#a") == MW_SCRIPT_VM_UNSUPPORTED
        && vm.instance_count == 2
        && mw_script_vm_start_instance(&vm, "ActorScript", "cell#1#a") == MW_SCRIPT_VM_OK
        && vm.instance_count == 2;
    if (!ok) goto fail;

    ok = mw_script_vm_run_once_for_named_instance(&vm, "Dialogue", "ActorScript",
            "cell#1#a", 64) == MW_SCRIPT_VM_OK
        && mw_script_vm_get_local_instance(&vm, "ActorScript", "cell#1#a", "state",
            &value) == MW_SCRIPT_VM_OK && value == 42.0f
        && mw_script_vm_get_local_instance(&vm, "ActorScript", "cell#2#a", "state",
            &value) == MW_SCRIPT_VM_OK && value == 0.0f
        && mw_script_vm_get_local_instance(&vm, "ActorScript", "cell#9#z", "state",
            &value) == MW_SCRIPT_VM_OK && value == 0.0f
        && mw_script_vm_get_local_instance(&vm, "ActorScript", "cell#1#a", "missing",
            &value) == MW_SCRIPT_VM_NOT_FOUND;
    if (!ok) goto fail;

    ok = mw_script_vm_restore_named_instance(&vm, "ActorScript", "cell#2#a",
            &saved_local, 1, 1) == MW_SCRIPT_VM_OK
        && mw_script_vm_get_local_instance(&vm, "ActorScript", "cell#2#a", "state",
            &value) == MW_SCRIPT_VM_OK && value == 7.0f
        && mw_script_vm_get_local_instance(&vm, "ActorScript", "cell#1#a", "state",
            &value) == MW_SCRIPT_VM_OK && value == 42.0f;
    if (!ok) goto fail;

    mw_script_vm_stop_instance(&vm, "ActorScript", "cell#2#a");
    ok = find_named(&vm, "cell#2#a") != NULL
        && find_named(&vm, "cell#2#a")->active == 0
        && find_named(&vm, "cell#1#a")->active == 1
        && mw_script_vm_is_running(&vm, "ActorScript") == 1;
    if (!ok) goto fail;

    ok = mw_script_vm_run_once_for_named_instance(&vm, "Dialogue", "ActorScript",
            "cell#2#a", 64) == MW_SCRIPT_VM_OK
        && find_named(&vm, "cell#2#a")->active == 0
        && mw_script_vm_get_local_instance(&vm, "ActorScript", "cell#2#a", "state",
            &value) == MW_SCRIPT_VM_OK && value == 42.0f;
    if (!ok) goto fail;

    ok = mw_script_vm_restore_named_instance(&vm, "ActorScript", "cell#4#b",
            &saved_local, 1, 0) == MW_SCRIPT_VM_OK
        && vm.instance_count == 3
        && find_named(&vm, "cell#4#b")->active == 0
        && mw_script_vm_get_local_instance(&vm, "ActorScript", "cell#4#b", "state",
            &value) == MW_SCRIPT_VM_OK && value == 7.0f;
    if (!ok) goto fail;

    mw_script_vm_stop_instance(&vm, "ActorScript", "missing#instance");
    mw_script_vm_stop_instance(&vm, "MissingScript", "cell#1#a");
    ok = find_named(&vm, "cell#1#a")->active == 1 && vm.instance_count == 3;
    if (!ok) goto fail;

    ok = mw_script_vm_run_once_for_instance(&vm, "Dialogue", "ActorScript",
            64) == MW_SCRIPT_VM_OK
        && find_named(&vm, "ActorScript") != NULL
        && mw_script_vm_get_local(&vm, "ActorScript", "state", &value)
            == MW_SCRIPT_VM_OK && value == 42.0f
        && vm.instance_count == 4
        && mw_script_vm_get_local(&vm, "ActorScript", "state", &value) == MW_SCRIPT_VM_OK;
    if (!ok) goto fail;

    mw_script_vm_stop(&vm, "ActorScript");
    ok = find_named(&vm, "cell#1#a")->active == 0
        && find_named(&vm, "ActorScript")->active == 0
        && mw_script_vm_is_running(&vm, "ActorScript") == 0;
    if (!ok) goto fail;

    mw_script_vm_shutdown(&vm);
    mw_mws1_close(&package);
    remove(path);
    puts("MWS1 named script instances passed");
    return 0;

fail:
    mw_script_vm_shutdown(&vm);
    mw_mws1_close(&package);
    remove(path);
    fprintf(stderr, "MWS1 named script instances failed\n");
    return 1;
}
