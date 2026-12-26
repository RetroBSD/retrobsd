/*
 * UMSBSD.C - DOS-side Metadata Sync & Directory Promoter for UMSBSD
 *
 * Compatible with Turbo C / Borland C / Open Watcom C (16-bit DOS)
 * Compiles with:
 *   tcc -ml umsbsd.c
 *   wcl -bcl=dos -ml umsbsd.c
 *
 * Maintains a "--BSD---.---" metadata file in DOS directories to store
 * UNIX permissions, UID/GID, timestamps, file types, and long-to-8.3
 * filename mappings for a BSD FUSE / kernel overlay.
 */

#include <ctype.h>
#include <dir.h>
#include <dos.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define META_FILENAME "--BSD---.---"
#define META_MAGIC "UMSBSD01"
#define MAX_LONGNAME 256
#define MAX_ENTRIES 512

/* POSIX file type bits (matching standard BSD <sys/stat.h>) */
#define S_IFMT_BSD 0170000
#define S_IFDIR_BSD 0040000
#define S_IFREG_BSD 0100000
#define S_IFLNK_BSD 0120000

#pragma pack(push, 1)
typedef struct {
    char magic[8];          /* "UMSBSD01" */
    unsigned short version; /* 1 */
    unsigned short count;   /* Number of records following */
} MetaHeader;

typedef struct {
    char dos_name[13];             /* 8.3 uppercase name + NUL */
    unsigned short name_len;       /* Length of POSIX name */
    char posix_name[MAX_LONGNAME]; /* Case-sensitive long name */
    unsigned short mode;           /* POSIX st_mode (type + perms) */
    unsigned short uid;            /* Owner UID */
    unsigned short gid;            /* Group GID */
    unsigned long size;            /* File size in bytes */
    unsigned long mtime;           /* UNIX timestamp */
    unsigned char flags;           /* Bit 0: valid/seen during sync */
} MetaRecord;
#pragma pack(pop)

static MetaRecord records[MAX_ENTRIES];
static int record_count = 0;

