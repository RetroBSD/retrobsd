/*
 *	Author:	Milo Mesquita (Miguel Vicente Mesquita)
 *	Created: 03/12/2026
 *
 *	Description: Implementation of the MSDOS/FAT filesystem
 *	for 2.11BSD/GothBSD
 *
 *	--This file is under the BSD Clause-2 License terms--
 *
 */

#include <sys/types.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Little-endian helpers (safe for MIPS/PDP-11 alignment) */ // <-- need to implement stuff for ARM32 & ARM32e
#define RD16(p) ((unsigned short)((p)[0] | ((p)[1] << 8)))
#define RD32(p) ((unsigned long)((p)[0] | ((p)[1] << 8) | \
                ((unsigned long)(p)[2] << 16) | ((unsigned long)(p)[3] << 24)))

/* DOS Directory Entry Attributes */
#define ATTR_RO      0x01
#define ATTR_HIDDEN  0x02
#define ATTR_SYS     0x04
#define ATTR_VOLUME  0x08
#define ATTR_DIR     0x10
#define ATTR_ARCH    0x20
#define ATTR_LFN     0x0F

struct fat_fs {
    int fd;
    unsigned short bytes_per_sec;
    unsigned char  sec_per_clus;
    unsigned short rsvd_secs;
    unsigned char  num_fats;
    unsigned short root_entries;
    unsigned short fat_secs;
    unsigned long  total_secs;
    unsigned long  fat_start_sec;
    unsigned long  root_start_sec;
    unsigned long  root_secs;
    unsigned long  data_start_sec;
    unsigned long  total_clusters;
    int is_fat16;
};

struct dos_dirent {
    char name[13];          /* Formatted 8.3 null-terminated */
    unsigned char attr;
    unsigned short cluster;
    unsigned long size;
};

static unsigned char sec_buf[512];

static int read_sector(struct fat_fs *fs, unsigned long sec, unsigned char *buf) {
    off_t offset = (off_t)sec * fs->bytes_per_sec;
    if (lseek(fs->fd, offset, SEEK_SET) < 0) return -1;
    if (read(fs->fd, buf, fs->bytes_per_sec) != fs->bytes_per_sec) return -1;
    return 0;
}

static int fat_mount(struct fat_fs *fs, const char *dev) {
    fs->fd = open(dev, O_RDONLY);
    if (fs->fd < 0) {
        perror("open");
        return -1;
    }

    fs->bytes_per_sec = 512;
    if (read_sector(fs, 0, sec_buf) < 0) {
        perror("read boot sector");
        close(fs->fd);
        return -1;
    }

    /* Basic BPB validation */
    if (sec_buf[510] != 0x55 || sec_buf[511] != 0xAA) {
        fprintf(stderr, "Invalid DOS boot signature\n");
        close(fs->fd);
        return -1;
    }

    fs->bytes_per_sec = RD16(sec_buf + 11);
    fs->sec_per_clus  = sec_buf[13];
    fs->rsvd_secs     = RD16(sec_buf + 14);
    fs->num_fats      = sec_buf[16];
    fs->root_entries  = RD16(sec_buf + 17);
    fs->total_secs    = RD16(sec_buf + 19);
    if (fs->total_secs == 0)
        fs->total_secs = RD32(sec_buf + 32);
    fs->fat_secs      = RD16(sec_buf + 22);

    if (fs->bytes_per_sec != 512 || fs->sec_per_clus == 0) {
        fprintf(stderr, "Unsupported sector/cluster geometry\n");
        close(fs->fd);
        return -1;
    }

    fs->fat_start_sec  = fs->rsvd_secs;
    fs->root_start_sec = fs->fat_start_sec + (fs->num_fats * fs->fat_secs);
    fs->root_secs      = ((fs->root_entries * 32) + (fs->bytes_per_sec - 1)) / fs->bytes_per_sec;
    fs->data_start_sec = fs->root_start_sec + fs->root_secs;
    fs->total_clusters = (fs->total_secs - fs->data_start_sec) / fs->sec_per_clus;
    fs->is_fat16       = (fs->total_clusters >= 4085) ? 1 : 0;

    return 0;
}

