/* SPDX-License-Identifier: GPL-3.0-only
 *
 * sandbox_mount.h - pure logic for the payload's game-sandbox self-mount (removes the ShadowMount+ dependency).
 *
 * Canonical PS5 /data layout (BYOF-strict: zero models or DLLs embedded in the ELF):
 *   /data/helixsr/             BYOF neural bundles (model-e-w32-*.hxbin, model-e-*.hxbin, fsr4-f8-*.f4bin, model-k)
 *   /data/ps5-lsfg/            in-process relocated module.img and user-supplied Lossless.dll
 *   /data/ps5-fg/              settings.txt, settings.applied, report.zip, codemem.txt, stage.img, sandbox-mount.txt
 *   /data/ps5-framegen-cache/  compiled Vulkan shader cache (ps5vk_shader_cache redirected from read-only /app0)
 *   /data/ps5-framegen-logs/   loader/auto/worker/f4 logs, markers (ps5-lsfg-ok.txt, ps5-lsfg-run.txt, ps5-fg-sensors.txt)
 *   /data/ps5-fg-presets/      user in-game presets
 *   /data/ps5-fg-patches/      user PS Patch System XML files
 *   /data/ps5-fg-compare/      comparison screenshot sets
 *   /data/ps5-fg-*             live menu & diagnostic switches (kept at /data root for full compatibility)
 *
 * Strategy: mount /data -> /mnt/sandbox/<TITLE_ID>_<SUFFIX>/data via FreeBSD nullfs (nmount) from the privileged
 * payload process right when the game PID appears, preserving /app0 and the game's sandbox intact, coexisting
 * idempotently with ShadowMount+/etaHEN if already mounted, and cleanly unmounting when the game exits (plus orphan
 * cleanup on startup).
 *
 * Portable C11, host-tested by native/one/tests/run_sandbox_mount_test.sh.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SB_STATE_PATH "/data/ps5-fg/sandbox-mount.txt"
#define SB_DISABLE_SWITCH "/data/ps5-fg-no-selfmount"
#define SB_SOURCE_DIR "/data"
#define SB_SANDBOX_PREFIX "/mnt/sandbox/"

#define SB_PATH_MAX 128u
#define SB_TITLE_MAX 10u
#define SB_FSTYPE_MAX 32u
#define SB_FILE_MAX 1024u

/* Canonical project directories under /data that the payload ensures exist (mode 0777 for game R/W). */
static inline size_t sb_canonical_dir_count(void) {
    return 8u;
}
static inline const char *sb_canonical_dir(size_t idx) {
    static const char *const dirs[8] = {
        "/data/helixsr",
        "/data/ps5-lsfg",
        "/data/ps5-fg",
        "/data/ps5-framegen-cache",
        "/data/ps5-framegen-logs",
        "/data/ps5-fg-presets",
        "/data/ps5-fg-patches",
        "/data/ps5-fg-compare",
    };
    return idx < 8u ? dirs[idx] : NULL;
}

enum sb_status {
    SB_ST_NONE = 0,       /* not attempted yet */
    SB_ST_DISABLED,       /* skipped because SB_DISABLE_SWITCH is present */
    SB_ST_MOUNTED,        /* mounted /data -> <sandbox>/data by this payload (owned = 1) */
    SB_ST_EXTERNAL,       /* <sandbox>/data was already mounted externally (ShadowMount+/etaHEN; owned = 0) */
    SB_ST_NO_SANDBOX,     /* no /mnt/sandbox/<TITLE_ID>_* mount found via getmntinfo() */
    SB_ST_MKDIR_FAILED,   /* mkdir(<sandbox>/data) failed */
    SB_ST_MOUNT_FAILED,   /* nmount("nullfs", ...) failed */
    SB_ST_PROBE_FAILED,   /* mounted, but R/W verification through <sandbox>/data failed */
};

static inline const char *sb_status_name(enum sb_status s) {
    switch (s) {
    case SB_ST_NONE: return "not-attempted";
    case SB_ST_DISABLED: return "disabled";
    case SB_ST_MOUNTED: return "mounted";
    case SB_ST_EXTERNAL: return "already-mounted-externally";
    case SB_ST_NO_SANDBOX: return "sandbox-not-found";
    case SB_ST_MKDIR_FAILED: return "mkdir-failed";
    case SB_ST_MOUNT_FAILED: return "nmount-failed";
    case SB_ST_PROBE_FAILED: return "rw-probe-failed";
    default: return "unknown";
    }
}

