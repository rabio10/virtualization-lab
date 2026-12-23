# Step 1 

* VM componenents that can be part of the deployed VM state : 
    - CPU registers
    - Special registers (sregs)
    - Model-specific registers (msrs)
    - FPU state
    - Guest physical memory
    - Host file descriptors (for open files)

* VM image format : this file will contain this parts one after the other.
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

