#!/usr/bin/env python3
"""The screen before each push and each post (tasks/screen.md): no login, key, secret value or at-mention of a bot goes out.

  python3 scripts/screen.py push             each commit that HEAD holds and origin/main does not, by itself
  python3 scripts/screen.py post <file>...   every line of each file

It screens the checkout of the current directory. Exit 0 only when all of it was read and nothing was found. A hit
prints its place and its kind, never the text of the line.
"""

import functools
import json
import os
from pathlib import Path
import re
import subprocess
import sys

import yaml

MAIN = "refs/remotes/origin/main"   # in full: a tag or a branch named origin/main would win over the short name
GITLINK, LF = b"160000", b"\n"
# A name with a literal password before the host of a URL. A reference ($VAR, <placeholder>, {template}) is no literal.
URL_LOGIN = re.compile(r"""://[^\s/?#@:]*:(?![$<{])[^\s/?#@"`]+@""")
# The pattern KEY of prompts/phase7/v7.7.3.3-checks.sh (PLAN-047). Three alternatives began with \w*, which changes no
# verdict of a search and takes quadratic time on a long line; it is left out there.
KEY = re.compile(r"""(?:password|passwd|pass|pwd)["']?\s*[:=]\s*["'](?![!$<{])[^"'\s]{4,}"""
                 r"""|(?:key|token|secret)["']?\s*[:=]\s*["'](?![!$<{])[A-Za-z0-9+/=_.-]{16,}"""
                 r"""|^[-+ ]?\s*\w*(?:password|passwd|pass|pwd)\s*:\s*(?![!$<{"'#])\S{4,}\s*$"""
                 r"""|^[-+ ]?\s*\w*(?:key|token|secret)\s*:\s*(?![!$<{])[A-Za-z0-9+/=_.-]{16,}\s*$"""
                 r"""|(?:api[_-]?key|password|passwd|pass|token|secret)\s*[:=]\s*(?=[A-Za-z0-9+/=_.-]*[0-9])(?=[A-Za-z0-9+/=_.-]*[A-Za-z])[A-Za-z0-9+/=_.-]{20,}"""
                 r"""|\bgh[pousr]_[A-Za-z0-9]{30,}|\bgithub_pat_[A-Za-z0-9_]{40,}""", re.I)
BEARER = re.compile(r"""authorization:\s*bearer\s+["'`]?[^\s$<{"`'.*]""", re.I)   # as login_literal() reads Basic
PEM = re.compile(r"-----BEGIN [A-Z0-9 ]*PRIVATE KEY")
MENTION = re.compile(r"(^|[^A-Za-z0-9_.])@(codex|copilot|claude|gemini)([^A-Za-z0-9_]|$)", re.I)   # PLAN-049


def login_literal(line):
    basic = r"author" r"ization:[\s]*basic[\s]+[\"'`]?[^\s$<{\"`'.*]"
    if re.search(basic, line, re.I):
        return True
    pattern = r'''(?:^|[^a-zA-Z0-9_-])(-u|--user)(?:\s+|=)?("[^"]*"|'[^']*'|[^\s"'|;&)]+)'''
    for match in re.finditer(pattern, line):
        value = match[2]
        if value.startswith(('"', "'")):
            value = value[1:]
        value = value.rstrip("\"'`")
        if ":" not in value:
            continue
        user, password = value.split(":", 1)
        if re.fullmatch(r"[A-Za-z0-9._@-]+", user):
            return True
        if user.startswith(("$", "<")) and password and not password.startswith(("$", "<")):
            return True
    return False


class Stop(Exception):
    """Something could not be read. The message never holds a name or a value."""


def cut(data):
    return data.split(LF)


def stripped(data):
    return {line.strip() for line in cut(data)}


def text(data):
    return data.decode("utf-8", "replace")


