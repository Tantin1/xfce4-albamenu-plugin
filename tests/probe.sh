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
wait_no_id() {
    for _ in {1..30}; do
        if ! xfconf-query -c xfce4-panel -p "/plugins/plugin-1/$1" 2>/dev/null | grep -Fxq alba-integration.desktop; then
            return
        fi
        sleep .25
    done
    echo "Timed out waiting for $1 without the entry" >&2
    return 1
}
visible() {
    xdotool search --onlyvisible --name '^(Alba Menu|Menú Alba)$' >/dev/null 2>&1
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
# Context menu from the keyboard: the Menu key opens it for the selected
# result while the search keeps the focus, and Escape closes only the menu.
# Its first entry removes the favorite added above, then adds it again.
xfce4-panel --plugin-event=albamenu:popup
wait_visible
xdotool type --delay 180 albapruebaunica
pause
xdotool key Menu
pause
xdotool key Escape
pause
visible
xdotool key Menu
pause
xdotool key Return
pause
wait_no_id favorites
visible
xdotool key Menu
pause
xdotool key Return
pause
wait_for_id favorites
xdotool key Escape Escape
pause
echo 'PASS Context menu'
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
# Right column: an XDG folder opens with the default file manager, here the
# recording stand-in from x11.sh. The search is still at the bottom and the
# other components take their traditional places, so the column holds only
# Downloads, at the top right of the application area.
opened="$HOME/alba-opened"
rm -f "$opened"
xfconf-query -c xfce4-panel -p /plugins/plugin-1/show-downloads -n -t bool -s true
xfconf-query -c xfce4-panel -p /plugins/plugin-1/components -n -t string -s 'downloads=column'
pause
xfce4-panel --plugin-event=albamenu:popup
wait_visible
eval "$(xdotool search --onlyvisible --name '^(Alba Menu|Menú Alba)$' getwindowgeometry --shell)"
xdotool mousemove $((X + WIDTH - 60)) $((Y + 36)) click 1
for _ in {1..40}; do [ -s "$opened" ] && break; sleep .25; done
grep -Eq 'Descargas( |%20)de( |%20)prueba' "$opened"
echo 'PASS Right column + XDG folder'
# Recent files: the column shows them on the left, and Down and Return from
# the search open the first with its default application, the stand-in again.
# The Home/All button now sits below the list.
rm -f "$opened"
xfconf-query -c xfce4-panel -p /plugins/plugin-1/show-downloads -s false
xfconf-query -c xfce4-panel -p /plugins/plugin-1/show-recent-files -n -t bool -s true
xfconf-query -c xfce4-panel -p /plugins/plugin-1/switch-bottom -n -t bool -s true
xfconf-query -c xfce4-panel -p /plugins/plugin-1/components -s 'recent-files=column'
pause
xfce4-panel --plugin-event=albamenu:popup
wait_visible
eval "$(xdotool search --onlyvisible --name '^(Alba Menu|Menú Alba)$' getwindowgeometry --shell)"
xdotool mousemove $((X + WIDTH - 60)) $((Y + 36)) click 1
pause
xdotool key Down
pause
xdotool key Return
for _ in {1..40}; do [ -s "$opened" ] && break; sleep .25; done
grep -q 'alba-reciente.txt' "$opened"
echo 'PASS Recent files + bottom switch'
# Keyboard across zones. Right from the search enters the column; Up and
# Down stay within it (Downloads, then Recent files, which is the last);
# Return uses the item. The catalog is empty by now, so there is no content
# to stop at, and Tab from the search goes to the column, which remembers
# its last item.
rm -f "$opened"
xfconf-query -c xfce4-panel -p /plugins/plugin-1/show-downloads -s true
xfconf-query -c xfce4-panel -p /plugins/plugin-1/components -s 'downloads=column,recent-files=column'
pause
xfce4-panel --plugin-event=albamenu:popup
wait_visible
xdotool key Right
pause
xdotool key Down Down
pause
xdotool key Up Up
pause
xdotool key Return
for _ in {1..40}; do [ -s "$opened" ] && break; sleep .25; done
grep -Eq 'Descargas( |%20)de( |%20)prueba' "$opened"
rm -f "$opened"
xfce4-panel --plugin-event=albamenu:popup
wait_visible
xdotool key Tab
pause
xdotool key Return
for _ in {1..40}; do [ -s "$opened" ] && break; sleep .25; done
grep -Eq 'Descargas( |%20)de( |%20)prueba' "$opened"
echo 'PASS Keyboard across zones'
