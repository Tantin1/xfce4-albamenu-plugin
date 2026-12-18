#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Check a working tree after applying a patch and installing it:
#   1. a clean build in a temporary folder, with warnings as errors;
#   2. the unit tests of that build;
#   3. that the module exports only the panel entry point;
#   4. the Spanish catalog;
#   5. that build/ is up to date and installed, and not mixed with a package;
#   6. that the running panel uses the installed module.
# With --x11 it also runs tests/x11.sh against the installed module.
# The project's build/ is only read, never configured or built.
# Usage: tests/check.sh [--x11]
set -uo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
x11=false
[ "${1:-}" = "--x11" ] && x11=true
failed=0
ok()   { printf '  \033[32mOK\033[0m     %s\n' "$*"; }
warn() { printf '  \033[33mAVISO\033[0m  %s\n' "$*"; }
bad()  { printf '  \033[31mFALLA\033[0m  %s\n' "$*"; failed=1; }
step() { printf '\n%s\n' "$*"; }

tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT

step "Repositorio"
if git -C "$root" rev-parse >/dev/null 2>&1; then
    if head=$(git -C "$root" log -1 --format='%h %s' 2>/dev/null); then
        ok "último commit: $head"
    else
        warn "el repositorio todavía no tiene commits"
    fi
    changed=$(git -C "$root" status --porcelain | wc -l)
    if [ "$changed" -gt 0 ]; then
        warn "$changed archivos con cambios sin commit (normal antes del commit de la tanda)"
    fi
else
    warn "no es un repositorio git"
fi
leftovers=$(find "$root" -path "$root/build" -prune -o \( -name '*.orig' -o -name '*.rej' \) -print)
if [ -n "$leftovers" ]; then
    bad "restos de patch (revisá si algún bloque no se aplicó):"
    printf '         %s\n' $leftovers
else
    ok "sin archivos .orig ni .rej"
fi

step "Compilación limpia (avisos como errores)"
if meson setup "$tmp/build" "$root" --buildtype=debugoptimized -Dwerror=true \
        >"$tmp/setup.log" 2>&1 && meson compile -C "$tmp/build" >"$tmp/compile.log" 2>&1; then
    ok "compila sin avisos"
else
    bad "no compila; últimas líneas:"
    tail -n 15 "$tmp/setup.log" "$tmp/compile.log" 2>/dev/null | sed 's/^/         /'
fi

step "Pruebas unitarias"
if [ -f "$tmp/build/build.ninja" ]; then
    if meson test -C "$tmp/build" --print-errorlogs >"$tmp/test.log" 2>&1; then
        ok "$(grep -E '^Ok:' "$tmp/test.log" | tr -s ' ') $(grep -E '^Skipped:' "$tmp/test.log" | tr -s ' ')"
    else
        bad "fallan pruebas:"
        grep -E '^ *[0-9]+/[0-9]+ ' "$tmp/test.log" | grep -v ' OK ' | sed 's/^/         /'
    fi
fi

step "Símbolos exportados"
module="$tmp/build/libalbamenu.so"
if [ -f "$module" ]; then
    exported=$(nm -D --defined-only "$module" | awk '{print $3}' | grep -v '^xfce_panel_module_')
    if [ -z "$exported" ]; then
        ok "solo el punto de entrada del panel"
    else
        bad "exporta además: $(echo $exported)"
    fi
fi

step "Traducción"
if command -v msgfmt >/dev/null; then
    if stats=$(msgfmt -c --statistics -o /dev/null "$root/po/es.po" 2>&1); then
        case $stats in
            *untranslated*|*fuzzy*) warn "es.po: $stats" ;;
            *) ok "es.po: $stats" ;;
        esac
    else
        bad "es.po no es válido: $stats"
    fi
else
    warn "falta msgfmt (gettext); no se revisa es.po"
fi

step "Instalación"
libdir=$(pkg-config --variable=libdir libxfce4panel-2.0 2>/dev/null || echo /usr/lib)
installed="$libdir/xfce4/panel/plugins/libalbamenu.so"
if [ ! -f "$installed" ]; then
    bad "no hay módulo instalado en $installed"
elif [ ! -f "$root/build/libalbamenu.so" ]; then
    warn "no existe build/libalbamenu.so para comparar"
else
    if ninja -C "$root/build" -n 2>/dev/null | grep -q '^\['; then
        warn "build/ está desactualizado: falta meson compile -C build"
    fi
    if cmp -s "$installed" "$root/build/libalbamenu.so"; then
        ok "el módulo instalado es el de build/"
    else
        bad "el módulo instalado no es el de build/: falta sudo meson install -C build --no-rebuild"
    fi
    if command -v pacman >/dev/null && owner=$(pacman -Qqo "$installed" 2>/dev/null); then
        warn "lo instaló el paquete $owner; no mezclar con meson install (ver contexto)"
    fi
fi

step "Panel en ejecución"
pids=$(pgrep -f 'wrapper-2[.]0.*libalbamenu' || true)
if [ -z "$pids" ]; then
    warn "no hay ningún Menú Alba cargado en el panel ahora"
else
    for pid in $pids; do
        if grep -q 'libalbamenu.so (deleted)' "/proc/$pid/maps" 2>/dev/null; then
            bad "el panel usa una copia anterior (proceso $pid): falta xfce4-panel -r"
        else
            ok "el panel usa el módulo instalado (proceso $pid)"
        fi
    done
fi

if $x11; then
    step "Prueba con panel aislado (tests/x11.sh)"
    if bash "$root/tests/x11.sh" >"$tmp/x11.log" 2>&1; then
        ok "$(grep -c '^PASS' "$tmp/x11.log") comprobaciones"
    else
        bad "tests/x11.sh falló; últimas líneas:"
        grep -E '^PASS' "$tmp/x11.log" | sed 's/^/         /'
        tail -n 8 "$tmp/x11.log" | sed 's/^/         /'
    fi
fi

echo
if [ "$failed" = 0 ]; then
    printf '\033[32mTodo en orden.\033[0m\n'
else
    printf '\033[31mHay fallas: revisá las líneas marcadas.\033[0m\n'
fi
exit "$failed"
