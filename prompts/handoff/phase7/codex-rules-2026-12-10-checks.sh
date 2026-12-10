#!/usr/bin/env bash
# Check file of the routine PR of PLAN-072: every gate and checkpoint of
# prompts/handoff/phase7/codex-rules-2026-12-10-agent-prompt.md, so that the agent types no check (PLAN-031). It also writes
# the scope list, copies the thirteen supplied files, checks the decision log, the Code Review Rules, Rule 40 in its six
# files, the styleguide's copy and R10's anchors, records the operator's one Codex request, and writes the inputs of review B.
# Written 2026-12-10 by the planning session (session 28; PLAN-072 to PLAN-077); do not edit it.
# Fenced texts of the prompt are taken from the prompt by a tool (the function fence below), never retyped.
#
#   bash /root/cr/codex-rules-2026-12-10-checks.sh <sec2 | scope | copy [verify] | A | B [final] | screen [<file>] | prepr
#        | inline <PR#> | codex <PR#> | body <PR#> [final] | reviewb <PR#> [answer]>
#
# Each block ends with one PASS line, or prints "⛔ CHECKPOINT FAILED - <block>: <reason>" and exits 1; inline and codex may
# also print a WAIT line and exit 0. The blocks screen, prepr, body and reviewb read firmware/secrets.yaml and $ESP_PASS inside
# one python3 process, to find their values in a text of the PR, and print no value of them; no other block reads them.
# Temporary files go when the block ends.
set -u
REPO=/root/config/ESP32-GW-multi-sensor
SAVE=/root/cr
BRANCH=docs/codex-review-rules
PROD=f41dfd0
GHREPO=GCV-Sleeper-Service/ESP32-GW-multi-sensor
ROUNDS="Inline|Review C|Review B|Codex"
CHECKS="preflight-and-compile|prompt-lint|pr-body-check"   # the exact names of the required jobs of this PR; the latest run of each must end in success
CRITERIA=12   # the criteria of section 7 of the prompt
CLOSING="This PR closes no issue."   # the last line of the PR body (section 8)
PNAME=codex-rules-2026-12-10-agent-prompt.md
P=prompts/handoff/phase7/$PNAME
CF=prompts/handoff/phase7/codex-rules-2026-12-10-checks.sh
CFNAME=codex-rules-2026-12-10-checks.sh
RF=prompts/handoff/phase7/codex-rules-2026-12-10-review.md
REC=prompts/handoff/phase7/codex-rules-2026-12-10.md
OP=Docs/operator/codex-review-rules.md
DL=Docs/decisions/decision-log.md
AG=AGENTS.md
SG=.gemini/styleguide.md
CS=CURRENT-STATE.md
POR=Docs/plan-of-record.md
R40FILES="AGENTS.md .gemini/styleguide.md .github/instructions/firmware.instructions.md Docs/writing-guide/checklists/firmware.md Docs/architecture-overview.md prompts/prompt-index-and-workflow.md"
CODEXBOT="chatgpt-codex-connector[bot]"   # the login of the Codex review in GitHub (PR #253)
BOARDS=""
NAME="${1:-}"
case "$NAME" in sec2) LABEL="§2" ;; prepr) LABEL="PRE-PR" ;; A|B) LABEL="CHECKPOINT $NAME" ;; *) LABEL="$NAME" ;; esac
TMP="$(mktemp -d)" || { echo "⛔ CHECKPOINT FAILED - ${LABEL}: mktemp"; exit 1; }
trap 'rm -rf "$TMP"' EXIT
fail() { echo "⛔ CHECKPOINT FAILED - ${LABEL}: $1"; exit 1; }
sha() { sha256sum < "$1" | cut -d' ' -f1; }
COPY="f74de5b17ebac3dc1b11d68974f300fda18b97b4b24684cb1279c58adee771e4 AGENTS.md
cce6ad042b458a6d3a4710ac111f309194feca946a24d2130c1f6b7cdfb71de1 .gemini/styleguide.md
77a3f8ea3ecea4a14478bc3e9fa5952395248b436a7e50ab7029f220778c8bdc .github/instructions/firmware.instructions.md
d367f7f1afbeef08c6fd9240d3cc3419c27537409bbeb6092233170043d50fd7 Docs/writing-guide/checklists/firmware.md
9591d157073606d4aab3e6619fd7df5c5f8440929dfd29ad0b097a470021385a Docs/architecture-overview.md
1c7d840c9b21964b56314cad86ada9005d478c837dddb57035c844d003a930a7 prompts/prompt-index-and-workflow.md
8890ebc37033fbb2b9f8f9facde714efa6534ae62d1c0dc13b1200e66ca22707 Docs/decisions/decision-log.md
cdc93376d7d9eadafd42122d1f070b61be372e4c902a0c4854f40356d7ba3e8c Docs/development-process-guide.md
e7649a3e8b60261fe0e6b9198349db0a40dfcaddcdec049d89eb029892b498cd Docs/plan-of-record.md
f0055d3714039c59cd0f422d60abcde75d4efa6a5da882525ba54e53e980545b CURRENT-STATE.md
d2a704f5bdee3f1e22526e9590b68dc91329f200fa539f30e8125f644bd72215 prompts/handoff/phase7/codex-rules-2026-12-10.md
5c97af12146f5937eec0de340be80b46b4cdc2c345ddda0c04c28d9d82002d08 prompts/handoff/phase7/codex-rules-2026-12-10-review.md
e60091f068eaa1a634d410d0b04e98c4591d013dbc70b78eb323e749fef02a66 Docs/operator/codex-review-rules.md"   # the files of Task Group 1: <SHA-256> <path>, one per line
NEWFILES="$REC $RF $OP"
cd "$REPO" 2>/dev/null || fail "repository path $REPO"
# fence <file> <start of the line before the fence> <out>: the text between the next fence lines after that line.
fence() {
  python3 -I - "$1" "$2" "$3" <<'PYEOF'
import sys
lines = open(sys.argv[1], encoding="utf-8").read().split("\n")
hits = [i for i, l in enumerate(lines) if l.startswith(sys.argv[2])]
if len(hits) != 1:
    sys.exit("%d lines begin with the label" % len(hits))
i = hits[0] + 1
while i < len(lines) and not lines[i].startswith("```"):
    i += 1
j = i + 1
while j < len(lines) and lines[j] != "```":
    j += 1
if i >= len(lines) or j >= len(lines):
    sys.exit("no fenced text after the label")
open(sys.argv[3], "w", encoding="utf-8").write("\n".join(lines[i + 1:j]) + "\n")
PYEOF
}
scope_list() { git rev-parse --git-path scope-allowed.txt; }
same_as_prod() { test "$(git show "$PROD:$1" 2>/dev/null | sha256sum | cut -d' ' -f1)" = "$(sha "$1")"; }

# The values that must never appear in a text of the PR: every value of firmware/secrets.yaml but the two names, and
# $ESP_PASS, 8 characters or longer, read in one process and written one per line, with no name, to a file that goes when
# the block ends. The block prints no value. (This step needs no board and no login; it only screens for them.)
secrets_py() {
  cat > "$TMP/secrets.py" <<'PYEOF'
import os, re, sys
try:
    import yaml
except ImportError:
    print("ERROR python3 has no yaml module (python3-yaml)"); sys.exit()
try:
    y = yaml.safe_load(open("firmware/secrets.yaml", encoding="utf-8"))
except OSError:
    print("ERROR firmware/secrets.yaml cannot be read"); sys.exit()
except yaml.YAMLError:
    print("ERROR firmware/secrets.yaml is not valid YAML"); sys.exit()
if not isinstance(y, dict):
    print("ERROR firmware/secrets.yaml holds no mapping"); sys.exit()
# every value of the file except the names (the Wi-Fi name and the user name are no secret, and a user name can be a word
# of the text), and the password of the login; 8 characters or more (PR #252, inline Copilot)
vals = [str(v) for k, v in y.items() if v is not None and str(k) not in ("wifi_ssid", "gateway_mgmt_username")]
vals += [os.environ.get("ESP_PASS", "")]
vals = sorted({v for v in vals if len(v) >= 8}, key=len, reverse=True)
open(sys.argv[4], "w", encoding="utf-8").write("\n".join(vals) + ("\n" if vals else ""))
print("OK %d" % len(vals))
PYEOF
}
values() { # writes $TMP/values.txt
  secrets_py
  python3 -I "$TMP/secrets.py" values "$PROD" "$BOARDS" "$TMP/values.txt" > "$TMP/values.log" 2>&1
  grep -q '^OK ' "$TMP/values.log" || fail "the values of the secrets: $(sed 's/^ERROR //' "$TMP/values.log")"
}

