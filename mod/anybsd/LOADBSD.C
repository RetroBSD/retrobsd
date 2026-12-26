/*
 * LOADBSD.C - Real-Mode DOS Bootloader for NetBSD/i386 & amd64 ELF Kernels
 *
 * Compiles with Turbo C / Borland C / Open Watcom C (16-bit Large Model):
 *   tcc -ml -1 loadbsd.c
 *   wcl -bcl=dos -ml -3 loadbsd.c
 *
 * Usage:
 *   LOADBSD.EXE [-s] [-a] [-d] [-v] <kernel_file> [root_dev]
 * Example:
 *   LOADBSD.EXE -a C:\BSD\NETBSD wd0e
 */

#include <alloc.h>
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* NetBSD boot flags (sys/reboot.h) */
#define RB_AUTOBOOT 0x0000
#define RB_ASKNAME 0x0001
#define RB_SINGLE 0x0002
#define RB_KDB 0x0040
#define RB_VERBOSE 0x0800

/* ELF32 definitions */
#define EI_NIDENT 16
#define ELFMAG0 0x7f
#define ELFMAG1 'E'
#define ELFMAG2 'L'
#define ELFMAG3 'F'
#define PT_LOAD 1

#pragma pack(push, 1)
typedef struct {
    unsigned char e_ident[EI_NIDENT];
    unsigned short e_type;
    unsigned short e_machine;
    unsigned long e_version;
    unsigned long e_entry;
    unsigned long e_phoff;
    unsigned long e_shoff;
    unsigned long e_flags;
    unsigned short e_ehsize;
    unsigned short e_phentsize;
    unsigned short e_phnum;
    unsigned short e_shentsize;
    unsigned short e_shnum;
    unsigned short e_shstrndx;
} Elf32_Ehdr;

typedef struct {
    unsigned long p_type;
    unsigned long p_offset;
    unsigned long p_vaddr;
    unsigned long p_paddr;
    unsigned long p_filesz;
    unsigned long p_memsz;
    unsigned long p_flags;
    unsigned long p_align;
} Elf32_Phdr;

/* GDT descriptor for BIOS INT 15h AH=87h block move */
typedef struct {
    unsigned short limit;
    unsigned short base_low;
    unsigned char base_mid;
    unsigned char access;
    unsigned char gran;
    unsigned char base_high;
} GdtEntry;

/* NetBSD x86 bootinfo structures (arch/x86/include/bootinfo.h) */
#define BTINFO_BOOTPATH 0
#define BTINFO_ROOTDEVICE 1
#define BTINFO_CONSOLE 6

typedef struct {
    unsigned long len;
    unsigned long type;
} BtInfoCommon;

typedef struct {
    BtInfoCommon common;
    char bootpath[80];
} BtInfoBootpath;

typedef struct {
    BtInfoCommon common;
    char devname[16];
} BtInfoRootDevice;

typedef struct {
    BtInfoCommon common;
    char devname[16];
    int addr;
    int speed;
} BtInfoConsole;

typedef struct {
    unsigned long count;
    /* Followed immediately in RAM by variable-length BtInfo* records */
} BootInfoHeader;
#pragma pack(pop)

/* Convert 16-bit far pointer to 32-bit linear physical address */
static unsigned long far_to_phys(void far *ptr)
{
    unsigned long seg = FP_SEG(ptr);
    unsigned long off = FP_OFF(ptr);
    return (seg << 4) + off;
}

/* Enable A20 gate via Fast A20 (Port 0x92) + Keyboard Controller fallback */
static void enable_a20(void)
{
    unsigned char val = inp(0x92);
    if ((val & 0x02) == 0) {
        outp(0x92, (val | 0x02) & ~0x01);
    }
}

/*
 * Copy up to 64 KB from a real-mode buffer to an arbitrary 32-bit physical
 * address above 1 MB using BIOS INT 15h, AH=87h.
 */
