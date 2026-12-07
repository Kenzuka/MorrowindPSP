#include "components/script/vm.h"

#include <stdio.h>
#include <string.h>

static int stub_native(void *userdata, const char *reference,
                       const char *function,
                       const mw_script_value *arguments,
                       uint32_t argument_count, mw_script_value *result)
{
    (void)userdata;
    (void)reference;
    (void)function;
    (void)arguments;
    (void)argument_count;
    memset(result, 0, sizeof(*result));
    return 1;
}

int main(int argc, char **argv)
{
    mw_mws1_file package;
    mw_script_vm vm;
    unsigned int frame;

    if (argc != 2) {
        fprintf(stderr, "usage: %s scripts.mws\n", argv[0]);
        return 2;
    }
    if (mw_mws1_open(&package, argv[1]) != MW_MWS1_OK)
        return 1;
    if (mw_script_vm_init(&vm, &package, stub_native, NULL)
            != MW_SCRIPT_VM_OK
        || mw_script_vm_start(&vm, "Main") != MW_SCRIPT_VM_OK) {
        mw_mws1_close(&package);
        return 1;
    }
    for (frame = 0; frame < 60; ++frame) {
        enum mw_script_vm_result result = mw_script_vm_tick(&vm, 128);
        if (result == MW_SCRIPT_VM_INVALID || result == MW_SCRIPT_VM_MEMORY) {
            mw_script_vm_shutdown(&vm);
            mw_mws1_close(&package);
            fprintf(stderr, "VM failed on tick %u: %d\n", frame, result);
            return 1;
        }
    }
    printf("MWS1 VM passed: 60 bounded Main ticks, %lu active instances\n",
           (unsigned long)vm.instance_count);
    mw_script_vm_shutdown(&vm);
    mw_mws1_close(&package);
    return 0;
}