b_sec2() {
  local f
  test "$(git branch --show-current)" = "$BRANCH" || fail "the branch is not $BRANCH"
  git fetch -q origin || fail "git fetch"
  test "$(git rev-parse origin/main)" = "$(git rev-parse "$PROD^{commit}" 2>/dev/null)" || fail "origin/main is not $PROD: main moved since production; the planning session renders the bundle again"
  test "$(git merge-base origin/main HEAD)" = "$(git rev-parse origin/main)" || fail "the branch does not start at origin/main: branch again from origin/main"
  test "$(git diff --name-only origin/main HEAD | sort | tr '\n' ' ')" = "$(printf '%s\n' "$P" "$CF" | sort | tr '\n' ' ')" || fail "the branch must change only $P and $CF (the commit of the setup file); it changes: $(git diff --name-only origin/main HEAD | head -n 4 | tr '\n' ' ')"
  test "$(cat VERSION)" = "7.7.1.5" || fail "VERSION is not 7.7.1.5"
  test -z "$(git status --porcelain)" || fail "the working tree is not clean"
  cmp -s "$P" "$SAVE/$PNAME" || fail "$P differs from $SAVE/$PNAME"
  cmp -s "$CF" "$SAVE/$CFNAME" || fail "$CF differs from $SAVE/$CFNAME"
  for f in python3 node npx git gh sha256sum; do command -v "$f" >/dev/null || fail "the tool $f is missing"; done
  python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3, 12) else 1)' || fail "python3 is older than 3.12"
  python3 -c 'import yaml' 2>/dev/null || fail "python3 has no yaml module (python3-yaml)"
  test -d node_modules/@playwright/test || fail "node_modules/@playwright/test is missing"
  gh auth status >/dev/null 2>&1 || fail "gh is not logged in"
  while read -r _ f; do
    [ -n "$f" ] || continue
    test -f "$SAVE/files/$f" || fail "the supplied file $SAVE/files/$f is missing"
    if [[ " $NEWFILES " == *" $f "* ]]; then
      test ! -e "$f" || fail "$f exists already: the planning session renders the bundle again"
    else
      same_as_prod "$f" || fail "$f changed since $PROD: the planning session renders the bundle again"
    fi
  done <<< "$COPY"
  fence "$P" "**2.1** " "$TMP/f.txt" || fail "the prompt has no single fenced text after '**2.1** '"
  values
  echo "§2 PASS"
}

b_scope() {
  local a
  a="$(scope_list)" || fail "git rev-parse"
  cat > "$a" <<'EOF'
prompts/handoff/phase7/codex-rules-2026-12-10-agent-prompt.md
prompts/handoff/phase7/codex-rules-2026-12-10-checks.sh
AGENTS.md
.gemini/styleguide.md
.github/instructions/firmware.instructions.md
Docs/writing-guide/checklists/firmware.md
Docs/architecture-overview.md
prompts/prompt-index-and-workflow.md
Docs/decisions/decision-log.md
Docs/development-process-guide.md
Docs/plan-of-record.md
CURRENT-STATE.md
prompts/handoff/phase7/codex-rules-2026-12-10.md
prompts/handoff/phase7/codex-rules-2026-12-10-review.md
Docs/operator/codex-review-rules.md
EOF
  test "$(grep -c . "$a")" = "15" || fail "the scope list does not hold 15 paths"
  echo "scope list written: 15 paths"
}

rec_ok() { # $1 the record: its text up to and including the heading of §6 is the supplied text's (sections 1 to 5 are fixed)
  python3 -I - "$SAVE/files/$REC" "$1" <<'PYEOF'
import sys
mark = "\n## §6 Review findings by severity\n"
a = open(sys.argv[1], encoding="utf-8").read()
b = open(sys.argv[2], encoding="utf-8").read()
if a.count(mark) != 1 or b.count(mark) != 1:
    sys.exit("the heading '## §6 Review findings by severity' is not once in the record")
if b.split(mark)[0] != a.split(mark)[0]:
    x = next((i for i, (p, q) in enumerate(zip(a.split(mark)[0].split("\n"), b.split(mark)[0].split("\n") + [""])) if p != q), 0)
    sys.exit("sections 1 to 5 of the record differ from the supplied text, from line %d" % (x + 1))
PYEOF
}

b_copy() { # copy [verify]: Task Group 1 copies the thirteen supplied files; verify (PRE-PR) checks them again
  local mode="${1:-}" want f n=0
  [ -z "$mode" ] || [ "$mode" = "verify" ] || fail "usage: copy [verify]"
  while read -r want f; do
    [ -n "$f" ] || continue
    if [ "$mode" != "verify" ]; then
      test "$(sha "$SAVE/files/$f")" = "$want" || fail "the supplied file $SAVE/files/$f differs from the bundle"
    fi
    if [ -f "$f" ] && [ "$(sha "$f")" = "$want" ]; then
      n=$((n + 1)); continue
    fi
    if [ "$f" = "$REC" ] && [ -f "$f" ] && rec_ok "$f" > "$TMP/rec.log" 2>&1; then
      n=$((n + 1)); continue   # copied before, then sections 6 to 8 written, as Task Group 2 says
    fi
    [ "$mode" != "verify" ] || fail "$f differs from its supplied text: a file that the block copy wrote was edited ($(tail -n 1 "$TMP/rec.log" 2>/dev/null))"
    if [[ " $NEWFILES " == *" $f "* ]]; then
      test ! -e "$f" || fail "$f exists and is not its supplied text"
      mkdir -p "$(dirname "$f")" || fail "cannot create the folder of $f"
    else
      same_as_prod "$f" || fail "$f is neither the file of $PROD nor its supplied text"
    fi
    cp "$SAVE/files/$f" "$f" || fail "cannot write $f"
    test "$(sha "$f")" = "$want" || fail "$f does not equal its supplied text after the copy"
    n=$((n + 1))
  done <<< "$COPY"
  test "$n" = "13" || fail "the list of the block copy holds $n files, not 13"
  if [ "$mode" = "verify" ]; then echo "copy verify PASS: 13 files"; return; fi
  echo "copied 13 files"
  echo "CHECKPOINT 0 PASS"
}

b_A() { # record §3: the decision log gains PLAN-073 to PLAN-077; the Code Review Rules; Rule 40 in six files; the styleguide's copy; R10's anchors
  local base
  base="$(git merge-base origin/main HEAD)" || fail "merge-base"
  git diff --quiet "$base" -- "$DL" && fail "$DL is unchanged: run the block copy first"
  git diff --no-color -U0 --no-renames "$base" -- "$DL" > "$TMP/dl.txt" || fail "git diff $DL"
  python3 -I - "$TMP/dl.txt" <<'PYEOF' || fail "$DL (see the line above)"
import re, sys
d = open(sys.argv[1], encoding="utf-8").read().split("\n")
minus = [l[1:] for l in d if l.startswith("-") and not l.startswith("--- ")]
plus = [l[1:] for l in d if l.startswith("+") and not l.startswith("+++ ")]
if len(minus) != 1 or not minus[0].startswith("_Updated: "):
    sys.exit("the decision log may lose only its line '_Updated: ...'; it loses %d lines" % len(minus))
rows = [re.match(r"^\| 2026-12-10 \| (PLAN-0\d\d) \| ", l) for l in plus if l.startswith("| ")]
ids = [m.group(1) if m else "?" for m in rows]
if ids != ["PLAN-073", "PLAN-074", "PLAN-075", "PLAN-076", "PLAN-077"]:
    sys.exit("the added rows must be PLAN-073 to PLAN-077 of 2026-12-10, in order; found " + ", ".join(ids))
if [l for l in plus if not l.startswith("| ") and not l.startswith("_Updated: ")]:
    sys.exit("the decision log gains a line that is no row")
PYEOF
  git show "$base:$AG" > "$TMP/ag-main.md" 2>/dev/null || fail "git show $base:$AG"
  python3 -I - "$AG" "$SG" "$TMP/ag-main.md" "$R40FILES" <<'PYEOF' || fail "AGENTS.md, Rule 40 or the styleguide (see the line above)"
import re, sys
ag_p, sg_p, main_p, files = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4].split()
rd = lambda p: open(p, encoding="utf-8").read()
ag, sg, agm = rd(ag_p), rd(sg_p), rd(main_p)
def sec(t, h):   # the text of a '## ' section, from its heading to the next '## ' heading, without the blank lines at its end
    m = re.findall(r"(?ms)^" + re.escape(h) + r"\n.*?(?=^## |\Z)", t)
    return m[0].rstrip("\n") if len(m) == 1 else None
bad = []
crr = sec(ag, "## Code Review Rules")
if crr is None:
    bad.append("AGENTS.md has the heading '## Code Review Rules' %d times, not once" % len(re.findall(r"(?m)^## Code Review Rules$", ag)))
else:
    rules = [l for l in crr.split("\n")[1:] if l.strip()]
    want = ("- History data, P1: ", "- Gates, P1: ", "- Secrets, P0: ")
    if len(rules) != 3 or any(not r.startswith(w) or "Safe path:" not in r for r, w in zip(rules, want)):
        bad.append("'## Code Review Rules' must hold three rules, '- History data, P1: ...', '- Gates, P1: ...', '- Secrets, P0: ...', in order, each with a 'Safe path:'")
if len(ag.split("\n")) - (1 if ag.endswith("\n") else 0) >= 200:
    bad.append("AGENTS.md has %d lines: PLAN-029 keeps it under 200" % (len(ag.split("\n")) - (1 if ag.endswith("\n") else 0)))
old = ["performing NVS operations", "NVS operations must NEVER", "NVS on httpd stack", "touching NVS", "NVS-heavy", "NVS-Heavy",
       "(read, write, erase)", "Never perform NVS work", "NVS operations still require", "for NVS handlers"]
