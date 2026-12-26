/*
 * Hardware Abstraction Layer (HAL) dispatch.
 *
 * Machine-independent kernel code calls these routines; each one forwards
 * to the backend provided by the platform in hal_machine_ops.
 */
#include <sys/param.h>
#include <sys/hal.h>

static const struct hal_ops * const ops = &hal_machine_ops;

int
hal_spl0(void)
{
    return (*ops->spl0)();
}

int
hal_splnet(void)
{
    return (*ops->splnet)();
}

int
hal_splbio(void)
{
    return (*ops->splbio)();
}

int
hal_spltty(void)
{
    return (*ops->spltty)();
}

int
hal_splclock(void)
{
    return (*ops->splclock)();
}

int
hal_splsoftclock(void)
{
    return (*ops->splsoftclock)();
}

int
hal_splhigh(void)
{
    return (*ops->splhigh)();
}

void
hal_splx(int level)
{
    (*ops->splx)(level);
}

int
hal_usermode(int ps)
{
    return (*ops->usermode)(ps);
}

int
hal_basepri(int ps)
{
    return (*ops->basepri)(ps);
}

void
hal_startup(void)
{
    (*ops->startup)();
}

void
hal_clkstart(void)
{
    (*ops->clkstart)();
}

void
hal_idle(void)
{
    (*ops->idle)();
}

void
hal_udelay(unsigned usec)
{
    (*ops->udelay)(usec);
}

void
hal_boot(dev_t dev, int howto)
{
    (*ops->boot)(dev, howto);
}

int
hal_baduaddr(caddr_t addr)
{
    return (*ops->baduaddr)(addr);
}

int
hal_badkaddr(caddr_t addr)
{
    return (*ops->badkaddr)(addr);
}

void
hal_led_control(int mask, int on)
{
    if (ops->led_control)
        (*ops->led_control)(mask, on);
}

const char *
hal_machine_name(void)
{
    return (ops->machine ? ops->machine : "unknown");
}

const char *
hal_model_name(void)
{
    return (ops->model ? ops->model : "unknown");
}

int
hal_elf_machine(void)
{
    return ops->elf_machine;
}

int
hal_frame_words(void)
{
    return ops->frame_words;
}

void
hal_exec_setup_frame(unsigned sp, int argc, caddr_t argv, caddr_t envp)
{
    if (ops->exec_setup_frame)
        (*ops->exec_setup_frame)(sp, argc, argv, envp);
}

void
hal_exec_clear_regs(void)
{
    if (ops->exec_clear_regs)
        (*ops->exec_clear_regs)();
}

void
hal_set_secondary_retval(int val)
{
    if (ops->set_secondary_retval)
        (*ops->set_secondary_retval)(val);
}

void
hal_frame_set_pc(int pc)
{
    if (ops->frame_set_pc)
        (*ops->frame_set_pc)(pc);
}

void
hal_frame_step(void)
{
    if (ops->frame_step)
        (*ops->frame_step)();
}
