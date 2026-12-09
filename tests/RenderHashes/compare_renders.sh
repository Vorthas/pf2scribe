#!/bin/bash
# Compares every rendered page of the samples between a git commit and the
# working tree: run before committing a change to the renderer, to see
# exactly which pages it moved (or prove it moved none).
#
#   tests/RenderHashes/compare_renders.sh [COMMIT]     (default: HEAD)
#
# Builds RenderHashes against the commit's src/Rendering and against the
# working tree's, renders frozen copies of every samples/*.md (with the
# images beside them) in each theme, with and without compact spacing, and
# lists the pages that differ. Exit status 0 when none do. Everything goes
# into a new folder under $TMPDIR (or /tmp), left there for a closer look.
set -euo pipefail

root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
ref=${1:-HEAD}
git -C "$root" rev-parse --verify --quiet "$ref^{commit}" >/dev/null || {
    echo "Not a commit: $ref" >&2
    exit 2
}
work=$(mktemp -d "${TMPDIR:-/tmp}/pf2scribe-compare-XXXXXX")
echo "Comparing $ref with the working tree in $work"

# Frozen copies of the documents (they may be edited while this runs), with
# everything else in samples/ linked beside them for their images.
mkdir -p "$work/docs"
for entry in "$root"/samples/*; do
    case "$entry" in
        *.md) cp "$entry" "$work/docs/" ;;
        *) ln -s "$entry" "$work/docs/" ;;
    esac
done
docs=("$work"/docs/*.md)

# One build of RenderHashes per source tree.
mkdir -p "$work/base-src"
git -C "$root" archive "$ref" src | tar -x -C "$work/base-src"
cat > "$work/CMakeLists.txt" <<CMAKE
cmake_minimum_required(VERSION 3.21)
project(RenderHashesCompare LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(Fontconfig)
file(GLOB_RECURSE SRC \${SRCDIR}/Rendering/*.cpp \${SRCDIR}/Rendering/*.h)
add_executable(RenderHashes "$root/tests/RenderHashes/RenderHashes.cpp" \${SRC})
target_include_directories(RenderHashes PRIVATE \${SRCDIR})
target_link_libraries(RenderHashes Qt6::Widgets)
if(Fontconfig_FOUND)
    target_link_libraries(RenderHashes Fontconfig::Fontconfig)
    target_compile_definitions(RenderHashes PRIVATE SCRIBE_HAVE_FONTCONFIG)
endif()
CMAKE
for side in base current; do
    src="$work/base-src/src"
    [ "$side" = current ] && src="$root/src"
    echo "Building $side..."
    cmake -S "$work" -B "$work/build-$side" -DCMAKE_BUILD_TYPE=Release -DSRCDIR="$src" >/dev/null
    cmake --build "$work/build-$side" -j"$(nproc)" >"$work/build-$side.log" 2>&1 || {
        echo "Build failed: see $work/build-$side.log" >&2
        exit 2
    }
done

# Rendered from the project root, so ./fonts loads as it does for the app.
for side in base current; do
    (cd "$root" && QT_QPA_PLATFORM=offscreen "$work/build-$side/RenderHashes" "$work/$side" "${docs[@]}" 2>/dev/null)
done

differ=0
for before in "$work"/base/*.txt; do
    name=$(basename "$before" .txt)
    after="$work/current/$name.txt"
    pagesBefore=$(wc -l <"$before")
    pagesAfter=$(wc -l <"$after")
    # Page by page, in order (a page count change is reported as well).
    changed=$(paste -d' ' "$before" "$after" | awk 'NF == 4 && $2 != $4 {print $1}' | tr '\n' ' ')
    if [ "$pagesBefore" != "$pagesAfter" ] || [ -n "$changed" ]; then
        differ=1
        echo "  $name: $pagesBefore -> $pagesAfter pages; differ: ${changed:-(page count only)}"
    fi
done
if [ "$differ" = 0 ]; then
    echo "Identical: every page of every sample, in every theme."
else
    echo "Pages differ (hashes in $work/base and $work/current)."
fi
exit "$differ"
