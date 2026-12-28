// SPDX-License-Identifier: GPL-3.0-only
// The driver's disk cache of compiled shaders, given a directory the console can write.
//
// ps5vk keeps every compiled shader (ps5vk_shader_cache.c: keyed by the SPIR-V, the compile options and the compiler's
// build; checksummed; written to a temporary name, synced and renamed), but its default directory is /app0/..., which
// a game cannot write: every load of a chain compiled all its kernels again. build-lsfg.sh points three symbols of a
// copy of the driver here: the cache's getenv, and the load / store calls of the pipeline code (counted, then passed
// on). Only while f4sc_scope is on (an FSR4 / HelixSR / LSFG pipeline is being made) is a directory named; every other compile
// is as before.
//
//   <F4SC_ROOT>/<tag>/<key>.bin   tag: the hash of the driver archives this build links (F4SC_TAG, build-lsfg.sh)
//   <F4SC_ROOT>/loading           there while a chain is being built and for its first blocks. Found at the start of a
//                                 session, the last one ended in that window: the cache is emptied, so a bad entry
//                                 cannot stop the game twice.
// Host-tested with the driver's own object: tests/run_shader_cache_test.sh.
#pragma once
#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef F4SC_ROOT
#define F4SC_ROOT "/data/ps5-framegen-cache"
#endif
#ifndef F4SC_OFF_FLAG
#define F4SC_OFF_FLAG "/data/ps5-fg-no-shader-cache"
#endif
#ifndef F4SC_TAG
#define F4SC_TAG "" /* no tag: the build did not redirect the driver, the cache stays off */
#endif
#ifndef F4SC_BENCH
#define F4SC_BENCH "/data/ps5-framegen-cache-bench" /* the measurements' own cache: the player's is never touched */
#endif
#ifndef F4SC_BENCH_FLAG
#define F4SC_BENCH_FLAG "/data/ps5-fg-cache-bench-" /* + off, cold or warm: looked at as each load starts */
#endif
#ifndef F4SC_MAX_BYTES
#define F4SC_MAX_BYTES (64u << 20) /* above this at a session's start the oldest entries go, down to 3/4 of it */
#endif

extern "C" bool ps5vk_shader_cache_load(const void *key, void *output);
extern "C" void ps5vk_shader_cache_store(const void *key, const void *output);

struct f4sc_counts
{
    uint32_t hits, misses, bad, stored, store_failed;
    uint64_t load_ns, store_ns;
    uint64_t load_bytes, store_bytes; /* the files', on disk */
};
static char f4sc_dir[128];         /* "" = off */
static char f4sc_home[128];        /* the player's directory, "" = off; f4sc_dir is this load's */
static const char *f4sc_root = F4SC_ROOT; /* where this load's marker goes */
static void (*f4sc_missed)(void);  /* the cache had no entry: a real compile follows (null: nobody to tell) */
#ifdef F4SC_OWNER
static int f4sc_scope;
#else
static thread_local int f4sc_scope;
#define F4SC_OWNER() true
#endif
static bool f4sc_active()
{
    return F4SC_OWNER() && __atomic_load_n(&f4sc_scope, __ATOMIC_ACQUIRE);
}
static f4sc_counts f4sc_n;         /* written under the driver's compile mutex, read by the worker after the call */
static uint64_t (*f4sc_clock)(void); /* ns, for the costs above; null: not timed */

static bool f4sc_name_ok(const char *n, const char *suffix)
{
    const size_t l = strlen(n), s = strlen(suffix);
    return l > s && n[0] != '.' && strcmp(n + l - s, suffix) == 0;
}

/* the cache's own files of one directory: temporaries always, entries when `all` or while over the limit (oldest
 * first). Nothing else is touched. Returns the bytes left. */
static uint64_t f4sc_sweep(const char *dir, bool all, uint32_t *removed)
{
    uint64_t total = 0;
    uint64_t limit = F4SC_MAX_BYTES;
    for (int pass = 0; pass < 1024; pass++)
    {
        DIR *d = opendir(dir);
        if (!d)
            return 0;
        total = 0;
        char oldest[300] = "";
        int64_t oldest_t = INT64_MAX;
        off_t oldest_size = 0;
        bool again = false;
        while (struct dirent *e = readdir(d))
        {
            const bool tmp = f4sc_name_ok(e->d_name, ".tmp"), bin = f4sc_name_ok(e->d_name, ".bin");
            if (!tmp && !bin)
                continue;
            char p[300];
            if (snprintf(p, sizeof(p), "%s/%s", dir, e->d_name) >= (int)sizeof(p))
                continue;
            struct stat st = {};
            if (stat(p, &st) != 0 || !S_ISREG(st.st_mode))
                continue;
            if (tmp || all)
            {
                if (unlink(p) == 0)
                    (*removed)++, again = true; /* the listing changed under the walk: look once more */
                continue;
            }
            total += (uint64_t)st.st_size;
            if ((int64_t)st.st_mtime < oldest_t)
            {
                oldest_t = (int64_t)st.st_mtime;
                oldest_size = st.st_size;
                memcpy(oldest, p, sizeof(p));
            }
        }
        closedir(d);
        if (again)
            continue;
        if (total <= limit || !oldest[0])
            break;
        limit = F4SC_MAX_BYTES / 4u * 3u;
        if (unlink(oldest) != 0)
            break;
        (*removed)++;
        total -= (uint64_t)oldest_size;
    }
    return total;
}

