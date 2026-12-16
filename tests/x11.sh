#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Use an isolated X server, D-Bus session and home. The module must already
# be installed or have its staging prefix in XDG_DATA_DIRS.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
for cmd in Xvfb xvfb-run xauth dbus-run-session xfce4-panel xfconf-query xfwm4 xdotool; do
    command -v "$cmd" >/dev/null || { echo "Missing $cmd" >&2; exit 1; }
done
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export HOME=$tmp XDG_CONFIG_HOME=$tmp/config XDG_CACHE_HOME=$tmp/cache
export XDG_DATA_HOME=$tmp/data XDG_RUNTIME_DIR=$tmp/run
export GDK_BACKEND=x11 XDG_SESSION_TYPE=x11 XDG_CURRENT_DESKTOP=XFCE XDG_MENU_PREFIX=xfce-
export GSETTINGS_BACKEND=memory NO_AT_BRIDGE=1 ALBA_PRIVATE_TEST=1
unset SESSION_MANAGER DBUS_SESSION_BUS_ADDRESS WAYLAND_DISPLAY XFCE_PANEL_CHANNEL_NAME
xml="$XDG_CONFIG_HOME/xfce4/xfconf/xfce-perchannel-xml"
mkdir -p "$xml" "$XDG_CONFIG_HOME/menus" "$XDG_DATA_HOME/applications" "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
cp "$here/panel.xml" "$xml/xfce4-panel.xml"
# Keep unrelated launchers out of the test, even if the host has a custom menu.
cat >"$XDG_CONFIG_HOME/menus/xfce-applications.menu" <<'XML'
<Menu>
  <Name>AlbaTest</Name>
  <DefaultAppDirs/>
  <Include><Filename>alba-integration.desktop</Filename></Include>
</Menu>
XML
cd "$tmp"
xvfb-run -a -s '-screen 0 1280x800x24 -nolisten tcp' dbus-run-session -- bash -euc '
    xfwm4 --compositor=off >wm.log 2>&1 &
    wm=$!
    sleep "${ALBA_WAIT:-1}"
    G_DEBUG=fatal-criticals xfce4-panel --disable-wm-check >panel.log 2>&1 &
    panel=$!
    finish() {
        kill "$panel" "$wm" 2>/dev/null || true
        wait "$panel" "$wm" 2>/dev/null || true
    }
    trap finish EXIT
    sleep "${ALBA_BOOT:-4}"
    if ! bash "$1/probe.sh"; then
        cat panel.log >&2
        exit 1
    fi
    if grep -E "CRITICAL|segmentation fault|assertion failed" panel.log; then exit 1; fi
    kill -0 "$panel"
' alba "$here"
