#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
{
    sed -n '/^static volatile int g_capture_left/,/^static bool cap_take_try()/p; /^static bool cap_take_try()/,/^}/{ /^static bool cap_take_try()/!p; }; /^static bool off_direct_ok(/,/^}/p; /^static void capture_image(/,/^}/p' loop_label_inline.inc
    sed -n '/^static void f4k_write_now(/,/^}/p' fsr4/fsr4_f4k.inc
    sed -n '/^static bool f5_out_4k(/,/^}/p' fsr4/fsr4_f4s.inc
    sed -n '/^static bool f4v_wants_copy(/,/^}/p' fsr4/fsr4_f4v.inc
    echo 'static unsigned copy_layers() { unsigned layers=0;'
    sed -n '/const bool clean = .*g_shot_clean/p; /const bool stats_on = menu_stats_on()/p; /if (stats_on)/p; /layers |= 2u;/p; /if (menu_note_on() && !clean)/p; /layers |= 4u;/p' menu.inc
    echo 'return layers; }'
    sed -n '/^static void f4v_on_show(/,/^}/p' fsr4/fsr4_f4v.inc
    sed -n '/^static void f4s_freeze_step(/,/^}/p; /^static const char \*f4s_fz_ask(/,/^}/p' fsr4/fsr4_f4s.inc
    sed -n '/^struct f4_key/,/^};/p' fsr4/fsr4_f4.inc
    echo 'static struct { uint64_t seq; uint32_t words[sizeof(f4_key)/4]; uint64_t call,tsc; } g_f4_pub;'
    echo 'static void publish(const f4_key &K, uint64_t call) {'
    sed -n '/const uint64_t ps = __atomic_load_n(&g_f4_pub.seq/,/store_n(&g_f4_pub.seq, (ps/p' fsr4/fsr4_f4.inc
    echo '}'
    # Interrupt the reader after its first sequence sample.
    sed -n '/^static bool f4_pub_read(/,/^}/p' fsr4/fsr4_f4.inc |
        sed '/const uint64_t s0 =/a\        if (!tries) { f4_key newer = {}; newer.lw = 1920; publish(newer, 2); }'
    echo 'static void dispatch() { do {'
    sed -n '/if (.*g_f4v_write_req/,/^        }/p' mvview.inc
    echo '} while(false); }'
    sed -n '/^struct menu_selection/,/^static bool menu_snapshot(/p; /^static bool menu_snapshot(/,/^}/{ /^static bool menu_snapshot(/!p; }; /^static void menu_render_write(/,/^}/p' menu.inc
    echo 'static void serialize(const menu_selection &pick) { const int *g_ival = pick.values;'
    sed -n '/flag_set("upscaler-helixsr/p; /menu_render_write(pick.render/p' menu.inc
    echo '}'
} | tr -d '\r' > "$tmp/runtime.inc"
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$tmp" tests/runtime_safety_test.cpp -o "$tmp/test"
"$tmp/test"
