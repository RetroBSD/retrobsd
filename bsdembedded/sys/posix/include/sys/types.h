#ifndef _SYS_TYPES_H_
#define _SYS_TYPES_H_

#define major(x)        ((int)(((int)(x)>>8)&0377))
#define minor(x)        ((int)((x)&0377))
#define makedev(x,y)    ((dev_t)(((x)<<8) | (y)))

typedef unsigned char   u_char;
typedef unsigned short  u_short;
typedef unsigned int    u_int;
typedef unsigned long   u_long;
typedef unsigned short  ushort;

typedef struct  label_t {
    int     val[12];
} label_t;

typedef unsigned long   size_t;
typedef long            ssize_t;
typedef long            time_t;
typedef long            off_t;
typedef long            daddr_t;
typedef char           *caddr_t;
typedef unsigned int   ino_t;
typedef int            pid_t;
typedef int            dev_t;
typedef unsigned int   uid_t;
typedef unsigned int   gid_t;
typedef unsigned int   mode_t;
typedef int            bool_t;

#define NBBY            8
#ifndef howmany
#define howmany(x, y)   (((x)+((y)-1))/(y))
#endif

#endif
