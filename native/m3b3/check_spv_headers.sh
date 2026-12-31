#!/bin/bash
# Check that the generated SPIR-V headers match the .comp sources in the tree. This is the same guard
# setup.sh applies before a build, without needing the PS5 SDK or a shader compiler, so CI can run it.
#   bash native/m3b3/check_spv_headers.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
sha() { (sha256sum 2>/dev/null || shasum -a 256) | cut -c1-16; }
fail=0

check() { # <LABEL> <header> <generator> <source>...
    local label=$1 header=$2 gen=$3
    shift 3
    local want have
    want=$(for f in "$@"; do tr -d '\r' < "$HERE/$f"; done | sha)
    have=$(sed -n "s/^#define ${label}_SRC_HASH \"\([0-9a-f]*\)\".*/\1/p" "$HERE/$header")
    if [ "$have" != "$want" ]; then
        echo "FAIL: $header is stale (built from ${have:-unknown}, the tree has $want): run native/m3b3/$gen" >&2
        fail=1
    else
        echo "OK: $header ($want)"
    fi
}

check MVFG mvfg_spv.h gen_mvfg_spv_h.sh mvfg.comp
check MVFG mvfg_spv_f4i.h "gen_mvfg_spv_h.sh with MVFG_RW=1920 MVFG_RH=1080 MVFG_OUT=mvfg_spv_f4i.h" mvfg.comp
check MVVIEW mvview_spv.h gen_mvview_spv_h.sh mvview.comp mvcalib.comp
FSR3_SRCS=(
    fsr3/of_luma.comp fsr3/of_downsample.comp fsr3/of_scd.comp fsr3/of_scd_finalize.comp
    fsr3/of_search.comp fsr3/of_filter.comp fsr3/of_scale.comp fsr3/of_warp.comp
    fsr3/fi_of_clear.comp fsr3/fi_of_scatter.comp fsr3/fi_of_resolve.comp
    fsr3/fi_mv_prep.comp fsr3/fi_mv_scatter_keys.comp fsr3/fi_mv_scatter_write.comp
    fsr3/fi_mv_down4.comp fsr3/fi_resolve.comp
)
check FSR3 fsr3_spv.h fsr3/gen_fsr3_spv_h.sh "${FSR3_SRCS[@]}"
# F4s: the same sources for a 960x540 field (setup.sh takes it in place of fsr3_spv.h when G6_FSR4_FG=1)
check FSR3 fsr3_spv_f4s.h "fsr3/gen_fsr3_spv_h.sh with FSR3_MW=960 FSR3_MH=540 FSR3_SRW=1920 FSR3_SRH=1080 FSR3_OUT=fsr3_spv_f4s.h" \
    "${FSR3_SRCS[@]}"
check POST post_spv.h gen_post_spv_h.sh post_rcas.comp
check FG_COPY fg_copy_spv.h gen_fg_copy_spv_h.sh fg_copy.comp # F6g: the copy into P in its own pipeline
check HXK_EASU fsr4/hxk_easu_spv.h fsr4/gen_hxk_easu.sh fsr4/hxk_easu_4k.comp
check HXK_LS1 fsr4/hxk_ls1_spv.h fsr4/gen_hxk_ls1.sh fsr4/hxk_ls1_pre.comp fsr4/hxk_ls1_post.comp
check HXK_SPATIAL fsr4/hxk_spatial_spv.h fsr4/gen_hxk_spatial.sh \
    fsr4/hxk_lanczos2_ar.comp fsr4/hxk_catmull_rom.comp fsr4/hxk_jinc2_ar.comp fsr4/hxk_cr_sharp.comp
check PRISM5_FSR31 fsr4/prism5_fsr31_spv.h fsr4/gen_prism5_fsr31.sh \
    fsr4/prism5/opti_exp.comp fsr4/prism5/opti_fsr31_prepare.comp fsr4/prism5/opti_fsr31_reactivity.comp \
    fsr4/prism5/opti_fsr31_upscale.comp fsr4/prism5/opti_rcas.comp
exit $fail
