#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
: "${DISPLAY:?Set DISPLAY to the host for nested Xephyr}"
if ! python3 tests/isolated_session.py --check-session; then
    exec python3 tests/isolated_session.py awm-session-test. sh "$0" "$@"
fi
TEST_TMP=$AWM_TEST_ROOT
WM_PID= SERVER_PID=
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP
. tests/test_wm_build.sh
prepare_test_wm "$TEST_TMP"
TEST_DISPLAY=${INTEGRATION_TEST_DISPLAY:-:96}
export INTEGRATION_TEST_DISPLAY=$TEST_DISPLAY
if DISPLAY=$TEST_DISPLAY xdpyinfo >/dev/null 2>&1; then echo "$TEST_DISPLAY already in use" >&2; exit 1; fi
cc -D_POSIX_C_SOURCE=200809L -Iinclude -I. $(pkg-config --cflags xft) \
    -std=c11 -Wall -Wextra -Wpedantic -Werror ${TEST_SANITIZERS:-} \
    tests/x11_integration.c src/icon.c -o "$TEST_TMP/integration" -lX11 -lXtst -lXft -lz -ldl
EVIDENCE_DIR=${EVIDENCE_DIR:-$TEST_TMP/evidence}
mkdir -p "$EVIDENCE_DIR"
INTEGRATION_EVIDENCE=$(CDPATH= cd -- "$EVIDENCE_DIR" && pwd)
export INTEGRATION_EVIDENCE
Xephyr "$TEST_DISPLAY" -sw-cursor -no-host-grab -screen 1280x800 -ac -noreset -nolisten tcp >"$EVIDENCE_DIR/integration-server.log" 2>&1 &
SERVER_PID=$!
i=0
until DISPLAY=$TEST_DISPLAY xdpyinfo >/dev/null 2>&1; do
    i=$((i+1)); [ "$i" -lt 100 ] || exit 1; sleep 0.05
done
mkdir -p "$TEST_TMP/applications-system" "$TEST_TMP/applications-user"
export ANTONIOWM_SYSTEM_APPLICATIONS_DIR="$TEST_TMP/applications-system"
export ANTONIOWM_USER_APPLICATIONS_DIR="$TEST_TMP/applications-user"
printf 'autostart.count=0\ndesktop.count=4\ntaskbar.launcher_count=0\ntaskbar.preview_delay=180\n' >"$TEST_TMP/config"
DISPLAY=$TEST_DISPLAY ANTONIOWM_CONFIG="$TEST_TMP/config" ANTONIOWM_LOG_XERRORS=1 \
    "$WM_BINARY" >"$EVIDENCE_DIR/integration-wm.log" 2>&1 &
WM_PID=$!
DISPLAY=$TEST_DISPLAY "$TEST_TMP/integration" "$TEST_TMP/config"
python3 tests/isolated_session.py --terminate "$WM_PID"; wait "$WM_PID"; WM_PID=
if grep -E 'X11 diagnostic|error X11|AddressSanitizer|runtime error:|LeakSanitizer' "$EVIDENCE_DIR/integration-wm.log"; then exit 1; fi
for name in icons preview desktops6 desktops16; do
    convert "$INTEGRATION_EVIDENCE/$name.ppm" "$INTEGRATION_EVIDENCE/$name.png"
done
