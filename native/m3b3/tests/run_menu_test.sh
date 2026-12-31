#!/bin/bash
# Host test of the in-game menu's Game graphics pages (native/m3b3/menu_draw.h md_build_gg_pages, F4z2 part B): page
# and row states, lower-only choices, help widths, labels, md_render of every page, under ASan + UBSan. Needs g++ or
# clang++ with AVX2 (menu_draw.h's blends). Also builds K Hybrid alongside the default build, FSR4 (-DG6_FSR4_F4=1:
# its main page's Frame gen row - F5d's ON X4, THIET-KE-F5D-X4.md S7), and as the owner's LSFG build (-DG6_FSR4_LSFG=1,
# F4t: THIET-KE-F4T-LSFG.md 4.2 - LSFG's help in the Generator row; while LSFG is not offered the main page renders
# byte for byte as the FSR4 build's, checked with --dump).
#   bash native/m3b3/tests/run_menu_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CXX=${CXX:-c++}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
# UTF-8 read as cp1252 and written again (C3 A2 = a circumflex, C3 82 = A circumflex: neither is in our texts)
if LC_ALL=C grep -nP '\xC3[\xA2\x82\x83]' "$HERE"/../menu*.{inc,h} "$HERE"/../fsr4/*.inc; then echo "FAIL: double-encoded text" >&2; exit 1; fi
# the XML patches page's rows, as built
tr -d '\r' < "$HERE/../menu.inc" | sed -n '/^#define MX_MAX /,/^static int mx_count_on(void)/p' | sed '$d' > "$B/mx_rows.inc"
grep -q '^static void mx_build_rows(void)' "$B/mx_rows.inc"
"$CXX" -I"$B" -DG6_EXTRAS=${G6_EXTRAS:-1} -std=c++20 -O1 -g -mavx2 -Wall -Wextra -Werror -Wno-unused-function -fsanitize=address,undefined \
    -fno-sanitize-recover=all -o "$B/menu_test" "$HERE/menu_test.cpp"
"$CXX" -I"$B" -DG6_EXTRAS=${G6_EXTRAS:-1} -std=c++20 -O1 -g -mavx2 -Wall -Wextra -Werror -Wno-unused-function -DG6_FSR4_F4=1 \
    -fsanitize=address,undefined -fno-sanitize-recover=all -o "$B/menu_test_f4" "$HERE/menu_test.cpp"
"$CXX" -I"$B" -DG6_EXTRAS=${G6_EXTRAS:-1} -std=c++20 -O1 -g -mavx2 -Wall -Wextra -Werror -Wno-unused-function -DG6_FSR4_F4=1 -DG6_FSR4_LSFG=1 \
    -fsanitize=address,undefined -fno-sanitize-recover=all -o "$B/menu_test_f4t" "$HERE/menu_test.cpp"
"$CXX" -I"$B" -DG6_EXTRAS=${G6_EXTRAS:-1} -std=c++20 -O1 -g -mavx2 -Wall -Wextra -Werror -Wno-unused-function -DG6_FSR4_F4=1 -DG6_FSR4_LSFG=1 \
    -DG6_HELIXSR_BYOF=1 -DG6_HELIXSR_K_BYOF=1 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -o "$B/menu_test_k" "$HERE/menu_test.cpp"
# the canonical build: K Hybrid + the Dark-spot fix row (G6_HX_DF, fsr4/hx_df.inc); and HELIXSR E with it, no K
"$CXX" -I"$B" -DG6_EXTRAS=${G6_EXTRAS:-1} -std=c++20 -O1 -g -mavx2 -Wall -Wextra -Werror -Wno-unused-function -DG6_FSR4_F4=1 -DG6_FSR4_LSFG=1 \
    -DG6_HELIXSR_BYOF=1 -DG6_HELIXSR_K_BYOF=1 -DG6_HX_DF=1 -fsanitize=address,undefined -fno-sanitize-recover=all \
    -o "$B/menu_test_df" "$HERE/menu_test.cpp"
"$CXX" -I"$B" -DG6_EXTRAS=${G6_EXTRAS:-1} -std=c++20 -O1 -g -mavx2 -Wall -Wextra -Werror -Wno-unused-function -DG6_FSR4_F4=1 -DG6_HELIXSR_BYOF=1 \
    -DG6_HX_DF=1 -fsanitize=address,undefined -fno-sanitize-recover=all -o "$B/menu_test_dfe" "$HERE/menu_test.cpp"
echo "Model K Hybrid + Dark-spot fix build (G6_HX_DF=1):"
"$B/menu_test_df"
echo "HELIXSR E + Dark-spot fix build (G6_HX_DF=1, no K):"
"$B/menu_test_dfe"
echo "Model K Hybrid build:"
"$B/menu_test_k"
echo "default build:"
"$B/menu_test"
echo "FSR4 build (G6_FSR4_F4=1):"
"$B/menu_test_f4"
echo "FSR4 + LSFG build (G6_FSR4_F4=1 G6_FSR4_LSFG=1):"
"$B/menu_test_f4t"
"$B/menu_test_f4" --dump "$B/main_f4.bin"
"$B/menu_test_f4t" --dump "$B/main_f4t.bin"
cmp "$B/main_f4.bin" "$B/main_f4t.bin" || { echo "F4t: the main page differs from the FSR4 build's while LSFG is not offered"; exit 1; }
echo "F4t: main page, Generator MOTION / LSFG / FSR3, LSFG not offered: byte for byte the FSR4 build's ($(stat -c %s "$B/main_f4.bin") bytes)"
