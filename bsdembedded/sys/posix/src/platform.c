#include <stdio.h>
#include <stdlib.h>

const char version[] = "2.11 BSD Unix for POSIX host\n";

void
kconfig(void)
{
    printf("kconfig: no configuration\n");
}

void
panic(char *s)
{
    printf("panic: %s\n", s);
    exit(0);
}