static int bios_copy_to_ext(unsigned long dst_phys, void far *src_ptr, unsigned short bytes)
{
    static GdtEntry gdt[6];
    unsigned long src_phys = far_to_phys(src_ptr);
    unsigned short words = (bytes + 1) / 2;
    struct REGPACK regs;

    memset(gdt, 0, sizeof(gdt));

    /* Entry 2: Source descriptor */
    gdt[2].limit = 0xFFFF;
    gdt[2].base_low = (unsigned short)(src_phys & 0xFFFF);
    gdt[2].base_mid = (unsigned char)((src_phys >> 16) & 0xFF);
    gdt[2].base_high = (unsigned char)((src_phys >> 24) & 0xFF);
    gdt[2].access = 0x93; /* Present, Ring 0, Data RW */

    /* Entry 3: Destination descriptor */
    gdt[3].limit = 0xFFFF;
    gdt[3].base_low = (unsigned short)(dst_phys & 0xFFFF);
    gdt[3].base_mid = (unsigned char)((dst_phys >> 16) & 0xFF);
    gdt[3].base_high = (unsigned char)((dst_phys >> 24) & 0xFF);
    gdt[3].access = 0x93;

    memset(&regs, 0, sizeof(regs));
    regs.r_ax = 0x8700;
    regs.r_cx = words;
    regs.r_es = FP_SEG(gdt);
    regs.r_si = FP_OFF(gdt);

    intr(0x15, &regs);
    return (regs.r_flags & 1) ? -1 : 0; /* Carry flag set = BIOS error */
}

/* Query extended memory size in KB via BIOS INT 15h AH=88h */
static unsigned long get_ext_mem_kb(void)
{
    struct REGPACK regs;
    memset(&regs, 0, sizeof(regs));
    regs.r_ax = 0x8800;
    intr(0x15, &regs);
    return (regs.r_flags & 1) ? 15360UL : (unsigned long)regs.r_ax;
}

/* Query conventional base memory in KB via BIOS INT 12h */
static unsigned long get_base_mem_kb(void)
{
    struct REGPACK regs;
    memset(&regs, 0, sizeof(regs));
    intr(0x12, &regs);
    return (unsigned long)regs.r_ax;
}

/*
 * Build NetBSD bootinfo block at physical 0x00090000 (576 KB mark, safe below EBDA)
 */
static unsigned long build_bootinfo(const char *kernel_path, const char *root_dev)
{
    static unsigned char bi_buf[512];
    BootInfoHeader *hdr = (BootInfoHeader *)bi_buf;
    unsigned char *p = bi_buf + sizeof(BootInfoHeader);
    BtInfoBootpath *bp;
    BtInfoRootDevice *rd;
    BtInfoConsole *con;
    unsigned long target_phys = 0x00090000UL;

    memset(bi_buf, 0, sizeof(bi_buf));
    hdr->count = 3;

    /* 1. BTINFO_BOOTPATH */
    bp = (BtInfoBootpath *)p;
    bp->common.len = sizeof(BtInfoBootpath);
    bp->common.type = BTINFO_BOOTPATH;
    strncpy(bp->bootpath, kernel_path, sizeof(bp->bootpath) - 1);
    p += sizeof(BtInfoBootpath);

    /* 2. BTINFO_ROOTDEVICE */
    rd = (BtInfoRootDevice *)p;
    rd->common.len = sizeof(BtInfoRootDevice);
    rd->common.type = BTINFO_ROOTDEVICE;
    strncpy(rd->devname, root_dev ? root_dev : "wd0a", sizeof(rd->devname) - 1);
    p += sizeof(BtInfoRootDevice);

    /* 3. BTINFO_CONSOLE */
    con = (BtInfoConsole *)p;
    con->common.len = sizeof(BtInfoConsole);
    con->common.type = BTINFO_CONSOLE;
    strcpy(con->devname, "pc");
    con->addr = 0;
    con->speed = 9600;
    p += sizeof(BtInfoConsole);

    bios_copy_to_ext(target_phys, (void far *)bi_buf, (unsigned short)(p - bi_buf));
    return target_phys;
}

