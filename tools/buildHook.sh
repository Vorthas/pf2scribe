#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Vorthas
#
# Claude Code PostToolUse hook (see .claude/settings.json): after an edit to
# a C++ or CMake file of this project, runs tools/check.sh (build, then the
# tests). On a failed build, a failed test or a warning it passes check.sh's
# report (each problem once) to stderr and exits 2, which hands it back to
# Claude. Other files (docs, notes, markdown), and files of other projects
# open in the same session (pf2monster), are skipped.

file=$(jq -r '.tool_input.file_path // empty')

case "$file" in
    *.cpp|*.h|*.hpp|*/CMakeLists.txt|*.cmake)
        ;;
    *)
        exit 0
        ;;
esac

project=$(realpath "${CLAUDE_PROJECT_DIR:-.}") || exit 0
case "$(realpath -m "$file")" in
    "$project"/*)
        ;;
    *)
        exit 0
        ;;
esac

cd "$project" || exit 0

if ! out=$(tools/check.sh 2>&1); then
    echo "After editing $file:" >&2
    echo "$out" >&2
    exit 2
fi

exit 0
