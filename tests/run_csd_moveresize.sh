#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
RUN_DIR=$(mktemp -d /tmp/awm-csd-test.XXXXXX)
SERVER_PID= WM_PID= APP_PID=
cleanup() {
    for pid in "$APP_PID" "$WM_PID" "$SERVER_PID"; do
        [ -z "$pid" ] || kill "$pid" 2>/dev/null || true
    done
    for pid in "$APP_PID" "$WM_PID" "$SERVER_PID"; do
        [ -z "$pid" ] || wait "$pid" 2>/dev/null || true
    done
    echo "Evidence: $RUN_DIR"
}
trap cleanup EXIT INT TERM
TEST_DISPLAY=${CSD_TEST_DISPLAY:-:173}
if DISPLAY=$TEST_DISPLAY xdpyinfo >/dev/null 2>&1; then echo 'Display already in use' >&2; exit 1; fi
cc -std=c11 -Wall -Wextra -Wpedantic -Werror tests/csd_moveresize_test.c -o "$RUN_DIR/client" -lX11 -lXtst
Xephyr "$TEST_DISPLAY" -sw-cursor -no-host-grab -screen 1280x900 -ac -noreset -nolisten tcp >"$RUN_DIR/server.log" 2>&1 &
SERVER_PID=$!
export DISPLAY=$TEST_DISPLAY
export GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix
export GTK_USE_PORTAL=0
n=0
until xdpyinfo >/dev/null 2>&1; do n=$((n+1)); [ "$n" -lt 100 ] || exit 1; sleep .05; done
printf 'autostart.count=0\ntaskbar.launcher_count=0\ndesktop.count=4\n' >"$RUN_DIR/config"
ANTONIOWM_CONFIG="$RUN_DIR/config" ANTONIOWM_LOG_XERRORS=1 "${WM_BINARY:-./antoniowm}" >"$RUN_DIR/wm.log" 2>&1 &
WM_PID=$!
sleep .3
if [ "${CSD_REAL_ONLY:-0}" != 1 ]; then "$RUN_DIR/client" >"$RUN_DIR/protocol.log" 2>&1; cat "$RUN_DIR/protocol.log"; fi
mkdir -p "$RUN_DIR/home" "$RUN_DIR/config-home" "$RUN_DIR/cache" "$RUN_DIR/data" "$RUN_DIR/runtime"
chmod 700 "$RUN_DIR/runtime"
printf 'Temporary AntonioWM CSD test.\n' >"$RUN_DIR/document.txt"
# A private D-Bus prevents forwarding to an editor in the real desktop.
env HOME="$RUN_DIR/home" XDG_CONFIG_HOME="$RUN_DIR/config-home" XDG_CACHE_HOME="$RUN_DIR/cache" \
    XDG_DATA_HOME="$RUN_DIR/data" XDG_RUNTIME_DIR="$RUN_DIR/runtime" GDK_BACKEND=x11 \
    dbus-run-session -- gedit --standalone "$RUN_DIR/document.txt" >"$RUN_DIR/gedit.log" 2>&1 &
APP_PID=$!
sleep 1
xprop -root _NET_SUPPORTED _NET_CLIENT_LIST >"$RUN_DIR/root-properties.log"
xwininfo -root -tree >"$RUN_DIR/tree.log"
"$RUN_DIR/client" gedit >"$RUN_DIR/gedit-test.log" 2>&1
cat "$RUN_DIR/gedit-test.log"
WINDOW=$(sed -n 's/^APP window=\([^ ]*\).*/\1/p' "$RUN_DIR/gedit-test.log")
xprop -id "$WINDOW" _MOTIF_WM_HINTS _GTK_FRAME_EXTENTS _NET_FRAME_EXTENTS WM_CLASS WM_STATE >"$RUN_DIR/gedit-properties.log"
printf '%s\n' "$WINDOW" >>"$RUN_DIR/closed-windows"
"$RUN_DIR/client" --close "$WINDOW"
wait "$APP_PID"; APP_PID=
if [ "${CSD_GEDIT_ONLY:-0}" = 1 ]; then :;
elif pkg-config --exists gtk+-3.0; then
    cc -Wno-deprecated-declarations tests/csd_gtk_client.c -o "$RUN_DIR/gtk-client" $(pkg-config --cflags --libs gtk+-3.0)
    HOME="$RUN_DIR/home" XDG_CONFIG_HOME="$RUN_DIR/config-home" XDG_RUNTIME_DIR="$RUN_DIR/runtime" GDK_BACKEND=x11 \
        dbus-run-session -- "$RUN_DIR/gtk-client" >"$RUN_DIR/gtk.log" 2>&1 &
    APP_PID=$!
    "$RUN_DIR/client" awm-csd-gtk >"$RUN_DIR/gtk-test.log" 2>&1
    cat "$RUN_DIR/gtk-test.log"
    WINDOW=$(sed -n 's/^APP window=\([^ ]*\).*/\1/p' "$RUN_DIR/gtk-test.log")
    printf '%s\n' "$WINDOW" >>"$RUN_DIR/closed-windows"
    "$RUN_DIR/client" --close "$WINDOW"
    wait "$APP_PID"; APP_PID=
else echo 'SKIP GTK fixture: gtk+-3.0 development files missing'; fi
if [ "${CSD_GEDIT_ONLY:-0}" = 1 ]; then :;
elif pkg-config --exists Qt6Widgets; then
    c++ tests/csd_qt_client.cpp -o "$RUN_DIR/awm-csd-qt" $(pkg-config --cflags --libs Qt6Widgets)
    HOME="$RUN_DIR/home" XDG_CONFIG_HOME="$RUN_DIR/config-home" XDG_RUNTIME_DIR="$RUN_DIR/runtime" QT_QPA_PLATFORM=xcb \
        "$RUN_DIR/awm-csd-qt" >"$RUN_DIR/qt.log" 2>&1 &
    APP_PID=$!
    "$RUN_DIR/client" awm-csd-qt >"$RUN_DIR/qt-test.log" 2>&1
    cat "$RUN_DIR/qt-test.log"
    WINDOW=$(sed -n 's/^APP window=\([^ ]*\).*/\1/p' "$RUN_DIR/qt-test.log")
    printf '%s\n' "$WINDOW" >>"$RUN_DIR/closed-windows"
    "$RUN_DIR/client" --close "$WINDOW"
    wait "$APP_PID"; APP_PID=
else echo 'SKIP Qt fixture: Qt6Widgets development files missing'; fi
sleep .3
kill "$WM_PID"; wait "$WM_PID"; WM_PID=
# Report the existing recoverable property-read/close race explicitly. Accept
# only GetProperty/BadWindow for an XID that this test has requested to close.
if grep -E 'error X11|AddressSanitizer|runtime error:' "$RUN_DIR/wm.log"; then exit 1; fi
awk '
    NR == FNR { closed[$1] = 1; next }
    /X11 diagnostic/ {
        xid = $NF; sub(/^resource=/, "", xid);
        if ($0 ~ /BadWindow .* request=20 / && closed[xid]) {
            print "KNOWN teardown diagnostic: " $0;
        } else { print; failed = 1 }
    }
    END { exit failed }
' "$RUN_DIR/closed-windows" "$RUN_DIR/wm.log"
