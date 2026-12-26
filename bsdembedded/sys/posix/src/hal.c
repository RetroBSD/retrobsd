#include <sys/hal.h>
#include <unistd.h>

static int
posix_spl0(void)
{
    return 0;
}

static int
posix_splnet(void)
{
    return 0;
}

static int
posix_splbio(void)
{
    return 0;
}

static int
posix_spltty(void)
{
    return 0;
}

static int
posix_splclock(void)
{
    return 0;
}

static int
posix_splsoftclock(void)
{
    return 0;
}

static int
posix_splhigh(void)
{
    return 0;
}

static void
posix_splx(int level)
{
    (void)level;
}

static int
posix_usermode(int ps)
{
    (void)ps;
    return 0;
}

static int
posix_basepri(int ps)
{
    (void)ps;
    return 0;
}

static void
posix_startup(void)
{
}

static void
posix_clkstart(void)
{
}

static void
posix_idle(void)
{
}

static void
posix_udelay(unsigned usec)
{
    usleep(usec);
}

static void
posix_boot(dev_t dev, int howto)
{
    (void)dev;
    (void)howto;
}

static int
posix_baduaddr(caddr_t addr)
{
    (void)addr;
    return 0;
}

static int
posix_badkaddr(caddr_t addr)
{
    (void)addr;
    return 0;
}

static void
posix_led_control(int mask, int on)
{
    (void)mask;
    (void)on;
}

static void
posix_exec_setup_frame(unsigned sp, int argc, caddr_t argv,
    caddr_t envp)
{
    (void)sp;
    (void)argc;
    (void)argv;
    (void)envp;
}

static void
posix_exec_clear_regs(void)
{
}

static void
posix_set_secondary_retval(int val)
{
    (void)val;
}

static void
posix_frame_set_pc(int pc)
{
    (void)pc;
}

static void
posix_frame_step(void)
{
}

const struct hal_ops hal_machine_ops = {
    .machine = "posix",
    .model = "host",
    .elf_machine = 0,
    .frame_words = 0,

    .spl0 = posix_spl0,
    .splnet = posix_splnet,
    .splbio = posix_splbio,
    .spltty = posix_spltty,
    .splclock = posix_splclock,
    .splsoftclock = posix_splsoftclock,
    .splhigh = posix_splhigh,
    .splx = posix_splx,
    .usermode = posix_usermode,
    .basepri = posix_basepri,

    .startup = posix_startup,
    .clkstart = posix_clkstart,
    .idle = posix_idle,
    .udelay = posix_udelay,
    .boot = posix_boot,

    .baduaddr = posix_baduaddr,
    .badkaddr = posix_badkaddr,
    .led_control = posix_led_control,

    .exec_setup_frame = posix_exec_setup_frame,
    .exec_clear_regs = posix_exec_clear_regs,
    .set_secondary_retval = posix_set_secondary_retval,
    .frame_set_pc = posix_frame_set_pc,
    .frame_step = posix_frame_step,
};

void
hal_startup(void)
{
}
