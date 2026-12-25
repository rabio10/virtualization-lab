# Step 1 

* VM components that can be part of the deployed VM state : 
    - CPU registers
    - Special registers (sregs)
    - Model-specific registers (msrs)
    - FPU state
    - Guest physical memory
    - Host file descriptors (for open files)
    - Devices and pending IO requests: none to save. This VM has no emulated device, and system calls are executed synchronously by the VMM, so no IO is pending at SAVE time.

* VM image format : this file will contain these parts one after the other.
    - kvm_regs : cpu registers 
    - kvm_sregs : special registers
    - MSR block : we want to save just the STAR and LSTAR entries (seen from boot.asm)
    - kvm_fpu : FPU state (Floating-point unit)
    - path: file path that was opened in the app.c that we get from the syscall open when it gets called
    - flags: file open flags (they are declared in app.c and passed to syscall handler)
    - fd: file descriptor returned by the open syscall in syscall_handler 
    - offset: current file offset of the open file
    - memory size: size of the guest physical memory
    - memory: guest physical memory of the specified size

* dump() function called by a custom syscall that we defined and it's handled in the syscall_handler.c file. dump() is defined in syscall_handler.c

# Step 2

* SAVE() function in app.c triggers a custom syscall we made (3000). 
    - the syscall triggers a vm exit (runs vmexit_handler() in manager.c)
    - since the exit reason is a syscall that was called, so the case is KVM_EXIT_HLT. (it calls syscall_handler())
    - syscall_handler() then calls dump() to save the VM state into the VM image file. and exit VMM.

# Step 3

* RESTORE is implemented in vm_src/src/restore.c and run with `make restore`. It creates a new VMM process that rebuilds the VM from vm_state.dump.

1. Read the VM image file, in the same order as dump() wrote it. Every read is checked.
2. Create a blank VM:
    - create_vm() creates the VM
    - create_bootstrap() creates the vCPU, sets its CPUID and maps the kvm_run area
    - add_memory() allocates the guest memory, with the size read from the image
    - the saved memory is then copied into it
    - load_file() and create_stack() are not needed: code, stack and page tables are already in the saved memory
3. Restore the vCPU with restore_vcpu() (manager.c): KVM_SET_SREGS, KVM_SET_MSRS, KVM_SET_FPU and KVM_SET_REGS.
4. Restore the open file. The host file descriptor was lost when the first VMM exited:
    - reopen the file without O_CREAT and O_TRUNC, to keep its content
    - use dup2() to put it on the same fd number (8), because the guest application still holds it
    - use lseek() to go back to the saved offset (16)
5. Resume the VM with resume_vm() (manager.c): a KVM_RUN loop that reuses vmexit_handler(). launch_vm() cannot be used because it overwrites the registers.

* Where execution resumes: the saved RIP points to the `sysret` instruction that follows `hlt` in the syscall handler of boot.asm. sysret returns to the application (address in RCX, flags in R11), right after SAVE(). The application then writes "Bye Bye !!!", closes the file and exits.

* Limitations: restore must be run from vm_src/ (relative paths), only one open file is supported, and the file must not be modified between SAVE and RESTORE.
