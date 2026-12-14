#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Vorthas
"""Mutation check: do the tests notice when the code is broken?

Copies the project into a scratch folder, builds the given test programs
there, checks they pass, then applies each case of a cases file on its own
(one text replacement in one source file), rebuilds, and runs the tests.
A case the tests don't notice SURVIVED: either a test is missing, or the
change makes no difference (say which in the plan). The project itself is
never touched.

    .claude/skills/test-checks/scripts/mutate.py CASES TEST... [--scratch DIR]

TEST is a ctest name (the same as its program's target). The scratch
folder (default: $TMPDIR/<project>-mutate) is kept between runs, so later
runs rebuild only what changed; the copy is refreshed each run.

A cases file: comment lines (#) at the top, then one block per case. The
old and new text go either after "old:"/"new:" on the same line or on the
lines below them, exactly as in the file (indentation included); "old"
must occur exactly once in it. An empty "new:" deletes the text.

    === row not marked
    file: src/Rendering/TraitRow.cpp
    old: mark.setProperty(kRowProperty, true);
    new: mark.setProperty(kRowProperty, false);
    === padding never restored
    file: src/Rendering/TraitRow.cpp
    old:
                row.setUserData(nullptr);
                return true;
    new:
                return false;

Exit status: 0 every case was caught; 1 a case survived or didn't
compile; 2 a bad cases file, or the tests fail with no case applied.

The same script is in pf2scribe and pf2monster; only the two settings
below differ.
"""

import os
import re
import subprocess
import sys
from pathlib import Path

TEST_OPTION = "SCRIBE_BUILD_TESTS"
# Large local files no test reads, left out of the copy.
EXTRA_EXCLUDES = ["samples/Resource/"]

ROOT = Path(__file__).resolve().parents[4]  # the project, above .claude/skills/test-checks/scripts/
EXCLUDES = [".git/", "/build/", "/build-*/", ".cache/", "*.pdf"] + EXTRA_EXCLUDES


def fail(message, status=2):
    print(f"mutate: {message}", file=sys.stderr)
    sys.exit(status)


def read_cases(path):
    cases = []
    lines = Path(path).read_text(encoding="utf-8").split("\n")
    current = None
    field = None
    for number, line in enumerate(lines, 1):
        if line.startswith("=== "):
            current = {"label": line[4:].strip(), "old": None, "new": None, "at": number}
            cases.append(current)
            field = None
            continue
        if current is None:
            if line.strip() and not line.startswith("#"):
                fail(f"{path}:{number}: text before the first '=== label' line")
            continue
        if field is None or line.startswith(("file:", "old:", "new:")):
            key, _, rest = line.partition(":")
            if key not in ("file", "old", "new"):
                if line.strip():
                    fail(f"{path}:{number}: expected file:, old: or new:")
                continue
            if key == "file":
                current["file"] = rest.strip()
                field = None
            else:
                inline = rest[1:] if rest.startswith(" ") else rest
                current[key] = [inline] if rest.strip() else []
                field = key
            continue
        current[field].append(line)
    for case in cases:
        where = f"{path}:{case['at']} ({case['label']})"
        if not case.get("file") or case["old"] is None or case["new"] is None:
            fail(f"{where}: needs file:, old: and new:")
        for key in ("old", "new"):
            while case[key] and not case[key][-1].strip():
                case[key].pop()
            case[key] = "\n".join(case[key])
        source = ROOT / case["file"]
        if not source.is_file():
            fail(f"{where}: no file {case['file']}")
        count = source.read_text(encoding="utf-8").count(case["old"])
        if count != 1:
            fail(f"{where}: 'old' occurs {count} times in {case['file']}, not once")
    if not cases:
        fail(f"{path}: no cases")
    return cases


def run(command, **kwargs):
    return subprocess.run(command, capture_output=True, text=True, **kwargs)


def build(build_dir, tests):
    result = run(["cmake", "--build", str(build_dir), "-j", str(os.cpu_count() or 4),
                  "--target", *tests])
    return result.returncode == 0, result.stdout + result.stderr


