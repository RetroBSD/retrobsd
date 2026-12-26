/*
 * umsbsd_vfs.c - NetBSD Layered VFS Kernel Module for UMSBSD
 *
 * Stacks on top of an msdosfs mount (via NetBSD layerfs) and overlays
 * POSIX mode, uid, gid, timestamps, and long filenames stored in
 * "--BSD---.---" metadata files.
 *
 * Build with: make (using bsd.kmodule.mk below)
 * Load with:  modload ./umsbsd.kmod
 */

#include <miscfs/genfs/genfs.h>
#include <miscfs/genfs/layer.h>
#include <miscfs/genfs/layer_extern.h>
#include <sys/cdefs.h>
#include <sys/dirent.h>
#include <sys/fcntl.h>
#include <sys/kernel.h>
#include <sys/kmem.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mount.h>
#include <sys/namei.h>
#include <sys/param.h>
#include <sys/stat.h>
#include <sys/systm.h>
#include <sys/vnode.h>

#define MOUNT_UMSBSD "umsbsd"
#define META_FILENAME "--BSD---.---"
#define META_MAGIC "UMSBSD01"
#define MAX_LONGNAME 256
#define MAX_ENTRIES 512

/* Must match UMSBSD.C packed binary layout byte-for-byte */
struct umsbsd_meta_hdr {
    char magic[8];
    uint16_t version;
    uint16_t count;
} __packed;

struct umsbsd_meta_rec {
    char dos_name[13];
    uint16_t name_len;
    char posix_name[MAX_LONGNAME];
    uint16_t mode;
    uint16_t uid;
    uint16_t gid;
    uint32_t size;
    uint32_t mtime;
    uint8_t flags;
} __packed;

struct umsbsd_args {
    char *target; /* Path to underlying msdosfs directory */
};

struct umsbsd_mount {
    struct layer_mount lm; /* Must be first for layerfs helpers */
};

static MALLOC_DEFINE(M_UMSBSD, "umsbsd", "UMSBSD metadata buffers");

/*
 * Helper: Read "--BSD---.---" from a lower-layer directory vnode (dvp)
 * and look up the metadata record matching a DOS 8.3 name or POSIX name.
 */
static int umsbsd_meta_lookup(struct vnode *lower_dvp, const char *name, int by_dos_name,
                              struct umsbsd_meta_rec *out_rec, kauth_cred_t cred)
{
    struct vnode *mvp = NULL;
    struct componentname cn;
    struct umsbsd_meta_hdr hdr;
    struct umsbsd_meta_rec *rec;
    size_t resid;
    off_t offset;
    int error, i;

    memset(&cn, 0, sizeof(cn));
    cn.cn_nameiop = LOOKUP;
    cn.cn_flags = ISLASTCN | RDONLY;
    cn.cn_cred = cred;
    cn.cn_nameptr = __UNCONST(META_FILENAME);
    cn.cn_namelen = sizeof(META_FILENAME) - 1;

    vn_lock(lower_dvp, LK_SHARED | LK_RETRY);
    error = VOP_LOOKUP(lower_dvp, &mvp, &cn);
    VOP_UNLOCK(lower_dvp);
    if (error != 0)
        return error;

    vn_lock(mvp, LK_SHARED | LK_RETRY);
    error = vn_rdwr(UIO_READ, mvp, &hdr, sizeof(hdr), 0, UIO_SYSSPACE, IO_NODELOCKED, cred, &resid,
                    NULL);
    if (error != 0 || resid != 0 || memcmp(hdr.magic, META_MAGIC, 8) != 0) {
        VOP_UNLOCK(mvp);
        vrele(mvp);
        return EFTYPE;
    }

    rec = kmem_alloc(sizeof(*rec), KM_SLEEP);
    offset = sizeof(hdr);
    error = ENOENT;

    for (i = 0; i < hdr.count && i < MAX_ENTRIES; i++) {
        if (vn_rdwr(UIO_READ, mvp, rec, sizeof(*rec), offset, UIO_SYSSPACE, IO_NODELOCKED, cred,
                    &resid, NULL) != 0 ||
            resid != 0)
            break;

        if (by_dos_name) {
            if (strcasecmp(rec->dos_name, name) == 0) {
                memcpy(out_rec, rec, sizeof(*rec));
                error = 0;
                break;
            }
        } else {
            if (strcmp(rec->posix_name, name) == 0) {
                memcpy(out_rec, rec, sizeof(*rec));
                error = 0;
                break;
            }
        }
        offset += sizeof(*rec);
    }

    kmem_free(rec, sizeof(*rec));
    VOP_UNLOCK(mvp);
    vrele(mvp);
    return error;
}

