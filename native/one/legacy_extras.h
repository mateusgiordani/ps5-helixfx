#pragma once
#include <string.h>

/* Owner-review switches (v1.4.9): compiled out of slim builds but NOT retired yet - the owner decides whether FOV,
 * the visual patches, quality lock and LOD lock come back. Slim leaves them in /data untouched (no migration), and
 * settings import/export does not list them (they stay as they are; full builds read them again). */
static inline int fg_owner_review(const char *key) {
    static const char *const exact[] = {
        "patch-fov-70", "patch-fov-80", "patch-fov-90", "patch-fov-110", "patch-fov-120",
        "patch-fov-130", "patch-fov-140", "patch-qualitylock", "patch-lodlock",
    };
    static const char *const visual[] = {"lightgfx", "novignette", "nodarkedges", "nodof", "nolensflare"};
    for (size_t i = 0; i < sizeof(exact) / sizeof(*exact); ++i)
        if (!strcmp(key, exact[i]))
            return 1;
    if (!strncmp(key, "patch-", 6))
        for (size_t i = 0; i < sizeof(visual) / sizeof(*visual); ++i) {
            const size_t n = strlen(visual[i]);
            if (!strncmp(key + 6, visual[i], n) && (!key[6+n] || !strcmp(key + 6+n, "-off")))
                return 1;
        }
    return 0;
}

/* Retired for good in slim builds: moved to the quarantine folder at startup (cleanup.inc fg_migrate_extras). */
static inline int fg_retired_extra(const char *key) {
    static const char *const exact[] = {
        "trainer", "look", "look.txt", "patch-seriesx", "patch-gamegfx", "patch-gamegfx-full",
        "game-graphics.txt", "seriess-skip.txt", "gfxtab-desc.txt", "gfxset-shots",
        "gfx-up-armed.txt", "gfx-up-tripped.txt", "gfx-kbase.txt", "test-gamegfx-untested",
        "test-preset-key-s", "test-preset-key-x", "test-preset-keys", "allow-weather-fix",
    };
    if (!strncmp(key, "tr-", 3) || !strncmp(key, "lk-", 3) ||
        !strncmp(key, "patch-weather", 13) || !strncmp(key, "patch-seriess", 13))
        return 1;
    if (!strncmp(key, "patch-gfx", 9))
        return !strcmp(key + 9, "tab") || !strcmp(key + 9, "probe");
    for (size_t i = 0; i < sizeof(exact) / sizeof(*exact); ++i)
        if (!strcmp(key, exact[i]))
            return 1;
    return 0;
}

/* A switch basename without ps5-fg-, unknown to slim builds: settings import/export neither lists nor touches it. */
static inline int fg_legacy_extra(const char *key) {
    return fg_retired_extra(key) || fg_owner_review(key);
}