class Git:
    """Names and content from git's objects, never from a patch text: no attribute, diff driver or config hides a line."""

    def __init__(self):
        # A replace ref or a graft changes what the history looks like here, not what a push sends.
        self.env = dict(os.environ, GIT_NO_REPLACE_OBJECTS="1", GIT_GRAFT_FILE=os.devnull)
        self.batch = None

    def call(self, *args):
        return subprocess.run(["git", *args], env=self.env, capture_output=True)

    def run(self, *args):
        result = self.call(*args)
        if result.returncode:
            raise Stop(f"git {args[0]} failed with exit {result.returncode}")
        return result.stdout

    def commit_id(self, name):
        result = self.call("rev-parse", "--verify", "--quiet", name + "^{commit}")
        return result.stdout.strip() if result.returncode == 0 else None

    def read(self, oid):
        """The content of the object, or None when this clone does not hold it."""
        if self.batch is None:
            self.batch = subprocess.Popen(["git", "cat-file", "--batch"], env=self.env, stdin=subprocess.PIPE,
                                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        self.batch.stdin.write(oid + b"\n")
        self.batch.stdin.flush()
        head = self.batch.stdout.readline().split()
        if head[1:] == [b"missing"]:
            return None
        if len(head) != 3:
            raise Stop("git cat-file gave no answer")
        data = self.batch.stdout.read(int(head[2]) + 1)
        if len(data) != int(head[2]) + 1:
            raise Stop("git cat-file gave a short answer")
        return data[:-1]

    def commit(self, oid):
        """The parents and the message, from the object itself: git log ends at the edge of a shallow clone."""
        data = self.read(oid)
        if data is None:
            return None
        head, _, message = data.partition(b"\n\n")
        return re.findall(rb"^parent ([0-9a-f]+)$", head, re.M), message

    @functools.cache
    def files(self, commit):
        """{path: (mode, id)} of every file of the commit."""
        entries = {}
        for entry in self.run("ls-tree", "-r", "-z", "--full-tree", commit.decode()).split(b"\0")[:-1]:
            head, _, path = entry.partition(b"\t")
            mode, _, oid = head.split()
            entries[path] = (mode, oid)
        return entries

    def content(self, entry):
        mode, oid = entry
        data = oid if mode == GITLINK else self.read(oid)   # a submodule is the id of its commit, and no object here
        if data is None:
            raise Stop(f"the object {oid[:12].decode()} is missing: fetch it")
        return data

    @functools.cached_property
    def main_objects(self):
        return set(cut(self.run("rev-list", "--objects", "--no-object-names", MAIN)))

    def outgoing(self):
        """HEAD and {commit: (parents, message)} of what HEAD holds and origin/main does not. Each parent is there."""
        main, head = self.commit_id(MAIN), self.commit_id("HEAD")
        if main is None:
            raise Stop(f"origin/main is missing: git fetch origin +refs/heads/main:{MAIN}")
        if head is None:
            raise Stop("HEAD is no commit")
        public, todo = set(), [main]
        while todo:
            oid = todo.pop()
            found = None if oid in public else self.commit(oid)
            if found:   # a commit that is missing here only leaves more to screen
                public.add(oid)
                todo += found[0]
        commits, todo, met = {}, [head], False
        while todo:
            oid = todo.pop()
            if oid in public:
                met = True
            elif oid not in commits:
                commits[oid] = self.commit(oid)
                if commits[oid] is None:
                    raise Stop(f"the parent {oid[:12].decode()} of a commit to screen is missing: "
                               "git fetch --unshallow origin")
                todo += commits[oid][0]
        if not met:
            raise Stop("no common ancestor of HEAD and origin/main is here: git fetch --unshallow origin")
        return head, commits


def secret_values(top):
    """The values that no line may hold: those of firmware/secrets.yaml but two names, and $ESP_PASS; 8 characters or more."""
    path, found = Path(top) / "firmware/secrets.yaml", [os.environ.get("ESP_PASS", "")]
    if os.path.lexists(path):
        try:
            # The nodes, not the loaded mapping: a number keeps its text, and a key that stands twice both its values.
            root = yaml.compose(path.read_bytes(), Loader=yaml.BaseLoader)
        except (OSError, yaml.YAMLError):   # their text can hold a line of the file
            raise Stop("firmware/secrets.yaml cannot be read") from None
        if not isinstance(root, yaml.MappingNode):
            raise Stop("firmware/secrets.yaml holds no mapping")
        for key, value in root.value:
            if key.value not in ("wifi_ssid", "gateway_mgmt_username"):
                found += scalars(value)
    return sorted({part for value in found for part in value.split("\n") if len(part) >= 8})


def scalars(node):
    if isinstance(node, yaml.ScalarNode):
        return [node.value]
    pairs = node.value if isinstance(node, yaml.MappingNode) else [(child,) for child in node.value]
    return [value for pair in pairs for child in pair for value in scalars(child)]


class Screen:
    def __init__(self, values):
        self.values, self.stops = values, 0

    def kinds(self, line, *, signed=False, public=False):
        """The kinds of hit in one line. signed: it is read without its first character too. public: origin/main holds it."""
        found = []
        if any(login_literal(part) or URL_LOGIN.search(part) for part in ([line, line[1:]] if signed else [line])):
            found.append("login")
        if not public and (KEY.search(line) or BEARER.search(line) or PEM.search(line)):
            found.append("key or token")
        if not public and any(value in line for value in self.values):
            found.append("secret value")
        if MENTION.search(line):
            found.append("mention of a bot")
        return found

    def shown(self, name):
        """The name in quotes on one line, or a stand-in when it must not be printed."""
        quoted = json.dumps(name)
        return "(name withheld)" if self.kinds(name) or self.kinds(quoted) else quoted

    def check(self, place, line, **how):
        found = self.kinds(line, **how)
        if found:
            self.stops += 1
            print(f"STOP {place}: {', '.join(found)}")

    def push(self, git):
        head, commits = git.outgoing()
        for oid, (parents, message) in commits.items():
            commit = f"commit {oid[:12].decode()}"
            for number, line in enumerate(cut(message), 1):
                self.check(f"{commit} message line {number}", text(line))
            before = [git.files(parent) for parent in parents]
            held = {entry[1] for files in before for entry in files.values()}
            for path, entry in git.files(oid).items():
                if any(files.get(path) == entry for files in before):
                    continue
                name = text(path)
                place = f"{commit} {self.shown(name)}"
                self.check(f"{place} file name", name)
                if entry[1] in held or entry[1] in git.main_objects:
                    continue   # the whole content was screened, or is public, under some name
                old = set().union(*(stripped(git.content(files[path])) for files in before if path in files))
                for number, line in enumerate(cut(git.content(entry)), 1):
                    if line.strip() not in old:
                        self.check(f"{place} line {number}", text(line))
        return f"push: head {head.decode()}, {len(commits)} commits"

    def post(self, git, names):
        read = []
        for name in names:
            shown = self.shown(name)
            try:
                data = Path(name).read_bytes()
            except (OSError, ValueError):
                raise Stop(f"{shown} cannot be read") from None
            if not data.strip():
                raise Stop(f"{shown} is empty")
            diff = data.startswith(b"diff --git")
            lines = diff_lines(git, data) if diff else ((line, False) for line in cut(data))
            for number, (line, public) in enumerate(lines, 1):
                self.check(f"{shown} line {number}", text(line),
                           signed=diff and line[:1] in (b"+", b"-", b" "), public=public)
            read.append(f"{shown} {len(cut(data.removesuffix(LF)))} lines")
        return "post: " + ", ".join(read)


def diff_lines(git, data):
    """Each line of a diff, and whether it is a removed or a context line that origin/main holds in the file of its hunk."""
    main = git.commit_id(MAIN)
    held, old, new = set(), 0, 0   # old, new: the lines of each side that the hunk still has, so a text behind it is none
    for line in cut(data):
        sign = line[:1] or b" "
        if (old > 0 or new > 0) and sign in b"+- \\":
            old -= sign in b"- "
            new -= sign in b"+ "
            yield line, sign in b"- " and line[1:].strip() in held
            continue
        old = new = 0
        if line.startswith((b"diff --", b"--- ")):
            held = set()
        if line.startswith(b"--- a/") and main:   # a name that git puts in quotes is not looked up: its lines are read
            entry = git.files(main).get(line[6:].removesuffix(b"\t"))
            held = stripped(git.content(entry)) if entry else set()
        hunk = re.match(rb"@@ -\d+(?:,(\d+))? \+\d+(?:,(\d+))? @@", line)
        if hunk:
            old, new = (int(count or 1) for count in hunk.groups())
        yield line, False


def main(args):
    try:
        if args != ["push"] and (args[:1] != ["post"] or len(args) < 2):
            raise Stop("usage: python3 scripts/screen.py push | post <file>...")
        git = Git()
        screen = Screen(secret_values(os.fsdecode(git.run("rev-parse", "--show-toplevel")[:-1])))
        done = screen.push(git) if args == ["push"] else screen.post(git, args[1:])
    except Stop as stop:
        print(f"STOP {stop}")
        return 1
    if screen.stops:
        return 1
    print(f"PASS {done}; " + (f"{len(screen.values)} secret values read" if screen.values else "no secret value was read"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