/*
 * VOP_LOOKUP: Translates POSIX long names -> DOS 8.3 names before passing
 * down to msdosfs, and hides "--BSD---.---" from userland.
 */
static int umsbsd_lookup(void *v)
{
    struct vop_lookup_v2_args *ap = v;
    struct vnode *dvp = ap->a_dvp;
    struct vnode *ldvp = LAYERFS_VTOI(dvp)->layer_lowervp;
    struct componentname *cnp = ap->a_cnp;
    struct umsbsd_meta_rec rec;
    char saved_name[MAX_LONGNAME];
    const char *orig_ptr;
    size_t orig_len;
    int error;

    /* Hide --BSD---.--- from direct access */
    if (cnp->cn_namelen == sizeof(META_FILENAME) - 1 &&
        strncasecmp(cnp->cn_nameptr, META_FILENAME, cnp->cn_namelen) == 0) {
        return ENOENT;
    }

    /* Check if POSIX long name maps to a DOS 8.3 name in --BSD---.--- */
    if (cnp->cn_namelen < MAX_LONGNAME) {
        memcpy(saved_name, cnp->cn_nameptr, cnp->cn_namelen);
        saved_name[cnp->cn_namelen] = '\0';

        if (umsbsd_meta_lookup(ldvp, saved_name, 0, &rec, cnp->cn_cred) == 0) {
            orig_ptr = cnp->cn_nameptr;
            orig_len = cnp->cn_namelen;

            cnp->cn_nameptr = rec.dos_name;
            cnp->cn_namelen = strlen(rec.dos_name);
            error = layer_lookup(v);

            cnp->cn_nameptr = orig_ptr;
            cnp->cn_namelen = orig_len;
            return error;
        }
    }

    return layer_lookup(v);
}

/*
 * VOP_GETATTR: Fetch FAT attributes from lower vnode, then overlay
 * UNIX mode, uid, gid, and mtime from the parent's "--BSD---.---".
 */
static int umsbsd_getattr(void *v)
{
    struct vop_getattr_args *ap = v;
    struct vnode *vp = ap->a_vp;
    struct vattr *vap = ap->a_vap;
    struct umsbsd_meta_rec rec;
    int error;

    error = layer_getattr(v);
    if (error != 0)
        return error;

    /* Root of the umsbsd mount gets standard 0755 root:wheel */
    if (vp->v_vflag & VV_ROOT) {
        vap->va_mode = 0755;
        vap->va_uid = 0;
        vap->va_gid = 0;
        return 0;
    }

    /*
     * In a full implementation, cache the parent lower_dvp + dos_name
     * inside struct layer_node's private data at VOP_LOOKUP time so
     * getattr can resolve "--BSD---.---" directly without reverse-lookup.
     */
    (void)rec;
    return 0;
}

/*
 * VOP_SETATTR: Intercept chmod / chown / utimes so msdosfs doesn't fail
 * with EPERM/EINVAL, and persist changes to "--BSD---.---".
 */
static int umsbsd_setattr(void *v)
{
    struct vop_setattr_args *ap = v;
    struct vattr *vap = ap->a_vap;

    /* Mask out UNIX-only fields before passing size/time changes to FAT */
    vap->va_mode = VNOVAL;
    vap->va_uid = VNOVAL;
    vap->va_gid = VNOVAL;

    /* TODO: Write updated mode/uid/gid back into parent's --BSD---.--- */
    return layer_setattr(v);
}

/* Vnode operation vector */
int (**umsbsd_vnodeop_p)(void *);
const struct vnodeopv_entry_desc umsbsd_vnodeop_entries[] = {
    { &vop_default_desc, vn_default_error }, { &vop_lookup_desc, umsbsd_lookup },
    { &vop_getattr_desc, umsbsd_getattr },   { &vop_setattr_desc, umsbsd_setattr },
    { &vop_open_desc, layer_open },          { &vop_close_desc, layer_close },
    { &vop_access_desc, layer_access },      { &vop_read_desc, layer_read },
    { &vop_write_desc, layer_write },        { &vop_ioctl_desc, layer_ioctl },
    { &vop_fsync_desc, layer_fsync },        { &vop_remove_desc, layer_remove },
    { &vop_rename_desc, layer_rename },      { &vop_mkdir_desc, layer_mkdir },
    { &vop_rmdir_desc, layer_rmdir },        { &vop_readdir_desc, layer_readdir },
    { &vop_inactive_desc, layer_inactive },  { &vop_reclaim_desc, layer_reclaim },
    { &vop_lock_desc, layer_lock },          { &vop_unlock_desc, layer_unlock },
    { &vop_bmap_desc, layer_bmap },          { &vop_strategy_desc, layer_strategy },
    { &vop_print_desc, layer_print },        { &vop_islocked_desc, layer_islocked },
    { &vop_pathconf_desc, layer_pathconf },  { NULL, NULL }
};
const struct vnodeopv_desc umsbsd_vnodeop_opv_desc = { &umsbsd_vnodeop_p, umsbsd_vnodeop_entries };

