#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <limits.h>
#include <kvm.h>
#include <nlist.h>

int main(void) {
    kvm_t *kd;
    char errbuf[_POSIX2_LINE_MAX];
    char cur_os[8];
    const char new_os[8] = "GothBSD";
    struct nlist nl[2];

    /* 1. Initialize the symbol lookup list */
    memset(nl, 0, sizeof(nl));
    nl[0].n_name = "ostype";
    nl[1].n_name = NULL;

    /* 2. Open live kernel virtual memory (/dev/kmem) for read/write */
    kd = kvm_openfiles(NULL, NULL, NULL, O_RDWR, errbuf);
    if (kd == NULL) {
        fprintf(stderr, "kvm_openfiles failed: %s\n", errbuf);
        return EXIT_FAILURE;
    }

    /* 3. Resolve the memory address of the 'ostype' symbol */
    if (kvm_nlist(kd, nl) < 0 || nl[0].n_value == 0) {
        fprintf(stderr, "Failed to locate 'ostype' symbol: %s\n", kvm_geterr(kd));
        kvm_close(kd);
        return EXIT_FAILURE;
    }

    /* 4. Read the current string to ensure safe 8-byte alignment */
    if (kvm_read(kd, nl[0].n_value, cur_os, sizeof(cur_os)) != sizeof(cur_os)) {
        fprintf(stderr, "kvm_read failed: %s\n", kvm_geterr(kd));
        kvm_close(kd);
        return EXIT_FAILURE;
    }

    cur_os[7] = '\0';
    printf("Current ostype at 0x%lx: %s\n", (unsigned long)nl[0].n_value, cur_os);

    /* 5. Overwrite with "GothBSD\0" (exact same 8-byte footprint) */
    if (kvm_write(kd, nl[0].n_value, new_os, sizeof(new_os)) != sizeof(new_os)) {
        fprintf(stderr, "kvm_write failed: %s\n", kvm_geterr(kd));
        kvm_close(kd);
        return EXIT_FAILURE;
    }

    printf("Successfully patched ostype to: %s\n", new_os);

    kvm_close(kd);
    return EXIT_SUCCESS;
}

