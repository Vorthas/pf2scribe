#!/usr/bin/env python3
"""Checks engine_cases.txt against real Vim (vim -u NONE: no vimrc, Vim's
defaults), so the expected results are Vim's behaviour, not a guess.

  check_with_vim.py            report cases whose expected text differs
  check_with_vim.py --update   write Vim's results into the file

Not needed to run the tests (ctest reads the file as it is); only to add or
re-check cases. Needs vim on the PATH.
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
CASES = HERE / "engine_cases.txt"


def split_cursor(text):
    text = text.replace("\\n", "\n").replace("\\t", "\t")
    at = text.index("|")
    return text[:at] + text[at + 1:], at


def vim_keys(keys):
    # <Esc> -> \<Esc> inside a double-quoted Vim string.
    keys = keys.replace("\\", "\\\\").replace('"', '\\"')
    return re.sub(r"<([^<>]+)>", r"\\<\1>", keys)


def run_vim(before, keys):
    text, at = split_cursor(before)
    with tempfile.TemporaryDirectory() as tmp:
        src = pathlib.Path(tmp, "in.txt")
        out = pathlib.Path(tmp, "out.txt")
        src.write_text(text, encoding="utf-8")
        script = pathlib.Path(tmp, "run.vim")
        script.write_text("\n".join([
            "set nofixendofline noendofline",
            "call cursor(byte2line(%d + 1), 1)" % at,
            "call cursor(line('.'), %d + 1 - line2byte(line('.')) + 1)" % at,
            'exe "normal! %s"' % vim_keys(keys),
            "let pos = line2byte(line('.')) + col('.') - 2",
            "let lines = getline(1, '$')",
            "call writefile([pos] + lines, '%s')" % out,
            "qa!",
        ]), encoding="utf-8")
        env = dict(os.environ, HOME=tmp)
        subprocess.run(["vim", "-N", "-u", "NONE", "-i", "NONE", "-n", "-es",
                        "-S", str(script), str(src)],
                       env=env, check=False, timeout=20,
                       stdin=subprocess.DEVNULL)
        if not out.exists():
            return None
        data = out.read_text(encoding="utf-8").split("\n")
        pos = int(data[0])
        result = "\n".join(data[1:-1] if data[-1] == "" else data[1:])
        pos = max(0, min(pos, len(result)))
        return (result[:pos] + "|" + result[pos:]).replace("\n", "\\n").replace("\t", "\\t")


def main():
    update = "--update" in sys.argv
    lines = CASES.read_text(encoding="utf-8").split("\n")
    changed = 0
    for i, line in enumerate(lines):
        if not line or line.startswith("#"):
            continue
        fields = line.split("\t")
        if len(fields) < 3:
            print("bad line %d: %r" % (i + 1, line))
            continue
        name, before, keys = fields[:3]
        expected = fields[3] if len(fields) > 3 else ""
        got = run_vim(before, keys)
        if got is None:
            print("VIM FAILED  %s" % name)
            continue
        if got != expected:
            changed += 1
            print("%-28s keys %-24r file %-28r vim %r" % (name, keys, expected, got))
            if update:
                lines[i] = "\t".join([name, before, keys, got] + fields[4:])
    if update and changed:
        CASES.write_text("\n".join(lines), encoding="utf-8")
    print("%d case(s) %s" % (changed, "updated" if update else "differ from Vim"))
    return 1 if changed and not update else 0


if __name__ == "__main__":
    sys.exit(main())
