#!/bin/bash
# heap.cpp's host tests: large-block reuse (heap_reuse_test.cpp) and the F4t build's hold (heap_hold_test.cpp), each in
# its own process (the heap's state is global).
#   bash native/m3b3/tests/run_heap_test.sh
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CXX=${CXX:-g++}
B=$(mktemp -d); trap 'rm -rf "$B"' EXIT
"$CXX" -O1 -std=c++17 -c -Dmalloc=lsfg_malloc -Dfree=lsfg_free -Dcalloc=lsfg_calloc -Drealloc=lsfg_realloc \
    -Dposix_memalign=lsfg_posix_memalign -Daligned_alloc=lsfg_aligned_alloc -Dmemalign=lsfg_memalign \
    "$HERE/../heap.cpp" -o "$B/heap.o"
for t in heap_reuse_test heap_hold_test; do
    "$CXX" -O1 -std=c++17 "$HERE/$t.cpp" "$B/heap.o" -o "$B/$t"
    "$B/$t"
done
# the model builds (setup.sh: G6_HEAP_KEEP_STACK): the same tests of reuse and hold, and what repeated loads take
"$CXX" -O1 -std=c++17 -c -DG6_HEAP_KEEP_STACK=1 -Dmalloc=lsfg_malloc -Dfree=lsfg_free -Dcalloc=lsfg_calloc \
    -Drealloc=lsfg_realloc -Dposix_memalign=lsfg_posix_memalign -Daligned_alloc=lsfg_aligned_alloc \
    -Dmemalign=lsfg_memalign "$HERE/../heap.cpp" -o "$B/heap_keep.o"
"$CXX" -O1 -std=c++17 -DG6_HEAP_KEEP_STACK=1 "$HERE/heap_hold_test.cpp" "$B/heap_keep.o" -o "$B/hold_keep" && "$B/hold_keep"
for o in heap heap_keep; do "$CXX" -O1 -std=c++17 "$HERE/heap_models_test.cpp" "$B/$o.o" -o "$B/models_$o"; done
echo "before:"; "$B/models_heap" 1 || true
echo "parts only:"; "$B/models_heap" 0 || true
echo "parts, the stack kept:"; "$B/models_heap_keep" 0 16
# module start: the third 64 MiB chunk goes away once the thread test gives its stack back
"$CXX" -O1 -std=c++17 "$HERE/heap_start_test.cpp" "$B/heap_keep.o" -o "$B/start"
"$B/start" 0 208; "$B/start" 1 144
