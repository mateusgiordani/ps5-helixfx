#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# The warm hold, the compare button, the Upscaler row's wait and the one-reset hold (fsr4/ab_compare.h), and the
# console code that uses them, cut out of fsr4_f4.inc, upscale_live.inc and menu.inc.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tr -d '\r' < "$here/../../upscale_live.inc" | sed -n '/^static uint32_t ul_switch_mode(void)/,/^}/p' > "$tmp/switch_mode.inc"
tr -d '\r' < "$here/../fsr4_f4.inc" |
    sed -n '/^static int f4_picked_mode()/,/^}/p; /^static int f4_selected_mode()/,/^}/p; /^static bool f4_handoff(/,/^}/p; /^static bool f4_hold_fg_waits(/,/^}/p; /^static bool f4_taa_warming(/,/^}/p; /^static bool f4_reset_warming(/,/^}/p; /^static uint64_t g_f4_rdrain_t0/p; /^static bool g_f4_rdrain_said/p; /^static bool f4_reset_drained(/,/^}/p; /^static bool f4_compare_tick(/,/^}/p' > "$tmp/mode.inc"
# Production worker gates, with synthetic GPU and registration state in the fixture.
{
    sed -n '/^#define F4Q_HOLD_RESET_PRE/,/^static void ul_videoout_poll()/{p;}; /^static void ul_videoout_poll()/,/^}/{ /^static void ul_videoout_poll()/!p; }' "$here/../../upscale_live.inc"
    sed -n '/^static uint64_t g_pre_tsc/,/^static bool f4fg_reset_quiesced()/{p;}; /^static bool f4fg_reset_quiesced()/,/^}/{ /^static bool f4fg_reset_quiesced()/!p; }; /^static void f4q_reset_hold(/,/^}/p; /^static void f4_pool_reclaim(/,/^static bool f4_pool_ensure(/{ /^static bool f4_pool_ensure(/!p; }' "$here/../fsr4_f4.inc"
    sed -n '/^static bool f4fg_lsfg_done(/,/^}/p' "$here/../../loop_label_inline.inc"
    echo 'static unsigned effective_gens() {'
    sed -n '/^    const uint32_t gens = g_f4fg_on/,/ : 0u;/p' "$here/../../loop_label_inline.inc"
    echo 'return gens; }'
} | tr -d '\r' > "$tmp/reset.inc"
# R1's whole way: ul_poll and the hook, the 4K gate, the menu's rules and its pad block
{
    tr -d '\r' < "$here/../../upscale_live.inc" |
        sed -n '/^static bool ul_taa_wanted(/,/^}/p; /^static unsigned g_ul_reset_arm/p; /^static void ul_reset_boundary(/,/^}/p; /^static void ul_reset_fallback(/,/^}/p; /^static void ul_slot10_hook(/,/^}/p; /^static void ul_hook_in(/,/^}/p; /^static void ul_hook_out(/,/^}/p; /^static bool ul_reset_open(/,/^}/p; /^static bool ul_same_size_reset(/,/^}/p; /^static bool ul_fxo_restore_safe(/,/^}/p; /^static int ul_menu_state(/,/^}/p; /^static bool ul_request_reset(/,/^}/p; /^static void ul_poll(/,/^}/p'
    sed -n '/^static bool f4s_holds_4k(/,/^}/p' "$here/../fsr4_f4s.inc"
    sed -n '/^static bool f4t_first(/,/^}/p; /^static bool f4t_holds_4k(/,/^}/p' "$here/../fsr4_f4t.inc"
    tr -d '\r' < "$here/../fsr4_f4.inc" | sed -n '/^static bool f4_apply_reset_busy(/,/^}/p; /^static bool f4fg_build_window(/,/^}/p; /^static bool f4q_4k_hold(/,/^}/p; /^static void f4q_poll(/,/^}/p'
    tr -d '\r' < "$here/../../menu.inc" |
        sed -n '/^static int g_ab_refused/,/^};/p; /^    AB_NOTE_NONE,/,/^};/{s/^    AB_NOTE_NONE,/enum\n{\n    AB_NOTE_NONE,/;p}; /^static int menu_compare_blocked(/,/^}/p; /^static bool menu_compare_over(/,/^}/p; /^static void menu_compare_poll(/,/^}/p; /^static void menu_compare_picked(/,/^}/p'
    sed -n '/^static const char \*f4o_settled_text(/,/^}/p' "$here/../fsr4_f4s.inc"
} > "$tmp/native.inc"
{
    echo 'static void pad_r1(uint32_t pressed, uint32_t recent, uint64_t now) {'
    tr -d '\r' < "$here/../../menu.inc" | sed -n '/^    if (g_ab_refused && pressed)/,/^#endif/{/^#endif/!p}'
    echo '}'
    echo 'static void pad_pick(int id, int ups_was, int render_was, int out_was) {'
    tr -d '\r' < "$here/../../menu.inc" | sed -n '/^    if (ab_compare_on(g_ab) && (id == IT_UPSCALER/,/g_ab_pick = true/p'
    echo '}'
} > "$tmp/pad.inc"
for f in ul_taa_wanted ul_slot10_hook ul_hook_in ul_hook_out ul_reset_open ul_menu_state ul_request_reset ul_poll f4q_4k_hold f4q_poll menu_compare_blocked menu_compare_poll menu_compare_picked; do grep -q "$f(" "$tmp/native.inc"; done
grep -q ab_compare_button "$tmp/pad.inc" && grep -q 'g_ab_pick = true' "$tmp/pad.inc"
grep -q ab_one_reset_wait "$tmp/switch_mode.inc"
for f in f4_reset_drained f4_picked_mode f4_selected_mode f4_handoff f4_hold_fg_waits f4_taa_warming; do grep -q "$f(" "$tmp/mode.inc"; done
"${CXX:-g++}" -std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined \
    -fno-sanitize-recover=all -I"$tmp" "$here/ab_compare_test.cpp" -o "$tmp/test"
"$tmp/test"
