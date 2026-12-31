/* Slim builds migrate retired switches independently of tester cleanup below.
 * Original tester builds (v0.9 TEST 4, 2026-12-03): the switches earlier test rounds left in /data are removed at
 * the payload's start, and named in the loader log.
 *
 * Each of them exists for an A/B, a debug view, a capture or a test size. Left in /data, they change what frame
 * generation does or shows, and nothing in the menu says so: two testers with the same file saw different pictures.
 * Never touched: the player's own settings (what the in-game menu writes), the game patches (patch-*, closefix-off and
 * PSSR's included), their XML entries (xml-*) and VI-Patch picks (vp-*, vp-untested, and the payload's vp-trying /
 * vp-ids.txt), the launch resolution (profile-balanced / -fast / -perf), their presets,
 * nopssr / keep-pssr, fsr3-fillfix / fsr3-nofillfix, the hdr / sdr overrides (README), testpad, and the files the launcher and the
 * payload keep there. prof-* is left alone too: a tester build (G6_PROF=0) does not read it.
 * Included by ps5fg.c in tester builds, after profiles.inc. FG_CLEANUP_ROOT exists for the host test
 * (native/one/tests/profiles_test.c). */
#ifndef FG_CLEANUP_ROOT
#define FG_CLEANUP_ROOT "/data"
#endif
#if defined(G6_EXTRAS) && !G6_EXTRAS
#include "legacy_extras.h"
#include <errno.h>

/* Slim migration (v1.4.9): retired Trainer / Look & World / weather / Series S/X / Game graphics / gfxtab / gfxprobe
 * entries are MOVED, never deleted, into <root>/ps5-framegen-retired (a user's saved places, look rows and picks stay
 * recoverable: moving them back to /data and running a full build restores them). Owner-review switches (FOV, visual
 * patches, quality / LOD lock: legacy_extras.h fg_owner_review) are not touched at all.
 * Safe by construction: entries are renamed, not opened or followed (a symlink moves as a link); folders move whole,
 * without recursion; an existing name in the quarantine is never replaced (<name>.1 .. .9, else left in place); a
 * quarantine path that is not a real folder (a symlink, a file) stops the migration with nothing moved; the logs
 * folder is skipped if it is a symlink. Idempotent: a second start finds nothing to move.
 * Returns the moved count or -1 for incomplete migration. Only zero can indicate a fresh console. */
