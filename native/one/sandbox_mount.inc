/* SPDX-License-Identifier: GPL-3.0-only
 *
 * sandbox_mount.inc - PS5 runtime self-mount of /data into the game's sandbox (/mnt/sandbox/<TITLE_ID>_<NNN>/data).
 *
 * Included by native/one/ps5fg.c (SB_LOG = out) and native/auto/ps5fg_auto.c (SB_LOG = logf_).
 * Requires: <ps5/kernel.h>, <sys/mount.h>, <sys/uio.h>, <sys/stat.h>, <fcntl.h>, <unistd.h>, <errno.h>,
 *           sceKernelGetAppInfo(), app_info_t, and TITLE_ID defined before inclusion.
 */
#ifndef ONE_SANDBOX_MOUNT_INC
#define ONE_SANDBOX_MOUNT_INC

#include <sys/mount.h>
#include <sys/uio.h>

#include "sandbox_mount.h"

#ifndef SB_LOG
#define SB_LOG printf
#endif

#define SB_PROBE_SRC "/data/ps5-fg/.sb-probe"
#define SB_PROBE_W_REL "ps5-fg/.sb-probe-w"
#define SB_PROBE_R_REL "ps5-fg/.sb-probe"

struct sb_priv_saved {
    pid_t self;
    intptr_t orig_root;
    intptr_t orig_jail;
    intptr_t orig_prison;
    uid_t orig_uid;
    int changed_root;
    int changed_jail;
    int changed_prison;
    int changed_uid;
};

/* Temporarily ensure the PAYLOAD process itself (never the game process) has uid=0, prison0 and rootvnode so
 * getmntinfo()/mkdir()/nmount()/unmount() always see /mnt/sandbox/... regardless of which ELF loader launched us. */
static void sb_priv_enter(struct sb_priv_saved *sv) {
    memset(sv, 0, sizeof(*sv));
    sv->self = getpid();
    const intptr_t rv = kernel_get_root_vnode();
    sv->orig_root = kernel_get_proc_rootdir(sv->self);
    sv->orig_jail = kernel_get_proc_jaildir(sv->self);
    sv->orig_prison = kernel_get_ucred_prison(sv->self);
    sv->orig_uid = kernel_get_ucred_uid(sv->self);
    if (rv && sv->orig_root && sv->orig_root != rv && kernel_set_proc_rootdir(sv->self, rv) == 0)
        sv->changed_root = 1;
    if (rv && sv->orig_jail && sv->orig_jail != rv && kernel_set_proc_jaildir(sv->self, rv) == 0)
        sv->changed_jail = 1;
    if (KERNEL_ADDRESS_PRISON0 && sv->orig_prison && sv->orig_prison != KERNEL_ADDRESS_PRISON0 &&
        kernel_set_ucred_prison(sv->self, KERNEL_ADDRESS_PRISON0) == 0)
        sv->changed_prison = 1;
    if (sv->orig_uid != 0 && kernel_set_ucred_uid(sv->self, 0) == 0)
        sv->changed_uid = 1;
}

static void sb_priv_leave(const struct sb_priv_saved *sv) {
    if (sv->changed_uid)
        (void)kernel_set_ucred_uid(sv->self, sv->orig_uid);
    if (sv->changed_prison)
        (void)kernel_set_ucred_prison(sv->self, sv->orig_prison);
    if (sv->changed_jail)
        (void)kernel_set_proc_jaildir(sv->self, sv->orig_jail);
    if (sv->changed_root)
        (void)kernel_set_proc_rootdir(sv->self, sv->orig_root);
}

