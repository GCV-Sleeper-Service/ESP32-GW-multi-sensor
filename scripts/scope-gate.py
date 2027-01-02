#!/usr/bin/env python3
"""scope-gate.py - fail if a branch changes a path that its task does not list.

Run inside the repository. Options (a shortened name is a bad argument):
--target REF: the protected branch, default origin/main. The task is read from REF with git,
  never from the working tree. Base: the merge-base of HEAD and REF.
--tasks-dir DIR: default tasks/. The task is the one file under DIR at REF whose only Branch
  line is 'Branch: NAME'.
--branch NAME: default the current branch. A detached head needs it.
--task FILE: read this file at REF, with no search. Its Branch line still binds.
--protected PATH: repeatable. A file, or a directory and all under it. DIR and FILE are
  always protected. One '/' at the end of DIR, FILE or PATH is dropped.
--allow-protected: a changed protected path passes if the task lists it. The output names
  it. One outside the list is printed once, as outside the list.
--help, -h: print the options, check nothing, exit 0.

Path list: the lines from '## Paths' to the next line that starts with '#' or the end of the
file. Each non-empty line is '- <path>'. A path that ends with '/' allows all under that
directory; any other allows one file. Refused: no such heading or two, no entry, any other
line.

Path rules, for an entry and for DIR, FILE and PATH: relative to the top of the repository.
Refused: an empty path, a leading '/', '//', a part '.', '..' anywhere (also inside a name:
'a..b'), one of * ? [, white space at an end.

Changed paths: committed since the base, staged, unstaged, untracked and not ignored (by a
.gitignore, .git/info/exclude or the user's exclude file). A rename is a removal plus an
addition. A change of mode only or of type counts. So does a submodule with another commit,
or with a changed or untracked file inside. A changed protected path fails even when listed.
A changed path that lies above a protected path (a submodule, a nested repository) counts as
protected.
Names are printed sorted.

Exit codes:
0  every changed path is listed and none is protected (or --allow-protected); also --help
1  a changed path is outside the list, or a protected path changed
2  the gate cannot decide: a bad argument, a failed git command, no task or several, a
   malformed path block, an internal error. An error never passes.
"""
import argparse
import os
import subprocess
import sys


def die(msg):
    sys.stderr.write(f"scope-gate: cannot decide: {msg}\n")
    sys.exit(2)


def git(*args):
    try:
        return subprocess.run(["git", *args], check=True, capture_output=True).stdout
    except subprocess.CalledProcessError as e:
        die(f"git {' '.join(args)} failed: {e.stderr.decode(errors='replace').strip()}")


def line(*args):
    return git(*args).decode().strip()


def bad(p):
    parts = (p[:-1] if p.endswith(b"/") else p).split(b"/")
    return (p != p.strip() or b".." in p or b"" in parts or b"." in parts
            or any(c in p for c in b"*?["))


def arg(s):
    if bad(os.fsencode(s)):
        die(f"bad path argument {s!r}")
    return os.fsencode(s).rstrip(b"/")


def main():
    ap = argparse.ArgumentParser(allow_abbrev=False)
    ap.add_argument("--target", default="origin/main")
    ap.add_argument("--tasks-dir", default="tasks/", type=arg)
    ap.add_argument("--branch")
    ap.add_argument("--task", type=arg)
    ap.add_argument("--protected", action="append", default=[], type=arg)
    ap.add_argument("--allow-protected", action="store_true")
    a = ap.parse_args()
    sys.stdout.reconfigure(line_buffering=True, errors="backslashreplace")

    os.chdir(git("rev-parse", "--show-toplevel")[:-1])
    head = line("rev-parse", "--verify", "HEAD")
    print(f"scope-gate: head {head}")
    branch = a.branch or line("branch", "--show-current")
    if not branch:
        die("detached head: give --branch")
    ref = line("rev-parse", "--verify", a.target + "^{commit}")
    base = line("merge-base", head, ref)
    print(f"scope-gate: branch {branch}, target {a.target} at {ref}, base {base}")

    names = [a.task] if a.task else [
        p for p in git("ls-tree", "-r", "-z", "--name-only", ref).split(b"\0")
        if p.startswith(a.tasks_dir + b"/")]
    found = []
    for n in names:
        text = git("cat-file", "blob", f"{ref}:{os.fsdecode(n)}")
        binds = [ln[8:] for ln in text.splitlines() if ln.startswith(b"Branch: ")]
        if binds == [os.fsencode(branch)]:
            found.append((os.fsdecode(n), text))
    if len(found) != 1:
        die(f"need exactly one task for 'Branch: {branch}' at {ref}, found {[f[0] for f in found]}")
    task, text = found[0]
    lines = text.splitlines()
    if lines.count(b"## Paths") != 1:
        die(f"{task}: path block: need exactly one line '## Paths'")
    listed = []
    for ln in filter(None, lines[lines.index(b"## Paths") + 1:]):
        if ln.startswith(b"#"):
            break
        if not ln.startswith(b"- ") or bad(ln[2:]):
            die(f"{task}: path block: {ln!r} is not an allowed '- <path>'")
        listed.append(ln[2:])
    if not listed:
        die(f"{task}: path block: no entry")
    print(f"scope-gate: task {task}, read at {ref}")

    diff = ["diff", "--name-only", "--no-renames", "--ignore-submodules=none", "-z"]
    changed = set()
    for cmd in ([*diff, base, head, "--"], [*diff, "--cached", "--"], [*diff, "--"],
                ["ls-files", "--others", "--exclude-standard", "-z", "--"]):
        changed.update(p for p in git(*cmd).split(b"\0") if p)
    out = sorted(p for p in changed if not any(
        p == e or e.endswith(b"/") and p.startswith(e) for e in listed))
    prot = [a.tasks_dir, a.task or a.tasks_dir, *a.protected]
    hit = sorted(p for p in changed if any(
        p == e or p.startswith(e + b"/") or e.startswith(p.rstrip(b"/") + b"/") for e in prot))
    print(f"scope-gate: {len(changed)} changed, {len(listed)} listed, "
          f"{len(out)} outside the list, {len(hit)} protected")

    ok = not out and (a.allow_protected or not hit)
    to = sys.stdout if ok else sys.stderr
    note = "protected"
    if a.allow_protected:
        note += ", allowed by --allow-protected"
        hit = [p for p in hit if p not in out]
    for label, paths in (("outside the task's path list", out), (note, hit)):
        for p in paths:
            to.write(f"  {label}: {os.fsdecode(p)!r}\n")
    if not ok:
        to.write(f"scope-gate: FAIL at {head}\n")
        sys.exit(1)
    print(f"scope-gate: PASS at {head}: every changed path is allowed.")


if __name__ == "__main__":
    try:
        main()
    except Exception as e:  # exit 2, never a pass
        die(f"internal error: {e!r}")