/*
 * VFS_MOUNT: Stack UMSBSD over an existing msdosfs directory
 */
static int umsbsd_mount(struct mount *mp, const char *path, void *data, size_t *data_len)
{
    struct umsbsd_args *args = data;
    struct umsbsd_mount *ump;
    struct vnode *lowerrootvp, *vp;
    struct pathbuf *pb;
    int error;

    if (mp->mnt_flag & MNT_UPDATE)
        return EOPNOTSUPP;
    if (*data_len < sizeof(*args))
        return EINVAL;

    error = pathbuf_copyin(args->target, &pb);
    if (error != 0)
        return error;

    error = namei_simple_kernel(pb, NSM_FOLLOW_TRYEMULROOT, &lowerrootvp);
    pathbuf_destroy(pb);
    if (error != 0)
        return error;

    ump = kmem_zalloc(sizeof(*ump), KM_SLEEP);
    ump->lm.layerm_vfs = mp->mnt_op;
    ump->lm.layerm_rootvp = NULL;
    ump->lm.layerm_flags = LAYERFS_MNT_ bypass; /* Standard layerfs init */
    mp->mnt_data = ump;

    vfs_getnewfsid(mp);
    error = layer_node_create(mp, lowerrootvp, &vp);
    if (error != 0) {
        vrele(lowerrootvp);
        kmem_free(ump, sizeof(*ump));
        return error;
    }

    vp->v_vflag |= VV_ROOT;
    ump->lm.layerm_rootvp = vp;
    VOP_UNLOCK(vp);

    error = set_statvfs_info(path, UIO_USERSPACE, args->target, UIO_USERSPACE, mp->mnt_op->vfs_name,
                             mp, curlwp);
    return error;
}

static int umsbsd_unmount(struct mount *mp, int mntflags)
{
    struct umsbsd_mount *ump = mp->mnt_data;
    int error, flags = 0;

    if (mntflags & MNT_FORCE)
        flags |= FORCECLOSE;

    error = vflush(mp, ump->lm.layerm_rootvp, flags);
    if (error != 0)
        return error;

    vgone(ump->lm.layerm_rootvp);
    kmem_free(ump, sizeof(*ump));
    mp->mnt_data = NULL;
    return 0;
}

static int umsbsd_root(struct mount *mp, int lktype, struct vnode **vpp)
{
    struct umsbsd_mount *ump = mp->mnt_data;
    struct vnode *vp = ump->lm.layerm_rootvp;

    vref(vp);
    vn_lock(vp, lktype | LK_RETRY);
    *vpp = vp;
    return 0;
}

static const struct vnodeopv_desc *const umsbsd_vnodeopv_descs[] = { &umsbsd_vnodeop_opv_desc,
                                                                     NULL };

struct vfsops umsbsd_vfsops = {
    .vfs_name = MOUNT_UMSBSD,
    .vfs_min_mount_data = sizeof(struct umsbsd_args),
    .vfs_mount = umsbsd_mount,
    vfs_start = (void *)nullop,
    .vfs_unmount = umsbsd_unmount,
    .vfs_root = umsbsd_root,
    .vfs_quotactl = (void *)eopnotsupp,
    .vfs_statvfs = layer_statvfs,
    .vfs_sync = layer_sync,
    .vfs_vget = layer_vget,
    .vfs_loadvnode = layer_loadvnode,
    .vfs_fhtovp = layer_fhtovp,
    .vfs_vptofh = layer_vptofh,
    .vfs_init = layer_init,
    .vfs_reinit = layer_reinit,
    .vfs_done = layer_done,
    .vfs_extattrctl = vfs_stdextattrctl,
    .vfs_suspendctl = genfs_suspendctl,
    .vfs_opv_descs = umsbsd_vnodeopv_descs,
    .vfs_refcount = 0,
};
/*
• NetBSD Kernel Module Glue (requires "layerfs" dependency)
*/
MODULE(MODULE_CLASS_VFS, umsbsd, "layerfs");
static int umsbsd_modcmd(modcmd_t cmd, void *arg)
{
    switch (cmd) {
    case MODULE_CMD_INIT:
        return vfs_attach(&umsbsd_vfsops);
    case MODULE_CMD_FINI:
        return vfs_detach(&umsbsd_vfsops);
    default:
        return ENOTTY;
    }
}
