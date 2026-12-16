#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -eu
# For the private panel instance in tests/x11.sh only.
: "${ALBA_PRIVATE_TEST:?Use tests/x11.sh}"
test "$(xfconf-query -c xfce4-panel -p /plugins/plugin-1)" = albamenu
wait_ui=${ALBA_WAIT:-1}
pause() { sleep "$wait_ui"; }
wait_for_id() {
    for _ in {1..30}; do
        if xfconf-query -c xfce4-panel -p "/plugins/plugin-1/$1" 2>/dev/null | grep -Fx alba-integration.desktop; then
            return
        fi
        sleep .25
    done
    echo "Timed out waiting for $1" >&2
    return 1
}
wait_visible() {
    for _ in {1..60}; do
        if xdotool search --onlyvisible --name '^(Alba Menu|Menú Alba)$' >/dev/null 2>&1; then
            pause
            return
        fi
        sleep .25
    done
    echo 'Alba did not appear' >&2
    return 1
}
desktop="$XDG_DATA_HOME/applications/alba-integration.desktop"
mkdir -p "$XDG_DATA_HOME/applications"
result="$HOME/alba-launched"
trap 'rm -f "$desktop" "$result"' EXIT
printf '[Desktop Entry]\nType=Application\nName=AlbaPruebaúnica\nIcon=utilities-terminal\nExec=/bin/touch "%s"\nCategories=Utility;\n' "$result" >"$desktop"
pause
xfce4-panel --plugin-event=albamenu:popup
wait_visible
# First keystrokes must reach the search field without a click or Ctrl+F.
xdotool type --delay 180 albapruebaunica
pause
xdotool key --delay 150 ctrl+d
pause
wait_for_id favorites
test "$(xfconf-query -c xfce4-panel -p /plugins/plugin-1/render-profile)" = 0
echo 'PASS Garcon + Ctrl+D'
xdotool key Return
pause
wait_for_id recent
test -f "$result"
echo 'PASS Launch + history'
xfconf-query -c xfce4-panel -p /plugins/plugin-1/remember -n -t bool -s false
pause
if xfconf-query -c xfce4-panel -p /plugins/plugin-1/recent >/dev/null 2>&1; then
    echo 'History was not cleared' >&2
    exit 1
fi
echo 'PASS Privacy'
# Check keyboard selection and launch in the optional icon view. The private
# catalog contains only the harmless launcher created above.
rm -f "$result"
xfconf-query -c xfce4-panel -p /plugins/plugin-1/grid -n -t bool -s true
xfconf-query -c xfce4-panel -p /plugins/plugin-1/start -n -t int -s 1
xfconf-query -c xfce4-panel -p /plugins/plugin-1/side -n -t int -s 2
xfconf-query -c xfce4-panel -p /plugins/plugin-1/search-bottom -n -t bool -s true
xfconf-query -c xfce4-panel -p /plugins/plugin-1/components -n -t string \
    -s 'avatar=top-left,user=top-center,session=top-right,settings=search-left,home-folder=search-left,preferences=search-right,lock=search-right'
pause
xfce4-panel --plugin-event=albamenu:popup
wait_visible
xdotool key Down
pause
xdotool key Return
pause
test -f "$result"
if xfconf-query -c xfce4-panel -p /plugins/plugin-1/recent >/dev/null 2>&1; then
    echo 'Launch recorded despite disabled history' >&2
    exit 1
fi
echo 'PASS Grid + keyboard + disabled history'
# Switch the live instance and launch the same favorite from Home with
# both renderers. The only .desktop file in this fixture runs touch.
for profile in 1 0; do
    rm -f "$result"
    xfconf-query -c xfce4-panel -p /plugins/plugin-1/render-profile -s "$profile"
    pause
    xfce4-panel --plugin-event=albamenu:popup
    wait_visible
    xdotool key --delay 120 ctrl+1
    pause
    xdotool key Down
    pause
    xdotool key Return
    pause
    test -f "$result"
done
echo 'PASS Live profile switch + Home favorites'
# The lower entry must still receive the first keystrokes between buttons.
rm -f "$result"
xfce4-panel --plugin-event=albamenu:popup
wait_visible
xdotool type --delay 180 albapruebaunica
pause
xdotool key Return
pause
test -f "$result"
echo 'PASS Bottom search + custom components'
# Refresh an already visited source while the window is open. Exercise the
# return from a temporary search and the keyboard path on the reused grid.
rm -f "$result"
xfce4-panel --plugin-event=albamenu:popup
wait_visible
xdotool key ctrl+1
pause
xdotool key ctrl+2
pause
sed 's/^Name=.*/Name=AlbaRenombrada/' "$desktop" >"$desktop.tmp"
mv "$desktop.tmp" "$desktop"
pause
xdotool type --delay 100 albarenombrada
pause
xdotool key Return
pause
test -f "$result"
echo 'PASS Live launcher rename after grid reuse'
rm -f "$desktop" "$result"
pause
xfce4-panel --plugin-event=albamenu:popup
wait_visible
xdotool key --delay 120 ctrl+f
pause
xdotool type --delay 180 albarenombrada
pause
xdotool key Return
pause
test ! -e "$result"
wait_visible
xdotool key Escape
pause
xdotool key Escape
pause
echo 'PASS No launch after removal'