/* once a session, on the worker, before the first chain is built. what: one line for the log */
static bool f4sc_start(char *what, size_t cap)
{
    f4sc_dir[0] = f4sc_home[0] = 0;
    f4sc_root = F4SC_ROOT;
    const char *const tag = F4SC_TAG;
    if (!tag[0])
    {
        snprintf(what, cap, "off (this build does not redirect the driver's cache)");
        return false;
    }
    struct stat st = {};
    if (stat(F4SC_OFF_FLAG, &st) == 0)
    {
        snprintf(what, cap, "off (%s)", F4SC_OFF_FLAG);
        return false;
    }
    char dir[sizeof(f4sc_dir)];
    snprintf(dir, sizeof(dir), "%s/%s", F4SC_ROOT, tag);
    (void)mkdir(F4SC_ROOT, 0777);
    (void)mkdir(dir, 0777);
    /* a real write, not the directory's mode: what the first store would meet */
    char probe[sizeof(dir) + 16];
    snprintf(probe, sizeof(probe), "%s/probe.tmp", dir);
    const int fd = open(probe, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    const bool writable = fd >= 0 && write(fd, "ok", 2) == 2;
    if (fd >= 0)
        close(fd);
    (void)unlink(probe);
    if (!writable)
    {
        snprintf(what, cap, "off (%s cannot be written): every load compiles", dir);
        return false;
    }
    uint32_t removed = 0, stale = 0;
    const bool crashed = stat(F4SC_ROOT "/loading", &st) == 0;
    /* the entries of other builds: their keys can never match again */
    if (DIR *d = opendir(F4SC_ROOT))
    {
        while (struct dirent *e = readdir(d))
        {
            if (e->d_name[0] == '.' || strcmp(e->d_name, tag) == 0 || strlen(e->d_name) != strlen(tag))
                continue;
            // A matching length alone does not identify one of our archive tags.
            bool hex = true;
            for (const char *c = e->d_name; *c; ++c)
                if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'f')))
                    hex = false;
            if (!hex || e->d_type == DT_LNK)
                continue;
            char old[300];
            if (snprintf(old, sizeof(old), "%s/%s", F4SC_ROOT, e->d_name) >= (int)sizeof(old) ||
                stat(old, &st) != 0 || !S_ISDIR(st.st_mode))
                continue;
            (void)f4sc_sweep(old, true, &stale);
            (void)rmdir(old);
        }
        closedir(d);
    }
    const uint64_t left = f4sc_sweep(dir, crashed, &removed);
    (void)unlink(F4SC_ROOT "/loading");
    memcpy(f4sc_dir, dir, sizeof(dir));
    memcpy(f4sc_home, dir, sizeof(dir));
    snprintf(what, cap, "%s, %.1f MiB kept%s, %u files removed, %u of other builds", dir, (double)left / 1048576.0,
             crashed ? " - EMPTIED: the last session ended while a chain was loading" : "", removed, stale);
    return true;
}

/* the window a bad entry could end the game in */
static bool f4sc_marked = false;
static void f4sc_mark(bool on)
{
    if (on == f4sc_marked || !f4sc_dir[0])
        return;
    f4sc_marked = on;
    char p[160];
    snprintf(p, sizeof(p), "%s/loading", f4sc_root);
    if (!on)
    {
        (void)unlink(p);
        return;
    }
    const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0)
        close(fd);
}

/* no entry left? The sweep's byte count cannot say: it is 0 as well for a file it could not delete or a directory it
 * could not open (a console load of 2026-12-19 was named cold and had every shader from the cache) */
static bool f4sc_empty(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d)
        return false;
    bool none = true;
    while (struct dirent *e = readdir(d))
        none = none && !f4sc_name_ok(e->d_name, ".bin");
    closedir(d);
    return none;
}

/* a load starts: which cache it uses. Returns its name for the log.
 *   no file         the player's
 *   ...-bench-off   none: every shader compiled, nothing read or stored (wins over the others)
 *   ...-bench-cold  F4SC_BENCH, emptied first: every shader compiled and stored
 *   ...-bench-warm  F4SC_BENCH as the load before left it
 * Call it with the marker off: the marker belongs to the directory of its load. Only .bin / .tmp files go. */
