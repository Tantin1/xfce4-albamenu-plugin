#!/bin/sh
# Prints the version of the packages built from this checkout, as two lines
# for $GITHUB_OUTPUT:
#   base=0.2.0             from meson.build
#   snapshot=12.g0e978e8   commits since the last v* tag and the short hash;
#                          empty when HEAD is the tag v<base> (a release).
# Each package format adds the snapshot its own way, always sorting after the
# base version: 0.2.0+git12.g0e978e8 (deb), 0.2.0^git12.g0e978e8 (rpm),
# 0.2.0.r12.g0e978e8 (Arch).
set -eu
cd "$(dirname "$0")/.."
base=$(sed -n "s/^project(.*version: *'\([^']*\)'.*/\1/p" meson.build)
[ -n "$base" ] || { echo "version.sh: no version in meson.build" >&2; exit 1; }
snapshot=
if ! git describe --exact-match --tags --match "v$base" HEAD >/dev/null 2>&1; then
    last=$(git describe --tags --abbrev=0 --match 'v*' 2>/dev/null || true)
    count=$(git rev-list --count ${last:+"$last"..}HEAD)
    snapshot="$count.g$(git rev-parse --short=7 HEAD)"
fi
echo "base=$base"
echo "snapshot=$snapshot"