static void sb_sleep_ms(long ms) {
    struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

static int sb_state_read_file(struct sb_state *st) {
    memset(st, 0, sizeof(*st));
    const int fd = open(SB_STATE_PATH, O_RDONLY);
    if (fd < 0)
        return 0;
    char buf[SB_FILE_MAX];
    const ssize_t n = read(fd, buf, sizeof(buf) - 1u);
    close(fd);
    if (n <= 0)
        return 0;
    return sb_state_parse(buf, (size_t)n, st);
}

static int sb_get_mounts(struct statfs **out_buf) {
    *out_buf = NULL;
    int n = getmntinfo(out_buf, MNT_NOWAIT);
    if (n <= 0)
        n = getmntinfo(out_buf, MNT_WAIT);
    return n;
}

static int sb_is_path_mounted(const char *path, char *fstype_out, size_t fstype_cap) {
    if (fstype_out && fstype_cap)
        fstype_out[0] = '\0';
    struct statfs *buf = NULL;
    const int n = sb_get_mounts(&buf);
    if (n <= 0 || !buf)
        return 0;
    int found = 0;
    for (int i = 0; i < n; i++) {
        if (strcmp(buf[i].f_mntonname, path) == 0) {
            found = 1;
            if (fstype_out && fstype_cap)
                sb_copy_str(fstype_out, fstype_cap, buf[i].f_fstypename);
            break;
        }
    }
    return found;
}

/* Safe unmount of /mnt/sandbox/<...>/data with EBUSY retry and MNT_FORCE fallback.
 * Returns 0 on success (including already unmounted / ENOENT / EINVAL), or -errno on failure. */
static int sb_unmount_path(const char *mount_path, int created_dir, int *used_force, int *was_mounted) {
    if (used_force)
        *used_force = 0;
    if (was_mounted)
        *was_mounted = 0;
    if (!sb_path_is_sandbox_data(mount_path))
        return -EINVAL;
    struct sb_priv_saved sv;
    sb_priv_enter(&sv);
    char fstype[SB_FSTYPE_MAX];
    if (!sb_is_path_mounted(mount_path, fstype, sizeof(fstype))) {
        if (created_dir)
            (void)rmdir(mount_path);
        sb_priv_leave(&sv);
        return 0;
    }
    if (was_mounted)
        *was_mounted = 1;
    int rc = 0;
    int last_err = 0;
    for (int tries = 0; tries < 4; tries++) {
        errno = 0;
        rc = unmount(mount_path, 0);
        if (rc == 0) {
            last_err = 0;
            break;
        }
        last_err = errno;
        if (last_err == ENOENT || last_err == EINVAL) {
            last_err = 0;
            break;
        }
        if (last_err != EBUSY)
            break;
        sb_sleep_ms(50);
    }
    if (last_err != 0) {
        errno = 0;
        if (unmount(mount_path, MNT_FORCE) == 0) {
            last_err = 0;
            if (used_force)
                *used_force = 1;
        } else {
            const int e2 = errno;
            if (e2 == ENOENT || e2 == EINVAL)
                last_err = 0;
            else
                last_err = e2 ? e2 : last_err;
        }
    }
    if (last_err == 0 && created_dir)
        (void)rmdir(mount_path);
    sb_priv_leave(&sv);
    return last_err ? -last_err : 0;
}

/* Clean up any orphan self-mount recorded in SB_STATE_PATH when its game PID is no longer alive.
 * Safe to call at startup of both ps5fg.c and ps5fg_auto.c and immediately after a game exits. */
static void sb_cleanup_orphan(pid_t active_game_pid) {
    struct sb_state st;
    if (!sb_state_read_file(&st))
        return;
    if (!st.owned) {
        (void)unlink(SB_STATE_PATH);
        return;
    }
    if (active_game_pid > 0 && active_game_pid == (pid_t)st.pid)
        return; /* still belongs to the running game */
    int used_force = 0, was_mounted = 0;
    const int rc = sb_unmount_path(st.mount, st.created_dir, &used_force, &was_mounted);
    if (rc == 0) {
        if (was_mounted)
            SB_LOG("sandbox mount: cleaned up orphan mount %s (old pid %d%s)\n", st.mount, (int)st.pid,
                   used_force ? ", MNT_FORCE" : "");
        (void)unlink(SB_STATE_PATH);
    } else {
        SB_LOG("sandbox mount: WARNING - could not unmount orphan %s (old pid %d, errno %d: %s)\n", st.mount,
               (int)st.pid, -rc, strerror(-rc));
    }
}

#ifndef SB_AUTO_ONLY /* full mount helpers used by ps5fg.c; ps5fg_auto.c only needs orphan/post-exit cleanup */

static struct sb_state g_sb_active;
static enum sb_status g_sb_last_status = SB_ST_NONE;
static int g_sb_last_errno = 0;
static pid_t g_sb_failed_pid = 0;
static char g_sb_last_detail[256] = "";

static void sb_state_write_file(const struct sb_state *st) {
    char buf[SB_FILE_MAX];
    const size_t n = sb_state_format(st, buf, sizeof(buf));
    if (!n)
        return;
    (void)mkdir("/data/ps5-fg", 0777);
    const int fd = open(SB_STATE_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        (void)!write(fd, buf, n);
        close(fd);
    }
}

static void sb_prepare_canonical_dirs(void) {
    static int logged = 0;
    struct stat st;
    if (!logged && stat(SB_SOURCE_DIR, &st) == 0) {
        logged = 1;
        SB_LOG("sandbox mount: source %s mode %04o uid %u gid %u\n", SB_SOURCE_DIR, (unsigned)(st.st_mode & 07777),
               (unsigned)st.st_uid, (unsigned)st.st_gid);
    }
    for (size_t i = 0; i < sb_canonical_dir_count(); i++) {
        const char *d = sb_canonical_dir(i);
        (void)mkdir(d, 0777);
        (void)chmod(d, 0777);
    }
}

/* FreeBSD nullfs mount via nmount(2): fstype="nullfs", fspath=dst, target=src (+ optional kernel errmsg). */
static int sb_nmount_nullfs(const char *src, const char *dst, char *errmsg, size_t errcap) {
    if (errmsg && errcap)
        errmsg[0] = '\0';
    struct iovec iov[8];
    memset(iov, 0, sizeof(iov));
    char k_fstype[] = "fstype";
    char v_fstype[] = "nullfs";
    char k_fspath[] = "fspath";
    char k_target[] = "target";
    char k_errmsg[] = "errmsg";
    iov[0].iov_base = k_fstype;
    iov[0].iov_len = sizeof(k_fstype);
    iov[1].iov_base = v_fstype;
    iov[1].iov_len = sizeof(v_fstype);
    iov[2].iov_base = k_fspath;
    iov[2].iov_len = sizeof(k_fspath);
    iov[3].iov_base = (void *)(uintptr_t)dst;
    iov[3].iov_len = strlen(dst) + 1u;
    iov[4].iov_base = k_target;
    iov[4].iov_len = sizeof(k_target);
    iov[5].iov_base = (void *)(uintptr_t)src;
    iov[5].iov_len = strlen(src) + 1u;
    if (errmsg && errcap) {
        iov[6].iov_base = k_errmsg;
        iov[6].iov_len = sizeof(k_errmsg);
        iov[7].iov_base = errmsg;
        iov[7].iov_len = errcap;
        errno = 0;
        if (nmount(iov, 8u, 0) == 0)
            return 0;
        const int e = errno;
        if (e != EINVAL || errmsg[0] != '\0')
            return -(e ? e : EIO);
    }
    errno = 0;
    if (nmount(iov, 6u, 0) == 0)
        return 0;
    return -(errno ? errno : EIO);
}

/* Verify that files written in /data appear identically through <sandbox>/data AND that writing through
 * <sandbox>/data is reflected back in /data. Cleans up both probe files before returning. */
static int sb_probe_rw(const char *mount_path, pid_t pid, char *diag, size_t cap) {
    char token[48], mnt_r[SB_PATH_MAX + 32], mnt_w[SB_PATH_MAX + 32], src_w[96];
    const int tlen = snprintf(token, sizeof(token), "ps5fg-sb-probe-%d", (int)pid);
    snprintf(mnt_r, sizeof(mnt_r), "%s/" SB_PROBE_R_REL, mount_path);
    snprintf(mnt_w, sizeof(mnt_w), "%s/" SB_PROBE_W_REL, mount_path);
    snprintf(src_w, sizeof(src_w), SB_SOURCE_DIR "/" SB_PROBE_W_REL);

    int ok_r = 0, ok_w = 0, err_r = 0, err_w = 0;
    const int fd = open(SB_PROBE_SRC, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) {
        (void)!write(fd, token, (size_t)tlen);
        close(fd);
        (void)chmod(SB_PROBE_SRC, 0666);
        const int fr = open(mnt_r, O_RDONLY);
        if (fr >= 0) {
            char back[64] = {0};
            const ssize_t n = read(fr, back, sizeof(back) - 1u);
            close(fr);
            if (n == (ssize_t)tlen && memcmp(back, token, (size_t)tlen) == 0)
                ok_r = 1;
            else
                err_r = EIO;
        } else {
            err_r = errno ? errno : EIO;
        }
        (void)unlink(SB_PROBE_SRC);
    } else {
        err_r = errno ? errno : EIO;
    }

    const int fw = open(mnt_w, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fw >= 0) {
        const ssize_t wn = write(fw, token, (size_t)tlen);
        const int we = errno;
        close(fw);
        if (wn == (ssize_t)tlen) {
            const int fs = open(src_w, O_RDONLY);
            if (fs >= 0) {
                char back[64] = {0};
                const ssize_t rn = read(fs, back, sizeof(back) - 1u);
                close(fs);
                if (rn == (ssize_t)tlen && memcmp(back, token, (size_t)tlen) == 0)
                    ok_w = 1;
                else
                    err_w = EIO;
            } else {
                err_w = errno ? errno : EIO;
            }
        } else {
            err_w = we ? we : EIO;
        }
        (void)unlink(mnt_w);
    } else {
        err_w = errno ? errno : EIO;
    }

    if (diag && cap) {
        if (ok_r && ok_w)
            snprintf(diag, cap, "R/W verified through %s", mount_path);
        else
            snprintf(diag, cap, "read %s (errno %d), write %s (errno %d)", ok_r ? "OK" : "FAIL", err_r,
                     ok_w ? "OK" : "FAIL", err_w);
    }
    return (ok_r && ok_w) ? 0 : -(err_r ? err_r : (err_w ? err_w : EIO));
}

static int sb_discover_for_title(const char *title_id, struct sb_discovery *out) {
    struct statfs *buf = NULL;
    const int n = sb_get_mounts(&buf);
    if (n <= 0 || !buf) {
        memset(out, 0, sizeof(*out));
        return 0;
    }
    struct sb_mnt_entry *ents = (struct sb_mnt_entry *)malloc((size_t)n * sizeof(*ents));
    if (!ents) {
        memset(out, 0, sizeof(*out));
        return 0;
    }
    for (int i = 0; i < n; i++) {
        ents[i].fstype = buf[i].f_fstypename;
        ents[i].from = buf[i].f_mntfromname;
        ents[i].on = buf[i].f_mntonname;
        ents[i].flags = buf[i].f_flags;
    }
    const int ok = sb_find_sandbox_from_mounts(ents, (size_t)n, title_id, out);
    free(ents);
    return ok;
}

/* Idempotently mount /data into the sandbox of game `pid` via nullfs.
 * Returns: 1 = ready (mounted or already externally mounted), 0 = skipped/sandbox not visible yet, -1 = error. */
static int sb_mount_for_game(pid_t pid, int force_retry) {
    if (pid <= 0)
        return 0;
    if (g_sb_active.valid && g_sb_active.pid == (int32_t)pid &&
        (g_sb_last_status == SB_ST_MOUNTED || g_sb_last_status == SB_ST_EXTERNAL))
        return 1;
    if (!force_retry && g_sb_failed_pid == pid)
        return -1;

    struct stat sw;
    if (stat(SB_DISABLE_SWITCH, &sw) == 0) {
        if (g_sb_last_status != SB_ST_DISABLED) {
            g_sb_last_status = SB_ST_DISABLED;
            g_sb_last_errno = 0;
            snprintf(g_sb_last_detail, sizeof(g_sb_last_detail), "disabled by " SB_DISABLE_SWITCH);
            SB_LOG("sandbox mount: disabled (" SB_DISABLE_SWITCH " is present)\n");
        }
        return 0;
    }

    char title_id[SB_TITLE_MAX] = {0};
    app_info_t ai;
    memset(&ai, 0, sizeof(ai));
    const int air = sceKernelGetAppInfo(pid, &ai);
    (void)sb_extract_title_id(air == 0 ? &ai : NULL, sizeof(ai), TITLE_ID, title_id);

    sb_prepare_canonical_dirs();

    struct sb_priv_saved sv;
    sb_priv_enter(&sv);

    struct sb_discovery disc;
    if (!sb_discover_for_title(title_id, &disc)) {
        sb_priv_leave(&sv);
        g_sb_last_status = SB_ST_NO_SANDBOX;
        g_sb_last_errno = ENOENT;
        snprintf(g_sb_last_detail, sizeof(g_sb_last_detail), "no /mnt/sandbox/%s_* mount seen in getmntinfo()",
                 title_id);
        return 0; /* may appear on next launch poll tick once /app0 finishes mounting */
    }

    SB_LOG("sandbox mount: discovered %s for pid %d (%s, anchor %s from %s)\n", disc.sandbox_root, (int)pid, title_id,
           disc.from_app0 ? "/app0" : "fallback", disc.app0_from[0] ? disc.app0_from : "?");

    if (disc.already_mounted) {
        char pdiag[160] = {0};
        const int prc = sb_probe_rw(disc.mount_point, pid, pdiag, sizeof(pdiag));
        sb_priv_leave(&sv);
        memset(&g_sb_active, 0, sizeof(g_sb_active));
        g_sb_active.valid = 1;
        g_sb_active.pid = (int32_t)pid;
        g_sb_active.owned = 0; /* do NOT unmount a mount created by ShadowMount+/etaHEN */
        sb_copy_str(g_sb_active.title, sizeof(g_sb_active.title), title_id);
        sb_copy_str(g_sb_active.sandbox, sizeof(g_sb_active.sandbox), disc.sandbox_root);
        sb_copy_str(g_sb_active.mount, sizeof(g_sb_active.mount), disc.mount_point);
        sb_copy_str(g_sb_active.source, sizeof(g_sb_active.source), disc.existing_from);
        g_sb_last_status = SB_ST_EXTERNAL;
        g_sb_last_errno = prc < 0 ? -prc : 0;
        snprintf(g_sb_last_detail, sizeof(g_sb_last_detail), "external %s from %s%s (%s)",
                 disc.existing_fstype[0] ? disc.existing_fstype : "?",
                 disc.existing_from[0] ? disc.existing_from : "?", disc.existing_rdonly ? ", RDONLY" : "", pdiag);
        SB_LOG("sandbox mount: %s already mounted (%s) - reusing without remounting\n", disc.mount_point,
               g_sb_last_detail);
        return 1;
    }

    /* Create <sandbox_root>/data if it does not exist yet. */
    int created_dir = 0;
    struct stat dst_st;
    if (stat(disc.mount_point, &dst_st) != 0) {
        errno = 0;
        if (mkdir(disc.mount_point, 0777) == 0) {
            created_dir = 1;
            (void)chmod(disc.mount_point, 0777);
        } else if (errno != EEXIST) {
            const int e = errno;
            sb_priv_leave(&sv);
            g_sb_last_status = SB_ST_MKDIR_FAILED;
            g_sb_last_errno = e;
            g_sb_failed_pid = pid;
            snprintf(g_sb_last_detail, sizeof(g_sb_last_detail), "mkdir(%s) failed: errno %d (%s)", disc.mount_point, e,
                     strerror(e));
            SB_LOG("sandbox mount: FAILED - %s\n", g_sb_last_detail);
            return -1;
        }
    }

    char errmsg[160] = {0};
    const int mrc = sb_nmount_nullfs(SB_SOURCE_DIR, disc.mount_point, errmsg, sizeof(errmsg));
    if (mrc != 0) {
        const int e = -mrc;
        if (created_dir)
            (void)rmdir(disc.mount_point);
        sb_priv_leave(&sv);
        g_sb_last_status = SB_ST_MOUNT_FAILED;
        g_sb_last_errno = e;
        g_sb_failed_pid = pid;
        snprintf(g_sb_last_detail, sizeof(g_sb_last_detail), "nmount(nullfs %s -> %s) failed: errno %d (%s)%s%s",
                 SB_SOURCE_DIR, disc.mount_point, e, strerror(e), errmsg[0] ? " kernel: " : "", errmsg);
        SB_LOG("sandbox mount: FAILED - %s\n", g_sb_last_detail);
        return -1;
    }

    char pdiag[160] = {0};
    const int prc = sb_probe_rw(disc.mount_point, pid, pdiag, sizeof(pdiag));
    sb_priv_leave(&sv);

    memset(&g_sb_active, 0, sizeof(g_sb_active));
    g_sb_active.valid = 1;
    g_sb_active.pid = (int32_t)pid;
    g_sb_active.owned = 1;
    g_sb_active.created_dir = created_dir;
    sb_copy_str(g_sb_active.title, sizeof(g_sb_active.title), title_id);
    sb_copy_str(g_sb_active.sandbox, sizeof(g_sb_active.sandbox), disc.sandbox_root);
    sb_copy_str(g_sb_active.mount, sizeof(g_sb_active.mount), disc.mount_point);
    sb_copy_str(g_sb_active.source, sizeof(g_sb_active.source), SB_SOURCE_DIR);
    sb_state_write_file(&g_sb_active);

    if (prc != 0) {
        g_sb_last_status = SB_ST_PROBE_FAILED;
        g_sb_last_errno = -prc;
        snprintf(g_sb_last_detail, sizeof(g_sb_last_detail), "nullfs mounted at %s, probe issue: %s", disc.mount_point,
                 pdiag);
        SB_LOG("sandbox mount: WARNING - %s\n", g_sb_last_detail);
        return 1; /* keep mounted so game can still attempt access; warning logged with exact errno */
    }

    g_sb_last_status = SB_ST_MOUNTED;
    g_sb_last_errno = 0;
    snprintf(g_sb_last_detail, sizeof(g_sb_last_detail), "nullfs %s -> %s (%s)", SB_SOURCE_DIR, disc.mount_point, pdiag);
    SB_LOG("sandbox mount: OK - %s\n", g_sb_last_detail);
    return 1;
}

static int sb_mount_is_owned(void) {
    return g_sb_active.valid && g_sb_active.owned;
}

static void sb_unmount_active(const char *why) {
    if (!g_sb_active.valid || !g_sb_active.owned)
        return;
    int used_force = 0, was_mounted = 0;
    const int rc = sb_unmount_path(g_sb_active.mount, g_sb_active.created_dir, &used_force, &was_mounted);
    if (rc == 0) {
        SB_LOG("sandbox mount: unmounted %s (%s%s%s)\n", g_sb_active.mount, why ? why : "done",
               was_mounted ? "" : ", already gone", used_force ? ", MNT_FORCE" : "");
        (void)unlink(SB_STATE_PATH);
        memset(&g_sb_active, 0, sizeof(g_sb_active));
    } else {
        SB_LOG("sandbox mount: WARNING - unmount %s failed (%s, errno %d: %s); state kept for next cleanup\n",
               g_sb_active.mount, why ? why : "done", -rc, strerror(-rc));
    }
}

static void sb_diag_summary(char *buf, size_t cap) {
    if (!buf || !cap)
        return;
    snprintf(buf, cap, "status=%s errno=%d%s%s", sb_status_name(g_sb_last_status), g_sb_last_errno,
             g_sb_last_detail[0] ? " (" : "", g_sb_last_detail[0] ? g_sb_last_detail : "");
    const size_t n = strlen(buf);
    if (g_sb_last_detail[0] && n + 1u < cap) {
        buf[n] = ')';
        buf[n + 1u] = '\0';
    }
}

#endif /* !SB_AUTO_ONLY */
#endif /* ONE_SANDBOX_MOUNT_INC */