static unsigned short next_cluster(struct fat_fs *fs, unsigned short clus) {
    unsigned long fat_offset;
    unsigned long sec;
    unsigned short ent_offset;
    unsigned char tmp[2];

    if (fs->is_fat16) {
        fat_offset = (unsigned long)clus * 2;
        sec = fs->fat_start_sec + (fat_offset / 512);
        ent_offset = fat_offset % 512;
        if (read_sector(fs, sec, sec_buf) < 0) return 0xFFFF;
        return RD16(sec_buf + ent_offset);
    } else {
        /* FAT12: 1.5 bytes per entry, may span sector boundary */
        fat_offset = clus + (clus / 2);
        sec = fs->fat_start_sec + (fat_offset / 512);
        ent_offset = fat_offset % 512;
        if (read_sector(fs, sec, sec_buf) < 0) return 0x0FFF;
        tmp[0] = sec_buf[ent_offset];
        if (ent_offset == 511) {
            if (read_sector(fs, sec + 1, sec_buf) < 0) return 0x0FFF;
            tmp[1] = sec_buf[0];
        } else {
            tmp[1] = sec_buf[ent_offset + 1];
        }
        unsigned short val = RD16(tmp);
        return (clus & 1) ? (val >> 4) : (val & 0x0FFF);
    }
}

static int is_eoc(struct fat_fs *fs, unsigned short clus) {
    return fs->is_fat16 ? (clus >= 0xFFF8) : (clus >= 0x0FF8);
}

static void parse_83_name(const unsigned char *raw, char *out) {
    int i, j = 0;
    for (i = 0; i < 8 && raw[i] != ' '; i++)
        out[j++] = raw[i];
    if (raw[8] != ' ') {
        out[j++] = '.';
        for (i = 8; i < 11 && raw[i] != ' '; i++)
            out[j++] = raw[i];
    }
    out[j] = '\0';
}

/* Iterate directory entries (clus == 0 means fixed FAT12/16 root dir) */
static int scan_dir(struct fat_fs *fs, unsigned short start_clus,
                    int (*cb)(struct dos_dirent *, void *), void *arg) {
    unsigned long sec;
    unsigned short clus = start_clus;
    int s, e;
    struct dos_dirent de;

    while (1) {
        int count = (clus == 0) ? fs->root_secs : fs->sec_per_clus;
        unsigned long base = (clus == 0)
            ? fs->root_start_sec
            : fs->data_start_sec + ((unsigned long)(clus - 2) * fs->sec_per_clus);

        for (s = 0; s < count; s++) {
            if (read_sector(fs, base + s, sec_buf) < 0) return -1;
            for (e = 0; e < 16; e++) {
                unsigned char *p = sec_buf + (e * 32);
                if (p[0] == 0x00) return 0; /* End of dir */
                if (p[0] == 0xE5) continue; /* Deleted */
                if ((p[11] & ATTR_LFN) == ATTR_LFN) continue;
                if (p[11] & ATTR_VOLUME) continue;

                parse_83_name(p, de.name);
                if (p[0] == 0x05) de.name[0] = 0xE5;
                de.attr    = p[11];
                de.cluster = RD16(p + 26);
                de.size    = RD32(p + 28);

                if (cb(&de, arg) != 0) return 1; /* Callback requested stop */
            }
        }

        if (clus == 0) break;
        clus = next_cluster(fs, clus);
        if (is_eoc(fs, clus) || clus < 2) break;
    }
    return 0;
}

struct find_ctx {
    const char *target;
    struct dos_dirent result;
    int found;
};

