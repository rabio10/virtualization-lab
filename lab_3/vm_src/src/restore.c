#include "../../vm_manager/manager.h"
#include "../../load_manager/loader.h"
#include "../../utils/util.h"
#include "../../memory_manager/memory.h"

/* fread avec vérification d'erreur */
static void read_or_die(void *dst, size_t size, FILE *f)
{
    if (fread(dst, 1, size, f) != size)
        errx(1, "vm_state.dump : lecture incomplete");
}

int main(void)
{
    struct kvm_regs regs;
    struct kvm_sregs sregs;
    struct kvm_fpu fpu;
    size_t msrs_size = sizeof(struct kvm_msrs) + 2 * sizeof(struct kvm_msr_entry);
    struct kvm_msrs *msrs = malloc(msrs_size);

    /* 1. Lire l'image de la VM */
    FILE *f = fopen("vm_state.dump", "rb");
    if (!f)
        err(1, "vm_state.dump");

    /* Le vCPU */
    read_or_die(&regs, sizeof(regs), f);
    read_or_die(&sregs, sizeof(sregs), f);
    read_or_die(msrs, msrs_size, f);
    read_or_die(&fpu, sizeof(fpu), f);

    /* Le fichier ouvert (ordre de dump_fd) */
    char path[256];
    int flags, saved_fd;
    off_t offset;
    read_or_die(path, sizeof(path), f);
    read_or_die(&flags, sizeof(flags), f);
    read_or_die(&saved_fd, sizeof(saved_fd), f);
    read_or_die(&offset, sizeof(offset), f);

    /* Taille de la memoire */
    size_t mem_size;
    read_or_die(&mem_size, sizeof(mem_size), f);

    printf("rax=%llu rip=0x%llx\n", regs.rax, regs.rip);
    printf("path=%s flags=%d fd=%d offset=%ld mem_size=%zu\n",
           path, flags, saved_fd, offset, mem_size);

    /* 2. Creer une VM vierge et charger la memoire */
    /* 3. Restaurer le vCPU */
    /* 4. Restaurer le fichier */
    /* 5. Relancer la VM */

    fclose(f);   /* a deplacer apres la lecture de la memoire */
    return 0;
}