new = re.compile(r"writes, erases, initializes or commits NVS|write, erase, initialize or commit NVS|NVS writes, erases, initialization and commits")
for f in files:
    t = rd(f)
    for o in old:
        if o in t:
            bad.append("%s keeps the old wording of Rule 40: '%s'" % (f, o))
    if not new.search(t) or "PLAN-075" not in t:
        bad.append("%s lacks the new wording of Rule 40 or PLAN-075" % f)
for h in ("## Critical Rules", "## Code Review Checklist", "## Severity Classification"):
    if sec(ag, h) is None or sec(ag, h) != sec(sg, h):
        bad.append(".gemini/styleguide.md does not copy the section '%s' of AGENTS.md word for word (PLAN-039)" % h)
if sec(ag, "## Device Testing") is None or sec(ag, "## Device Testing") != sec(agm, "## Device Testing"):
    bad.append("the section '## Device Testing' of AGENTS.md differs from main: R10's item 6.6 anchors on it")
if bad:
    sys.exit("; ".join(bad[:4]) + ("; and %d more" % (len(bad) - 4) if len(bad) > 4 else ""))
PYEOF
  # the anchors of R10's check file (prompts/phase7/v7.7.2.1-checks.sh on main: the anchors of Task Group 6, por_ok and b_D)
  sed -n 3p "$CS" | grep -q '^_Last verified: ' && sed -n 4p "$CS" | grep -q '^_Next action: ' || fail "R10's anchors: lines 3 and 4 of $CS are '_Last verified: ...' and '_Next action: ...'"
  python3 -I - "$CS" "$POR" "$AG" <<'PYEOF' || fail "R10's anchors (see the line above)"
import sys
cs, por, ag = (open(p, encoding="utf-8").read().split("\n") for p in sys.argv[1:4])
bad = []
for x in ("- **Current version:** 7.7.1.5", "## What Just Shipped (last 3 steps)", "## Unimplemented Recommendations"):
    if cs.count(x) != 1:
        bad.append("'%s' is not once a line of CURRENT-STATE.md" % x)
for k in ("| sat-c6-4m-184 |", "| sat-s3-4m-173 |", "| esp32-c3-multi |", "| agg-s3-16m-1 |", "| PR #249 review A Q2 |",
          "| PR #249 review C Q1 |", "| Operator decision 2026-11-24 (PLAN-047) |", "| R18a lessons (R8r record, §5) |",
          "| PR #252 reviews (check file) |", "| C6 flash |", "1. **", "2. **"):
    if sum(1 for l in cs if l.startswith(k)) != 1:
        bad.append("no single line of CURRENT-STATE.md begins '%s'" % k)
for k in ("| 13 | R9 |", "| 14 | R10 |"):
    if sum(1 for l in por if l.startswith(k)) != 1:
        bad.append("no single row of the plan of record begins '%s'" % k)
i = [n for n, l in enumerate(por) if l == "## 2. You are here"]
if len(i) != 1 or por[i[0] + 1] != "" or not por[i[0] + 2].strip() or por[i[0] + 3] != "" or not por[i[0] + 4].startswith("## 3."):
    bad.append("section 2 of the plan of record is not its heading, a blank line, one paragraph line and a blank line before '## 3.'")
if sum(1 for l in ag if l == "- S3 aggregator: `192.168.120.191`") != 1:
    bad.append("the line '- S3 aggregator: `192.168.120.191`' is not once in AGENTS.md")
if bad:
    sys.exit("; ".join(bad[:4]))
PYEOF
  echo "CHECKPOINT A PASS: decision log +5 rows (PLAN-073 to PLAN-077), no row lost; AGENTS.md has Code Review Rules with 3 rules and under 200 lines; Rule 40 has the new wording in 6 files and the old in none; the styleguide copies AGENTS.md; R10's anchors hold"
}

b_B() { # B [final]: the record: sections 1 to 5 fixed; sections 6, 7 and 8 written; §7 holds the metric table of 2.1 verbatim;
        # final (run by body <PR#> final): no pending in §6, a screen line, the line codex PASS, a value in each row of the agent
  local mode="${1:-}"
  [ -z "$mode" ] || [ "$mode" = "final" ] || fail "usage: B [final]"
  rec_ok "$REC" > "$TMP/rec.log" 2>&1 || fail "$(tail -n 1 "$TMP/rec.log")"
  fence "$P" "**2.1** " "$TMP/metrics.txt" || fail "the prompt has no single fenced text after '**2.1** '"
  python3 -I - "$REC" "$TMP/metrics.txt" "$mode" <<'PYEOF' || fail "the record (see the line above)"
import re, sys
t = open(sys.argv[1], encoding="utf-8").read()
heads = re.findall(r"(?m)^## (§\d+) ", t)
if heads != ["§1", "§2", "§3", "§4", "§5", "§6", "§7", "§8"]:
    sys.exit("the record needs the sections §1 to §8, each once, in order; found " + ", ".join(heads))
parts = re.split(r"(?m)^## §[678] .*$", t)
for name, body in zip(("§6", "§7", "§8"), parts[-3:]):
    if not [l for l in body.split("\n") if l.strip()]:
        sys.exit("section %s of the record is empty" % name)
sec7 = parts[-2].split("\n")
for line in open(sys.argv[2], encoding="utf-8").read().rstrip("\n").split("\n"):
    if line not in sec7:
        sys.exit("section §7 of the record lacks the line of 2.1: " + line[:90])
if "pending" in parts[-2].lower():
    sys.exit("section §7 of the record still says pending")
for label in ("| Fix-cycle commits after the first review round | ", "| Defects that escaped the prompt gates into agent execution | ",
              "| Defects that escaped to devices | "):   # the three rows of 2.1 that the agent writes
    if sum(1 for l in sec7 if l.startswith(label)) != 1:
        sys.exit("section §7 of the record needs one row that begins '%s'" % label.strip())
if "| Round | Reviewers | Head reviewed | Findings by severity | Disposition |" not in parts[-3].split("\n"):
    sys.exit("section §6 of the record lacks the table header of 2.2")
codex = [l for l in parts[-3].split("\n") if l.startswith("The Codex review after review B: ")]
if len(codex) != 1:
    sys.exit("section §6 of the record needs one line 'The Codex review after review B: ...' of 2.2")
if sys.argv[3] == "final":
    if "pending" in parts[-3].lower():
        sys.exit("section §6 of the record still says pending: fill the rounds and the line of the Codex review")
    if not [l for l in parts[-3].split("\n") if l.startswith("screen PASS at ") or (l.startswith("screen of ") and l.endswith(": PASS"))]:
        sys.exit("section §6 of the record holds no line of a screen run (2.2)")
    if not codex[0].startswith("The Codex review after review B: codex PASS: "):
        sys.exit("the line of the Codex review in section §6 does not hold the line codex PASS of the block codex")
    for label in ("| Fix-cycle commits after the first review round | ", "| Defects that escaped the prompt gates into agent execution | ",
                  "| Defects that escaped to devices | "):
        row = [l for l in sec7 if l.startswith(label)][0]
        if not row[len(label):].strip().strip("|").strip():
            sys.exit("the row '%s' of section §7 has no value" % label.strip())
if "Findings against R10's prompt or check file: reported for R10's pre-dispatch gate (record §2, last paragraph)" not in parts[-1].split("\n"):
    sys.exit("section §8 of the record lacks the line of 2.3 on R10's prompt and check file")
PYEOF
  echo "CHECKPOINT B PASS${mode:+ (final)}"
}
# The screen of the added lines (PRE-PR): a key, password or token literal, as the key screen of review B finds it, and any
# value of firmware/secrets.yaml or of the login variables. It prints the file and the line number, never the value.
screen_added() { # $1 base
  values
  git diff --no-color -U0 --no-renames "$1" HEAD > "$TMP/diff.txt" || fail "git diff"
  keyscreen_py
  python3 -I - "$TMP/diff.txt" "$TMP/values.txt" "$TMP/keyscreen.py" <<'PYEOF' || fail "the screen of the added lines (see the line above)"
import importlib.util, re, sys
spec = importlib.util.spec_from_file_location("keyscreen", sys.argv[3]); ks = importlib.util.module_from_spec(spec); spec.loader.exec_module(ks)
vals = [v for v in open(sys.argv[2], encoding="utf-8").read().split("\n") if v]
f, n, bad = "", 0, []
for l in open(sys.argv[1], encoding="utf-8", errors="replace").read().split("\n"):
    if l.startswith("+++ b/"):
        f = l[6:]; continue
    m = re.match(r"^@@ -\S+ \+(\d+)", l)
    if m:
        n = int(m.group(1)); continue
    if l.startswith("+") and not l.startswith("+++"):
        if ks.KEY.search(l[1:]):
            bad.append("%s line %d: a key, password or token literal" % (f, n))
        if any(v in l for v in vals):
            bad.append("%s line %d: a value of firmware/secrets.yaml or of the login variables" % (f, n))
        n += 1
if bad:
    sys.exit("; ".join(bad[:5]) + ("; and %d more" % (len(bad) - 5) if len(bad) > 5 else ""))
PYEOF
}
keyscreen_py() { # the key screen of review B (R8, PLAN-047), also for the PRE-PR screen
  cat > "$TMP/keyscreen.py" <<'PYEOF'
import re
# A key, password or token literal (PLAN-047): a quoted value of 4 or more characters without a space after a password-like name; a quoted
# value of 16 or more after a key-, token- or secret-like name; an unquoted whole-line YAML value after such a name; a long
# mixed value after a credential name; a GitHub token. A reference ($VAR, !secret, <placeholder>, {template}) is no literal.
KEY = re.compile(r"""\w*(?:password|passwd|pass|pwd)["']?\s*[:=]\s*["'](?![!$<{])[^"'\s]{4,}"""
                 r"""|\w*(?:key|token|secret)["']?\s*[:=]\s*["'](?![!$<{])[A-Za-z0-9+/=_.-]{16,}"""
                 r"""|^[-+ ]?\s*\w*(?:password|passwd|pass|pwd)\s*:\s*(?![!$<{"'#])\S{4,}\s*$"""
                 r"""|^[-+ ]?\s*\w*(?:key|token|secret)\s*:\s*(?![!$<{])[A-Za-z0-9+/=_.-]{16,}\s*$"""
                 r"""|\w*(?:api[_-]?key|password|passwd|pass|token|secret)\s*[:=]\s*(?=[A-Za-z0-9+/=_.-]*[0-9])(?=[A-Za-z0-9+/=_.-]*[A-Za-z])[A-Za-z0-9+/=_.-]{20,}"""
                 r"""|\bgh[pousr]_[A-Za-z0-9]{30,}|\bgithub_pat_[A-Za-z0-9_]{40,}""", re.I)
def hits(name, text):
    return ["%s line %d" % (name, n) for n, line in enumerate(text.split("\n"), 1) if KEY.search(line)]
def discussion(gh, pages, rn, repo, pr, pull):
    """The PR text and discussion that review B may read: title, body, reviews, review comments, comments."""
    reviews = pages("repos/%s/pulls/%s/reviews" % (repo, pr))
    review_comments = pages("repos/%s/pulls/%s/comments" % (repo, pr))
    comments = pages("repos/%s/issues/%s/comments" % (repo, pr))
    return [("pr-title", pull["title"]), ("pr-body", pull.get("body") or ""),
            ("reviews", "\n\n".join("%s %s: %s" % (r["user"]["login"], r["state"], r.get("body") or "") for r in reviews)),
            ("review-comments", "\n\n".join(rn.review_comment(c) for c in review_comments)),
            ("comments", "\n\n".join("%s: %s" % (c["user"]["login"], c.get("body") or "") for c in comments))]
def added(diff):
    """The diff without its deleted and unchanged context lines (R18a): they are the text of main, which git history keeps
    public (the old literals that this step removes, the placeholder values of CI). The added lines and the headers of
    files and hunks are screened, as the PRE-PR gate screens the added lines."""
    keep = [l for l in diff.split("\n") if not ((l.startswith("-") and not l.startswith("--- ")) or l.startswith(" "))]
    return "\n".join(keep), diff.count("\n") + 1 - len(keep)
def refused(rn, data, diff=None):
    """The first refusal of the runner's screen or of the key screen, or None."""
    try:
        if diff is not None:
            rn.screen("diff", diff, diff=True)
        for name, content in data:
            rn.screen(name, content)
    except (rn.Refused, rn.Failed) as e:
        return "%s" % e
    for name, content in ([("diff", diff)] if diff is not None else []) + data:
        bad = hits(name, content)
        if bad:
            return "%s: a key, password or token literal" % bad[0]
    return None
def digest(data):
    import hashlib
    return hashlib.sha256("\n\0".join(c for _, c in data).encode("utf-8")).hexdigest()
PYEOF
}

