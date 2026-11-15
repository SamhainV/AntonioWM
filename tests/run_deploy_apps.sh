#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
if ! python3 tests/isolated_session.py --check-session; then
    exec python3 tests/isolated_session.py awm-deploy-apps. sh "$0" "$@"
fi
TEMP=$AWM_TEST_ROOT
: "${DEPLOY_TEST_BASE:?Set DEPLOY_TEST_BASE to the external test fixture directory}"
BASE=$(realpath -- "$DEPLOY_TEST_BASE")
[ -x "$BASE/real-apps-test" ] || { echo "Missing real-apps-test fixture" >&2; exit 1; }
: "${LUNA_BINARY:?Set LUNA_BINARY to the LunaExplorer test executable}"
XDO_TOOL=${XDO_TOOL:-xdotool}
SERVER= WM= APP=

trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP
. tests/test_wm_build.sh
prepare_test_wm "$TEMP"
if DISPLAY=:176 xdpyinfo >/dev/null 2>&1; then exit 1; fi
Xephyr :176 -sw-cursor -no-host-grab -screen 1600x1000 -ac -noreset -nolisten tcp >"$TEMP/server.log" 2>&1 & SERVER=$!
export DISPLAY=:176
n=0; until xdpyinfo >/dev/null 2>&1; do n=$((n+1)); [ "$n" -lt 100 ] || exit 1; sleep .05; done
printf 'autostart.count=0\ntaskbar.launcher_count=0\n' >"$TEMP/wm-config"
ANTONIOWM_CONFIG="$TEMP/wm-config" "$WM_BINARY" >"$TEMP/wm.log" 2>&1 & WM=$!
mkdir -p "$TEMP/config" "$TEMP/cache" "$TEMP/data" "$TEMP/runtime" "$TEMP/folder"
chmod 700 "$TEMP/runtime"
export XDG_CONFIG_HOME="$TEMP/config" XDG_CACHE_HOME="$TEMP/cache" XDG_DATA_HOME="$TEMP/data" XDG_RUNTIME_DIR="$TEMP/runtime"
export GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GTK_USE_PORTAL=0 GDK_BACKEND=x11
printf 'Temporary test document.\n' >"$TEMP/document.txt"
gedit --standalone "$TEMP/document.txt" >"$TEMP/gedit.log" 2>&1 & APP=$!
sleep 1
WINDOW=$(DISPLAY=:176 "$XDO_TOOL" search --onlyvisible --class gedit | head -1)
"$BASE/real-apps-test" --window "$WINDOW" gedit
"$BASE/real-apps-test" --close "$WINDOW"
wait "$APP"; APP=
QT_QPA_PLATFORM=xcb "$LUNA_BINARY" "$TEMP/folder" >"$TEMP/luna.log" 2>&1 & APP=$!
sleep 1
WINDOW=$(DISPLAY=:176 "$XDO_TOOL" search --onlyvisible --pid "$APP" | tail -1)
"$BASE/real-apps-test" --window "$WINDOW" luna
"$BASE/real-apps-test" --close "$WINDOW"
wait "$APP"; APP=
sleep .3
