#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Vorthas
# Copies the binary built by build.sh to ~/bin/pf2tools/. Builds nothing:
# run ./build.sh first. Safe while the app is running (the new binary is
# moved into place; the running copy keeps the old one until it closes).
# Fonts come from the binary (fonts/free, or every font with the CMake
# option ..._EMBED_ALL_FONTS=ON), so only the binary is copied.
#
# The same script is in pf2monster and pf2scribe; only the two settings
# below differ (tools/renderingDrift.sh checks that).

app=pf2scribe
sources="src fonts CMakeLists.txt" # what the binary is built from

set -u
cd "$(dirname "$0")" || exit 1

built=build/$app
dest="$HOME/bin/pf2tools/$app"

if [ ! -x "$built" ]; then
    echo "install: $built not found; run ./build.sh first." >&2
    exit 1
fi

# A source newer than the binary: the build is out of date (or unfinished).
# shellcheck disable=SC2086 # $sources is a list
newer=$(find $sources -newer "$built" -type f -print -quit 2>/dev/null)
if [ -n "$newer" ]; then
    echo "install: $built is older than $newer; run ./build.sh first." >&2
    exit 1
fi

if [ -f "$dest" ] && cmp -s "$built" "$dest"; then
    echo "install: $dest is already this build."
    exit 0
fi

mkdir -p "$(dirname "$dest")" || exit 1
install -m 755 "$built" "$dest.new" && mv -f "$dest.new" "$dest" || exit 1
echo "install: copied $built to $dest"