# The block screen (R18a audit round 1, L4): before each push, the screen of the added lines of the branch; with a file, before
# the agent posts it (the PR body or a comment), any value of firmware/secrets.yaml or of the login variables in that file.
b_screen() { # screen [<file>]
  local base
  if [ -n "${1:-}" ]; then
    test -f "$1" || fail "usage: screen [<file>]: $1 is not a file"
    values
    keyscreen_py
    python3 -I - "$1" "$TMP/values.txt" "$TMP/keyscreen.py" <<'PYEOF' || fail "$1 (see the line above): do not post it; remove it from the file"
import importlib.util, re, sys
spec = importlib.util.spec_from_file_location("keyscreen", sys.argv[3]); ks = importlib.util.module_from_spec(spec); spec.loader.exec_module(ks)
vals = [v for v in open(sys.argv[2], encoding="utf-8").read().split("\n") if v]
lines = open(sys.argv[1], encoding="utf-8", errors="replace").read().split("\n")
bad = [str(i) for i, l in enumerate(lines, 1) if any(v in l for v in vals)]
if bad:
    sys.exit("a value of firmware/secrets.yaml or of the login variables on line " + ", ".join(bad[:5]))
bad = [str(i) for i, l in enumerate(lines, 1) if ks.KEY.search(l)]
if bad:
    sys.exit("a key, password or token literal on line " + ", ".join(bad[:5]))
bad = [str(i) for i, l in enumerate(lines, 1) if re.search(r"(^|[^A-Za-z0-9_.])@(codex|copilot|claude|gemini)([^A-Za-z0-9_]|$)", l, re.I)]
if bad:
    sys.exit("an at-mention of a bot on line " + ", ".join(bad[:5]) + " (PLAN-049): write the name without the at sign")
PYEOF
    echo "screen PASS: $1"; return
  fi
  git fetch -q origin || fail "git fetch"
  base="$(git merge-base origin/main HEAD)" || fail "merge-base"
  screen_added "$base"
  echo "screen PASS at $(git rev-parse HEAD)"
}
b_prepr() {
  local base rc n x
  local -a f
  git fetch -q origin || fail "git fetch"
  python3 scripts/scope-gate.py --allowed "$(scope_list)" --target origin/main \
    || { rc=$?; echo "PRE-PR GATE FAILED (scope-gate exit $rc) - STOP"; exit "$rc"; }
  test -z "$(git status --porcelain)" || fail "uncommitted changes: commit before this gate"
  base="$(git merge-base origin/main HEAD)" || fail "merge-base"
  test "$(git diff --name-status --no-renames "$base" HEAD | grep -vc '^[MA]')" = "0" || fail "a file was deleted or changed its type"
  test "$(cat VERSION)" = "7.7.1.5" || fail "VERSION is not 7.7.1.5"
  cmp -s "$P" "$SAVE/$PNAME" || fail "the prompt differs from the saved one"
  cmp -s "$CF" "$SAVE/$CFNAME" || fail "the check file differs from the saved one"
  ( b_copy verify ) || exit 1
  ( b_A ) || exit 1
  ( b_B ) || exit 1
  screen_added "$base"
  # no at-mention of a bot in an added line (PLAN-049, decision 3)
  x="$(git diff --no-color -U0 "$base" HEAD | grep -E '^\+[^+]' | grep -iE '(^|[^[:alnum:]_.])@(codex|copilot|claude|gemini)([^[:alnum:]_]|$)' | head -n 3)"
  test -z "$x" || fail "an added line holds an at-mention of a bot (PLAN-049): $(head -c 160 <<< "$x" | tr '\n' ' ')"
  mapfile -t f < <(git diff --name-only --no-renames --diff-filter=d "$base" HEAD)
  bash scripts/lint-prompts.sh --baseline origin/main "${f[@]}" > "$TMP/lint.log" 2>&1; rc=$?
  n="$(grep -v '^EXISTING' "$TMP/lint.log" | grep -c 'L11')"
  test "$n" = "0" || fail "rule L11 finds a new login literal in a changed file ($n lines)"
  test "$rc" = "0" || fail "lint of the changed files ended with exit $rc: $(grep -m2 -E 'ERROR|L[0-9]+' "$TMP/lint.log" | tr '\n' '|')"
  bash scripts/preflight.sh || fail "preflight"
  test -z "$(git status --porcelain)" || fail "preflight changed files in the tree: $(git status --porcelain | tr '\n' ' ')"
  echo "PRE-PR PASS at $(git rev-parse HEAD)"
}
# --- review round: the blocks inline, codex and body (PLAN-043 to PLAN-049, PLAN-073; as in the check file of R9, with the rounds of this step) ---
# They read the PR through `gh api` and change nothing; body also reads the secret values, inside one process, to find them in the PR text.
b_inline() { # inline <PR#>: waits for Copilot and Gemini, at most 5 minutes per run and 30 minutes in all; names a post of Codex
  local pr="${1:-}" t0 now out rc
  [[ "$pr" =~ ^[0-9]+$ ]] || fail "usage: inline <PR#>"
  t0="$(date -u +%s)" || fail "date"
  while :; do
    gh api "repos/$GHREPO/pulls/$pr" > "$TMP/pull.json" 2> "$TMP/gh.err" \
      && gh api "repos/$GHREPO/pulls/$pr/reviews?per_page=100" > "$TMP/reviews.json" 2>> "$TMP/gh.err" \
      && gh api "repos/$GHREPO/issues/$pr/comments?per_page=100" > "$TMP/comments.json" 2>> "$TMP/gh.err" \
      || fail "gh api cannot read PR #$pr: $(head -c 200 "$TMP/gh.err" | tr '\n' ' ')"
    now="$(date -u +%s)" || fail "date"
    out="$(python3 -I - "$TMP" "$now" <<'PYEOF'
import json, re, sys
from datetime import datetime, timezone
d, now = sys.argv[1], int(sys.argv[2])
pull = json.load(open(d + "/pull.json", encoding="utf-8"))
reviews = json.load(open(d + "/reviews.json", encoding="utf-8"))
comments = json.load(open(d + "/comments.json", encoding="utf-8"))
def t(s):
    return int(datetime.strptime(s, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=timezone.utc).timestamp())
def who(x):
    return (x.get("user") or {}).get("login", "")
if pull.get("draft"):
    print("the PR is still a draft: run gh pr ready first"); sys.exit(2)
starts = [t(c["created_at"]) for c in comments if (c.get("body") or "").strip() == "/gemini review"]
if not starts:
    print("no comment '/gemini review' on the PR: post it first"); sys.exit(2)
if len(reviews) >= 100 or len(comments) >= 100:
    print("the PR has 100 or more reviews or comments: this block reads only the first 100"); sys.exit(2)
start, head = max(starts), pull["head"]["sha"]
posted = {}
def seen(name, commit, when, text):
    # A review of the head counts. A review of another commit counts as history when it came before
    # '/gemini review' and stops the block when it came after it: then a commit was pushed during the round.
    if commit and not head.startswith(commit):
        if when < start or name == "Codex":  # Codex is not waited for (PLAN-049): a post of another commit is skipped
            return
        print("%s reviewed %s, not the head %s: a commit was pushed during the inline round" % (name, commit, head)); sys.exit(2)
    posted.setdefault(name, text)
for r in reviews:
    if r.get("state") == "PENDING" or not r.get("submitted_at"):
        continue
    name = {"gemini-code-assist[bot]": "Gemini", "copilot-pull-request-reviewer[bot]": "Copilot",
            "chatgpt-codex-connector[bot]": "Codex"}.get(who(r))
    if not name or (name == "Gemini" and t(r["submitted_at"]) < start):
        continue
    note = " (incomplete: Copilot could not complete its review, PLAN-032)" if name == "Copilot" and "unable to complete" in (r.get("body") or "") else ""
    seen(name, r.get("commit_id") or "", t(r["submitted_at"]), "%s: review %s on %s%s" % (name, r["id"], (r.get("commit_id") or "")[:7], note))
for c in comments:
    b = c.get("body") or ""
    if who(c) != "chatgpt-codex-connector[bot]":
        continue
    if "<!-- codex-review-receipt" in b:
        m = re.search(r"Reviewed commit:\*\* `([0-9a-f]{7,40})`", b)
        seen("Codex", m.group(1) if m else "", t(c["created_at"]), "Codex: receipt comment %s" % c["id"])
    m = re.search(r"<!-- codex-review-state:v1 (\{.*?\}) -->", b)
    if m:
        try:
            cr = json.loads(m.group(1)).get("code_review") or {}
        except ValueError:
            cr = {}
        if cr.get("status") == "completed" and cr.get("commit_sha") and head.startswith(cr["commit_sha"]):
            # the status comment counts on the head only and never stops the block: Codex edits it in place
            posted.setdefault("Codex", "Codex: status comment %s, completed on %s" % (c["id"], cr["commit_sha"][:7]))
for n in ("Copilot", "Gemini"):
    print(posted.get(n, "%s: not posted" % n))
print(posted.get("Codex", "Codex: not posted (its automatic review is not waited for, PLAN-049)"))
need = [n for n in ("Copilot", "Gemini") if n in posted]
left = 30 - (now - start) // 60
if len(need) == 2:
    sys.exit(0)
if left <= 0:
    print("30 minutes have passed since '/gemini review'; the reviewers that did not post are named above"); sys.exit(0)
print("%d of 2 posted; %d minutes left" % (len(need), left)); sys.exit(3)
PYEOF
)"; rc=$?
    case "$rc" in
      0) echo "$out"; echo "inline PASS"; return 0 ;;
      3) if [ $((now - t0)) -ge 240 ]; then echo "$out"; echo "inline WAIT: run this block again"; return 0; fi   # 240 s + one sleep of 30 s + the requests: under 5 minutes in one run (audit round 1, L14)
         echo "inline: waiting, $(tail -n 1 <<< "$out")"
         sleep 30 ;;
      *) fail "$out" ;;
    esac
  done
}

