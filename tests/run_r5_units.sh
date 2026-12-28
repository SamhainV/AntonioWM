#!/bin/sh
# Use the pre-R5 sources already in Git as the ordering oracle.
set -eu
cd "$(dirname "$0")/.."
base=d676d72b83bd59bca8d3b1af2fea5faaa110c272
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
git show "$base:src/stacking.c" > "$out/stacking.c"
git show "$base:src/ewmh.c" > "$out/ewmh.c"
{
    printf '#include "wm.h"\n#include <stdlib.h>\n'
    sed -n '/^void ewmh_update_client_list(void)/,/^static bool get_cardinal_array/{
      /^static bool get_cardinal_array/d
      s/^void ewmh_update_client_list/void reference_ewmh_update_client_list/
      p
    }' "$out/ewmh.c"
} > "$out/reference.c"

compile() {
    "${CC:-cc}" -O1 -g -std=c11 -D_POSIX_C_SOURCE=200809L -Iinclude -I. \
        -Wall -Wextra -Wpedantic -Werror -ffunction-sections -fdata-sections \
        $(pkg-config --cflags xft) ${TEST_SANITIZERS:-} "$@"
}
run() {
    name=$1
    shift
    compile "$@" -Wl,--gc-sections -lX11 -o "$out/$name"
    "$out/$name"
}
compile -Dstacking_enforce=reference_stacking_enforce \
    -Dstacking_raise=reference_stacking_raise -Dstacking_lower=reference_stacking_lower \
    -Dstacking_restack_request=reference_stacking_restack_request \
    -c "$out/stacking.c" -o "$out/base.o"
compile -Dmain=awm_program_main -c src/main.c -o "$out/main.o"
run index tests/stacking_index_test.c src/stacking.c "$out/base.o"
run fairness tests/event_fairness_test.c "$out/main.o"
run snapshot tests/event_snapshot_test.c src/events.c
run batch tests/event_batch_test.c src/event_batch.c -Dclock_gettime=fixture_clock_gettime
run coalescing tests/stacking_batch_test.c src/stacking.c
run ewmh tests/ewmh_publication_test.c src/ewmh.c src/client_index.c "$out/reference.c" -Dcalloc=fixture_calloc
run desktop tests/desktop_order_test.c src/desktop.c src/client_index.c
run decor tests/decor_invalidate_test.c src/decor.c
