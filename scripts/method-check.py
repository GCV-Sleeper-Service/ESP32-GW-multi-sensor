#!/usr/bin/env python3
"""method-check.py - two checks on a project's own method files. Run it inside the repository.

sizes --limits FILE
  One rule per line of FILE (UTF-8 text). A word that starts with '#' starts a comment.
    file BYTES PATH    PATH is at most BYTES long
    sum BYTES PATH...  together at most BYTES; 'DIR/' is every file under DIR
    each BYTES DIR/    each file under DIR is at most BYTES long; the longest is named
    rows BYTES PATH    no line of PATH is longer than BYTES, its line end not counted
  A PATH is relative to the current directory and holds no blank. In one rule a file counts
  once, also when two spellings or a link lead to it.
  Exit 0: every limit is kept, or FILE holds no rule (one line says so).
  Exit 1: a limit is passed; each one is named.
  Exit 2: cannot decide: FILE is unreadable or not UTF-8, a bad line, a missing or unreadable
          PATH, a DIR that holds no file, a link to a directory under DIR.

rules [--target REF] FILE...
  Lists the marked lines of each FILE (UTF-8 text). A marker may stand anywhere in a line,
  so a line that only mentions one is marked:
    [deviation] TEXT  never expires
    [guard] TEXT  never expires
    [added rule, expires after N merges] TEXT Cost: TEXT  expires; 'merge' reads as 'merges'
  The last 'Cost:' ends the rule's TEXT. '[deviation', '[guard' or '[added rule', as whole
  words in any case of letters, starts a marker; one in none of these three forms is broken.
  Age of an added rule: the first-parent commits on REF (default origin/main) after the
  commit that last changed its line there (git blame -M --first-parent); a line that only
  moves inside its file keeps its age. A line whose exact text is not in REF's copy of the
  file has age 0, so a change of the line renews it. Of equal lines the oldest counts.
  Exit 0: no added rule is older than its N.
  Exit 1: an added rule is older than its N; each one is named with file, line, age and N.
  Exit 2: cannot decide: a broken marker, two markers in one line, an empty TEXT, no 'Cost:',
          a FILE that is unreadable, not UTF-8 or outside the repository, a shallow history,
          a failed git command.

Exit 2 wins over exit 1. A wrong argument or an unexpected error also ends with exit 2.
"""
import argparse
import os
import re
import subprocess
import sys

LIMIT = re.compile(r"sum [0-9]+( \S+)+|(file|rows) [0-9]+ \S*[^\s/]|each [0-9]+ \S*/")
START = re.compile(r"\[(deviation|guard|added rule)\b", re.I)
FULL = re.compile(r"\[(deviation|guard|added rule, expires after ([0-9]+) merges?)\](.*)")
KINDS = ("deviation", "guard", "added rule", "expired", "undecided")


def stop(msg):
    sys.stderr.write(f"method-check: cannot decide: {msg}\n")
    sys.exit(2)


def read(path):
    with open(path, "rb") as fh:
        return fh.read()


def under(top):
    """Every file under the directory top."""
    found, dirs = [], [top]
    for d in dirs:
        for p in (os.path.join(d, n) for n in os.listdir(d)):
            if os.path.isdir(p) and os.path.islink(p):
                raise OSError(f"{p} is a link to a directory")
            (dirs if os.path.isdir(p) else found).append(p)
    if not found:
        raise OSError(f"no file under {top}")
    return found