b_codex() { # codex <PR#>: the operator's one Codex request (PLAN-074) and the Codex review of the head that it asked for
  local pr="${1:-}" out i
  [[ "$pr" =~ ^[0-9]+$ ]] || fail "usage: codex <PR#>"
  for i in 1 2 3 4 5 6 7 8 9; do   # at most 5 minutes in one run (PLAN-056): 8 waits of 30 s
    gh api "repos/$GHREPO/pulls/$pr" > "$TMP/pull.json" 2> "$TMP/gh.err" \
      && gh api "repos/$GHREPO/issues/$pr/comments?per_page=100" > "$TMP/comments.json" 2>> "$TMP/gh.err" \
      && gh api "repos/$GHREPO/pulls/$pr/reviews?per_page=100" > "$TMP/reviews.json" 2>> "$TMP/gh.err" \
      && gh api "repos/$GHREPO/pulls/$pr/comments?per_page=100" > "$TMP/rcomments.json" 2>> "$TMP/gh.err" \
      || fail "gh api cannot read PR #$pr: $(head -c 200 "$TMP/gh.err" | tr '\n' ' ')"
    out="$(python3 -I - "$TMP" "$CODEXBOT" <<'PYEOF'
import json, re, sys
d, bot = sys.argv[1], sys.argv[2]
ld = lambda n: json.load(open("%s/%s.json" % (d, n), encoding="utf-8"))
pull, comments, reviews, rcomments = ld("pull"), ld("comments"), ld("reviews"), ld("rcomments")
head = pull["head"]["sha"]
if max(len(comments), len(reviews), len(rcomments)) >= 100:
    print("FAIL the PR has 100 or more comments, reviews or review-thread comments: this block reads only the first 100"); sys.exit()
isbot = lambda u: (u or {}).get("type") == "Bot" or ((u or {}).get("login") or "").endswith("[bot]")
REQ = "\x40codex review"   # the request as OpenAI's page writes it; this file does not hold it as text (PLAN-049)
req = [c for c in comments if not isbot(c.get("user")) and (c.get("body") or "").strip() == REQ]
if len(req) != 1:
    print("FAIL the operator's Codex request is on the PR %d times; PLAN-074 allows it once, after the assessment of review B: the operator posts it as the operator page says, or deletes the extra one" % len(req)); sys.exit()
req = req[0]
rb = [c for c in comments if re.match(r"## Review B\s*[-–—:]", (c.get("body") or "").lstrip())]
if not rb or min(c["created_at"] for c in rb) > req["created_at"]:
    print("FAIL the Codex request came before review B was posted: PLAN-074 asks for it after the assessment of review B; send this line to the planning session"); sys.exit()
summ = [c for c in comments if (c.get("user") or {}).get("login") == bot and "codex-review-state:v1" in (c.get("body") or "")]
state = None
for c in summ:
    m = re.search(r"codex-review-state:v1 (\{.*?\}) -->", c.get("body") or "")
    if m:
        try:
            st = json.loads(m.group(1)).get("code_review") or {}
        except ValueError:
            continue
        if state is None or c["updated_at"] > state[0]:
            state = (c["updated_at"], st)
if state is None or state[0] < req["created_at"]:
    print("WAIT no Codex review summary after the request of %s yet" % req["created_at"]); sys.exit()
st = state[1]
if st.get("status") != "completed":
    print("WAIT the Codex review is %s" % st.get("status")); sys.exit()
if st.get("commit_sha") != head:
    print("FAIL Codex reviewed %s, not the head %s: a commit came after the request; STOP and send this line to the planning session" % ((st.get("commit_sha") or "?")[:12], head[:12])); sys.exit()
mine = [r for r in reviews if (r.get("user") or {}).get("login") == bot and r.get("commit_id") == head and (r.get("submitted_at") or "") >= req["created_at"]]
ids = {r["id"] for r in mine}
found = []
for c in rcomments:
    if c.get("pull_request_review_id") in ids:
        t = c.get("body") or ""
        p = re.search(r"!\[(P\d) Badge\]", t)
        title = re.search(r"</sub></sub>\s*(.*?)\*\*", t)
        found.append((p.group(1) if p else "P?", c["id"], (title.group(1).strip() if title else t.strip().split("\n")[0])[:100]))
note = ""
if st.get("has_any_findings") and not found:
    if not mine:
        print("WAIT the summary says Codex has findings, and no review of the head is posted yet"); sys.exit()
    note = "; findings only in the body of review %s: read it" % ", ".join(str(r["id"]) for r in mine)   # internal round 1, Q1
count = {k: sum(1 for f in found if f[0] == k) for k in ("P0", "P1", "P2", "P3")}
other = len(found) - sum(count.values())
line = "codex PASS: Codex reviewed %s after the operator's request; findings P0 %d, P1 %d, P2 %d, P3 %d%s" % (
    head, count["P0"], count["P1"], count["P2"], count["P3"], ((", without a priority %d" % other) if other else "") + note)
print(line)
for f in sorted(found):
    print("  %s review comment %s: %s" % (f[0], f[1], f[2]))
PYEOF
)" || fail "the Codex review (python3)"
    case "$out" in
      "codex PASS:"*) echo "$out"; return ;;
      FAIL*) fail "${out#FAIL }" ;;
      WAIT*) [ "$i" = "9" ] && { echo "codex WAIT: run this block again (${out#WAIT })"; return; }; sleep 30 ;;
      *) fail "unexpected output: $(head -c 200 <<< "$out")" ;;
    esac
  done
}

