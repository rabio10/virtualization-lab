#include "../../vm_manager/manager.h"
#include "../../load_manager/loader.h"
#include "../../utils/util.h"
#include "../../memory_manager/memory.h"

/* fread with error checking */
static void read_or_die(void *dst, size_t size, FILE *f)
{
    if (fread(dst, 1, size, f) != size)
        errx(1, "vm_state.dump: incomplete read");
}

int main(void)
{
    struct kvm_regs regs;
    struct kvm_sregs sregs;
    struct kvm_fpu fpu;
    size_t msrs_size = sizeof(struct kvm_msrs) + 2 * sizeof(struct kvm_msr_entry);
    struct kvm_msrs *msrs = malloc(msrs_size);

    /* 1. Read the VM image file */
    FILE *f = fopen("vm_state.dump", "rb");
    if (!f)
        err(1, "vm_state.dump");

    /* vCPU state */
    read_or_die(&regs, sizeof(regs), f);
    read_or_die(&sregs, sizeof(sregs), f);
    read_or_die(msrs, msrs_size, f);
    read_or_die(&fpu, sizeof(fpu), f);

    /* Open file state (same order as dump_fd) */
    char path[256];
    int flags, saved_fd;
    off_t offset;
    read_or_die(path, sizeof(path), f);
    read_or_die(&flags, sizeof(flags), f);
    read_or_die(&saved_fd, sizeof(saved_fd), f);
    read_or_die(&offset, sizeof(offset), f);

    /* Guest memory size */
    size_t mem_size;
    read_or_die(&mem_size, sizeof(mem_size), f);

    /* 2. Create a blank VM and load the memory */
    create_vm();                              /* the VM */
    create_bootstrap();                       /* the vCPU, its CPUID and the run area */
    add_memory(mem_size, 0);                  /* empty RAM at guest physical address 0 */
    read_or_die(get_memory(), mem_size, f);   /* copy the saved RAM */

    fclose(f);

    /* 3. Restore the vCPU */
    restore_vcpu(&regs, &sregs, msrs, &fpu);
    free(msrs);

    /* 4. Restore the file on the same fd (without truncating it) */
    int fd = open(path, flags & ~(O_CREAT | O_EXCL | O_TRUNC));
    if (fd == -1)
        err(1, "open %s", path);
    if (fd != saved_fd) {
        if (dup2(fd, saved_fd) == -1)
            err(1, "dup2");
        close(fd);
    }
    if (lseek(saved_fd, offset, SEEK_SET) == -1)
        err(1, "lseek");

    /* 5. Resume the VM */
    printf("VM_APP - RESTORE OPERATION\n");
    resume_vm();
    return 0;
}