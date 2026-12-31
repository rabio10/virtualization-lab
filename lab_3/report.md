# ScratchVM - Lab 3: VM Migration

**Group:** 6\
**Authors:** ABOUISSA Rabii, AKHMARI Mohammed-Yassine, ELKASIRI Hajar, OUAHMANE Yassine, SADIKI Chayma\
**Course:** Virtualization M2 Mosig 2026/2027

## 1. General architecture

### 1.1 Roles

| Entity | Role | In this lab |
|---|---|---|
| Hypervisor | Privileged software that uses the hardware virtualization support to run guests | KVM, in the Linux kernel |
| Virtual Machine Monitor (VMM) | User-space program that creates and configures the VM and handles its exits | `manager.c`, `syscall_handler.c`, `save.c`, `restore.c` |
| Virtual Machine (VM) | The guest: vCPU and guest physical memory | 1 vCPU, 0xF000 bytes of memory, a bootloader and a C application |

### 1.2 Interactions

![Interactions between the VM, the hypervisor (KVM) and the VMM](figures/interactions.png)

The VMM drives KVM with `ioctl()` calls (`KVM_CREATE_VM`, `KVM_CREATE_VCPU`, `KVM_SET_USER_MEMORY_REGION`, `KVM_SET_REGS`, `KVM_RUN`). When the guest does something that must be handled outside the VM, KVM returns from `KVM_RUN` with an exit reason.

### 1.3 Workflow of the VM application

<!-- TODO: compare with our Lab 2 answers -->

1. The VMM creates the VM, the vCPU and the guest memory, builds the guest page tables (identity mapping) and loads the bootloader and the application.
2. The vCPU starts in `boot.asm` (real mode), switches to protected mode, then to long mode with paging.
3. The bootloader configures the `syscall` instruction (`EFER`, `LSTAR`, `STAR`) and jumps to the application in user mode with `sysret`.
4. When the application makes a system call, the CPU jumps to the guest handler (`LSTAR`), which executes `hlt`.
5. `hlt` causes a VM exit (`KVM_EXIT_HLT`). The VMM reads the syscall number in `rax`, performs the operation on the host and writes the result back in `rax`.
6. The VMM calls `KVM_RUN` again. The guest executes `sysret` and returns to the application.

## 2. Implementation

### 2.1 VM state and image format

The VM has no emulated device and system calls are synchronous, so there is no pending I/O to save. The image is a binary file written in this order:

| Offset | Size (bytes) | Content |
|---|---|---|
| 0 | 144 | General purpose registers (`kvm_regs`) |
| 144 | 312 | Special registers (`kvm_sregs`) |
| 456 | 40 | MSRs `STAR` and `LSTAR` |
| 496 | 416 | FPU state (`kvm_fpu`) |
| 912 | 256 | Path of the open file |
| 1168 | 4 | Open flags |
| 1172 | 4 | File descriptor number |
| 1176 | 8 | File offset |
| 1184 | 8 | Guest memory size |
| 1192 | 61440 | Guest memory |

Total: 62632 bytes.

### 2.2 SAVE

`SAVE()` in `app.c` issues the custom system call 3000. It follows the usual syscall path and reaches `syscall_handler()`, which calls `dump()` and then returns 0 to stop the run loop. The VMM exits.

![SAVE: the application stops after the first write](figures/save.png)

![Values read back from the VM image](figures/dump.png)

The saved `rip` (0x8099) is `LSTAR` + 1: it points to the `sysret` that follows `hlt`.

### 2.3 RESTORE

`restore.c`:

1. reads the image in the order it was written, checking every read;
2. creates a blank VM and copies the saved memory into it;
3. restores the vCPU with `restore_vcpu()`;
4. reopens the file without `O_CREAT` and `O_TRUNC`, moves it to the saved descriptor number with `dup2()` and sets the offset with `lseek()`;
5. resumes execution with `resume_vm()`.

![RESTORE: the application resumes and finishes](figures/restore.png)

### 2.4 Bonus: migration between two VMMs

The same state is sent over a TCP connection on the loopback interface (port 5555). The server (`restore --net`) waits for the client, and the client (`save --net`) sends the state on SAVE. The file mode is kept.

![Server (restore) and client (save)](figures/network.png)

### 2.5 How to run

From `lab_3/vm_src/`:

| Mode | Commands |
|---|---|
| Image file | `make save`, then `make restore` |
| Network | `make restore_net` (terminal 1), then `make save_net` (terminal 2) |

## 3. Challenges

<!-- difficulties met on SAVE -->

**Keeping the same file descriptor.** The guest memory still holds the descriptor number (8), but the host file is closed when the first VMM exits. We reopen it and use `dup2()` to give it the same number.

**Resuming without overwriting the registers.** `launch_vm()` initializes `rip`, `r14` and `r15`, so it cannot be used after a restore. We added `restore_vcpu()` and `resume_vm()`.

**Reading an image without headers.** The fields have no label, so the restore must read exactly the same sizes in the same order as `dump()`. We printed the values after reading them and compared them with the expected ones.

**Keeping all steps testable.** The network migration must not break the file-based version, so it is enabled by the `--net` option.

### Limitations

- One open file only.
- Both VMMs must run on the same machine and in the same directory: the file content is not transferred.
- The connection is not authenticated or encrypted.
- `dump()` does not check the result of the `KVM_GET_*` calls.

## Acknowledgements

- Course material: `INSTRUCTIONS.md` and the source code of the virtualization labs.
- Linux KVM API documentation: https://docs.kernel.org/virt/kvm/api.html
- Linux manual pages (`syscall(2)`, `open(2)`, `dup2(2)`, `lseek(2)`, `socket(2)`): https://man7.org/linux/man-pages/
- LWN.net, "Using the KVM API" (Josh Triplett): https://lwn.net/Articles/658511/