/* Convert DOS packed date/time to approximate UNIX timestamp */
static unsigned long dos_to_unix_time(unsigned int fdate, unsigned int ftime)
{
    int year = ((fdate >> 9) & 0x7F) + 1980;
    int month = (fdate >> 5) & 0x0F;
    int day = fdate & 0x1F;
    int hour = (ftime >> 11) & 0x1F;
    int min = (ftime >> 5) & 0x3F;
    int sec = (ftime & 0x1F) * 2;

    static const int mdays[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    long days;

    if (month < 1)
        month = 1;
    if (month > 12)
        month = 12;

    days = (long)(year - 1970) * 365 + (year - 1969) / 4;
    days += mdays[month - 1] + (day - 1);
    if (month > 2 && (year % 4 == 0))
        days++;

    return (unsigned long)(days * 86400L + hour * 3600L + min * 60L + sec);
}

/* Convert 8.3 DOS name to lowercase default POSIX name */
static void dos_to_lower_posix(const char *dos_name, char *posix_out)
{
    int i;
    for (i = 0; dos_name[i] && i < MAX_LONGNAME - 1; i++) {
        posix_out[i] = (char)tolower((unsigned char)dos_name[i]);
    }
    posix_out[i] = '\0';
}

/* Load existing --BSD---.--- file if present */
static int load_metadata(const char *dir_path)
{
    char filepath[260];
    FILE *fp;
    MetaHeader hdr;
    int i;

    record_count = 0;
    sprintf(filepath, "%s\\%s", dir_path, META_FILENAME);

    fp = fopen(filepath, "rb");
    if (!fp)
        return 0; /* Does not exist yet */

    if (fread(&hdr, sizeof(MetaHeader), 1, fp) != 1 || memcmp(hdr.magic, META_MAGIC, 8) != 0) {
        fclose(fp);
        return -1;
    }

    for (i = 0; i < hdr.count && i < MAX_ENTRIES; i++) {
        if (fread(&records[i], sizeof(MetaRecord), 1, fp) != 1)
            break;
        records[i].flags &= ~0x01; /* Clear seen bit before scan */
        record_count++;
    }

    fclose(fp);
    return 1;
}

/* Save updated --BSD---.--- file */
static int save_metadata(const char *dir_path)
{
    char filepath[260];
    FILE *fp;
    MetaHeader hdr;
    int i, active = 0;

    for (i = 0; i < record_count; i++) {
        if (records[i].flags & 0x01)
            active++;
    }

    sprintf(filepath, "%s\\%s", dir_path, META_FILENAME);
    fp = fopen(filepath, "wb");
    if (!fp) {
        perror("Failed to write metadata");
        return -1;
    }

    memcpy(hdr.magic, META_MAGIC, 8);
    hdr.version = 1;
    hdr.count = (unsigned short)active;
    fwrite(&hdr, sizeof(MetaHeader), 1, fp);

    for (i = 0; i < record_count; i++) {
        if (records[i].flags & 0x01) {
            fwrite(&records[i], sizeof(MetaRecord), 1, fp);
        }
    }

    fclose(fp);
    return 0;
}

/* Find existing record by DOS 8.3 name */
static int find_record(const char *dos_name)
{
    int i;
    for (i = 0; i < record_count; i++) {
        if (stricmp(records[i].dos_name, dos_name) == 0) {
            return i;
        }
    }
    return -1;
}

/* Sync directory contents with --BSD---.--- (like umssync) */
static void sync_directory(const char *dir_path, int verbose)
{
    char search_spec[260];
    struct ffblk ff;
    int done, idx;

    load_metadata(dir_path);

    sprintf(search_spec, "%s\\*.*", dir_path);
    done = findfirst(search_spec, &ff, FA_RDONLY | FA_HIDDEN | FA_SYSTEM | FA_DIREC | FA_ARCH);

    while (!done) {
        /* Skip "." and ".." and our own metadata file */
        if (strcmp(ff.ff_name, ".") != 0 && strcmp(ff.ff_name, "..") != 0 &&
            stricmp(ff.ff_name, META_FILENAME) != 0) {
            idx = find_record(ff.ff_name);
            if (idx >= 0) {
                /* Entry already exists: keep POSIX perms/name, update size & seen flag */
                records[idx].flags |= 0x01;
                records[idx].size = (unsigned long)ff.ff_fsize;
                if (verbose) {
                    printf("  [KEEP] %-12s -> %s (mode %04o)\n", records[idx].dos_name,
                           records[idx].posix_name, records[idx].mode & 07777);
                }
            } else if (record_count < MAX_ENTRIES) {
                /* New DOS file added while in DOS: promote with default BSD permissions */
                MetaRecord *r = &records[record_count++];
                memset(r, 0, sizeof(MetaRecord));
                strncpy(r->dos_name, ff.ff_name, 12);
                strupr(r->dos_name);
                dos_to_lower_posix(r->dos_name, r->posix_name);
                r->name_len = (unsigned short)strlen(r->posix_name);

                if (ff.ff_attrib & FA_DIREC) {
                    r->mode = S_IFDIR_BSD | 0755;
                } else if (ff.ff_attrib & FA_RDONLY) {
                    r->mode = S_IFREG_BSD | 0444;
                } else {
                    r->mode = S_IFREG_BSD | 0644;
                }

                r->uid = 0; /* root */
                r->gid = 0; /* wheel */
                r->size = (unsigned long)ff.ff_fsize;
                r->mtime = dos_to_unix_time(ff.ff_fdate, ff.ff_ftime);
                r->flags = 0x01;

                if (verbose) {
                    printf("  [NEW ] %-12s -> %s (mode %04o)\n", r->dos_name, r->posix_name,
                           r->mode & 07777);
                }
            }
        }
        done = findnext(&ff);
    }

    if (save_metadata(dir_path) == 0) {
        printf("Synced %s\\%s successfully.\n", dir_path, META_FILENAME);
    }
}

/* Set POSIX chmod/chown/longname on a specific entry from DOS */
static void set_entry_attrs(const char *dir_path, const char *dos_name, unsigned int mode_perm,
                            unsigned int uid, unsigned int gid, const char *long_name)
{
    int idx;
    sync_directory(dir_path, 0);
    idx = find_record(dos_name);
    if (idx < 0) {
        printf("Error: %s not found in %s\n", dos_name, dir_path);
        return;
    }

    records[idx].mode = (records[idx].mode & S_IFMT_BSD) | (mode_perm & 07777);
    records[idx].uid = (unsigned short)uid;
    records[idx].gid = (unsigned short)gid;
    if (long_name && long_name[0]) {
        strncpy(records[idx].posix_name, long_name, MAX_LONGNAME - 1);
        records[idx].posix_name[MAX_LONGNAME - 1] = '\0';
        records[idx].name_len = (unsigned short)strlen(records[idx].posix_name);
    }

    save_metadata(dir_path);
    printf("Updated %s -> %s (mode %04o, %u:%u)\n", records[idx].dos_name, records[idx].posix_name,
           records[idx].mode & 07777, records[idx].uid, records[idx].gid);
}

/* List UNIX view of directory while booted in DOS */
static void list_directory(const char *dir_path)
{
    int i;
    if (load_metadata(dir_path) <= 0) {
        printf("No %s found in %s (run 'UMSBSD sync %s' first).\n", META_FILENAME, dir_path,
               dir_path);
        return;
    }

    printf("DOS Name     Mode   UID:GID  Size       POSIX Name\n");
    printf("------------ ------ -------- ---------- -------------------------\n");
    for (i = 0; i < record_count; i++) {
        char type_ch = ((records[i].mode & S_IFMT_BSD) == S_IFDIR_BSD) ? 'd' : '-';
        printf("%-12s %c%04o  %3u:%-3u  %10lu %s\n", records[i].dos_name, type_ch,
               records[i].mode & 07777, records[i].uid, records[i].gid, records[i].size,
               records[i].posix_name);
    }
}

static void print_usage(void)
{
    printf("UMSBSD - DOS-side POSIX metadata utility for BSD-on-FAT\n");
    printf("Usage:\n");
    printf("  UMSBSD sync <dir>                     Promote/sync directory (--BSD---.---)\n");
    printf("  UMSBSD ls <dir>                       View stored UNIX attributes\n");
    printf("  UMSBSD set <dir> <8.3> <octal_mode> <uid> <gid> [long_name]\n");
    printf("Example:\n");
    printf("  UMSBSD sync C:\\BSD\\BIN\n");
    printf("  UMSBSD set C:\\BSD\\BIN SH.EXE 0755 0 0 sh\n");
}

int main(int argc, char *argv[])
{
    if (argc < 3) {
        print_usage();
        return 1;
    }

    if (stricmp(argv[1], "sync") == 0) {
        sync_directory(argv[2], 1);
    } else if (stricmp(argv[1], "ls") == 0) {
        list_directory(argv[2]);
    } else if (stricmp(argv[1], "set") == 0 && argc >= 7) {
        unsigned int mode = (unsigned int)strtol(argv[4], NULL, 8);
        unsigned int uid = (unsigned int)atoi(argv[5]);
        unsigned int gid = (unsigned int)atoi(argv[6]);
        const char *lname = (argc >= 8) ? argv[7] : NULL;
        set_entry_attrs(argv[2], argv[3], mode, uid, gid, lname);
    } else {
        print_usage();
        return 1;
    }
    return 0;
}
