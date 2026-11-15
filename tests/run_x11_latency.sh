#!/bin/sh
# Measure a chosen WM only in a new nested display. Raw logs are retained.
set -eu
cd "$(dirname "$0")/.."
: "${WM_BINARY:?Set WM_BINARY to the executable to benchmark}"
WM_BINARY=$(realpath "$WM_BINARY")
MODE=${LATENCY_MODE:-normal}
case "$MODE" in normal|large) COUNT=6;; stress) COUNT=30;; *) echo 'LATENCY_MODE must be normal, large or stress' >&2; exit 2;; esac
REPETITIONS=${LATENCY_REPETITIONS:-3}
RUN_DIR=${EVIDENCE_DIR:-$(mktemp -d /tmp/awm-latency.XXXXXX)}
mkdir -p "$RUN_DIR"
RUN_DIR=$(CDPATH= cd -- "$RUN_DIR" && pwd)
cc -O2 -std=c11 -Wall -Wextra -Wpedantic -Werror tests/x11_latency_bench.c -o "$RUN_DIR/bench" -lX11 -lXtst
HOST_DISPLAY=${DISPLAY:?Xephyr needs a host display}
TEST_DISPLAY=${LATENCY_TEST_DISPLAY:-:177}
SERVER= WM= PROBE=
cleanup() {
    for pid in "$PROBE" "$WM" "$SERVER"; do [ -z "$pid" ] || kill "$pid" 2>/dev/null || true; done
    for pid in "$PROBE" "$WM" "$SERVER"; do [ -z "$pid" ] || wait "$pid" 2>/dev/null || true; done
}
trap cleanup EXIT INT TERM
rep=1
while [ "$rep" -le "$REPETITIONS" ]; do
    OUT="$RUN_DIR/$MODE-$rep";mkdir -p "$OUT"
    if DISPLAY=$TEST_DISPLAY xdpyinfo >/dev/null 2>&1; then echo 'Test display occupied' >&2;exit 1;fi
    DISPLAY=$HOST_DISPLAY Xephyr "$TEST_DISPLAY" -sw-cursor -no-host-grab -screen 1280x900 -ac -noreset -nolisten tcp >"$OUT/server.log" 2>&1 & SERVER=$!
    export DISPLAY=$TEST_DISPLAY
    n=0;until xdpyinfo >/dev/null 2>&1; do n=$((n+1));[ "$n" -lt 100 ] || exit 1;sleep .05;done
    printf 'autostart.count=0\ntaskbar.launcher_count=0\ntaskbar.preview=false\nfocus_follows_mouse=false\n' >"$OUT/config"
    ANTONIOWM_CONFIG="$OUT/config" ANTONIOWM_LOG_XERRORS=1 "$WM_BINARY" >"$OUT/wm.log" 2>&1 & WM=$!
    sleep .2
    "$RUN_DIR/bench" probe "$OUT/heartbeat.csv" >"$OUT/probe.log" 2>&1 & PROBE=$!
    "$RUN_DIR/bench" "$COUNT" "$OUT/input.csv" "$MODE" >"$OUT/client.log" 2>&1
    kill "$PROBE";wait "$PROBE";PROBE=
    kill "$WM";wait "$WM";WM=
    kill "$SERVER";wait "$SERVER" 2>/dev/null || true;SERVER=
    # Baseline diagnostics are never discarded; benchmarks do not replace the
    # strict BadWindow/regression runners which separately require zero errors.
    grep -E 'X11 diagnostic|error X11' "$OUT/wm.log" || true
    printf 'PASS latency %s repetition %s: %s\n' "$MODE" "$rep" "$OUT"
    rep=$((rep+1))
done
