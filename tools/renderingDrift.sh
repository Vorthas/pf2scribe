#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Vorthas
#
# Compares the code this project shares with its sister app (src/Rendering/,
# the RenderTests files copied with it, the preview widget, the file dialog
# with favorite folders (and its test) and the
# appearance code) against the sister's copy, and
# lists every difference that isn't recorded. A deliberate difference
# (pf2monster's theme presets and fit-to-width preview, pf2scribe's Find in
# the preview's menu, a sync left pending) is recorded in
# tools/renderingDrift/<path>.diff (local, git-ignored): the differing
# lines, "<" this project's
# and ">" the sister's, without line numbers, so edits made to both copies
# elsewhere in the file leave the record valid.
#
#   tools/renderingDrift.sh                   list unrecorded differences
#   tools/renderingDrift.sh -v                ... and show them (diff)
#   tools/renderingDrift.sh --accept FILE...  record FILE's difference as it
#                                             is now (none: drop the record)
#
# Exit status: 0 the copies match apart from recorded differences; 1 they
# don't, or a record is out of date; 3 the sister project isn't next to
# this one (nothing compared). tools/check.sh runs it and warns on 1.
#
# The same script is in both projects; only the two lines below differ.

sister=../PF2eMonsterBuilderNative
sisterName=pf2monster

set -u
cd "$(dirname "$0")/.." || exit 3
records=tools/renderingDrift
# Files only one of the two apps has.
appSpecific=" src/Rendering/PdfOutline.cpp src/Rendering/PdfOutline.h src/Rendering/Statblock.cpp src/Rendering/Statblock.h "
# Copied files outside src/Rendering.
sharedOther="install.sh src/Appearance.cpp src/Appearance.h src/Widgets/FavoritesFileDialog.cpp src/Widgets/FavoritesFileDialog.h src/Widgets/PreviewWidget.cpp src/Widgets/PreviewWidget.h"
sharedTests="tests/WidgetTests/FavoritesFileDialogTests.cpp tests/RenderTests/BoxStyleTests.cpp tests/RenderTests/PageOutputTests.cpp tests/RenderTests/RenderSchedulerTests.cpp tests/RenderTests/RenderTestHelpers.h tests/RenderTests/TraitRowTests.cpp"

if [ ! -d "$sister/src/Rendering" ]; then
    echo "renderingDrift: no $sisterName at $sister; nothing compared."
    exit 3
fi

# "N line(s)" for the lines of $1.
count() {
    local n
    n=$(printf '%s\n' "$1" | wc -l)
    [ "$n" -eq 1 ] && echo "1 line" || echo "$n lines"
}

# The differing lines of $1, without diff's line numbers.
differences() {
    diff -- "$1" "$sister/$1" | grep -E '^[<>]'
}

if [ "${1:-}" = "--accept" ]; then
    shift
    for f in "$@"; do
        if [ ! -f "$f" ] || [ ! -f "$sister/$f" ]; then
            echo "renderingDrift: $f isn't in both projects." >&2
            exit 1
        fi
        d=$(differences "$f")
        if [ -z "$d" ]; then
            rm -f "$records/$f.diff"
            echo "renderingDrift: $f matches $sisterName's; no record kept."
        else
            mkdir -p "$(dirname "$records/$f.diff")"
            printf '%s\n' "$d" > "$records/$f.diff"
            echo "renderingDrift: recorded $(count "$d") of $f."
        fi
    done
    exit 0
fi
verbose=false
[ "${1:-}" = "-v" ] && verbose=true

files=$( { (ls src/Rendering; ls "$sister/src/Rendering") | sed 's#^#src/Rendering/#'; \
           printf '%s\n' $sharedOther $sharedTests; } | sort -u)
problems=0
for f in $files; do
    case "$appSpecific" in
        *" $f "*) continue ;;
    esac
    if [ ! -f "$f" ] || [ ! -f "$sister/$f" ]; then
        where=$([ -f "$f" ] && echo "only here" || echo "only in $sisterName")
        echo "renderingDrift: $f is $where (copy it, or add it to appSpecific in both scripts)."
        problems=$((problems + 1))
        continue
    fi
    d=$(differences "$f")
    recorded=$(cat "$records/$f.diff" 2>/dev/null)
    if [ "$d" = "$recorded" ]; then
        continue
    fi
    problems=$((problems + 1))
    if [ -z "$d" ]; then
        echo "renderingDrift: $f matches $sisterName's now; drop its record with --accept $f."
        continue
    fi
    note=""
    [ -n "$recorded" ] && note=", not as recorded"
    echo "renderingDrift: $f differs from $sisterName's ($(count "$d")$note)."
    if $verbose; then
        diff -- "$f" "$sister/$f" | sed 's/^/    /'
    fi
done

if [ $problems -gt 0 ]; then
    $verbose || echo "renderingDrift: sync them, or record a deliberate difference with --accept FILE (-v shows them)."
    exit 1
fi
exit 0
