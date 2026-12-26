/*
 * Hardware Abstraction Layer (HAL).
 *
 * The machine-independent kernel accesses CPU and board facilities only
 * through the operations defined in this file.  Each platform provides a
 * `struct hal_ops' instance named `hal_machine_ops'; the dispatch routines
 * in sys/kernel/hal.c route kernel requests to that backend.
 */
#ifndef _SYS_HAL_H_
#define _SYS_HAL_H_

#include <sys/types.h>

/*
 * Logical LED identifiers, passed as a bitmask to led_control().
 */
#define LED_MISC4       0x80
#define LED_MISC3       0x40
#define LED_MISC2       0x20
#define LED_MISC1       0x10
#define LED_TTY         0x08
#define LED_SWAP        0x04
#define LED_DISK        0x02
#define LED_KERNEL      0x01

struct hal_ops {
    const char  *machine;       /* HW_MACHINE string */
    const char  *model;         /* HW_MODEL string */
    int         elf_machine;    /* ELF e_machine value */
    int         frame_words;    /* number of words in user frame */

    /*
     * Interrupt priority levels.
     */
    int     (*spl0)(void);
    int     (*splnet)(void);
    int     (*splbio)(void);
    int     (*spltty)(void);
    int     (*splclock)(void);
    int     (*splsoftclock)(void);
    int     (*splhigh)(void);
    void    (*splx)(int level);

    /*
     * Decode saved processor status.
     */
    int     (*usermode)(int ps);
    int     (*basepri)(int ps);

    /*
     * Startup, clock, idle and reboot.
     */
    void    (*startup)(void);
    void    (*clkstart)(void);
    void    (*idle)(void);
    void    (*udelay)(unsigned usec);
    void    (*boot)(dev_t dev, int howto);

    /*
     * Address space validation.
     */
    int     (*baduaddr)(caddr_t addr);
    int     (*badkaddr)(caddr_t addr);

    /*
     * Board LEDs.
     */
    void    (*led_control)(int mask, int on);

    /*
     * User process register frame.
     */
    void    (*exec_setup_frame)(unsigned sp, int argc, caddr_t argv,
                                caddr_t envp);
    void    (*exec_clear_regs)(void);
    void    (*set_secondary_retval)(int val);
    void    (*frame_set_pc)(int pc);
    void    (*frame_step)(void);
};

extern const struct hal_ops hal_machine_ops;

/*
 * HAL dispatch entry points.
 */
int     hal_spl0(void);
int     hal_splnet(void);
int     hal_splbio(void);
int     hal_spltty(void);
int     hal_splclock(void);
int     hal_splsoftclock(void);
int     hal_splhigh(void);
void    hal_splx(int level);
int     hal_usermode(int ps);
int     hal_basepri(int ps);

void    hal_startup(void);
void    hal_clkstart(void);
void    hal_idle(void);
void    hal_udelay(unsigned usec);
void    hal_boot(dev_t dev, int howto);

int     hal_baduaddr(caddr_t addr);
int     hal_badkaddr(caddr_t addr);
void    hal_led_control(int mask, int on);

const char *hal_machine_name(void);
const char *hal_model_name(void);
int     hal_elf_machine(void);
int     hal_frame_words(void);
void    hal_exec_setup_frame(unsigned sp, int argc, caddr_t argv,
                             caddr_t envp);
void    hal_exec_clear_regs(void);
void    hal_set_secondary_retval(int val);
void    hal_frame_set_pc(int pc);
void    hal_frame_step(void);

#ifdef KERNEL
/*
 * Existing kernel interfaces mapped onto the HAL.
 */
#define spl0()          hal_spl0()
#define splnet()        hal_splnet()
#define splbio()        hal_splbio()
#define spltty()        hal_spltty()
#define splclock()      hal_splclock()
#define splsoftclock()  hal_splsoftclock()
#define splhigh()       hal_splhigh()
#define splx(s)         hal_splx(s)

#define USERMODE(ps)    hal_usermode(ps)
#define BASEPRI(ps)     hal_basepri(ps)

#define baduaddr(addr)  hal_baduaddr(addr)
#define badkaddr(addr)  hal_badkaddr(addr)
#define udelay(usec)    hal_udelay(usec)
#define led_control(mask, on)   hal_led_control(mask, on)
#endif /* KERNEL */

#endif /* !_SYS_HAL_H_ */
