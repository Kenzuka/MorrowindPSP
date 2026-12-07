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

int main(void)
{
    const char *path = "/tmp/mwpsp-mws1-locals.mws";
    mw_mws1_file package;
    mw_script_vm vm;
    float value = -1.0f;
    const float saved_local = 7.0f;
    int ok = 0;
    enum mw_script_vm_result result;
    if (!write_package(path) || mw_mws1_open(&package, path) != MW_MWS1_OK)
        return 1;
    if (mw_script_vm_init(&vm, &package, NULL, NULL) != MW_SCRIPT_VM_OK) {
        mw_mws1_close(&package);
        remove(path);
        return 1;
    }
    ok = mw_script_vm_get_local(&vm, "ActorScript", "State", &value)
            == MW_SCRIPT_VM_OK && value == 0.0f
        && mw_script_vm_get_local(&vm, "ActorScript", "missing", &value)
            == MW_SCRIPT_VM_NOT_FOUND
        && mw_script_vm_restore_instance(&vm, "ActorScript", &saved_local,
                                         1, 0) == MW_SCRIPT_VM_OK
        && mw_script_vm_run_once_for_instance(&vm, "Dialogue", "ActorScript",
                                               64) == MW_SCRIPT_VM_OK
        && mw_script_vm_get_local(&vm, "ActorScript", "state", &value)
            == MW_SCRIPT_VM_OK && value == 42.0f;
    if (ok) {
        result = mw_script_vm_restore_instance(&vm, "ActorScript", &saved_local, 1, 0);
        ok = result == MW_SCRIPT_VM_OK
            && mw_script_vm_run_once(&vm, "Dialogue", 64) == MW_SCRIPT_VM_OK
            && mw_script_vm_get_local(&vm, "ActorScript", "state", &value)
                == MW_SCRIPT_VM_OK && value == saved_local;
    }
    if (ok) {
        ok = mw_script_vm_get_local(&vm, "MissingScript", "state", &value)
            == MW_SCRIPT_VM_UNSUPPORTED
            && mw_script_vm_run_once_for_instance(&vm, "Dialogue", "ActorScript",
                                                   64) == MW_SCRIPT_VM_OK;
    }
    mw_script_vm_shutdown(&vm);
    mw_mws1_close(&package);
    remove(path);
    if (!ok) {
        fprintf(stderr, "MWS1 actor-local execution failed\n");
        return 1;
    }
    puts("MWS1 actor-local execution passed");
    return 0;
}
