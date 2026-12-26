#include <stdio.h>

extern void hal_startup(void);
extern const char version[];
extern void kconfig(void);
extern void panic(char *msg);

int
main(void)
{
    hal_startup();
    printf("\n%s", version);
    kconfig();
    panic("No root filesystem found!");
    return 0;
}