b_body() { # body <PR#> [final]: the PR body after a round, or before the merge
  local pr="${1:-}" mode="${2:-}" out head
  [[ "$pr" =~ ^[0-9]+$ ]] || fail "usage: body <PR#> [final]"
  [ -z "$mode" ] || [ "$mode" = "final" ] || fail "usage: body <PR#> [final]"
  gh api "repos/$GHREPO/pulls/$pr" > "$TMP/pull.json" 2> "$TMP/gh.err" \
    && gh api "repos/$GHREPO/issues/$pr/comments?per_page=100" > "$TMP/comments.json" 2>> "$TMP/gh.err" \
    && gh api "repos/$GHREPO/pulls/$pr/reviews?per_page=100" > "$TMP/reviews.json" 2>> "$TMP/gh.err" \
    && gh api "repos/$GHREPO/pulls/$pr/comments?per_page=100" > "$TMP/rcomments.json" 2>> "$TMP/gh.err" \
    || fail "gh api cannot read PR #$pr: $(head -c 200 "$TMP/gh.err" | tr '\n' ' ')"
  echo '{"check_runs": []}' > "$TMP/checks.json"
  values
  if [ "$mode" = "final" ]; then
    ( b_B final ) || exit 1   # the record is complete (internal round 1, M4)
    head="$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["head"]["sha"])' "$TMP/pull.json")" || fail "the head of PR #$pr"
    gh api "repos/$GHREPO/commits/$head/check-runs?per_page=100" > "$TMP/checks.json" 2>> "$TMP/gh.err" \
      || fail "gh api cannot read the check runs of $head: $(head -c 200 "$TMP/gh.err" | tr '\n' ' ')"
  fi
  out="$(python3 -I - "$TMP" "$mode" "$ROUNDS" "$CHECKS" "$CRITERIA" "$CLOSING" "$P" "$CODEXBOT" <<'PYEOF'
import json, re, sys
d, mode, rounds, checks = sys.argv[1], sys.argv[2], sys.argv[3].split("|"), sys.argv[4].split("|")
criteria, closing, prompt, codexbot = int(sys.argv[5]), sys.argv[6], sys.argv[7], sys.argv[8]
REQ = "\x40codex review"   # the operator's one Codex request (PLAN-074); this file does not hold it as text (PLAN-049)
norm = lambda t: re.sub(r"\s+", " ", t).strip()
sec7 = open(prompt, encoding="utf-8").read().split("\n## §7 — ", 1)[1].split("\n## §8 — ", 1)[0]
canon = [norm(l[6:]) for l in sec7.split("\n") if l.startswith("- [ ] ")]
if len(canon) != criteria:
    bad0 = ["section 7 of %s holds %d criteria, not %d" % (prompt, len(canon), criteria)]
else:
    bad0 = []
pull = json.load(open(d + "/pull.json", encoding="utf-8"))
comments = json.load(open(d + "/comments.json", encoding="utf-8"))
runs = json.load(open(d + "/checks.json", encoding="utf-8")).get("check_runs") or []
body, head, bad = (pull.get("body") or "").replace("\r\n", "\n"), pull["head"]["sha"], bad0
if len(comments) >= 100:
    bad.append("the PR has 100 or more comments: this block reads only the first 100")
heads = [h for h in re.findall(r"(?m)^## (.+?)\s*$", body)]
want = ["Pre-Implementation Verification", "Per-Item Verification", "Acceptance Criteria", "Files Modified", "Round Summary"]
got = [h for h in heads if h in want]
if got[:5] != want or len(got) != 5:
    bad.append("the body needs the headings ## " + ", ## ".join(want) + ", each once, in this order; found: " + ", ".join(got))
pre = re.findall(r"PRE-PR PASS at ([0-9a-f]{40})", body)
if not pre or pre[-1] != head:
    bad.append("the last 'PRE-PR PASS at <commit>' of the body is %s, not the head %s" % (pre[-1] if pre else "missing", head))
for l in body.split("\n"):
    if re.match(r"^\s*[-*] \[[xX]\]", l) and "pending" in l.lower():
        bad.append("a ticked criterion says pending: " + l.strip()[:120])
    if mode == "final" and re.match(r"^\s*[-*] \[ \]", l):
        bad.append("a criterion is not ticked: " + l.strip()[:120])
ac = re.search(r"(?ms)^## Acceptance Criteria\s*$(.*?)(?=^## |\Z)", body)
boxes = [norm(re.sub(r"^\s*[-*] \[[xX]\]", "", l)) for l in (ac.group(1) if ac else "").split("\n") if re.match(r"^\s*[-*] \[[xX]\]", l)]
if mode == "final":
    for c in canon:   # each criterion of section 7, as the prompt writes it, once and ticked; evidence may follow it
        n = sum(1 for b in boxes if b.startswith(c))
        if n != 1:
            bad.append("the section Acceptance Criteria holds the criterion %d time(s) ticked, not once: %s" % (n, c[:100]))
# no at-mention of a bot (PLAN-049, decision 3): the body, and each comment and review whose author is no bot
MENTION = re.compile(r"(?i)(?<![\w.])@(?:codex|copilot|claude|gemini)(?!\w)")
reviews = json.load(open(d + "/reviews.json", encoding="utf-8"))
rcomments = json.load(open(d + "/rcomments.json", encoding="utf-8"))   # the comments of review threads (internal round 1, M6)
if len(reviews) >= 100 or len(rcomments) >= 100:
    bad.append("the PR has 100 or more reviews or review-thread comments: this block reads only the first 100")
if MENTION.search(body):
    bad.append("the PR body holds an at-mention of a bot: %s; name the bot without the at sign (PLAN-049)" % MENTION.search(body).group(0))
isbot = lambda u: (u or {}).get("type") == "Bot" or ((u or {}).get("login") or "").endswith("[bot]")
req = [c for c in comments if not isbot(c.get("user")) and (c.get("body") or "").strip() == REQ]
if len(req) > 1:
    bad.append("the operator's Codex request is on the PR %d times; PLAN-074 allows it once: the operator deletes the extra one" % len(req))
for x in comments + reviews + rcomments:
    u = x.get("user") or {}
    if x in req[:1]:
        continue   # the operator's one Codex request is a command, not a mention (PLAN-074)
    if u.get("type") != "Bot" and not (u.get("login") or "").endswith("[bot]") and MENTION.search(x.get("body") or ""):
        bad.append("the comment or review %s of %s holds an at-mention of a bot (%s): the operator edits it, or deletes it (PLAN-049)" % (x.get("id"), u.get("login"), MENTION.search(x.get("body") or "").group(0)))
vals = [v for v in open(d + "/values.txt", encoding="utf-8").read().split("\n") if v]
for name, text in [("the PR body", body)] + [("the comment or review %s" % x.get("id"), x.get("body") or "") for x in comments + reviews + rcomments]:
    if any(v in text for v in vals):
        bad.append("%s holds a value of firmware/secrets.yaml or of the login variables: the operator deletes or edits it at once (SEC-003)" % name)
if [l for l in body.rstrip().split("\n") if l.strip()][-1:] != [closing]:
    bad.append("the last line of the body is not '%s'" % closing)
m = re.search(r"(?ms)^## Round Summary\s*$(.*?)(?=^## |\Z)", body)
rows = {}
for l in (m.group(1) if m else "").split("\n"):
    for r in rounds:
        if l.startswith("| %s |" % r):
            rows.setdefault(r, []).append(l)
def reviews_of(r):   # the posted reviews of round r: a comment whose first line is '## Review X - ...' (or a dash or colon)
    return [(c.get("body") or "").replace("\r\n", "\n").lstrip() for c in comments
            if re.match(r"## %s\s*[-\u2013\u2014:]" % re.escape(r), (c.get("body") or "").lstrip())]
def reviewed(t):   # the field Head reviewed of the header table of a review (rule 9 of the review file): a commit of 7 to 40 hex, or None
    rows = []          # every table row before the first '### ' heading, as reviewb <PR#> answer reads it (Neon audit, M-2)
    for line in t.split("\n")[1:]:
        if line.startswith("### "):
            break
        if line.strip().startswith("|"):
            rows.append([c.strip() for c in line.strip().strip("|").split("|")])
    v = [c[1].strip("`* ") for c in rows if len(c) >= 2 and c[0].strip("`* ") == "Head reviewed"]
    return v[0] if len(v) == 1 and re.fullmatch(r"[0-9a-f]{7,40}", v[0]) else None   # a short commit counts too (internal round 3, L6)
codex_sha = None   # the commit of the Codex review that the operator's request asked for: Codex's summary comment, completed after it
for c in comments:
    m = re.search(r"codex-review-state:v1 (\{.*?\}) -->", c.get("body") or "")
    if req and m and (c.get("user") or {}).get("login") == codexbot and c.get("updated_at", "") >= req[0]["created_at"]:
        try:
            st = json.loads(m.group(1)).get("code_review") or {}
        except ValueError:
            continue
        if st.get("status") == "completed" and st.get("commit_sha"):
            codex_sha = st["commit_sha"]
posted = {"Inline": not pull.get("draft"), "Review A": bool(reviews_of("Review A")), "Review B": bool(reviews_of("Review B")),
          "Review C": bool(reviews_of("Review C")), "Codex": bool(codex_sha)}
for r in rounds:
    if len(rows.get(r, [])) != 1:
        bad.append("the Round Summary needs one row that begins '| %s |'; found %d" % (r, len(rows.get(r, []))))
        continue
    cells = [c.strip() for c in rows[r][0].strip().strip("|").split("|")]
    commits = [x for x in re.findall(r"\b[0-9a-f]{7,40}\b", cells[2] if len(cells) > 2 else "") if not (x.isdigit() and len(x) >= 9)]
    if any(c.lower() == "pending" for c in cells[1:]):
        if mode == "final" or posted.get(r):
            bad.append("the Round Summary row of %s still says pending" % r)
    elif len(cells) < 5 or not commits:
        bad.append("the Round Summary row of %s names no commit in its column 'Head reviewed' (a review or comment id is not one)" % r)
    elif not posted.get(r):
        bad.append("the Round Summary row of %s is filled, but %s" % (r, "the PR is still a draft" if r == "Inline" else
                   "Codex has not completed a review after the operator's request" if r == "Codex" else "no comment begins '## %s - '" % r))
    elif r == "Codex":   # the commit of the row is the commit that Codex reviewed after the request (the block codex prints it)
        if len(commits) != 1 or not codex_sha.startswith(commits[0]):
            bad.append("the Round Summary row of Codex names %s in 'Head reviewed'; it must name one commit, %s, which Codex reviewed after the request" % (", ".join(commits), codex_sha[:12]))
    elif r != "Inline":   # the field Head reviewed of a posted review's opening table is the commit of the row (re-audit 2, H04)
        named = [h for h in (reviewed(t) for t in reviews_of(r)) if h]
        if len(commits) != 1 or not any(h.startswith(commits[0]) or commits[0].startswith(h) for h in named):
            bad.append("the Round Summary row of %s names %s in 'Head reviewed'; it must name one commit, the field Head reviewed of a posted '## %s' review (found %s)" % (r, ", ".join(commits), r, ", ".join(h[:12] for h in named) or "none"))
if mode == "final":
    if len(runs) >= 100:
        bad.append("the head has 100 or more check runs: this block reads only the first 100")
    for name in checks:   # each required job by its exact name
        if not [x for x in runs if x.get("name") == name]:
            bad.append("no check run '%s' on the head %s" % (name, head[:7]))
    latest = {}
    for x in runs:  # a name can have several runs on one head (each edit of the body starts pr-body-check): the latest counts
        k = x.get("name") or ""
        key = (x.get("started_at") or "9999", x.get("id") or 0)  # a queued run has no start yet: it counts as the latest
        if k not in latest or key >= latest[k][0]:
            latest[k] = (key, x)
    latest = {k: v[1] for k, v in latest.items()}
    for k, x in sorted(latest.items()):
        mandatory = k in checks
        if x.get("status") != "completed":
            bad.append("the latest check run '%s' on the head is %s" % (k, x.get("status")))
        elif x.get("conclusion") not in (("success",) if mandatory else ("success", "skipped", "neutral")):
            bad.append("the latest check run '%s' on the head ended %s%s" % (k, x.get("conclusion"), ", and a required check must succeed" if mandatory else ""))
for b in bad:
    print(b)
sys.exit(1 if bad else 0)
PYEOF
)" || fail "$(printf '%s' "$out" | tr '\n' '|')"
  if [ "$mode" = "final" ]; then echo "body final PASS at $head"; else echo "body PASS"; fi
}
# --- review B (PLAN-047, PLAN-075): the operator runs this block on the build host ---
b_reviewb() { # reviewb <PR#>: checks the PR and writes the one line for review B, with the head commit, to $SAVE/reviewb-<PR#>/message.txt
  # reviewb <PR#> answer: checks the saved answer.md (header, head, login and key screen, length) and writes comment.md, cleaned as the runner cleans its comment
  local pr="${1:-}" mode="${2:-}" out want_rf want_p
  [[ "$pr" =~ ^[0-9]+$ ]] && [[ "$mode" =~ ^(|answer)$ ]] || fail "usage: reviewb <PR#> [answer]"
  git fetch -q origin || fail "git fetch"   # origin/main as GitHub has it now (PR #252, inline Gemini)
  git show origin/main:scripts/external-review.py > "$TMP/external-review.py" 2>/dev/null || fail "cannot read scripts/external-review.py of origin/main"   # the runner's code of main, never the PR's
  keyscreen_py
  if [ "$mode" = "answer" ]; then
    rm -f "$SAVE/reviewb-$pr/comment.md"   # a failed run leaves no candidate of an earlier run (re-audit 2, H05)
    out="$(python3 -I - "$GHREPO" "$pr" "$SAVE/reviewb-$pr" "$TMP/external-review.py" "$TMP/keyscreen.py" <<'PYEOF'
import hashlib, importlib.util, json, os, re, subprocess, sys
repo, pr, outdir, runner, keyscreen = sys.argv[1:6]
def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod
rn, ks = load("runner", runner), load("keyscreen", keyscreen)
for name in ("expect.txt", "answer.md"):
    if not os.path.isfile(os.path.join(outdir, name)):
        print("ERROR %s/%s is missing: run reviewb <PR#> first, and save the file that review B returned as answer.md" % (outdir, name)); sys.exit()
expect = open(os.path.join(outdir, "expect.txt"), encoding="utf-8").read().split()
head, screened = expect[0], expect[3]
norm = lambda t: "\n".join(l.rstrip() for l in t.replace("\r\n", "\n").replace("\r", "\n").strip().split("\n"))
answer = norm(open(os.path.join(outdir, "answer.md"), encoding="utf-8").read())
try:
    rn.screen("answer", answer, answer=True)
except (rn.Failed, rn.Refused) as e:
    print("ERROR refused: %s: do not post it; send this line to the planning session" % e); sys.exit()
bad = ks.hits("answer", answer)
if bad:
    print("ERROR refused: %s: a key, password or token literal: do not post it; send this line to the planning session" % bad[0]); sys.exit()
lines = answer.split("\n")
if not re.match(r"## Review B\s*[-–—:]", lines[0]):   # as body <PR#> finds the comment (Gemini 4 Neon's second re-audit, L1)
    print("ERROR answer.md does not begin with a line '## Review B - ...': save the whole file that review B returned"); sys.exit()
table, twice = {}, []   # every row as body <PR#> reads it: split at '|', without backticks, asterisks and spaces (GPT Astra's
for l in lines[1:]:     # re-audit, L2; internal round 4, LOW-5)
    if l.startswith("### "):
        break
    if not l.strip().startswith("|"):
        continue
    c = [x.strip() for x in l.strip().strip("|").split("|")]
    if len(c) >= 2 and c[0] and not set(c[0]) <= set("-: "):
        k = c[0].strip("`* ")
        if k in table:
            twice.append(k)
        table[k] = c[1].strip("`* ")
if twice:
    print("ERROR the header table of answer.md has the field %s more than once: ask review B, in the same session, for its file with one header (the review file, common part, rule 9)" % ", ".join(sorted(set(twice)))); sys.exit()
need = ["Pull request", "Head reviewed", "Model", "Context window", "Reasoning effort", "Tokens", "Compaction"]
missing = [k for k in need if not table.get(k)]
if missing:
    print("ERROR the header table of answer.md lacks %s (the review file, common part, rule 9): ask review B, in the same session, for its file with that header" % ", ".join(missing)); sys.exit()
if table["Pull request"].strip().lstrip("#") != pr:
    print("ERROR the field Pull request of the header is not #%s" % pr); sys.exit()
if table["Head reviewed"].strip().strip("`") != head:
    print("ERROR the field Head reviewed of the header is not %s, the commit of the one line: give the line of message.txt to a new session" % head); sys.exit()
comment = rn.clean(answer) + "\n"
try:   # the text that would be posted passes the same screens (GPT Astra's re-audit, R2-M4)
    rn.screen("comment", comment, answer=True)
except (rn.Failed, rn.Refused) as e:
    print("ERROR refused: %s: do not post it; send this line to the planning session" % e); sys.exit()
bad = ks.hits("comment", comment)
if bad:
    print("ERROR refused: %s: a key, password or token literal: do not post it; send this line to the planning session" % bad[0]); sys.exit()
if len(comment) > 65000:
    print("ERROR comment.md would have %d characters, more than the 65,000 of one GitHub comment: ask review B, in the same session, for a shorter file" % len(comment)); sys.exit()
changed = sum(1 for x, y in zip(answer.split("\n"), comment.rstrip("\n").split("\n")) if x != y)
def gh(path):
    r = subprocess.run(["gh", "api", path], capture_output=True, text=True)
    if r.returncode != 0:
        print("ERROR gh api %s: %s" % (path, r.stderr.strip()[:200])); sys.exit()
    return r.stdout
def pages(path):
    out, page = [], 1
    while True:
        chunk = json.loads(gh("%s?per_page=100&page=%d" % (path, page)))
        out += chunk
        if len(chunk) < 100:
            return out
        page += 1
pull = json.loads(gh("repos/%s/pulls/%s" % (repo, pr)))
now = pull["head"]["sha"]
data = ks.discussion(gh, pages, rn, repo, pr, pull)   # what review B may have read on GitHub since the block wrote its line
why = ks.refused(rn, data)
if why:
    print("ERROR refused: %s: the PR text or discussion now holds it; do not post the answer; send this line to the planning session" % why); sys.exit()
again = json.loads(gh("repos/%s/pulls/%s" % (repo, pr)))   # read twice: a change while the block reads is a stop (re-audit 2, H05)
if again["head"]["sha"] != now or ks.digest(ks.discussion(gh, pages, rn, repo, pr, again)) != ks.digest(data):
    print("ERROR the PR's head, text or discussion changed while the block read it: run 'reviewb %s answer' again" % pr); sys.exit()
open(os.path.join(outdir, "comment.md"), "w", encoding="utf-8").write(comment)
print("reviewb answer: the header names PR #%s and the head %s; no login and no key literal found; %d line(s) cleaned as the runner cleans (a line that starts with / is marked, @ becomes (at))" % (pr, head, changed))
if now != head:
    print("reviewb answer: the head of the PR is now %s; the review names %s, the commit it read" % (now, head))
if ks.digest(data) != screened:   # the residual risk that the operator accepted (PLAN-048): what review B read between the two reads is not known
    print("reviewb answer: the PR text or discussion changed after 'reviewb %s'; the new text passed both screens; what review B read in between is not known: say so to the planning session" % pr)
print("%s/comment.md: %d characters, SHA-256 %s" % (outdir, len(comment), hashlib.sha256(comment.encode("utf-8")).hexdigest()))
print("PASS")
PYEOF
)"
    grep -v '^ERROR\|^PASS$' <<< "$out"
    grep -q '^ERROR' <<< "$out" && fail "$(grep '^ERROR' <<< "$out" | head -n 1 | sed 's/^ERROR //')"
    [ "$(tail -n 1 <<< "$out")" = "PASS" ] || fail "unexpected output of the block"
    echo "reviewb answer PASS"
    return
  fi
  want_rf="$(grep " $RF\$" <<< "$COPY" | cut -d' ' -f1)"
  want_p="$(sha "$SAVE/$PNAME" 2>/dev/null)"
  [[ "$want_rf" =~ ^[0-9a-f]{64}$ ]] && [[ "$want_p" =~ ^[0-9a-f]{64}$ ]] || fail "the SHA-256 of the supplied review file or of $SAVE/$PNAME"
  mkdir -p "$SAVE/reviewb-$pr" || fail "cannot create $SAVE/reviewb-$pr"
  rm -f "$SAVE/reviewb-$pr/message.txt" "$SAVE/reviewb-$pr/expect.txt" "$SAVE/reviewb-$pr/comment.md"
  out="$(python3 -I - "$GHREPO" "$pr" "$P" "$RF" "$SAVE/reviewb-$pr" "$TMP/external-review.py" "$TMP/keyscreen.py" "$want_p" "$want_rf" <<'PYEOF'
