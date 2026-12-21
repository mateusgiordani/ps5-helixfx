/* SPDX-License-Identifier: GPL-3.0-only
 *
 * Host unit test for native/one/sandbox_mount.h:
 *   - dynamic title ID extraction from app_info_t at varying offsets + fallback;
 *   - sandbox root discovery from getmntinfo()-shaped tables (/app0 primary, /pfsmnt & /download0 fallback,
 *     latest instance selection when stale _000 + active _001 exist);
 *   - idempotent detection of existing /data mount (ShadowMount+/etaHEN coexistence, RDONLY flag);
 *   - strict safety validation of /mnt/sandbox/<component>/data paths (rejects traversal/system paths);
 *   - state file formatting & parsing round-trip + rejection of malformed/tampered state files.
 *
 * Run: bash native/one/tests/run_sandbox_mount_test.sh
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../sandbox_mount.h"

static int g_fail, g_checks;
#define CHECK(c, ...)                                                                                                   \
    do {                                                                                                                \
        g_checks++;                                                                                                     \
        if (!(c)) {                                                                                                     \
            g_fail++;                                                                                                   \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                                 \
            printf(__VA_ARGS__);                                                                                        \
            printf("\n");                                                                                               \
        }                                                                                                               \
    } while (0)
#define CHECK_STR(got, want) CHECK(strcmp((got), (want)) == 0, "\n  got  \"%s\"\n  want \"%s\"", (got), (want))

static void test_title_extraction(void) {
    char out[SB_TITLE_MAX] = {0};
    unsigned char ai[80];
    memset(ai, 0, sizeof(ai));
    memcpy(ai + 16, "PPSA38500", 9);
    CHECK(sb_extract_title_id(ai, sizeof(ai), "PPSA00001", out) == 1, "offset 16 match");
    CHECK_STR(out, "PPSA38500");

    memset(ai, 0, sizeof(ai));
    memcpy(ai + 20, "CUSA12345", 9);
    CHECK(sb_extract_title_id(ai, sizeof(ai), "PPSA38500", out) == 1, "offset 20 match");
    CHECK_STR(out, "CUSA12345");

    memset(ai, 0, sizeof(ai));
    memcpy(ai + 33, "PPSA99999", 9);
    CHECK(sb_extract_title_id(ai, sizeof(ai), "PPSA38500", out) == 1, "arbitrary offset scan");
    CHECK_STR(out, "PPSA99999");

    memset(ai, 0, sizeof(ai));
    memcpy(ai + 16, "NPXS40001", 9); /* system app must be skipped */
    CHECK(sb_extract_title_id(ai, sizeof(ai), "PPSA38500", out) == 1, "NPXS excluded -> fallback");
    CHECK_STR(out, "PPSA38500");

    CHECK(sb_extract_title_id(NULL, 0, "PPSA38500", out) == 1, "NULL buf -> fallback");
    CHECK_STR(out, "PPSA38500");
    CHECK(sb_extract_title_id(NULL, 0, "invalid", out) == 0 && out[0] == '\0', "invalid fallback rejected");
}

static void test_path_safety(void) {
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox/PPSA38500_000/data") == 1, "standard sandbox data path");
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox/PPSA38500_a1B2c3-x/data") == 1, "random-word sandbox data path");
    CHECK(sb_path_is_sandbox_data("/data") == 0, "root /data rejected");
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox/PPSA38500_000") == 0, "missing /data rejected");
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox/PPSA38500_000/app0") == 0, "/app0 rejected");
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox/../data") == 0, "dotdot traversal rejected");
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox/./data") == 0, "dot component rejected");
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox/a/b/data") == 0, "nested path rejected");
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox//data") == 0, "empty component rejected");
    CHECK(sb_path_is_sandbox_data("/mnt/sandbox/PPSA38500_000/data/") == 0, "trailing slash rejected");
    CHECK(sb_path_is_sandbox_data(NULL) == 0, "NULL rejected");
}

