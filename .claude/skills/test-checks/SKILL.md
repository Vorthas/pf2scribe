---
name: test-checks
description: Checks for new or changed tests (mutation check that they can fail, AddressSanitizer run). Use after writing a test, before calling a plan's tests done.
---

# Checking new tests

Every new test program or case gets both checks before its plan is done. Run them from the project root; both work on copies, never on `build/` or the project files.

## 1. Mutation check: can the tests fail?

```
.claude/skills/test-checks/scripts/mutate.py CASES TEST... [--scratch DIR]
```

Write a cases file beside the plan in `tools/improvements/` (named like `ContentsMutations.txt` beside `ContentsPlan.txt`); its format is in the script's header. Each case breaks the code the new test is meant to guard. The script copies the project to a scratch folder, checks TEST passes unchanged, then applies each case alone and reruns.

Done when every case is caught, or each SURVIVED case is explained in the plan: a missing test (add it, rerun) or a change that makes no difference.

## 2. AddressSanitizer

```
.claude/skills/test-checks/scripts/asan.sh TEST...
```

Debug build with `-fsanitize=address` in `build-asan/`, a fresh HOME and XDG folders for each run (stale settings once hid a use-after-free in `~MainWindow`). Leak reports are off. Done when it prints the tests passed; report any ASan error with its stack. Reports from inside Qt: see the shared-pf2-tools skill.

## Sister project

pf2monster (`../PF2eMonsterBuilderNative/`) has the same two scripts in the same folder; only the settings near the top of each differ. A fix to one is a fix to both.