/* Portable mount entry mirroring the fields we read from FreeBSD struct statfs (getmntinfo). */
struct sb_mnt_entry {
    const char *fstype;
    const char *from;
    const char *on;
    uint64_t flags;
};

struct sb_discovery {
    int found;                              /* 1 = sandbox root found */
    int from_app0;                          /* 1 = matched via /app0, 0 = fallback submount (/pfsmnt, /download0) */
    int already_mounted;                    /* 1 = <sandbox_root>/data is already in mount table */
    int existing_rdonly;                    /* 1 = existing mount has MNT_RDONLY (bit 0x1) */
    char sandbox_root[SB_PATH_MAX];         /* e.g. "/mnt/sandbox/PPSA38500_000" */
    char mount_point[SB_PATH_MAX];          /* e.g. "/mnt/sandbox/PPSA38500_000/data" */
    char app0_from[SB_PATH_MAX];            /* f_mntfromname of the matched anchor mount */
    char existing_fstype[SB_FSTYPE_MAX];    /* fstype if already_mounted */
    char existing_from[SB_PATH_MAX];        /* f_mntfromname if already_mounted */
};

struct sb_state {
    int valid;
    int32_t pid;
    int owned;                              /* 1 = mounted by our payload (safe to unmount) */
    int created_dir;                        /* 1 = we created <sandbox>/data dir ourselves */
    char title[SB_TITLE_MAX];
    char sandbox[SB_PATH_MAX];
    char mount[SB_PATH_MAX];
    char source[SB_PATH_MAX];
};

static inline int sb_is_title_id(const char *s) {
    if (!s)
        return 0;
    for (int i = 0; i < 4; i++)
        if (s[i] < 'A' || s[i] > 'Z')
            return 0;
    for (int i = 4; i < 9; i++)
        if (s[i] < '0' || s[i] > '9')
            return 0;
    return memcmp(s, "NPXS", 4) != 0; /* exclude system apps */
}

/* Extract the 9-character game title ID dynamically from sceKernelGetAppInfo's struct (its exact field offset varies
 * across firmware/SDK definitions, so scan the buffer; fall back to `fallback` if none is found). */
static inline int sb_extract_title_id(const void *app_info_buf, size_t len, const char *fallback, char out[SB_TITLE_MAX]) {
    const char *b = (const char *)app_info_buf;
    if (b && len >= 9) {
        /* Prefer the standard offset 16 first when valid (app_id:4 + pad:4 + unk:8 = 16 or +4 = 20). */
        static const size_t pref[] = {16u, 20u, 12u};
        for (size_t k = 0; k < sizeof(pref) / sizeof(pref[0]); k++) {
            if (pref[k] + 9u <= len && sb_is_title_id(b + pref[k]) &&
                (pref[k] + 9u == len || b[pref[k] + 9u] == '\0')) {
                memcpy(out, b + pref[k], 9u);
                out[9] = '\0';
                return 1;
            }
        }
        for (size_t o = 0; o + 9u <= len; o++) {
            if (sb_is_title_id(b + o) && (o + 9u == len || b[o + 9u] == '\0')) {
                memcpy(out, b + o, 9u);
                out[9] = '\0';
                return 1;
            }
        }
    }
    if (fallback && sb_is_title_id(fallback)) {
        memcpy(out, fallback, 9u);
        out[9] = '\0';
        return 1;
    }
    out[0] = '\0';
    return 0;
}

/* Strict safety check: path MUST be exactly "/mnt/sandbox/<single-component>/data" with safe characters only.
 * Guards unmount() and rmdir() so a corrupt state file can never touch any path outside a game sandbox's /data. */
static inline int sb_path_is_sandbox_data(const char *path) {
    if (!path)
        return 0;
    const size_t plen = strlen(SB_SANDBOX_PREFIX);
    const size_t len = strlen(path);
    if (len < plen + 1u + 5u || len >= SB_PATH_MAX)
        return 0;
    if (strncmp(path, SB_SANDBOX_PREFIX, plen) != 0)
        return 0;
    if (strcmp(path + len - 5u, "/data") != 0)
        return 0;
    const char *comp = path + plen;
    const size_t clen = len - plen - 5u;
    if (clen == 0 || (clen == 1u && comp[0] == '.') || (clen == 2u && comp[0] == '.' && comp[1] == '.'))
        return 0;
    for (size_t i = 0; i < clen; i++) {
        const unsigned char c = (unsigned char)comp[i];
        const int ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
                       c == '-';
        if (!ok)
            return 0;
    }
    return 1;
}

static inline void sb_copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || !cap)
        return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap)
        n = cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/* Match "/mnt/sandbox/<title_id>_<suffix>/<submount>" and extract "/mnt/sandbox/<title_id>_<suffix>". */