static void test_discovery_and_coexistence(void) {
    struct sb_discovery d;
    const struct sb_mnt_entry basic[] = {
        {"ufs", "/dev/da0p1", "/", 0},
        {"ufs", "/dev/da0p2", "/data", 0},
        {"pfs", "/mnt/pfs/PPSA38500-app0", "/mnt/sandbox/PPSA38500_000/app0", 1},
        {"nullfs", "/user/download/PPSA38500", "/mnt/sandbox/PPSA38500_000/download0", 0},
    };
    CHECK(sb_find_sandbox_from_mounts(basic, 4, "PPSA38500", &d) == 1, "basic discovery");
    CHECK(d.found == 1 && d.from_app0 == 1 && d.already_mounted == 0, "app0 matched, /data not mounted");
    CHECK_STR(d.sandbox_root, "/mnt/sandbox/PPSA38500_000");
    CHECK_STR(d.mount_point, "/mnt/sandbox/PPSA38500_000/data");
    CHECK_STR(d.app0_from, "/mnt/pfs/PPSA38500-app0");

    /* Multiple instances: stale _000 followed by active _001 -> must pick latest (_001) */
    const struct sb_mnt_entry multi[] = {
        {"pfs", "/mnt/pfs/old", "/mnt/sandbox/PPSA38500_000/app0", 1},
        {"nullfs", "/data", "/mnt/sandbox/PPSA38500_000/data", 0},
        {"pfs", "/mnt/pfs/new", "/mnt/sandbox/PPSA38500_001/app0", 1},
    };
    CHECK(sb_find_sandbox_from_mounts(multi, 3, "PPSA38500", &d) == 1, "multi instance discovery");
    CHECK_STR(d.sandbox_root, "/mnt/sandbox/PPSA38500_001");
    CHECK_STR(d.mount_point, "/mnt/sandbox/PPSA38500_001/data");
    CHECK(d.already_mounted == 0, "new _001 does not have /data mounted yet");

    /* Already mounted by ShadowMount+/etaHEN -> idempotent coexistence */
    const struct sb_mnt_entry coex[] = {
        {"pfs", "/mnt/pfs/cur", "/mnt/sandbox/PPSA38500_000/app0", 1},
        {"nullfs", "/data", "/mnt/sandbox/PPSA38500_000/data", 1}, /* RDONLY */
    };
    CHECK(sb_find_sandbox_from_mounts(coex, 2, "PPSA38500", &d) == 1, "coexistence discovery");
    CHECK(d.already_mounted == 1 && d.existing_rdonly == 1, "detected existing mount + rdonly bit");
    CHECK_STR(d.existing_fstype, "nullfs");
    CHECK_STR(d.existing_from, "/data");

    /* Fallback submount (/pfsmnt) when /app0 is absent */
    const struct sb_mnt_entry fb[] = {
        {"nullfs", "/mnt/pfs/x", "/mnt/sandbox/PPSA38500_002/pfsmnt", 0},
    };
    CHECK(sb_find_sandbox_from_mounts(fb, 1, "PPSA38500", &d) == 1, "pfsmnt fallback");
    CHECK(d.from_app0 == 0, "marked as fallback");
    CHECK_STR(d.sandbox_root, "/mnt/sandbox/PPSA38500_002");

    /* Different title must not match */
    CHECK(sb_find_sandbox_from_mounts(basic, 4, "PPSA99999", &d) == 0 && d.found == 0, "other title ignored");
}