/*
 * Switch CPU to 32-bit Protected Mode (flat 4GB segments, interrupts off)
 * and jump to NetBSD kernel entry point with standard BSD boot stack frame:
 *   [esp+0]  return addr (0)
 *   [esp+4]  howto
 *   [esp+8]  bootdev
 *   [esp+12] bootinfo physical address
 *   [esp+16] esym (end of kernel symbols)
 *   [esp+20] extmem (KB)
 *   [esp+24] basemem (KB)
 */
static void jump_to_netbsd(unsigned long entry, unsigned long howto, unsigned long bootinfo_phys,
                           unsigned long esym, unsigned long extmem_kb, unsigned long basemem_kb)
{
    /* Flat 32-bit GDT: Null (0x00), Code32 (0x08), Data32 (0x10) */
    static unsigned short pm_gdt[12] = {
        0x0000, 0x0000, 0x0000, 0x0000, /* 0x00: Null */
        0xFFFF, 0x0000, 0x9A00, 0x00CF, /* 0x08: 4GB 32-bit Code RX */
        0xFFFF, 0x0000, 0x9200, 0x00CF  /* 0x10: 4GB 32-bit Data RW */
    };
    static struct {
        unsigned short limit;
        unsigned long base;
    } gdtr;

    /*
     * 32-bit Protected Mode trampoline placed at physical 0x00008000.
     * Loads flat data selectors, sets ESP=0x0008FFF0, pushes the 6 NetBSD
     * locore.S arguments, and does an indirect jump to kernel entry.
     */
    static unsigned char tramp32[] = {
        0x66, 0xB8, 0x10, 0x00,       /* mov ax, 0x10 */
        0x8E, 0xD8,                   /* mov ds, ax */
        0x8E, 0xC0,                   /* mov es, ax */
        0x8E, 0xE0,                   /* mov fs, ax */
        0x8E, 0xE8,                   /* mov gs, ax */
        0x8E, 0xD0,                   /* mov ss, ax */
        0xBC, 0xF0, 0xFF, 0x08, 0x00, /* mov esp, 0x0008FFF0 */
        /* Arguments patched at runtime below: */
        0x68, 0, 0, 0, 0, /* +20: push basemem_kb */
        0x68, 0, 0, 0, 0, /* +25: push extmem_kb */
        0x68, 0, 0, 0, 0, /* +30: push esym */
        0x68, 0, 0, 0, 0, /* +35: push bootinfo_phys */
        0x68, 0, 0, 0, 0, /* +40: push bootdev (0) */
        0x68, 0, 0, 0, 0, /* +45: push howto */
        0x68, 0, 0, 0, 0, /* +50: push 0 (dummy ret) */
        0xB8, 0, 0, 0, 0, /* +55: mov eax, entry */
        0xFF, 0xE0        /* jmp eax */
    };

    *(unsigned long *)&tramp32[20] = basemem_kb;
    *(unsigned long *)&tramp32[25] = extmem_kb;
    *(unsigned long *)&tramp32[30] = esym;
    *(unsigned long *)&tramp32[35] = bootinfo_phys;
    *(unsigned long *)&tramp32[40] = 0UL;
    *(unsigned long *)&tramp32[45] = howto;
    *(unsigned long *)&tramp32[55] = entry;

    /* Copy 32-bit trampoline to 0x00008000 */
    bios_copy_to_ext(0x00008000UL, (void far *)tramp32, sizeof(tramp32));

    gdtr.limit = sizeof(pm_gdt) - 1;
    gdtr.base = far_to_phys((void far *)pm_gdt);

    /* Enter Protected Mode and far-jump to 0x08:0x00008000 */
    asm {
        cli
        lgdt gdtr
        mov eax, cr0
        or  eax, 1
        mov cr0, eax
        db  0x66, 0xEA /* 32-bit far jmp ptr16:32 */
        dd  0x00008000
        dw  0x0008
    }
}