static inline int sb_match_anchor(const char *mnton, const char *title_id, const char *submount, char *root_out,
                                  size_t root_cap) {
    if (!mnton || !title_id || !submount)
        return 0;
    const size_t plen = strlen(SB_SANDBOX_PREFIX);
    const size_t tlen = strlen(title_id);
    const size_t slen = strlen(submount);
    if (tlen == 0 || slen == 0)
        return 0;
    if (strncmp(mnton, SB_SANDBOX_PREFIX, plen) != 0)
        return 0;
    const char *p = mnton + plen;
    if (strncmp(p, title_id, tlen) != 0 || p[tlen] != '_')
        return 0;
    const char *suf = p + tlen + 1u;
    const char *slash = strchr(suf, '/');
    if (!slash || slash == suf)
        return 0;
    /* Suffix must be a single clean component (e.g. "000", "001", or sandbox random word). */
    for (const char *c = suf; c < slash; c++) {
        const unsigned char ch = (unsigned char)*c;
        const int ok = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' ||
                       ch == '-';
        if (!ok)
            return 0;
    }
    if (strcmp(slash, submount) != 0)
        return 0;
    const size_t rlen = (size_t)(slash - mnton);
    if (rlen + 6u > root_cap) /* room for "/data\0" */
        return 0;
    memcpy(root_out, mnton, rlen);
    root_out[rlen] = '\0';
    return 1;
}

/* Discover the game's sandbox root from a list of mounted filesystems and check if <sandbox>/data is already mounted.
 * FreeBSD appends new mounts to the tail of mountlist, so taking the LAST matching /app0 entry selects the active
 * instance if a stale sandbox directory remained from an earlier session. */
static inline int sb_find_sandbox_from_mounts(const struct sb_mnt_entry *mnts, size_t n, const char *title_id,
                                              struct sb_discovery *out) {
    memset(out, 0, sizeof(*out));
    if (!mnts || !n || !title_id || !title_id[0])
        return 0;
    char root[SB_PATH_MAX];
    int found_app0 = 0;
    int found_fallback = 0;
    char app0_root[SB_PATH_MAX] = {0}, app0_from[SB_PATH_MAX] = {0};
    char fb_root[SB_PATH_MAX] = {0}, fb_from[SB_PATH_MAX] = {0};

    for (size_t i = 0; i < n; i++) {
        if (!mnts[i].on)
            continue;
        if (sb_match_anchor(mnts[i].on, title_id, "/app0", root, sizeof(root))) {
            found_app0 = 1;
            sb_copy_str(app0_root, sizeof(app0_root), root);
            sb_copy_str(app0_from, sizeof(app0_from), mnts[i].from);
        } else if (sb_match_anchor(mnts[i].on, title_id, "/pfsmnt", root, sizeof(root)) ||
                   sb_match_anchor(mnts[i].on, title_id, "/download0", root, sizeof(root))) {
            found_fallback = 1;
            sb_copy_str(fb_root, sizeof(fb_root), root);
            sb_copy_str(fb_from, sizeof(fb_from), mnts[i].from);
        }
    }
    if (found_app0) {
        out->found = 1;
        out->from_app0 = 1;
        sb_copy_str(out->sandbox_root, sizeof(out->sandbox_root), app0_root);
        sb_copy_str(out->app0_from, sizeof(out->app0_from), app0_from);
    } else if (found_fallback) {
        out->found = 1;
        out->from_app0 = 0;
        sb_copy_str(out->sandbox_root, sizeof(out->sandbox_root), fb_root);
        sb_copy_str(out->app0_from, sizeof(out->app0_from), fb_from);
    } else {
        return 0;
    }

    const int w = snprintf(out->mount_point, sizeof(out->mount_point), "%s/data", out->sandbox_root);
    if (w <= 0 || (size_t)w >= sizeof(out->mount_point) || !sb_path_is_sandbox_data(out->mount_point)) {
        memset(out, 0, sizeof(*out));
        return 0;
    }

    for (size_t i = 0; i < n; i++) {
        if (mnts[i].on && strcmp(mnts[i].on, out->mount_point) == 0) {
            out->already_mounted = 1;
            out->existing_rdonly = (mnts[i].flags & 1u) != 0; /* FreeBSD MNT_RDONLY == 0x1 */
            sb_copy_str(out->existing_fstype, sizeof(out->existing_fstype), mnts[i].fstype);
            sb_copy_str(out->existing_from, sizeof(out->existing_from), mnts[i].from);
        }
    }
    return 1;
}