import base64, hashlib, importlib.util, json, subprocess, sys
repo, pr, ppath, rpath, outdir, runner, keyscreen, want_p, want_rf = sys.argv[1:10]
def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod
rn, ks = load("runner", runner), load("keyscreen", keyscreen)   # the runner's own screen and review_comment functions
def gh(path, accept=None):
    cmd = ["gh", "api", path]
    if accept:
        cmd[2:2] = ["-H", "Accept: " + accept]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print("ERROR gh api %s: %s" % (path, r.stderr.strip()[:200])); sys.exit()
    return r.stdout
def pages(path):
    out, page = [], 1
    while True:
        chunk = json.loads(gh("%s?per_page=100&page=%d" % (path, page)))
        out += chunk
        if len(chunk) < 100:
            return out
        page += 1
sha = lambda s: hashlib.sha256(s.encode("utf-8")).hexdigest()
pull = json.loads(gh("repos/%s/pulls/%s" % (repo, pr)))
head, base, base_ref = pull["head"]["sha"], pull["base"]["sha"], pull["base"]["ref"]
def at_head(path):
    obj = json.loads(gh("repos/%s/contents/%s?ref=%s" % (repo, path, head)))
    return base64.b64decode(obj["content"].replace("\n", "")).decode("utf-8")
prompt, review = at_head(ppath), at_head(rpath)
if sha(review) != want_rf:
    print("ERROR the review file at the head %s is not its supplied text (SHA-256 %s): run no review B; send this line to the planning session" % (head, sha(review))); sys.exit()