def sizes(a):
    seen = []
    for no, line in enumerate(read(a.limits).decode().split("\n"), 1):
        w = re.sub(r"(^|\s)#.*", "", line).split()
        if not w:
            continue
        try:
            if not LIMIT.fullmatch(" ".join(w)):
                raise OSError("bad line")
            limit, data = int(w[1]), {}
            for p in w[2:]:
                for f in under(p) if p.endswith("/") else [p]:
                    data[os.path.realpath(f)] = f, read(f)
            got, unit = list(data.values()), {"rows": "line", "each": "file"}.get(w[0])
            if unit == "line":
                got = list(enumerate(got[0][1].splitlines() or [b""], 1))
            lens = [len(text) for _, text in got]
            size, note = sum(lens), ""
            if unit:
                size = max(lens)
                note = f" ({unit} {got[lens.index(size)][0]}; {sum(n > limit for n in lens)} {unit}s over)"
            seen.append("OVER" if size > limit else "ok")
            print(f"{seen[-1]:<4} {w[0]} {size}/{limit} {' '.join(w[2:])}{note}")
        except OSError as e:
            seen.append("undecided")
            print(f"undecided {a.limits}:{no}: {' '.join(w)}: {e}")
    if not seen:
        print(f"sizes: no limit is configured in {a.limits}")
    else:
        print(f"sizes: {len(seen)} rules, {seen.count('OVER')} over the limit, {seen.count('undecided')} undecided")
    return 2 if "undecided" in seen else 1 if "OVER" in seen else 0


def git(*args):
    r = subprocess.run(["git", *args], capture_output=True)
    if r.returncode:
        stop(f"git {' '.join(args)}: {r.stderr.decode(errors='replace').strip()}")
    return r.stdout.decode(errors="replace")


def parse(line):
    """Return (kind, N, text): kind '' without a marker; 'undecided' with the reason as text."""
    s = START.search(line)
    if not s:
        return "", 0, ""
    m = FULL.match(line, s.start())
    text = m.group(3).strip() if m else ""
    parts = text.rsplit("Cost:", 1) if m and m.group(2) else [text]
    why = ("a broken marker" if not m else
           "two markers in one line" if START.search(text) else
           "no 'Cost:'" if m.group(2) and len(parts) < 2 else
           "" if all(re.search(r"\w", p) for p in parts) else "an empty text")
    if why:
        return "undecided", 0, why
    return ("added rule" if m.group(2) else m.group(1)), int(m.group(2) or 0), text


def ages(ref, path):
    """Map each line of REF's copy of path to its age. Of equal lines the oldest counts."""
    found, sha = {}, None
    if git("ls-tree", ref, "--", path):
        chain = git("rev-list", "--first-parent", ref).split()
        for row in git("blame", "-M", "--first-parent", "--line-porcelain", ref, "--", path).split("\n"):
            if row.startswith("\t"):
                text = row[1:].rstrip("\r")
                found[text] = max(found.get(text, 0), chain.index(sha))
                sha = None
            elif sha is None:
                sha = row.split(" ")[0]
    return found


def rules(a):
    if git("rev-parse", "--is-shallow-repository").strip() != "false":
        stop("a shallow history")
    ref = git("rev-parse", "--verify", a.target + "^{commit}").strip()
    seen = []
    for f in a.files:
        try:
            lines = read(f).decode().split("\n")
        except (OSError, ValueError) as e:
            stop(f"{f}: {e}")
        on_ref = ages(ref, f)
        for no, line in enumerate(lines, 1):
            line = line.rstrip("\r")
            kind, n, text = parse(line)
            if kind == "added rule":
                age = on_ref.get(line, 0)
                seen += ["expired"] * (age > n)
                text = f"{age}/{n}  {'EXPIRED  ' * (age > n)}{text}"
            if kind:
                seen.append(kind)
                print(f"{kind:<11} {f}:{no}  {text}")
    print("rules: " + ", ".join(f"{seen.count(k)} {k}" for k in KINDS))
    return 2 if "undecided" in seen else 1 if "expired" in seen else 0


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("sizes").add_argument("--limits", required=True)
    r = sub.add_parser("rules")
    r.add_argument("--target", default="origin/main")
    r.add_argument("files", nargs="+")
    a = ap.parse_args()
    try:
        sys.exit(sizes(a) if a.cmd == "sizes" else rules(a))
    except Exception as e:  # an unexpected error never passes
        stop(f"{type(e).__name__}: {e}")


if __name__ == "__main__":
    main()