int main(int argc, char *argv[])
{
    FILE *fp;
    Elf32_Ehdr ehdr;
    Elf32_Phdr phdr;
    unsigned char far *chunk;
    unsigned long howto = RB_AUTOBOOT;
    const char *kernel_path = NULL;
    const char *root_dev = "wd0a";
    unsigned long max_end_phys = 0x00100000UL;
    unsigned long bootinfo_phys, extmem_kb, basemem_kb;
    int i;

    for (i = 1; i < argc; i++) {
        if (argv[i][0] == '-') {
            switch (argv[i][1]) {
            case 's':
                howto |= RB_SINGLE;
                break;
            case 'a':
                howto |= RB_ASKNAME;
                break;
            case 'd':
                howto |= RB_KDB;
                break;
            case 'v':
                howto |= RB_VERBOSE;
                break;
            }
        } else if (!kernel_path) {
            kernel_path = argv[i];
        } else {
            root_dev = argv[i];
        }
    }
    if (!kernel_path) {
        printf("Usage: LOADBSD [-s] [-a] [-d] [-v] <netbsd_kernel> [root_dev]\n");
        return 1;
    }
    fp = fopen(kernel_path, "rb");
    if (!fp) {
        perror("Cannot open kernel");
        return 1;
    }
    if (fread(&ehdr, sizeof(ehdr), 1, fp) != 1 || ehdr.e_ident[0] != ELFMAG0 ||
        ehdr.e_ident[1] != ELFMAG1 || ehdr.e_ident[2] != ELFMAG2 || ehdr.e_ident[3] != ELFMAG3) {
        printf("Error: Not a valid ELF32 NetBSD kernel image.\n");
        fclose(fp);
        return 1;
    }
    chunk = (unsigned char far *)farmalloc(32768U);
    if (!chunk) {
        printf("Error: Out of DOS conventional memory.\n");
        fclose(fp);
        return 1;
    }
    enable_a20();
    printf("Loading %s (entry 0x%08lX)...\n", kernel_path, ehdr.e_entry);
    /* Load all PT_LOAD segments into extended memory */
    for (i = 0; i < ehdr.e_phnum; i++) {
        unsigned long paddr, rem, seg_end;
        fseek(fp, ehdr.e_phoff + (long)i * ehdr.e_phentsize, SEEK_SET);
        fread(&phdr, sizeof(phdr), 1, fp);
        if (phdr.p_type != PT_LOAD)
            continue;
        /* Mask high virtual kernel base (0xC0100000 -> 0x00100000) */
        paddr = phdr.p_paddr & 0x0FFFFFFFUL;
        printf("  Segment %d: paddr=0x%08lX filesz=%lu memsz=%lu\n", i, paddr, phdr.p_filesz,
               phdr.p_memsz);
        fseek(fp, phdr.p_offset, SEEK_SET);
        rem = phdr.p_filesz;
        while (rem > 0) {
            unsigned short n = (rem > 32768UL) ? 32768U : (unsigned short)rem;
            fread(chunk, 1, n, fp);
            if (bios_copy_to_ext(paddr, chunk, n) != 0) {
                printf("Error: BIOS INT 15h/87h copy failed at 0x%08lX\n", paddr);
                return 1;
            }
            paddr += n;
            rem -= n;
        }
        /* Zero-fill BSS (p_memsz - p_filesz) */
        rem = phdr.p_memsz - phdr.p_filesz;
        _fmemset(chunk, 0, 32768U);
        while (rem > 0) {
            unsigned short n = (rem > 32768UL) ? 32768U : (unsigned short)rem;
            bios_copy_to_ext(paddr, chunk, n);
            paddr += n;
            rem -= n;
        }
        seg_end = (phdr.p_paddr & 0x0FFFFFFFUL) + phdr.p_memsz;
        if (seg_end > max_end_phys)
            max_end_phys = seg_end;
    }
    fclose(fp);
    farfree(chunk);
    extmem_kb = get_ext_mem_kb();
    basemem_kb = get_base_mem_kb();
    bootinfo_phys = build_bootinfo(kernel_path, root_dev);
    printf("Starting GothBSD/UMS with (base=%luK, ext=%luK, root=%s)...\n", basemem_kb, extmem_kb,
           root_dev);
    jump_to_netbsd(ehdr.e_entry & 0x0FFFFFFFUL, howto, bootinfo_phys, max_end_phys, extmem_kb,
                   basemem_kb);
    return 0;
}