if sha(prompt) != want_p:
    print("ERROR the agent prompt at the head %s is not the prompt of the setup file (SHA-256 %s): run no review B; send this line to the planning session" % (head, sha(prompt))); sys.exit()
diff = gh("repos/%s/compare/%s...%s" % (repo, base, head), accept="application/vnd.github.diff")
files = pages("repos/%s/pulls/%s/files" % (repo, pr))
if len(files) < pull["changed_files"]:
    print("ERROR incomplete file list: %d of %d" % (len(files), pull["changed_files"])); sys.exit()
changed = "\n".join("renamed %s -> %s" % (f["previous_filename"], f["filename"]) if f["status"] == "renamed"
                    else "%s %s" % (f["status"], f["filename"]) for f in files)
data = ks.discussion(gh, pages, rn, repo, pr, pull)
kept, dropped = ks.added(diff)   # R18a: the deleted and context lines are the text of main, public in git history; they are not screened
why = ks.refused(rn, data + [("changed-files", changed)], diff=kept)
if why:
    print("ERROR refused: %s: run no review B on this pull request, in any Gemini session or on the runner; send this line to the planning session" % why); sys.exit()
again = json.loads(gh("repos/%s/pulls/%s" % (repo, pr)))
if again["head"]["sha"] != head or again["base"]["sha"] != base:
    print("ERROR the head or the base of PR #%s moved while the block read it (head %s, now %s): run the block again" % (pr, head, again["head"]["sha"])); sys.exit()
if ks.digest(ks.discussion(gh, pages, rn, repo, pr, again)) != ks.digest(data):
    print("ERROR the PR text or discussion changed while the block read it: run the block again"); sys.exit()
url = "https://github.com/%s/blob/%s/%s" % (repo, head, rpath)
line = ("Review B of pull request #%s of %s, at the commit %s. Read %s: its common part, its checks of this step and part B, "
        "and follow them exactly. You are review B. Read the pull request only at that commit. Change nothing on GitHub. "
        "Return your review as one downloadable Markdown file." % (pr, repo, head, url))
open("%s/message.txt" % outdir, "w", encoding="utf-8").write(line + "\n")
open("%s/expect.txt" % outdir, "w", encoding="utf-8").write("%s %s %s %s\n" % (head, base, base_ref, ks.digest(data)))
print("reviewb PR #%s: head %s, base %s (%s)" % (pr, head, base, base_ref))
print("agent prompt at the head: SHA-256 %s, the prompt of the setup file" % sha(prompt))
print("review file at the head: SHA-256 %s, its supplied text" % sha(review))
print("no login and no key literal in the added lines of the diff, the PR text, the reviews and the comments; the %d deleted and unchanged context lines of the diff are not screened: they are the text of main (the old literals that this step removes, public in git history, and the placeholder values of CI)" % dropped)
print("start review B now, and let nobody post on the PR until its answer is checked")
print("the line for review B, also in %s/message.txt:" % outdir)
print(line)
print("PASS")
PYEOF
)"
  grep -v '^ERROR\|^PASS$' <<< "$out"
  grep -q '^ERROR' <<< "$out" && fail "$(grep '^ERROR' <<< "$out" | head -n 1 | sed 's/^ERROR //')"
  [ "$(tail -n 1 <<< "$out")" = "PASS" ] || fail "unexpected output of the block"
  echo "reviewb PASS"
}
case "$NAME" in
  sec2) b_sec2 ;;
  scope) b_scope ;;
  copy) b_copy "${2:-}" ;;
  A) b_A ;;
  B) b_B "${2:-}" ;;
  screen) b_screen "${2:-}" ;;
  prepr) b_prepr ;;
  inline) b_inline "${2:-}" ;;
  codex) b_codex "${2:-}" ;;
  body) b_body "${2:-}" "${3:-}" ;;
  reviewb) b_reviewb "${2:-}" "${3:-}" ;;
  *) echo "usage: bash $0 <sec2 | scope | copy [verify] | A | B [final] | screen [<file>] | prepr | inline <PR#> | codex <PR#> | body <PR#> [final] | reviewb <PR#> [answer]>"; exit 2 ;;
esac