#define FG_RETIRED_DIR "/ps5-framegen-retired"
#define FG_MIGRATE_NAMES 8 /* names per log line, then " ..." (the count is the total) */
struct fg_migrate_log {
    char name[FG_MIGRATE_NAMES][72]; /* the first names (a longer one shown cut) */
    int n;                           /* every one counted */
};
static inline void fg_migrate_note(struct fg_migrate_log *l, const char *name) {
    if (l->n < FG_MIGRATE_NAMES) {
        size_t k = strlen(name);
        if (k >= sizeof(l->name[0]))
            k = sizeof(l->name[0]) - 1; /* shown cut */
        memcpy(l->name[l->n], name, k);
        l->name[l->n][k] = 0;
    }
    l->n++;
}
static inline const char *fg_migrate_names(const struct fg_migrate_log *l, char *buf, size_t cap) {
    size_t len = 0;
    buf[0] = 0;
    for (int i = 0; i < l->n && i < FG_MIGRATE_NAMES; i++) {
        const int k = snprintf(buf + len, cap - len, " %s", l->name[i]);
        if (k < 0 || (size_t)k >= cap - len)
            break;
        len += (size_t)k;
    }
    if (l->n > FG_MIGRATE_NAMES && len + 4 < cap)
        memcpy(buf + len, " ...", 5);
    return buf;
}
/* 0 ready, 1 not there yet (made on the first move), -1 unusable */
static inline int fg_retired_ready(const char *q, int make) {
    struct stat st;
    if (lstat(q, &st)) {
        if (errno != ENOENT || !make)
            return errno == ENOENT ? 1 : -1;
        if (mkdir(q, 0777) && errno != EEXIST)
            return -1;
        if (lstat(q, &st))
            return -1;
    }
    if (S_ISDIR(st.st_mode))
        return 0;
    errno = S_ISLNK(st.st_mode) ? ELOOP : ENOTDIR;
    return -1;
}
static inline int fg_migrate_extras(const char *root) {
    static struct fg_migrate_log moved, failed, dirfail;
    memset(&moved, 0, sizeof(moved)), memset(&failed, 0, sizeof(failed));
    char q[512];
    if ((size_t)snprintf(q, sizeof(q), "%s" FG_RETIRED_DIR, root) >= sizeof(q))
        return -1;
    int qstate = fg_retired_ready(q, 0), qerror = qstate < 0 ? errno : 0, incomplete = 0;
    for (int logs = 0; logs <= 1; ++logs) {
        char dir[512];
        struct stat st;
        if ((size_t)snprintf(dir, sizeof(dir), "%s%s", root, logs ? "/ps5-framegen-logs" : "") >= sizeof(dir))
            return -1;
        const int stat_rc = lstat(dir, &st);
        if (stat_rc || !S_ISDIR(st.st_mode)) {
            if (stat_rc && logs && errno == ENOENT)
                continue;
            out("slim migration: cannot scan %s (errno %d)\n", dir, stat_rc ? errno : ENOTDIR);
            incomplete = 1;
            continue;
        }
        /* Repeat after successful moves in case directory offsets changed. A name that fails is tried again on the
         * next pass: only the last pass's failures of this folder are reported. */
        for (int pass = 0; pass < 4; ++pass) {
            int changed = 0;
            dirfail.n = 0;
            DIR *d = opendir(dir);
            if (!d) {
                out("slim migration: opendir %s failed (errno %d)\n", dir, errno);
                incomplete = 1;
                break;
            }
            for (;;) {
                errno = 0;
                struct dirent *entry = readdir(d);
                if (!entry) {
                    if (errno) {
                        out("slim migration: readdir %s failed (errno %d)\n", dir, errno);
                        incomplete = 1;
                    }
                    break;
                }
                const char *name = entry->d_name;
                if (logs ? strcmp(name, "ps5-trainer-thunk.txt") && strcmp(name, "ps5-look-thunk.txt")
                         : strncmp(name, "ps5-fg-", 7) || !fg_retired_extra(name + 7) || fg_owner_review(name + 7))
                    continue;
                char path[800], dst[800];
                if ((size_t)snprintf(path, sizeof(path), "%s/%s", dir, name) >= sizeof(path)) {
                    fg_migrate_note(&dirfail, name);
                    continue;
                }
                if (qstate > 0 && (qstate = fg_retired_ready(q, 1)) < 0)
                    qerror = errno;
                if (qstate < 0) {
                    fg_migrate_note(&dirfail, name); /* keep enumerating for the bounded report */
                    continue;
                }
                int ok = 0;
                for (int i = 0; i < 10 && !ok; ++i) {
                    const size_t k = i ? (size_t)snprintf(dst, sizeof(dst), "%s/%s.%d", q, name, i)
                                       : (size_t)snprintf(dst, sizeof(dst), "%s/%s", q, name);
                    struct stat ds;
                    if (k >= sizeof(dst))
                        break;
                    if (!lstat(dst, &ds) || errno != ENOENT)
                        continue; /* never replace what the quarantine already holds */
                    if (!rename(path, dst))
                        ok = 1;
                    else if (errno == ENOENT)
                        ok = -1; /* gone meanwhile */
                    else
                        break;
                }
                if (ok > 0) {
                    fg_migrate_note(&moved, name);
                    changed = 1;
                } else if (!ok)
                    fg_migrate_note(&dirfail, name);
            }
            closedir(d);
            if (!changed)
                break;
        }
        /* this folder's failures join the report (names past FG_MIGRATE_NAMES counted only) */
        for (int i = 0; i < dirfail.n; i++)
            fg_migrate_note(&failed, i < FG_MIGRATE_NAMES ? dirfail.name[i] : "");
    }
    if (qstate < 0)
        out("slim migration: quarantine %s unavailable (errno %d), retired switches left in place\n", q, qerror);
    char names[FG_MIGRATE_NAMES * 74 + 8];
    if (moved.n)
        out("slim migration: moved %d retired entr%s to %s (kept, not deleted):%s\n", moved.n, moved.n == 1 ? "y" : "ies",
            q, fg_migrate_names(&moved, names, sizeof(names)));
    if (failed.n)
        out("slim migration: could not move %d entr%s (left in place):%s\n", failed.n, failed.n == 1 ? "y" : "ies",
            fg_migrate_names(&failed, names, sizeof(names)));
    return incomplete || qstate < 0 || failed.n ? -1 : moved.n;
}
#endif