static const char *f4sc_select(void)
{
    f4sc_mark(false);
    struct stat st = {};
    const bool off = stat(F4SC_BENCH_FLAG "off", &st) == 0, cold = stat(F4SC_BENCH_FLAG "cold", &st) == 0,
               warm = stat(F4SC_BENCH_FLAG "warm", &st) == 0;
    f4sc_root = F4SC_ROOT;
    memcpy(f4sc_dir, f4sc_home, sizeof(f4sc_dir));
    if (off)
    {
        f4sc_dir[0] = 0;
        return "bench off";
    }
    if (!cold && !warm)
        return f4sc_home[0] ? "player's" : "off";
    if (!F4SC_TAG[0])
        return "off (this build does not redirect the driver's cache)";
    f4sc_root = F4SC_BENCH;
    snprintf(f4sc_dir, sizeof(f4sc_dir), "%s/%s", F4SC_BENCH, F4SC_TAG);
    (void)mkdir(F4SC_BENCH, 0777);
    (void)mkdir(f4sc_dir, 0777);
    const bool crashed = stat(F4SC_BENCH "/loading", &st) == 0; /* the last bench load never finished: not trusted */
    uint32_t removed = 0;
    if (cold || crashed)
    {
        (void)f4sc_sweep(f4sc_dir, true, &removed);
        (void)unlink(F4SC_BENCH "/loading");
        if (!f4sc_empty(f4sc_dir))
            return cold ? "bench cold, NOT empty" : "bench warm, NOT emptied after a load that did not finish";
    }
    return cold ? "bench cold" : crashed ? "bench warm, EMPTIED: the last load did not finish" : "bench warm";
}

// Worker-only. LSFG shares the player's cache even when the upscaler is
// benchmarking. Leave a pre-existing marker (including a bench marker) alone.
struct f4sc_lsfg_scope
{
    char saved[sizeof(f4sc_dir)];
    const char *root = f4sc_root;
    bool marked = f4sc_marked;
    int prior = __atomic_load_n(&f4sc_scope, __ATOMIC_ACQUIRE);

    f4sc_lsfg_scope()
    {
        memcpy(saved, f4sc_dir, sizeof saved);
        struct stat st{};
        memcpy(f4sc_dir, f4sc_home, sizeof f4sc_dir);
        if (stat(F4SC_OFF_FLAG, &st) == 0) f4sc_dir[0] = 0;
        f4sc_root = F4SC_ROOT;
        f4sc_marked = marked && !strcmp(root, F4SC_ROOT);
        f4sc_mark(true);
        __atomic_store_n(&f4sc_scope, f4sc_dir[0] ? 1 : 0, __ATOMIC_RELEASE);
    }
    ~f4sc_lsfg_scope()
    {
        __atomic_store_n(&f4sc_scope, 0, __ATOMIC_RELEASE);
        if (!marked || strcmp(root, F4SC_ROOT)) f4sc_mark(false);
        f4sc_root = root;
        f4sc_marked = marked;
        memcpy(f4sc_dir, saved, sizeof saved);
        __atomic_store_n(&f4sc_scope, prior, __ATOMIC_RELEASE);
    }
};

/* ---- what the driver's objects call (build-lsfg.sh) ---- */
extern "C" __attribute__((used, visibility("hidden"))) char *ps5fg_cache_getenv(const char *name)
{
    if (f4sc_active() && f4sc_dir[0] && strcmp(name, "PS5VK_SHADER_CACHE_DIR") == 0)
        return f4sc_dir;
    return nullptr; /* the driver's own default, as before */
}
/* key: struct ps5vk_shader_cache_key, whose first member is the file's path */
extern "C" __attribute__((used, visibility("hidden"))) bool ps5fg_shader_cache_load(const void *key, void *output)
{
    if (!f4sc_active())
        return ps5vk_shader_cache_load(key, output);
    const uint64_t t0 = f4sc_clock ? f4sc_clock() : 0;
    const bool hit = ps5vk_shader_cache_load(key, output);
    struct stat st = {};
    f4sc_n.hits += hit;
    f4sc_n.misses += !hit;
    const bool file = stat((const char *)key, &st) == 0;
    f4sc_n.bad += !hit && file;
    f4sc_n.load_bytes += hit && file ? (uint64_t)st.st_size : 0u;
    f4sc_n.load_ns += f4sc_clock ? f4sc_clock() - t0 : 0;
    if (!hit && f4sc_missed)
        f4sc_missed();
    return hit;
}
extern "C" __attribute__((used, visibility("hidden"))) void ps5fg_shader_cache_store(const void *key, const void *output)
{
    if (!f4sc_active())
        return ps5vk_shader_cache_store(key, output);
    const uint64_t t0 = f4sc_clock ? f4sc_clock() : 0;
    (void)unlink((const char *)key); /* a bad entry: so that what is there afterwards is this store's */
    ps5vk_shader_cache_store(key, output);
    struct stat st = {};
    const bool there = stat((const char *)key, &st) == 0 && st.st_size > 0;
    f4sc_n.stored += there;
    f4sc_n.store_bytes += there ? (uint64_t)st.st_size : 0u;
    f4sc_n.store_failed += !there;
    f4sc_n.store_ns += f4sc_clock ? f4sc_clock() - t0 : 0;
}
