#include <sys/param.h>
#include <sys/mount.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>

struct umsbsd_args {
    char *target;
};

int
main(int argc, char *argv[])
{
    struct umsbsd_args args;

    if (argc != 3) {
        fprintf(stderr, "usage: ldums <dos_dir> <mount_point>\n");
        return 1;
    }

    args.target = argv[1];
    if (mount("umsbsd", argv[2], 0, &args, sizeof(args)) == -1)
        err(1, "mount");

    return 0;
}

