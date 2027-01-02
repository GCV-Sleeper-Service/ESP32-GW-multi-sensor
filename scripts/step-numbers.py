#!/usr/bin/env python3
"""step-numbers.py - what each merged step cost, read from git alone.

Run inside the repository. A shortened option name is a bad argument.
--target REF: required. The protected branch. Commits are read, never the working tree.
--tasks-dir DIR: default tasks/. A task is a file under DIR at REF with a line that starts
  'Branch: '. Any other file under DIR is only counted.
--records-dir DIR: default records/. The record of the task DIR/NAME is NAME under this
  directory. A step is merged when both files are at REF.
--defects N: a person's count from the tracker. Printed, not checked.

A commit, below, is one on the first-parent line of REF, so a merge commit or a squashed
commit stands for its step. The oldest one that changed a file added it.

Output, TAB between fields: a heading, then one line per merged step, oldest merge first:
  task: NAME, in quotes with escapes if a character in it cannot be printed
  days: from the commit that added the task to the one that added the record, by
    committer date
  code lines: added plus deleted by the record's commit against its first parent, outside
    both directories; a binary file adds none
  task bytes: the size of the task at REF
  bytes per code line: '-' when no code line changed
  revisions: commits that changed the task, up to the record's commit, less one
Then one summary line. Under the last step's numbers: their medians over the merged steps
before it ('-' if none). Then the counts: steps merged, not read, tasks without a record
(steps still open), other files under DIR/, defects found after a merge (N or 'not
given'). Last: the target and its commit.

Exit codes:
0  printed (--help: the options only)
2  cannot decide: a bad argument, a failed git command or write, a shallow history, no
   file under DIR at REF, an internal error. Also when a step cannot be read (a record
   without a task, or older than its task): stderr names it with the reason, and the
   rest is printed.
"""
import argparse
import os
import subprocess
import sys
from statistics import median


def die(msg):
    try:
        sys.stderr.write(f"step-numbers: cannot decide: {msg}\n")
        sys.stderr.flush()
    finally:
        os._exit(2)


def git(*args):
    p = subprocess.run(["git", *args], capture_output=True)
    if p.returncode:
        die(f"git {' '.join(args)} failed: {os.fsdecode(p.stderr).strip()}")
    return os.fsdecode(p.stdout)


def count(s):
    if not (s.isascii() and s.isdigit()):
        raise ValueError
    return s


def show(x):
    return "-" if x is None else f"{x:.2f}" if isinstance(x, float) else str(x)


def main():
    ap = argparse.ArgumentParser(allow_abbrev=False)
    ap.add_argument("--target", required=True)
    ap.add_argument("--tasks-dir", default="tasks/")
    ap.add_argument("--records-dir", default="records/")
    ap.add_argument("--defects", type=count)
    a = ap.parse_args()
    sys.stdout.reconfigure(errors="backslashreplace")
    tdir, rdir = (d + "/" * (not d.endswith("/")) for d in (a.tasks_dir, a.records_dir))
    if tdir == rdir:
        die("one directory for tasks and records")
    ref = git("rev-parse", "--verify", a.target + "^{commit}").strip()
    if "true" in git("rev-parse", "--is-shallow-repository"):
        die("the history is shallow")
    chain = git("rev-list", "--first-parent", ref).split()  # newest first
    names = git("ls-tree", "-r", "-z", "--name-only", "--full-tree", ref).split("\0")
    files = [n[len(tdir):] for n in names if n.startswith(tdir)]
    recs = {n[len(rdir):] for n in names if n.startswith(rdir)}
    if not files:
        die(f"no file under {tdir} at {a.target}")
    size = {}
    for n in files:
        blob = os.fsencode(git("cat-file", "blob", ref + ":" + tdir + n))
        if b"\nBranch: " in b"\n" + blob:
            size[n] = len(blob)

    rows, bad = [], 0
    for n in sorted(recs):
        why = "a record without a task"
        if n in size:
            # t, r: 'date commit' per commit that changed the task, the record
            t, r = (git("rev-list", "--first-parent", "--timestamp", ref, "--",
                        ":(top,literal)" + d + n).split() for d in (tdir, rdir))
            i = chain.index(r[-1])
            revs = sum(chain.index(c) >= i for c in t[1::2]) - 1
            days = (int(r[-2]) - int(t[-2])) / 86400
            why = "its record is older than its task"
            if revs >= 0 and days >= 0:
                code = 0
                base = chain[i + 1:i + 2] or ["--root", "--no-commit-id"]
                for f in git("diff-tree", "--numstat", "-z", *base, r[-1]).split("\0"):
                    f = f.split("\t", 2)
                    if f[0].isdigit() and not f[2].startswith((tdir, rdir)):
                        code += int(f[0]) + int(f[1])
                rows.append((-i, n if n.isprintable() else repr(n), days, code, size[n],
                             size[n] / code if code else None, revs))
                continue
        bad += 1
        sys.stderr.write(f"step-numbers: cannot decide: {n}: {why}\n")

    rows.sort()
    print("task\tdays\tcode lines\ttask bytes\tbytes per code line\trevisions")
    for row in rows:
        print(*map(show, row[1:]), sep="\t")
    old = rows[:-1]
    med = ([x[k] for x in old if x[k] is not None] for k in range(2, 7))
    print(f"median of the {len(old)} before the last",
          *(show(float(median(v)) if v else None) for v in med),
          f"steps merged: {len(rows)}", f"not read: {bad}",
          f"tasks without a record: {len(set(size) - recs)}",
          f"other files under {tdir}: {len(files) - len(size)}",
          f"defects found after a merge: {a.defects or 'not given'}",
          f"target {a.target} at {ref}", sep="\t")
    sys.exit(bad and 2)


if __name__ == "__main__":
    try:
        try:
            main()
        finally:
            sys.stdout.flush()
    except Exception as e:  # exit 2, never a guess
        die(f"internal error: {e!r}")