/* ---- persistent state file (/data/ps5-fg/sandbox-mount.txt) ---- */

static inline int sb_key_is(const char *k, size_t kn, const char *name) {
    return kn == strlen(name) && memcmp(k, name, kn) == 0;
}

static inline int sb_parse_u32(const char *s, size_t n, uint32_t *out) {
    if (!s || !n)
        return 0;
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9')
            return 0;
        v = v * 10u + (uint64_t)(s[i] - '0');
        if (v > UINT32_MAX)
            return 0;
    }
    *out = (uint32_t)v;
    return 1;
}

static inline int sb_state_parse(const char *text, size_t len, struct sb_state *st) {
    struct sb_state t;
    memset(&t, 0, sizeof(t));
    memset(st, 0, sizeof(*st));
    if (!text || !len || len > SB_FILE_MAX || memchr(text, 0, len))
        return 0;
    unsigned seen = 0;
    size_t p = 0;
    while (p < len) {
        size_t e = p;
        while (e < len && text[e] != '\n')
            e++;
        size_t b = p, z = e;
        p = e < len ? e + 1u : len;
        while (z > b && (text[z - 1u] == '\r' || text[z - 1u] == ' ' || text[z - 1u] == '\t'))
            z--;
        while (b < z && (text[b] == ' ' || text[b] == '\t'))
            b++;
        if (b == z || text[b] == '#')
            continue;
        size_t k = b;
        while (k < z && text[k] != ' ' && text[k] != '\t')
            k++;
        size_t v = k;
        while (v < z && (text[v] == ' ' || text[v] == '\t'))
            v++;
        const char *key = text + b, *val = text + v;
        const size_t kn = k - b, vn = z - v;
        uint32_t u = 0;
        unsigned bit = 0;
        if (sb_key_is(key, kn, "pid")) {
            bit = 1u;
            if (!sb_parse_u32(val, vn, &u) || u == 0 || u > INT32_MAX)
                return 0;
            t.pid = (int32_t)u;
        } else if (sb_key_is(key, kn, "title")) {
            bit = 2u;
            if (vn != 9u || !sb_is_title_id(val))
                return 0;
            memcpy(t.title, val, 9u);
            t.title[9] = '\0';
        } else if (sb_key_is(key, kn, "sandbox")) {
            bit = 4u;
            if (!vn || vn >= sizeof(t.sandbox))
                return 0;
            memcpy(t.sandbox, val, vn);
            t.sandbox[vn] = '\0';
        } else if (sb_key_is(key, kn, "mount")) {
            bit = 8u;
            if (!vn || vn >= sizeof(t.mount))
                return 0;
            memcpy(t.mount, val, vn);
            t.mount[vn] = '\0';
        } else if (sb_key_is(key, kn, "source")) {
            bit = 16u;
            if (!vn || vn >= sizeof(t.source))
                return 0;
            memcpy(t.source, val, vn);
            t.source[vn] = '\0';
        } else if (sb_key_is(key, kn, "owned")) {
            bit = 32u;
            if (!sb_parse_u32(val, vn, &u) || u > 1u)
                return 0;
            t.owned = (int)u;
        } else if (sb_key_is(key, kn, "created_dir")) {
            bit = 64u;
            if (!sb_parse_u32(val, vn, &u) || u > 1u)
                return 0;
            t.created_dir = (int)u;
        } else {
            continue; /* ignore future keys */
        }
        if (seen & bit)
            return 0;
        seen |= bit;
    }
    if ((seen & 63u) != 63u)
        return 0;
    if (!sb_path_is_sandbox_data(t.mount))
        return 0;
    t.valid = 1;
    *st = t;
    return 1;
}

static inline size_t sb_state_format(const struct sb_state *st, char *buf, size_t cap) {
    if (!buf || !cap)
        return 0;
    buf[0] = '\0';
    if (!st || !st->valid || st->pid <= 0 || !sb_path_is_sandbox_data(st->mount) || !st->title[0] || !st->sandbox[0] ||
        !st->source[0])
        return 0;
    const int w = snprintf(buf, cap,
                           "# ps5-fg sandbox self-mount state (auto-managed)\n"
                           "pid %d\ntitle %s\nsandbox %s\nmount %s\nsource %s\nowned %d\ncreated_dir %d\n",
                           (int)st->pid, st->title, st->sandbox, st->mount, st->source, st->owned ? 1 : 0,
                           st->created_dir ? 1 : 0);
    if (w < 0 || (size_t)w >= cap) {
        buf[0] = '\0';
        return 0;
    }
    return (size_t)w;
}