static void test_state_roundtrip(void) {
    struct sb_state st;
    memset(&st, 0, sizeof(st));
    st.valid = 1;
    st.pid = 248;
    st.owned = 1;
    st.created_dir = 1;
    sb_copy_str(st.title, sizeof(st.title), "PPSA38500");
    sb_copy_str(st.sandbox, sizeof(st.sandbox), "/mnt/sandbox/PPSA38500_000");
    sb_copy_str(st.mount, sizeof(st.mount), "/mnt/sandbox/PPSA38500_000/data");
    sb_copy_str(st.source, sizeof(st.source), "/data");

    char buf[SB_FILE_MAX];
    const size_t n = sb_state_format(&st, buf, sizeof(buf));
    CHECK(n > 0 && n == strlen(buf), "formatted state");

    struct sb_state back;
    CHECK(sb_state_parse(buf, n, &back) == 1, "parsed state");
    CHECK(back.valid == 1 && back.pid == 248 && back.owned == 1 && back.created_dir == 1, "numeric fields");
    CHECK_STR(back.title, "PPSA38500");
    CHECK_STR(back.sandbox, "/mnt/sandbox/PPSA38500_000");
    CHECK_STR(back.mount, "/mnt/sandbox/PPSA38500_000/data");
    CHECK_STR(back.source, "/data");

    /* Tampered mount path must be rejected on parse */
    const char *bad_mount =
        "pid 248\ntitle PPSA38500\nsandbox /mnt/sandbox/PPSA38500_000\nmount /data\nsource /data\nowned 1\n";
    CHECK(sb_state_parse(bad_mount, strlen(bad_mount), &back) == 0 && back.valid == 0, "unsafe mount rejected");

    /* Missing required key must be rejected */
    const char *missing_key = "pid 248\ntitle PPSA38500\nmount /mnt/sandbox/PPSA38500_000/data\n";
    CHECK(sb_state_parse(missing_key, strlen(missing_key), &back) == 0, "incomplete state rejected");

    /* Duplicate key must be rejected */
    const char *dup_key =
        "pid 248\npid 249\ntitle PPSA38500\nsandbox /mnt/sandbox/PPSA38500_000\n"
        "mount /mnt/sandbox/PPSA38500_000/data\nsource /data\nowned 1\n";
    CHECK(sb_state_parse(dup_key, strlen(dup_key), &back) == 0, "duplicate key rejected");

    /* Future extra key must be tolerated */
    const char *future_key =
        "pid 248\ntitle PPSA38500\nsandbox /mnt/sandbox/PPSA38500_000\n"
        "mount /mnt/sandbox/PPSA38500_000/data\nsource /data\nowned 1\nextra_field hello\n";
    CHECK(sb_state_parse(future_key, strlen(future_key), &back) == 1 && back.created_dir == 0,
          "future key tolerated, optional created_dir defaults 0");
}

static void test_canonical_dirs(void) {
    CHECK(sb_canonical_dir_count() >= 6, "canonical dirs table populated");
    int has_hx = 0, has_lsfg = 0, has_fg = 0, has_cache = 0, has_logs = 0;
    for (size_t i = 0; i < sb_canonical_dir_count(); i++) {
        const char *d = sb_canonical_dir(i);
        CHECK(d && strncmp(d, "/data/", 6) == 0, "canonical dir under /data: %s", d ? d : "(null)");
        if (d && strcmp(d, "/data/helixsr") == 0) has_hx = 1;
        if (d && strcmp(d, "/data/ps5-lsfg") == 0) has_lsfg = 1;
        if (d && strcmp(d, "/data/ps5-fg") == 0) has_fg = 1;
        if (d && strcmp(d, "/data/ps5-framegen-cache") == 0) has_cache = 1;
        if (d && strcmp(d, "/data/ps5-framegen-logs") == 0) has_logs = 1;
    }
    CHECK(sb_canonical_dir(sb_canonical_dir_count()) == NULL, "out-of-range dir returns NULL");
    CHECK(has_hx && has_lsfg && has_fg && has_cache && has_logs, "all required canonical dirs present");
}

int main(void) {
    test_title_extraction();
    test_path_safety();
    test_discovery_and_coexistence();
    test_state_roundtrip();
    test_canonical_dirs();
    printf("sandbox_mount_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
