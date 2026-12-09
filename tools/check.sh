#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Vorthas
#
# Builds build/ and, only when the build succeeds, runs the tests (ctest), so
# the tests never run on test programs left over from an older build. Each
# compiler error or warning and each test failure is printed once: the app
# and the test programs share the sources in src/ (pf2scribe_core), and the
# RenderHashes tool and some tests include the same headers, so the compiler
# can repeat a message once per target.
#
#   tools/check.sh
#
# Then tools/renderingDrift.sh compares the code shared with the sister app
# (src/Rendering/) with its copy; a difference that isn't recorded is a
# warning.
#
# Exit status: 0 built and the tests passed; 1 the build failed (tests not
# run) or a test failed; 2 built and the tests passed, but with warnings
# (compiler, or shared code differing from the sister app's).

set -u
cd "$(dirname "$0")/.." || exit 1
root=$(pwd)

if [ ! -f build/CMakeCache.txt ]; then
    echo "check: no build/ yet; run ./build.sh -DSCRIBE_BUILD_TESTS=ON first." >&2
    exit 1
fi

log=$(mktemp)
trap 'rm -f "$log"' EXIT

# Lines matching $1, paths made relative to the project, each once, in order.
once() {
    grep -E "$1" "$log" | sed "s#^$root/##" | awk '!seen[$0]++'
}

cmake --build build -j"$(nproc)" >"$log" 2>&1
built=$?
errors=$(once ': (fatal )?error:|undefined reference|ld returned')
warnings=$(once ': warning:')

if [ $built -ne 0 ]; then
    echo "check: the build failed, so the tests weren't run (the old test programs would pass on stale code):"
    if [ -n "$errors" ]; then
        echo "$errors" | head -40
    else
        tail -20 "$log"
    fi
    exit 1
fi

if [ -n "$warnings" ]; then
    echo "check: built, with warnings:"
    echo "$warnings" | head -40
fi

if ! grep -q '^SCRIBE_BUILD_TESTS:BOOL=ON' build/CMakeCache.txt; then
    echo "check: built; build/ has no tests (run ./build.sh -DSCRIBE_BUILD_TESTS=ON once)."
    [ -n "$warnings" ] && exit 2
    exit 0
fi

if ! ctest --test-dir build --output-on-failure >"$log" 2>&1; then
    echo "check: tests failed:"
    once '^FAIL!|^   (Actual|Expected|Loc:)|The following tests FAILED|^\s+[0-9]+ - .*\(Failed\)' | head -40
    exit 1
fi

echo "check: $(grep -E 'tests passed' "$log")"
drift=$(tools/renderingDrift.sh 2>&1)
driftStatus=$?
if [ $driftStatus -eq 1 ]; then
    echo "check: shared code differs from the sister app's:"
    echo "$drift"
fi
{ [ -n "$warnings" ] || [ $driftStatus -eq 1 ]; } && exit 2
exit 0
