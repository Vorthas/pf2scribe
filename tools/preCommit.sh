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

# Formatting (src/.clang-format), staged lines in src/ only: most existing
# code predates the style, so whole files aren't checked. Fix with
#   git clang-format --staged -- src && git add -u src
# (that rewrites the working-tree copies of the staged files).
if ! command -v git-clang-format > /dev/null; then
    echo "pre-commit: git-clang-format not found (pacman: clang); commit stopped." >&2
    exit 1
fi
formatDiff=$(git clang-format --staged --diff --quiet -- src 2>&1)
formatStatus=$?
if [ $formatStatus -ne 0 ] && [ -n "$formatDiff" ] \
    && [ "$formatDiff" != "no modified files to format" ] \
    && [ "$formatDiff" != "clang-format did not modify any files" ]; then
    echo "pre-commit: staged lines in src/ don't match src/.clang-format:" >&2
    echo "$formatDiff" | head -60 >&2
    echo "Fix with: git clang-format --staged -- src && git add -u src" >&2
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

# clang-tidy (src/.clang-tidy) on the staged lines of src/: advisory only,
# because existing names (trailing-underscore members and so on) predate
# the naming rules. Prints warnings; never stops the commit.
tidyDiff=/usr/share/clang/clang-tidy-diff.py
if [ -f "$tidyDiff" ] && command -v clang-tidy > /dev/null \
    && [ -f build/compile_commands.json ]; then
    tidyOut=$(git diff --cached -U0 -- 'src/*.cpp' 'src/*.h' \
        | python3 "$tidyDiff" -p1 -path build -quiet -j"$(nproc)" 2>/dev/null \
        | grep -E 'warning:|error:')
    if [ -n "$tidyOut" ]; then
        echo "pre-commit: clang-tidy notes on staged lines (not blocking):" >&2
        echo "$tidyOut" | sort -u | head -40 >&2
    fi
fi
exit 0
