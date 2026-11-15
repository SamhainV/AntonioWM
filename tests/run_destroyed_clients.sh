#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
if ! python3 tests/isolated_session.py --check-session; then
    exec python3 tests/isolated_session.py awm-session-test. sh "$0" "$@"
fi
RUN_DIR=${EVIDENCE_DIR:-$AWM_TEST_ROOT}
mkdir -p "$RUN_DIR"
RUN_DIR=$(CDPATH= cd -- "$RUN_DIR" && pwd)
SERVER_PID= WM_PID=
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP
# Fail before starting X11 if the optional XRes dependency is unavailable.
python3 - <<'PYCHECK'
import ctypes
import os
try:
    ctypes.CDLL(os.environ.get('AWM_XRES_LIBRARY', 'libXRes.so.1'))
except OSError as error:
    raise SystemExit('XRes dependency unavailable; set AWM_XRES_LIBRARY: ' + str(error))
PYCHECK
. tests/test_wm_build.sh
prepare_test_wm "$RUN_DIR"
TEST_DISPLAY=${DESTROY_TEST_DISPLAY:-:172}
if DISPLAY=$TEST_DISPLAY xdpyinfo >/dev/null 2>&1; then echo 'Display already occupied' >&2;exit 1;fi
cc -std=c11 -Wall -Wextra -Wpedantic -Werror tests/destroyed_clients_test.c -o "$RUN_DIR/client" -lX11 -lXtst -ldl -lxcb
Xephyr "$TEST_DISPLAY" -sw-cursor -no-host-grab -screen 1280x900 -ac -noreset -nolisten tcp >"$RUN_DIR/server.log" 2>&1 & SERVER_PID=$!
export DISPLAY=$TEST_DISPLAY
n=0;until xdpyinfo >/dev/null 2>&1;do n=$((n+1));[ "$n" -lt 100 ] || exit 1;sleep .05;done
printf 'autostart.count=0\ntaskbar.launcher_count=0\ndesktop.count=4\n' >"$RUN_DIR/config"
ANTONIOWM_CONFIG="$RUN_DIR/config" ANTONIOWM_LOG_XERRORS=1 "$WM_BINARY" >"$RUN_DIR/wm.log" 2>&1 & WM_PID=$!
sleep .3
"$RUN_DIR/client" "${DESTROY_TEST_CYCLES:-3}" "${DESTROY_TEST_VARIANT:--1}" >"$RUN_DIR/client.log" 2>&1
cat "$RUN_DIR/client.log"
sleep .2
python3 tests/isolated_session.py --terminate "$WM_PID";wait "$WM_PID";WM_PID=
if grep -E 'X11 diagnostic|error X11|AddressSanitizer|runtime error:|LeakSanitizer' "$RUN_DIR/wm.log";then exit 1;fi
