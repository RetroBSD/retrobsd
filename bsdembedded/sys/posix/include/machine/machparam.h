#ifndef _MACHPARAM_H_
#define _MACHPARAM_H_

#define ENDIAN LITTLE

#define MAXSLP          20
#ifndef HZ
#define HZ              200
#endif
#ifndef NBUF
#define NBUF            10
#endif
#ifndef MAXUSERS
#define MAXUSERS        1
#endif
#ifndef NPROC
#define NPROC           25
#endif
#ifndef NINODE
#define NINODE          24
#endif
#ifndef NFILE
#define NFILE           24
#endif
#ifndef NNAMECACHE
#define NNAMECACHE      (NINODE * 11/10)
#endif
#ifndef NCALL
#define NCALL           (16 + 2 * MAXUSERS)
#endif
#ifndef NCLIST
#define NCLIST          32
#endif
#ifndef SMAPSIZ
#define SMAPSIZ         NPROC
#endif
#define DEV_BSIZE       1024
#define DEV_BSHIFT      10
#define DEV_BMASK       (DEV_BSIZE-1)
#define btod(x)        (((x) + DEV_BSIZE-1) >> DEV_BSHIFT)

#define FLASH_SIZE              (512*1024)
#define DATA_SIZE               (128*1024)
#define KERNEL_FLASH_SIZE       (192*1024)
#define KERNEL_DATA_SIZE        (32*1024)
#define KERNEL_FLASH_START      0
#define USER_FLASH_START        (KERNEL_FLASH_START + KERNEL_FLASH_SIZE)
#define USER_FLASH_END          (KERNEL_FLASH_START + FLASH_SIZE)
#define KERNEL_DATA_START       0
#define KERNEL_DATA_END         (KERNEL_DATA_START + KERNEL_DATA_SIZE)
#define USER_DATA_START         (KERNEL_DATA_END)
#define USER_DATA_END           USER_DATA_START

#ifndef USIZE
#define USIZE           3072
#endif
#ifndef SSIZE
#define SSIZE           2048
#endif

#ifdef KERNEL
#include "machine/io.h"
#define noop()          ((void)0)
#endif

#endif
