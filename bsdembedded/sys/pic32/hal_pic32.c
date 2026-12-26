/*
 * Hardware Abstraction Layer backend for PIC32 (MIPS32).
 */
#include <sys/param.h>
#include <sys/user.h>
#include <sys/exec_elf.h>

extern void pic32_startup(void);
extern void pic32_clkstart(void);
extern void pic32_idle(void);
extern void pic32_udelay(unsigned usec);
extern void pic32_boot(dev_t dev, int howto);
extern void pic32_led_control(int mask, int on);

static int
pic32_spl0(void)
{
    return mips_intr_enable();
}

static int
pic32_splnet(void)
{
    return mips_intr_enable();
}

static int
pic32_splbio(void)
{
    return mips_intr_disable();
}

static int
pic32_spltty(void)
{
    return mips_intr_disable();
}

static int
pic32_splclock(void)
{
    return mips_intr_disable();
}

static int
pic32_splsoftclock(void)
{
    return mips_intr_enable();
}

static int
pic32_splhigh(void)
{
    return mips_intr_disable();
}

static void
pic32_splx(int level)
{
    mips_intr_restore(level);
}

static int
pic32_usermode(int ps)
{
    return (ps & ST_UM) != 0;
}

static int
pic32_basepri(int ps)
{
    return CA_RIPL(ps) == 0;
}

/*
 * Return 0 if a user address is valid.
 * There are two memory regions allowed for user: flash and RAM.
 */
static int
pic32_baduaddr(caddr_t addr)
{
    if (addr >= (caddr_t) USER_FLASH_START &&
        addr < (caddr_t) USER_FLASH_END)
        return 0;
    if (addr >= (caddr_t) USER_DATA_START &&
        addr < (caddr_t) USER_DATA_END)
        return 0;
    return 1;
}

/*
 * Return 0 if a kernel address is valid.
 * There is only one memory region allowed for kernel: RAM.
 */
static int
pic32_badkaddr(caddr_t addr)
{
    if (addr >= (caddr_t) KERNEL_DATA_START &&
        addr < (caddr_t) KERNEL_DATA_END)
        return 0;
    if (addr >= (caddr_t) KERNEL_FLASH_START &&
        addr < (caddr_t) KERNEL_FLASH_START + FLASH_SIZE)
        return 0;
    return 1;
}

static void
pic32_exec_setup_frame(unsigned sp, int argc, caddr_t argv, caddr_t envp)
{
    u.u_frame [FRAME_SP] = (int) sp;
    u.u_frame [FRAME_R4] = argc;                /* $a0 := argc */
    u.u_frame [FRAME_R5] = (int) argv;          /* $a1 := argp */
    u.u_frame [FRAME_R6] = (int) envp;          /* $a2 := env */
}

static void
pic32_exec_clear_regs(void)
{
    u.u_frame [FRAME_R1] = 0;           /* $at */
    u.u_frame [FRAME_R2] = 0;           /* $v0 */
    u.u_frame [FRAME_R3] = 0;           /* $v1 */
    u.u_frame [FRAME_R7] = 0;           /* $a3 */
    u.u_frame [FRAME_R8] = 0;           /* $t0 */
    u.u_frame [FRAME_R9] = 0;           /* $t1 */
    u.u_frame [FRAME_R10] = 0;          /* $t2 */
    u.u_frame [FRAME_R11] = 0;          /* $t3 */
    u.u_frame [FRAME_R12] = 0;          /* $t4 */
    u.u_frame [FRAME_R13] = 0;          /* $t5 */
    u.u_frame [FRAME_R14] = 0;          /* $t6 */
    u.u_frame [FRAME_R15] = 0;          /* $t7 */
    u.u_frame [FRAME_R16] = 0;          /* $s0 */
    u.u_frame [FRAME_R17] = 0;          /* $s1 */
    u.u_frame [FRAME_R18] = 0;          /* $s2 */
    u.u_frame [FRAME_R19] = 0;          /* $s3 */
    u.u_frame [FRAME_R20] = 0;          /* $s4 */
    u.u_frame [FRAME_R21] = 0;          /* $s5 */
    u.u_frame [FRAME_R22] = 0;          /* $s6 */
    u.u_frame [FRAME_R23] = 0;          /* $s7 */
    u.u_frame [FRAME_R24] = 0;          /* $t8 */
    u.u_frame [FRAME_R25] = 0;          /* $t9 */
    u.u_frame [FRAME_FP] = 0;
    u.u_frame [FRAME_RA] = 0;
    u.u_frame [FRAME_LO] = 0;
    u.u_frame [FRAME_HI] = 0;
    u.u_frame [FRAME_GP] = 0;
}

static void
pic32_set_secondary_retval(int val)
{
    /* Move a secondary return value to register $v1. */
    u.u_frame [FRAME_R3] = val;
}

static void
pic32_frame_set_pc(int pc)
{
    u.u_frame [FRAME_PC] = pc;
}

static void
pic32_frame_step(void)
{
    /* Use Status.RP bit to indicate a single-step request. */
    u.u_frame [FRAME_STATUS] |= ST_RP;
}

const struct hal_ops hal_machine_ops = {
    .machine = "pic32",
    .model = "mips",
    .elf_machine = EM_MIPS,
    .frame_words = FRAME_WORDS,

    .spl0 = pic32_spl0,
    .splnet = pic32_splnet,
    .splbio = pic32_splbio,
    .spltty = pic32_spltty,
    .splclock = pic32_splclock,
    .splsoftclock = pic32_splsoftclock,
    .splhigh = pic32_splhigh,
    .splx = pic32_splx,
    .usermode = pic32_usermode,
    .basepri = pic32_basepri,

    .startup = pic32_startup,
    .clkstart = pic32_clkstart,
    .idle = pic32_idle,
    .udelay = pic32_udelay,
    .boot = pic32_boot,

    .baduaddr = pic32_baduaddr,
    .badkaddr = pic32_badkaddr,
    .led_control = pic32_led_control,

    .exec_setup_frame = pic32_exec_setup_frame,
    .exec_clear_regs = pic32_exec_clear_regs,
    .set_secondary_retval = pic32_set_secondary_retval,
    .frame_set_pc = pic32_frame_set_pc,
    .frame_step = pic32_frame_step,
};