static int find_cb(struct dos_dirent *de, void *arg) {
    struct find_ctx *ctx = (struct find_ctx *)arg;
    if (strcasecmp(de->name, ctx->target) == 0) {
        ctx->result = *de;
        ctx->found = 1;
        return 1;
    }
    return 0;
}

static int resolve_path(struct fat_fs *fs, const char *path, struct dos_dirent *out) {
    char buf[128];
    char *tok;
    unsigned short cur_clus = 0;

    memset(out, 0, sizeof(*out));
    out->attr = ATTR_DIR;

    if (!path || path[0] == '\0' || strcmp(path, "/") == 0)
        return 0;

    strncpy(buf, path, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    tok = strtok(buf, "/");
    while (tok != NULL) {
        struct find_ctx ctx;
        ctx.target = tok;
        ctx.found = 0;

        scan_dir(fs, cur_clus, find_cb, &ctx);
        if (!ctx.found) return -1;

        *out = ctx.result;
        cur_clus = out->cluster;
        tok = strtok(NULL, "/");
    }
    return 0;
}

static int print_cb(struct dos_dirent *de, void *arg) {
    (void)arg;
    printf("%-12s  %c  %8lu\n",
           de->name,
           (de->attr & ATTR_DIR) ? 'D' : '-',
           de->size);
    return 0;
}

static int extract_file(struct fat_fs *fs, struct dos_dirent *de, int out_fd) {
    unsigned short clus = de->cluster;
    unsigned long rem = de->size;
    int s;

    if (de->attr & ATTR_DIR) {
        fprintf(stderr, "Cannot extract a directory\n");
        return -1;
    }

    while (rem > 0 && clus >= 2 && !is_eoc(fs, clus)) {
        unsigned long base = fs->data_start_sec +
                             ((unsigned long)(clus - 2) * fs->sec_per_clus);
        for (s = 0; s < fs->sec_per_clus && rem > 0; s++) {
            unsigned long to_write = (rem > 512) ? 512 : rem;
            if (read_sector(fs, base + s, sec_buf) < 0) return -1;
            if (write(out_fd, sec_buf, to_write) != (ssize_t)to_write) return -1;
            rem -= to_write;
        }
        clus = next_cluster(fs, clus);
    }
    return 0;
}

int main(int argc, char **argv) {
    struct fat_fs fs;
    struct dos_dirent de;

    if (argc < 3) {
        fprintf(stderr, "Usage: %s <dev> <ls|cat|get> [dos_path] [local_out]\n", argv[0]);
        return 1;
    }

    if (fat_mount(&fs, argv[1]) < 0)
        return 1;

    if (strcmp(argv[2], "ls") == 0) {
        const char *p = (argc >= 4) ? argv[3] : "/";
        if (resolve_path(&fs, p, &de) < 0 || !(de.attr & ATTR_DIR)) {
            fprintf(stderr, "Directory not found: %s\n", p);
            return 1;
        }
        scan_dir(&fs, de.cluster, print_cb, NULL);
    } else if (strcmp(argv[2], "cat") == 0 && argc >= 4) {
        if (resolve_path(&fs, argv[3], &de) < 0) {
            fprintf(stderr, "File not found: %s\n", argv[3]);
            return 1;
        }
        extract_file(&fs, &de, STDOUT_FILENO);
    } else if (strcmp(argv[2], "get") == 0 && argc >= 4) {
        const char *out_name = (argc >= 5) ? argv[4] : argv[3];
        int out_fd;
        if (resolve_path(&fs, argv[3], &de) < 0) {
            fprintf(stderr, "File not found: %s\n", argv[3]);
            return 1;
        }
        out_fd = open(out_name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (out_fd < 0) {
            perror("open output");
            return 1;
        }
        extract_file(&fs, &de, out_fd);
        close(out_fd);
    } else {
        fprintf(stderr, "Invalid command\n");
        return 1;
    }

    close(fs.fd);
    return 0;
}

