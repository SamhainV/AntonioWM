#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export HOME=$tmp XDG_CONFIG_HOME=$tmp/.config XDG_DATA_HOME=$tmp/.local/share
export XDG_RUNTIME_DIR=$tmp DBUS_SESSION_BUS_ADDRESS=disabled: AWM_PRIVATE_TEST=1
export ANTONIOWM_LOG_XERRORS=1
unset ANTONIOWM_CONFIG XDG_SESSION_ID ANTONIOWM_SYSTEM_APPLICATIONS_DIR ANTONIOWM_USER_APPLICATIONS_DIR
xvfb-run -a -s '-screen 0 1600x960x24 -nolisten tcp' python3 tests/popup_x11.py "$@"
