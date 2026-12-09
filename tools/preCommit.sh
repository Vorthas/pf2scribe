#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Vorthas
#
# Git pre-commit check: stops the commit if patch leftovers (*.orig, *.rej)
# are in the tree, the build fails or a test fails. Install it once (git
# hooks aren't committed):
#
#   ln -s ../../tools/preCommit.sh .git/hooks/pre-commit
#
# Skip it for one commit with: git commit --no-verify
# It checks the working tree, not only what's staged.

set -u
cd "$(git rev-parse --show-toplevel)" || exit 1

# Backups and rejects left by patch or a merge tool, tracked or not (files
# git ignores are left alone).
leftovers=$(git ls-files --cached --others --exclude-standard | grep -E '\.(orig|rej)$')
if [ -n "$leftovers" ]; then
    echo "pre-commit: leftover patch files; remove them first:" >&2
    echo "$leftovers" | sed 's/^/    /' >&2
    exit 1
fi

if [ ! -f build/CMakeCache.txt ]; then
    echo "pre-commit: no build/ yet; run ./build.sh -DSCRIBE_BUILD_TESTS=ON first." >&2
    exit 1
fi

if ! grep -q '^SCRIBE_BUILD_TESTS:BOOL=ON' build/CMakeCache.txt; then
    echo "pre-commit: build/ has no tests; run ./build.sh -DSCRIBE_BUILD_TESTS=ON once." >&2
    exit 1
fi

if ! out=$(cmake --build build -j"$(nproc)" 2>&1); then
    echo "pre-commit: the build failed:" >&2
    echo "$out" | grep -E 'error|Error' | head -30 >&2
    exit 1
fi

if ! ctest --test-dir build --output-on-failure; then
    echo "pre-commit: tests failed; commit stopped." >&2
    exit 1
fi