def run_tests(build_dir, tests):
    """The failing tests, each with its first failure line."""
    pattern = "^(" + "|".join(re.escape(t) for t in tests) + ")$"
    result = run(["ctest", "--test-dir", str(build_dir), "-R", pattern,
                  "--output-on-failure"])
    out = result.stdout + result.stderr
    failed = re.findall(r"^\s*\d+ - (\S+) \(([^)]*)\)", out, re.M)
    first = re.findall(r"^FAIL!\s+:\s+(.*)$", out, re.M)
    if result.returncode != 0 and not failed:
        failed = [("ctest", out.strip().splitlines()[-1] if out.strip() else "failed")]
    return failed, first


def main():
    args = sys.argv[1:]
    scratch = None
    if "--scratch" in args:
        at = args.index("--scratch")
        if at + 1 >= len(args):
            fail("--scratch needs a folder")
        scratch = Path(args[at + 1]).resolve()
        del args[at:at + 2]
    if len(args) < 2:
        fail("usage: .claude/skills/test-checks/scripts/mutate.py CASES TEST... [--scratch DIR]")
    cases_file, tests = args[0], args[1:]
    cases = read_cases(cases_file)
    if scratch is None:
        scratch = Path(os.environ.get("TMPDIR", "/tmp")) / f"{ROOT.name}-mutate"
    copy = scratch / "project"
    build_dir = scratch / "build"
    copy.mkdir(parents=True, exist_ok=True)

    print(f"mutate: copying the project to {copy}")
    rsync = ["rsync", "-a", "--delete"] + [f"--exclude={e}" for e in EXCLUDES]
    result = run(rsync + [f"{ROOT}/", f"{copy}/"])
    if result.returncode != 0:
        fail(f"rsync failed: {result.stderr.strip()}")
    # Configured each run, not only the first (under a second once the
    # cache exists): building a target by name doesn't rerun CMake, so a
    # test added since the last run would be unknown to make.
    result = run(["cmake", "-S", str(copy), "-B", str(build_dir),
                  "-DCMAKE_BUILD_TYPE=Release", f"-D{TEST_OPTION}=ON"])
    if result.returncode != 0:
        fail("cmake failed:\n" + result.stdout[-2000:] + result.stderr[-2000:])

    print(f"mutate: building and running {' '.join(tests)} unchanged")
    ok, log = build(build_dir, tests)
    if not ok:
        fail("the unchanged copy doesn't build:\n" + "\n".join(log.splitlines()[-20:]))
    failed, first = run_tests(build_dir, tests)
    if failed:
        fail("the tests fail with no case applied: " +
             ", ".join(f"{n} ({why})" for n, why in failed) +
             ("\n  " + "\n  ".join(first[:5]) if first else ""))

    survived = []
    broken = []
    for case in cases:
        source = copy / case["file"]
        original = source.read_text(encoding="utf-8")
        try:
            source.write_text(original.replace(case["old"], case["new"], 1), encoding="utf-8")
            ok, log = build(build_dir, tests)
            if not ok:
                errors = [l for l in log.splitlines() if "error" in l][:3]
                print(f"== {case['label']}: DIDN'T COMPILE")
                for line in errors:
                    print(f"     {line.strip().replace(f'{copy}/', '')[:200]}")
                broken.append(case["label"])
                continue
            failed, first = run_tests(build_dir, tests)
        finally:
            source.write_text(original, encoding="utf-8")
        if failed:
            names = ", ".join(n if why == "Failed" else f"{n} ({why})" for n, why in failed)
            print(f"== {case['label']}: caught by {names}")
            for line in first[:2]:
                print(f"     {line[:200]}")
        else:
            print(f"== {case['label']}: SURVIVED")
            survived.append(case["label"])

    caught = len(cases) - len(survived) - len(broken)
    print(f"mutate: {caught} of {len(cases)} caught" +
          (f"; survived: {', '.join(survived)}" if survived else "") +
          (f"; didn't compile: {', '.join(broken)}" if broken else ""))
    sys.exit(1 if survived or broken else 0)


if __name__ == "__main__":
    main()