#if !defined(ONE_TESTER) || ONE_TESTER
static const char *const FG_CLEANUP_NAMES[] = {
    /* A/B and debug switches the module reads live */
    "ps5-fg-off",      /* frame generation off (native/tools/fg_toggle.py) */
    "ps5-fg-hidegens", /* only the real frames shown */
    "ps5-fg-x2",       /* one generated frame, whatever the mode */
    "ps5-fg-blend2", "ps5-fg-gate", "ps5-fg-onecmd", "ps5-fg-nobarrier", "ps5-fg-noearlysnap", "ps5-fg-noheadfix",
    "ps5-fg-nohudextra", "ps5-fg-nolivestep", "ps5-fg-nouimotion", "ps5-fg-nouiover",
    "ps5-fg-uimask-nofallback", "ps5-fg-uimask-norescan", "ps5-fg-uimask-oldoff", "ps5-fg-fsr3-nostilltext", /* F4y */
#if !defined(G6_EXTRAS) || G6_EXTRAS
    "ps5-fg-gfxtab-desc.txt", "ps5-fg-patch-gfxprobe", "ps5-fg-gfxset-shots", "ps5-fg-statbar-old", /* F4z */
    "ps5-fg-seriess-skip.txt", "ps5-fg-test-preset-key-s", /* F4z2: test only */
#else
    "ps5-fg-statbar-old",
#endif
    "ps5-fg-fsr3-dbg", /* FSR3's generated pixels tinted by the branch that made them */
    "ps5-fg-fsr3-noof", "ps5-fg-fsr3-allbarriers", "ps5-fg-fsr3-shadowmove", "ps5-fg-lsfg-rawcheck",
    "ps5-fg-uimaskdebug", /* the UI masks drawn magenta / cyan: the menu's UI mask SHOW now lasts one session */
    "ps5-fg-noshadowedge", "ps5-fg-noshadowhold", "ps5-fg-nostillmean", "ps5-fg-motion-nofillfix", "ps5-fg-notemporal",
    "ps5-fg-nominimapring", "ps5-fg-holdalways", "ps5-fg-drivelog", /* F6e: upstream's MOTION resolve A/B, as its cleanup */
    "ps5-fg-fsr3-noshadowhold", "ps5-fg-fsr3-nocarrelight", "ps5-fg-fsr3-nocarroad", /* F6e: #145's FSR3 parts' A/B */
    "ps5-fg-fsr3-hw10", "ps5-fg-uimo-fast", "ps5-fg-uimo-full", /* F7a/F7b: FSR3 10-bit view; UI motion early-out, its full search */
    "ps5-fg-tr-anchor-b", "ps5-fg-tr-tp-direct", /* the Trainer's developer switches (not ps5-fg-trainer itself) */
    "ps5-fg-uidesc.txt",  /* a hand-written UI layer, which overrides the automatic search */
    /* captures and dumps: live debug switches in every build (loop_label_inline.inc, dcbprobe.inc), slim included */
    "ps5-fg-capture", "ps5-fg-dcbdump", "ps5-fg-dcbdump-deep", "ps5-fg-dcbdump-noheap", "ps5-fg-thunt.txt",
    "ps5-fg-replay", "ps5-mv-calib",
    /* test overrides */
    "ps5-fg-allow-weather-fix"};
#define FG_CLEANUP_MAX 48
/* by pattern as well: ps5-fg-test-* (each breaks a part on purpose) and ps5-fg-profile-s<NN> (a test render size, which
 * takes precedence over the menu's Resolution row: patches.inc gp_res_profile_want) */
static int fg_cleanup_match(const char *name) {
    for (size_t i = 0; i < sizeof(FG_CLEANUP_NAMES) / sizeof(FG_CLEANUP_NAMES[0]); i++)
        if (!strcmp(name, FG_CLEANUP_NAMES[i]))
            return 1;
    if (!strncmp(name, "ps5-fg-test-", 12))
        return 1;
    if (!strncmp(name, "ps5-fg-profile-s", 16) && name[16]) {
        for (const char *c = name + 16; *c; c++)
            if (*c < '0' || *c > '9')
                return 0;
        return 1;
    }
    return 0;
}
static void fg_cleanup_add(char *buf, size_t cap, size_t *n, const char *name) {
    const char *const sw = strncmp(name, "ps5-fg-", 7) == 0 ? name + 7 : name;
    const int k = snprintf(buf + *n, cap - *n, " %s", sw);
    if (k > 0 && (size_t)k < cap - *n)
        *n += (size_t)k;
}
static void fg_cleanup(void) {
    char found[FG_CLEANUP_MAX][64];
    int n = 0;
    DIR *d = opendir(FG_CLEANUP_ROOT);
    if (!d)
        return;
    for (struct dirent *e; n < FG_CLEANUP_MAX && (e = readdir(d)) != NULL;) {
        const size_t len = strlen(e->d_name);
        if (len < sizeof(found[0]) && fg_cleanup_match(e->d_name))
            memcpy(found[n++], e->d_name, len + 1);
    }
    closedir(d); /* removed after the walk, not during it */
    char gone[512], left[256];
    size_t ng = 0, nl = 0;
    gone[0] = left[0] = 0;
    for (int i = 0; i < n; i++) {
        char path[128];
        snprintf(path, sizeof(path), FG_CLEANUP_ROOT "/%s", found[i]);
        if (rmdir(path) == 0 || unlink(path) == 0)
            fg_cleanup_add(gone, sizeof(gone), &ng, found[i]);
        else
            fg_cleanup_add(left, sizeof(left), &nl, found[i]);
    }
    if (ng)
        out("cleanup: removed what earlier tests left in /data:%s (debug views, A/B switches, captures, test sizes - "
            "your own settings stay)\n",
            gone);
    if (nl)
        out("cleanup: could not remove:%s (a folder with files in it? Delete it by hand)\n", left);
}
#endif
