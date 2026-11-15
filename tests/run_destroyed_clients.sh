#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
RUN_DIR=${EVIDENCE_DIR:-$(mktemp -d /tmp/awm-destroyed-test.XXXXXX)}
mkdir -p "$RUN_DIR"
RUN_DIR=$(CDPATH= cd -- "$RUN_DIR" && pwd)
SERVER_PID= WM_PID=
cleanup() {
    for pid in "$WM_PID" "$SERVER_PID"; do [ -z "$pid" ] || kill "$pid" 2>/dev/null || true; done
    for pid in "$WM_PID" "$SERVER_PID"; do [ -z "$pid" ] || wait "$pid" 2>/dev/null || true; done
    echo "Evidence: $RUN_DIR"
}
trap cleanup EXIT INT TERM
TEST_DISPLAY=${DESTROY_TEST_DISPLAY:-:172}
if DISPLAY=$TEST_DISPLAY xdpyinfo >/dev/null 2>&1; then echo 'Display already occupied' >&2;exit 1;fi
cc -std=c11 -Wall -Wextra -Wpedantic -Werror tests/destroyed_clients_test.c -o "$RUN_DIR/client" -lX11 -lXtst -ldl -lxcb
Xephyr "$TEST_DISPLAY" -sw-cursor -no-host-grab -screen 1280x900 -ac -noreset -nolisten tcp >"$RUN_DIR/server.log" 2>&1 & SERVER_PID=$!
export DISPLAY=$TEST_DISPLAY
n=0;until xdpyinfo >/dev/null 2>&1;do n=$((n+1));[ "$n" -lt 100 ] || exit 1;sleep .05;done
printf 'autostart.count=0\ntaskbar.launcher_count=0\ndesktop.count=4\n' >"$RUN_DIR/config"
ANTONIOWM_CONFIG="$RUN_DIR/config" ANTONIOWM_LOG_XERRORS=1 "${WM_BINARY:-./antoniowm}" >"$RUN_DIR/wm.log" 2>&1 & WM_PID=$!
sleep .3
"$RUN_DIR/client" "${DESTROY_TEST_CYCLES:-3}" "${DESTROY_TEST_VARIANT:--1}" >"$RUN_DIR/client.log" 2>&1
cat "$RUN_DIR/client.log"
sleep .2
kill "$WM_PID";wait "$WM_PID";WM_PID=
if grep -E 'X11 diagnostic|error X11|AddressSanitizer|runtime error:|LeakSanitizer' "$RUN_DIR/wm.log";then exit 1;fi
