#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
{
    sed -n '/^alignas.*static uint8_t g_worker_stack/p; /^#define F4SC_OWNER()/p' lsfg_test.cpp
    sed -n '/^#ifdef F4SC_OWNER/,/^}/p' fsr4/shader_cache.h
    sed -n '/^static int g_heap_notes/,/^static void heap_unlock(/p; /^static void heap_unlock(/,/^}/{ /^static void heap_unlock(/!p; }' heap.cpp |
        sed 's|"/data/ps5-framegen-logs/ps5-heap.txt"|"heap.log"|'
    sed -n '/^#define F4Q_HOLD_RESET_PRE/,/^#define F4Q_RESET_BITS/p; /^static bool f4fg_insert_blocked(/,/^}/p' upscale_live.inc
    sed -n '/^static bool f4_apply_reset_busy(/,/^}/p' fsr4/fsr4_f4.inc
    tr -d '\r' < loop_label_inline.inc | sed -n '/^struct agc_cb_head$/,/^static int64_t g_nop_delta/p; /^static void inline_chain_into(/,/^}/p'
    sed -n '/^static int32_t menu_pad_hook(/,/^}/p' menu.inc
    sed -n '/^static volatile uint64_t g_es_inserted/p; /^#define ES_RING /,/^static es_slot g_es_slots/p; /^static volatile uint64_t g_es_next_frame/,/^static es_slot .*g_es_pending/p; /^static volatile bool g_es_live_block/,/^static bool es_live_gpu_done/{ /^static bool es_live_gpu_done/!p; }; /^static uint64_t es_size_hook(/,/^}/p; /^static uint64_t es_write_hook(/,/^}/p' mvfg.inc
    sed -n '/^static bool lh_install(/,/^}/p; /^static void lh_forget(/,/^}/p' lsfg_hdr.inc
    sed -n '/^static uint64_t g_our_start = 2,/,/^static inline uint64_t game_buf(/{ /^static inline uint64_t game_buf(/!p; }' lsfg_test.cpp
    sed -n '/^static bool tr_reset_busy(/,/^}/p; /^static void tr_freeze_level(/,/^}/p; /^static void tr_spawn_edge(/,/^}/p' trainer.inc
    for f in tr_tick_body tr_spawn_caller; do
        sed -n "/^static void $f(/,/^        return;/p" trainer.inc
        echo '++entered; }'
    done
    sed -n '/^static int tr_write3(/,/^}/p; /^static pthread_mutex_t g_hook_mx/p' ../one/trainer.inc
    # Use the real install handshake, timeout and live retry. Stub the module and probe patch contention.
    cat <<'EOF'
#undef stat
#define stat(...) install_stat(__VA_ARGS__)
#define open(...) (thunk_ready ? 1 : -1)
#define read(...) 1
#define close(...) 0
#define proc_stopped(...) 0
#define out(...) ((void)0)
#define LK_THUNK_FILE "look-thunk"
#define lk_thunk_parse(...) true
#define tr_thunk_parse(...) true
EOF
    for hook in trainer look; do
        src=../one/trainer.inc
        if [[ $hook == look ]]; then src=../one/lookhook.inc; fi
        sed -n "/^static int g_.*_installed = 0;/p; /^static int g_.*_tried = 0;/p; /^static void .*_install_locked(/,/the module's marks/{ /the module's marks/!p; }" "$src"
        echo "probe(); g_${hook}_installed = 1; }"
        sed -n '/static void .*_install(/,/^}/p; /static void .*_try_locked(/,/^}/p; /static void .*_try_live(/,/^}/p' "$src"
    done
    echo '#undef open'
    echo '#undef read'
    echo '#undef close'
} | tr -d '\r' > "$tmp/hooks.inc"
g++ -std=c++17 -O1 -g -pthread -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$tmp" tests/lifecycle_test.cpp -o "$tmp/test"
(cd "$tmp" && ./test)
