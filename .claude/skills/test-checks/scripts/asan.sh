#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Vorthas
#
# Runs tests under AddressSanitizer, each with a fresh HOME and XDG folders
# (the settings left by an earlier run once hid a use-after-free in
# ~MainWindow). Builds a Debug copy with -fsanitize=address in build-asan/
# (kept between runs, so later runs rebuild only what changed).
#
#   .claude/skills/test-checks/scripts/asan.sh          every test
#   .claude/skills/test-checks/scripts/asan.sh TEST...  only these (ctest names)
#
# Leak reports are off (Qt and fontconfig keep memory until exit); set
# ASAN_OPTIONS to change that.
#
# Exit status: 0 the build and the tests passed; 1 they didn't.
#
# The same script is in pf2scribe and pf2monster; only the two settings
# below differ.

testOption=SCRIBE_BUILD_TESTS
# The tests' HOME and XDG folders, under build-asan/tests/<suite folder>/.
testHomes=(-name home -o -name 'home-*' -o -name config -o -name 'config-*')

set -u
cd "$(dirname "$0")/../../../.." || exit 1
dir=build-asan
export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}

if [ ! -f "$dir/CMakeCache.txt" ]; then
    echo "asan: configuring $dir/"
    cmake -S . -B "$dir" -DCMAKE_BUILD_TYPE=Debug -D"$testOption"=ON \
        -DCMAKE_CXX_FLAGS="-fsanitize=address -fno-omit-frame-pointer" \
        -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address \
        -DCMAKE_SHARED_LINKER_FLAGS=-fsanitize=address > /dev/null || exit 1
else
    # Configured again each run (under a second), so a test added since
    # the last run is a target make knows: building it by name doesn't
    # rerun CMake first.
    cmake "$dir" > /dev/null || exit 1
fi

targets=()
[ $# -gt 0 ] && targets=(--target "$@")
echo "asan: building ${*:-everything}"
if ! out=$(cmake --build "$dir" -j"$(nproc)" "${targets[@]}" 2>&1); then
    echo "$out" | grep -E ': (fatal )?error:|undefined reference|No rule to make target' | awk '!seen[$0]++' | head -30
    echo "asan: the build failed."
    exit 1
fi

# Fresh HOME and XDG folders: the tests make them again.
if [ -d "$dir/tests" ]; then
    find "$dir/tests" -mindepth 2 -maxdepth 2 -type d \( "${testHomes[@]}" \) -exec rm -rf {} +
fi

filter=()
if [ $# -gt 0 ]; then
    pattern=$(printf '%s|' "$@")
    filter=(-R "^(${pattern%|})\$")
fi
log=$(mktemp)
trap 'rm -f "$log"' EXIT
ctest --test-dir "$dir" "${filter[@]}" --output-on-failure > "$log" 2>&1
status=$?
grep -E '^==[0-9]+==ERROR|^SUMMARY: AddressSanitizer|^FAIL!|The following tests FAILED|^\s+[0-9]+ - .*\((Failed|Timeout|SEGFAULT|Subprocess aborted|Exception)' "$log" \
    | awk '!seen[$0]++' | head -40
if [ $status -ne 0 ]; then
    echo "asan: failed (full ctest output: rerun with ctest --test-dir $dir --output-on-failure)."
    exit 1
fi
echo "asan: $(grep -E 'tests passed' "$log")"
exit 0
