# ScratchVM - Lab 3: VM Migration

**Group:** 6\
**Authors:** ABOUAISSA Rabii, AKHMARI Mohammed-Yassine, ELKASIRI Hajar, OUAHMANE Yassine, SADIKI Chayma\
**Course:** Virtualization M2 Mosig 2026/2027

## Table of contents

- [1. General architecture](#1-general-architecture)
  - [1.1 Roles](#11-roles)
  - [1.2 Interactions](#12-interactions)
  - [1.3 Workflow of the VM application](#13-workflow-of-the-vm-application)
- [2. Implementation](#2-implementation)
  - [2.1 VM state and image format](#21-vm-state-and-image-format)
  - [2.2 SAVE](#22-save)
  - [2.3 RESTORE](#23-restore)
  - [2.4 Bonus: migration between two VMMs](#24-bonus-migration-between-two-vmms)
  - [2.5 How to run](#25-how-to-run)
- [3. Challenges](#3-challenges)
  - [Limitations](#limitations)
- [Acknowledgements](#acknowledgements)

## 1. General architecture

### 1.1 Roles

| Entity | Role | In this lab |
|---|---|---|
| Hypervisor | Privileged software that uses the hardware virtualization support to run guests | KVM, in the Linux kernel |
| Virtual Machine Monitor (VMM) | User-space program that creates and configures the VM and handles its exits | `manager.c`, `syscall_handler.c`, `save.c`, `restore.c` |
| Virtual Machine (VM) | The guest: vCPU and guest physical memory | 1 vCPU, 0xF000 bytes of memory, a bootloader and a C application |

### 1.2 Interactions

![Interactions between the VM, the hypervisor (KVM) and the VMM](figures/interactions_detailed.png)

The VMM drives KVM with `ioctl()` calls (`KVM_CREATE_VM`, `KVM_CREATE_VCPU`, `KVM_SET_USER_MEMORY_REGION`, `KVM_SET_REGS`, `KVM_RUN`). When the guest does something that must be handled outside the VM, KVM returns from `KVM_RUN` with an exit reason.

The figure reads as a loop: (1) the VMM calls `ioctl(KVM_RUN)`, (2) KVM enters the VM and the guest code runs, (3) the guest executes `hlt`, which causes a VM exit to KVM, (4) `KVM_RUN` returns to the VMM with the reason `KVM_EXIT_HLT`. The VMM handles the system call and calls `KVM_RUN` again.

### 1.3 Workflow of the VM application

<!-- TODO: compare with our Lab 2 answers -->

1. The VMM creates the VM, the vCPU and the guest memory, builds the guest page tables (identity mapping) and loads the bootloader and the application.
2. The vCPU starts in `boot.asm` (real mode), switches to protected mode, then to long mode with paging.
3. The bootloader configures the `syscall` instruction (`EFER`, `LSTAR`, `STAR`) and jumps to the application in user mode with `sysret`.
4. When the application makes a system call, the CPU jumps to the guest handler (`LSTAR`), which executes `hlt`.
5. `hlt` causes a VM exit (`KVM_EXIT_HLT`). The VMM reads the syscall number in `rax`, performs the operation on the host and writes the result back in `rax`.
6. The VMM calls `KVM_RUN` again. The guest executes `sysret` and returns to the application.

For example, when the application calls `open()`, `rax` contains 2. The VMM translates the address of the path from guest to host memory, calls `open()` on the host and puts the file descriptor in `rax`, which the application receives as the return value. The descriptor therefore belongs to the VMM process, not to the VM, which is why the migration must also save the state of the open file.

## 2. Implementation

### 2.1 VM state and image format

The VM has no emulated device and system calls are synchronous, so there is no pending I/O to save. The image is a binary file written in this order:

| Offset | Size (bytes) | Content | Needed to |
|---|---|---|---|
| 0 | 144 | General purpose registers and `rip` (`kvm_regs`) | resume at the right instruction |
| 144 | 312 | Special registers (`kvm_sregs`): segments, control registers, `EFER` | stay in long mode with paging |
| 456 | 40 | MSRs `STAR` and `LSTAR` | keep system calls working |
| 496 | 416 | FPU and SSE state (`kvm_fpu`) | keep the floating-point and SSE state |
| 912 | 256 | Path of the open file | reopen the file |
| 1168 | 4 | Open flags | reopen the file with the same access mode |
| 1172 | 4 | File descriptor number | give the file the same descriptor |
| 1176 | 8 | File offset | continue at the same position |
| 1184 | 8 | Guest memory size | allocate the same amount of memory |
| 1192 | 61440 | Guest memory | recover the code, the stack and the page tables |

Total: 62632 bytes. There is no file header.

The KVM structures are defined in the [KVM API documentation](https://docs.kernel.org/virt/kvm/api.html). Their sizes on x86-64 were obtained with `sizeof` and match those listed in [kvm-bindings](https://docs.rs/crate/kvm-bindings/0.14.0/source/src/x86_64/bindings.rs). The MSR part is an 8-byte `kvm_msrs` header followed by two 16-byte `kvm_msr_entry`. The path length (256) and the guest memory size (`0xF000` = 61440) are constants of our code.

`STAR` and `LSTAR` are saved separately because `kvm_sregs` does not contain them. The boot code sets them, and it is not executed again on RESTORE.

### 2.2 SAVE

`SAVE()` in `app.c` issues the custom system call 3000. It follows the same path as the other system calls (section 1.3), then:

1. `syscall_handler()` calls `dump()` instead of a host system call;
2. `dump()` reads the vCPU state from KVM with `KVM_GET_REGS`, `KVM_GET_SREGS`, `KVM_GET_MSRS` and `KVM_GET_FPU`;
3. it writes this state, the open file information and the guest memory to `vm_state.dump`;
4. the handler returns 0, which stops the run loop: the VM is not resumed and the VMM exits.

Only the first `write()` has been done at this point: `Bye Bye !!!` is written after RESTORE.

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

**Triggering SAVE.** We first thought of using `exit()`, but the application must be able to continue after the restore. All system calls cause the same VM exit (`KVM_EXIT_HLT`), and only `rax` tells them apart, so we defined our own system call number (3000).

**Choosing what to save.** It was not obvious which parts of the VM belong in the image. Our rule is to save what the guest changed while running (registers, MSRs, FPU, memory, open file) and to leave out what the restore creates again by calling the same setup functions: the VM and vCPU, the CPUID and the `kvm_run` area.

**Saving the MSRs and the memory with the right size.** `sizeof` was misleading in both cases: `sizeof(struct kvm_msrs)` covers only the 8-byte header, not the entries, and `sizeof(memory)` is the size of a pointer. We allocate the header plus two entries and set their indices (`STAR`, `LSTAR`) before calling `KVM_GET_MSRS`, and `manager.c` now keeps the memory size (`get_memory_size()`).

**Keeping the same file descriptor.** The guest memory still holds the descriptor number (8), but the host file is closed when the first VMM exits. We reopen it and use `dup2()` to give it the same number.

**Resuming without overwriting the registers.** `launch_vm()` initializes `rip`, `r14` and `r15`, so it cannot be used after a restore. We added `restore_vcpu()` and `resume_vm()`.

**Reading an image without a file header.** The fields have no label, so the restore must read exactly the same sizes in the same order as `dump()`. We printed the values after reading them and compared them with the expected ones.

**Keeping all steps testable.** The network migration must not break the file-based version, so it is enabled by the `--net` option.

### Limitations

- One open file only.
- Both VMMs must run on the same machine and in the same directory: the file content is not transferred.
- The connection is not authenticated or encrypted.
- `dump()` does not check the result of the `KVM_GET_*` calls.

## Acknowledgements

- Course material: `INSTRUCTIONS.md` and the source code of the virtualization labs.
- Linux KVM API documentation: https://docs.kernel.org/virt/kvm/api.html
- `kvm-bindings` crate (sizes of the KVM structures): https://docs.rs/crate/kvm-bindings/0.14.0/source/src/x86_64/bindings.rs
- Linux manual pages (`syscall(2)`, `open(2)`, `dup2(2)`, `lseek(2)`, `socket(2)`): https://man7.org/linux/man-pages/
- LWN.net, "Using the KVM API" (Josh Triplett): https://lwn.net/Articles/658511/
- Josh Triplett, "Build your own virtual machine with /dev/kvm and Rust!" (!!Con 2019, video): https://www.youtube.com/watch?v=A_diEEpAfpM
- rust-vmm project (virtualization components in Rust): https://github.com/rust-vmm/rust-vmm
