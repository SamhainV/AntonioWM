#!/bin/sh
# Optional visual evidence with five real X11 programs and disposable content.
set -eu
cd "$(dirname "$0")/.."
: "${DISPLAY:?Set a host DISPLAY for nested Xephyr}"
RUN=$(mktemp -d)
SERVER= WM= CHILDREN=
OUT=${EVIDENCE_DIR:-tests/evidence/cards/apps}
mkdir -p "$OUT"
cleanup() {
    [ -z "$SERVER" ] || DISPLAY=:152 xdotool keyup Alt 2>/dev/null || true
    for pid in $CHILDREN; do kill "$pid" 2>/dev/null || true; done
    [ -z "$WM" ] || kill "$WM" 2>/dev/null || true
    [ -z "$SERVER" ] || kill "$SERVER" 2>/dev/null || true
    for pid in $CHILDREN "$WM" "$SERVER"; do [ -z "$pid" ] || wait "$pid" 2>/dev/null || true; done
    rm -rf "$RUN"
}
trap cleanup EXIT INT TERM
for command in Xephyr xdpyinfo xrandr xdotool xwd convert xterm xcalc xedit xfontsel xmessage; do
    command -v "$command" >/dev/null || { echo "Missing $command" >&2; exit 1; }
done
if DISPLAY=:152 xdpyinfo >/dev/null 2>&1; then echo ':152 already in use' >&2; exit 1; fi
cp "${WM_BINARY:-./antoniowm}" "$RUN/antoniowm"
Xephyr :152 -sw-cursor -no-host-grab -screen 1280x800 -ac -noreset -nolisten tcp >"$OUT/server.log" 2>&1 & SERVER=$!
i=0
until DISPLAY=:152 xdpyinfo >/dev/null 2>&1; do i=$((i+1)); [ "$i" -lt 100 ] || exit 1; sleep 0.05; done
printf 'taskbar.preview=false\ntaskbar.launcher_count=0\nautostart.count=0\n' >"$RUN/config"
DISPLAY=:152 ANTONIOWM_CONFIG="$RUN/config" ANTONIOWM_LOG_XERRORS=1 "$RUN/antoniowm" >"$OUT/wm.log" 2>&1 & WM=$!
sleep 0.3
printf 'AntonioWM thumbnail validation\n\nFive real X11 programs\nIndependent taskbar setting\nMRU selection deferred until Alt release\n' >"$RUN/notes.txt"
DISPLAY=:152 xterm -title 'Terminal - build output' -geometry 60x16+30+40 \
    -e sh -c 'printf "AntonioWM build check\n\n[OK] XComposite capture\n[OK] XRender aspect ratio\n[OK] MRU and keyboard\n"; exec sh' >"$RUN/terminal.log" 2>&1 & CHILDREN="$CHILDREN $!"
DISPLAY=:152 xcalc -title 'Calculator' -geometry 250x360+500+80 >"$RUN/calculator.log" 2>&1 & CHILDREN="$CHILDREN $!"
DISPLAY=:152 xedit -title 'Editor - test notes' -geometry 480x350+100+250 "$RUN/notes.txt" >"$RUN/editor.log" 2>&1 & CHILDREN="$CHILDREN $!"
DISPLAY=:152 xfontsel -title 'Font browser' -geometry 500x300+650+320 >"$RUN/font.log" 2>&1 & CHILDREN="$CHILDREN $!"
DISPLAY=:152 xmessage -title 'Checklist' -geometry 300x180+850+60 -buttons Close \
    'Capture real windows. Preserve focus. Confirm on Alt release.' >"$RUN/message.log" 2>&1 & CHILDREN="$CHILDREN $!"
sleep 1
DISPLAY=:152 xprop -root _NET_CLIENT_LIST >"$OUT/clients.log"
FOCUS=$(DISPLAY=:152 xdotool getactivewindow)
DISPLAY=:152 xdotool keydown Alt key Tab
sleep 0.5
[ "$(DISPLAY=:152 xdotool getactivewindow)" = "$FOCUS" ] || { echo 'Focus changed before release' >&2; exit 1; }
POPUP=$(DISPLAY=:152 xdotool search --name '^AntonioWM Alt-Tab$' | head -n 1)
DISPLAY=:152 xwd -id "$POPUP" -silent -out "$RUN/cards.xwd"
convert "$RUN/cards.xwd" "$OUT/five-applications.png"
DISPLAY=:152 xdotool keyup Alt
sleep 0.2
[ "$(DISPLAY=:152 xdotool getactivewindow)" != "$FOCUS" ] || { echo 'Release did not confirm selection' >&2; exit 1; }
echo 'PASS actual xterm, xcalc, xedit, xfontsel and xmessage; deferred focus and confirmation'
