#include "../../vm_manager/manager.h"
#include "../../load_manager/loader.h"
#include "../../utils/util.h"
#include "../../memory_manager/memory.h"
#include <netinet/in.h>
#include <sys/socket.h>
#include "../../utils/migration.h"

/* fread with error checking */
static void read_or_die(void *dst, size_t size, FILE *f)
{
    if (fread(dst, 1, size, f) != size)
        errx(1, "vm_state.dump: incomplete read");
}

/* Wait for the VMM client and return the connection as a stream */
static FILE *receive_vm_state(void)
{
    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server == -1)
        err(1, "socket");

    /* allow restarting the server right away on the same port */
    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(MIGRATION_PORT),
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK),
    };
    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) == -1)
        err(1, "bind");
    if (listen(server, 1) == -1)
        err(1, "listen");

    fprintf(stderr, "VMM server: waiting on port %d\n", MIGRATION_PORT);
    int conn = accept(server, NULL, NULL);
    if (conn == -1)
        err(1, "accept");
    close(server);

    FILE *f = fdopen(conn, "rb");
    if (!f)
        err(1, "fdopen");
    return f;
}


int main(int argc, char *argv[])
{
    struct kvm_regs regs;
    struct kvm_sregs sregs;
    struct kvm_fpu fpu;
    size_t msrs_size = sizeof(struct kvm_msrs) + 2 * sizeof(struct kvm_msr_entry);
    struct kvm_msrs *msrs = malloc(msrs_size);

    /* 1. Read the VM state: from the image file, or from the network (--net) */
    FILE *f;
    if (argc > 1 && strcmp(argv[1], "--net") == 0)
        f = receive_vm_state();
    else
        f = fopen("vm_state.dump", "rb");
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