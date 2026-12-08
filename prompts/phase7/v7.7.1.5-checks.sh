#!/usr/bin/env bash
# v7.7.1.5 check file: every gate and checkpoint of prompts/phase7/v7.7.1.5-agent-prompt-gpt-codex.md, so that the
# agent types no check (PLAN-031). It also writes the scope list, copies the eight supplied files, checks the operator's
# secrets without printing them, reads the three boards of the step, restarts .191 once, and writes the inputs of review B.
# Written 2026-12-08 by the planning session for R18a (SEC-004, PLAN-050 to PLAN-055); do not edit it.
# Fenced texts of the prompt are taken from the prompt by a tool (the function fence below), never retyped.
#
#   bash /root/v7715/v7.7.1.5-checks.sh <sec2 | secrets | scope <PR#> <YYYY-MM-DD> | copy [verify] | A | B | C [noimage]
#        | image <c3 | s3 | agg> | dev <IP> <before | after> [c3heap] | ota <IP> | sats | reboot | D | screen [<file>] | prepr
#        | inline <PR#> | body <PR#> [final] | reviewb <PR#> [answer]>
#
# Each block ends with one PASS line, or prints "⛔ CHECKPOINT FAILED - <block>: <reason>" and exits 1; inline may also
# print a WAIT line and exit 0. The blocks secrets, dev, ota, sats, reboot, screen, prepr and body read firmware/secrets.yaml or the
# login variables ($ESP_USER, $ESP_PASS, $ESP_OLD_USER, $ESP_OLD_PASS) inside one python3 process and print no value of
# them; no other block reads them. Temporary files go when the block ends.
set -u
REPO=/root/config/ESP32-GW-multi-sensor
SAVE=/root/v7715
BRANCH=feature/v7.7.1.5-board-secrets
PROD=c96d16b
GHREPO=GCV-Sleeper-Service/ESP32-GW-multi-sensor
ROUNDS="Inline|Review A|Review C|Review B"
CHECKS="preflight-and-compile|prompt-lint|pr-body-check|browser-tests (3sensor)|browser-tests (1sensor)|browser-tests (2sensor)|browser-tests (4sensor)|browser-tests (mixed)|browser-tests (aggregator)|browser-tests (system)"   # the exact names of the required jobs; the latest run of each must end in success
CRITERIA=18   # the criteria of section 7 of the prompt
CLOSING="Fixes #250"   # the last line of the PR body (section 8)
EVLINES="image-c3|image-s3|image-agg|dev-192.168.120.173|dev-192.168.120.189|dev-192.168.120.191|c3heap|ota-192.168.120.173|ota-192.168.120.189|ota-192.168.120.191|sats|reboot"   # the PASS lines of Task Groups 4 and 5 that the blocks keep in $SAVE/ev-<name>.txt; each in the session log
P=prompts/phase7/v7.7.1.5-agent-prompt-gpt-codex.md
CF=prompts/phase7/v7.7.1.5-checks.sh
RF=prompts/phase7/v7.7.1.5-review.md
C3YAML=firmware/esp32-c3-multi-sensor.yaml
S3YAML=firmware/esp32-s3-supermini-4m-gw.yaml
AGYAML=firmware/esp32-s3-devkitc1-n16r8-gw.yaml
RS=scripts/render_sensor_config.py
BS1=firmware/bootstrap/esp32-n16r8-gw-1.yaml
BS2=firmware/bootstrap/esp32-wroom-32d.yaml
T1=scripts/device-test-v7.6.0.1.sh
T2=scripts/device-test-v7.6.0.2.sh
T3=scripts/device-test-v7.6.0.3.sh
AGBAK=config/aggregator-agg-s3-16m-1.json.bak
CI=.github/workflows/ci.yml
CS=CURRENT-STATE.md
POR=Docs/plan-of-record.md
CL=Docs/changelog.md
HDR=dashboard/sensor_history_multi.h
C3BIN=firmware/.esphome/build/esp32-c3-multi/.pioenvs/esp32-c3-multi/firmware.bin
S3BIN=firmware/.esphome/build/sat-s3-4m-173/.pioenvs/sat-s3-4m-173/firmware.bin
AGBIN=firmware/.esphome/build/agg-s3-16m-1/.pioenvs/agg-s3-16m-1/firmware.bin
SLOT=1769472      # ota_0 of the C3 and S3 4 MB partition tables, 0x1B0000
AGSLOT=3145728    # ota_0 of the S3 16 MB partition table of .191, 0x300000
BOARDS="esp32_c3_multi sat_s3_4m_173 agg_s3_16m_1"   # the <name> of the secrets of the three boards (Task Group 1)
NAME="${1:-}"
case "$NAME" in sec2) LABEL="§2" ;; prepr) LABEL="PRE-PR" ;; A|B|C|D) LABEL="CHECKPOINT $NAME" ;; *) LABEL="$NAME" ;; esac
TMP="$(mktemp -d)" || { echo "⛔ CHECKPOINT FAILED - ${LABEL}: mktemp"; exit 1; }
trap 'rm -rf "$TMP"' EXIT
fail() { echo "⛔ CHECKPOINT FAILED - ${LABEL}: $1"; exit 1; }
sha() { sha256sum < "$1" | cut -d' ' -f1; }
share() { local pm=$(( ($1 * 1000 + $2 / 2) / $2 )); echo "$((pm / 10)).$((pm % 10))"; }   # $1 of $2 in percent, rounded to one decimal
COPY="100cf8e710388894d8ce20e18414e6dd24287474ef3a59d9208274985132614f AGENTS.md
37504fc8d42eeaf1b842b0637a35c7c85f864f1a0b93b1e2d65c8c5bcadd59ca Docs/decisions/decision-log.md
4a13630664b00030696307f61074d14b3ab9484020d9d258becaab1c6ae4e95f Docs/plan-of-record.md
bb4260564041193fd10d385518c1574e32f53d48f02f2780415ed0e6a906f709 Docs/decisions/SEC-ADR-001-residual-vulnerabilities.md
fe743b564c83b98dfe7fdd5d1e7b374e2bfc1ac6d3caa9864899186b7bc1cf55 secrets/secrets-example.yaml
12bb3788e662de27b03abf7ccbdfdffcdf67f73dd8b52b78f27c8d65ffb6ddf0 prompts/phase7/v7.7.1.5-review.md
ddd15cf80d9a108e97e89fd3ed6f4df5093f3e54103f3b76d05c54890c9e4ed6 Docs/operator/R18a-board-secrets.md
13ee44c950adeb436f62616b4d0d88c4a0c167fceb63feb7178f5ed8e3b72d03 prompts/handoff/phase7/session-handoff-v7.7.1.5.md"   # the files of Task Group 0: <SHA-256> <path>, one per line
NEWFILES="prompts/phase7/v7.7.1.5-review.md Docs/operator/R18a-board-secrets.md prompts/handoff/phase7/session-handoff-v7.7.1.5.md"
HANDFILES="$C3YAML $RS $BS1 $BS2 $T1 $T2 $T3 $AGBAK $CI $CS $CL"   # the files that Task Groups 1, 2 and 6 change by hand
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
new_paths() { # the session log and the record, from the scope list
  local a; a="$(scope_list)" || return 1
  test -f "$a" || return 1
  grep -E '^Docs/session-log-[0-9]{4}-[0-9]{2}-[0-9]{2}-v7\.7\.1\.5\.md$|^prompts/phase7/v7\.7\.1\.5-PR[0-9]+-consolidated-audit-and-lessons\.md$' "$a"
}
same_as_prod() { test "$(git show "$PROD:$1" 2>/dev/null | sha256sum | cut -d' ' -f1)" = "$(sha "$1")"; }
keep() { # $1 name, $2 line: keeps a PASS line of Task Group 4 or 5 in $SAVE/ev-$1.txt; D and body <PR#> final find it in the session log
  mkdir -p "$SAVE" && printf '%s\n' "$2" > "$SAVE/ev-$1.txt" || fail "cannot write $SAVE/ev-$1.txt"
}
board_ok() { [[ "$1" =~ ^192\.168\.120\.(173|189|191)$ ]]; }   # the three boards of this step (PLAN-054); never .170 (PLAN-050)

# The secrets of this step (Task Group 3): firmware/secrets.yaml and the four login variables, read in one process.
# "check" prints one PASS line or the first failure, naming the entry and never its value. "values" writes, one per line
# with no name, every value that must never appear in a text of the PR: the passwords and keys of the file and of the
# variables, 8 characters or longer (user names and the Wi-Fi name are not secret); the file goes when the block ends.
secrets_py() {
  cat > "$TMP/secrets.py" <<'PYEOF'
import base64, os, re, subprocess, sys
mode, prod, boards = sys.argv[1], sys.argv[2], sys.argv[3].split()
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
env = {k: os.environ.get(k, "") for k in ("ESP_USER", "ESP_PASS", "ESP_OLD_USER", "ESP_OLD_PASS")}
if mode == "values":
    vals = [str(v) for k, v in y.items() if v is not None and re.search(r"(password|key)", str(k))]
    vals += [env["ESP_PASS"], env["ESP_OLD_PASS"]]
    vals = sorted({v for v in vals if len(v) >= 8}, key=len, reverse=True)
    open(sys.argv[4], "w", encoding="utf-8").write("\n".join(vals) + ("\n" if vals else ""))
    print("OK %d" % len(vals)); sys.exit()
for k in env:
    if not env[k]:
        print("ERROR $%s is not set in this shell: the operator page, 'Before you start'" % k); sys.exit()
if str(y.get("gateway_mgmt_username", "")) != env["ESP_USER"] or str(y.get("gateway_mgmt_password", "")) != env["ESP_PASS"]:
    print("ERROR gateway_mgmt_username and gateway_mgmt_password of firmware/secrets.yaml differ from $ESP_USER and $ESP_PASS"); sys.exit()
if env["ESP_PASS"] == env["ESP_OLD_PASS"]:
    print("ERROR the new management password equals $ESP_OLD_PASS: the login has not changed"); sys.exit()
if not re.fullmatch(r"[A-Za-z0-9._~-]{1,32}", env["ESP_USER"]):   # the firmware puts the login into C++ text (substitution)
    print("ERROR the new management user name needs 1 to 32 characters, only letters, digits and . _ ~ -"); sys.exit()
if not re.fullmatch(r"[A-Za-z0-9._~-]{12,64}", env["ESP_PASS"]):
    print("ERROR the new management password needs 12 to 64 characters, only letters, digits and . _ ~ -"); sys.exit()
def show(path):
    return subprocess.run(["git", "show", "%s:%s" % (prod, path)], capture_output=True, text=True).stdout
old = set()   # the keys and passwords that main held in tracked files: never reused
for path in ("firmware/esp32-c3-multi-sensor.yaml", "scripts/render_sensor_config.py",
             "firmware/bootstrap/esp32-n16r8-gw-1.yaml", "firmware/bootstrap/esp32-wroom-32d.yaml"):
    old |= set(re.findall(r"""(?:key|password):\s*["']([^"'\s]+)["']""", show(path)))
if len(old) < 5:
    print("ERROR the old keys of %s could not be read (%d found)" % (prod, len(old))); sys.exit()
keys, otas = [], []
for b in boards:
    k, o = y.get("api_encryption_key_" + b), y.get("ota_password_" + b)
    if k is None or o is None:
        print("ERROR firmware/secrets.yaml lacks api_encryption_key_%s or ota_password_%s" % (b, b)); sys.exit()
    try:
        ok = len(base64.b64decode(str(k), validate=True)) == 32
    except ValueError:
        ok = False
    if not ok:
        print("ERROR api_encryption_key_%s is not 32 bytes in base64" % b); sys.exit()
    if len(str(o)) < 16:
        print("ERROR ota_password_%s has fewer than 16 characters" % b); sys.exit()
    if str(k) in old or str(o) in old:
        print("ERROR api_encryption_key_%s or ota_password_%s is a value that main held in a tracked file" % (b, b)); sys.exit()
    keys.append(str(k)); otas.append(str(o))
if len(set(keys)) != len(keys) or len(set(otas)) != len(otas):
    print("ERROR two boards share an API key or an OTA password"); sys.exit()
print("secrets PASS: %d boards" % len(boards))
PYEOF
}
b_secrets() {
  local out
  secrets_py
  out="$(python3 -I "$TMP/secrets.py" check "$PROD" "$BOARDS" 2>&1)"
  [[ "$out" == "secrets PASS: 3 boards" ]] || fail "${out#ERROR }"
  echo "$out"
}

b_sec2() {
  local f x
  test "$(git branch --show-current)" = "$BRANCH" || fail "the branch is not $BRANCH"
  git fetch -q origin || fail "git fetch"
  test "$(git merge-base origin/main HEAD)" = "$(git rev-parse origin/main)" || fail "the branch does not start at origin/main: branch again from origin/main"
  test "$(git diff --name-only origin/main HEAD | sort | tr '\n' ' ')" = "$(printf '%s\n' "$P" "$CF" | sort | tr '\n' ' ')" || fail "the branch must change only $P and $CF (the commit of the setup file); it changes: $(git diff --name-only origin/main HEAD | head -n 4 | tr '\n' ' ')"
  test "$(cat VERSION)" = "7.7.1.4" || fail "VERSION is not 7.7.1.4"
  test -z "$(git status --porcelain)" || fail "the working tree is not clean"
  cmp -s "$P" "$SAVE/v7.7.1.5-agent-prompt-gpt-codex.md" || fail "$P differs from $SAVE/v7.7.1.5-agent-prompt-gpt-codex.md"
  cmp -s "$CF" "$SAVE/v7.7.1.5-checks.sh" || fail "$CF differs from $SAVE/v7.7.1.5-checks.sh"
  for f in python3 node npx git gh curl esphome sha256sum; do command -v "$f" >/dev/null || fail "the tool $f is missing"; done
  python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3, 12) else 1)' || fail "python3 is older than 3.12"
  python3 -c 'import yaml' 2>/dev/null || fail "python3 has no yaml module (python3-yaml)"
  esphome version 2>/dev/null | grep -qx 'Version: 2026.4.1' || fail "esphome is not 2026.4.1 (PLAN-016)"
  test -d node_modules/@playwright/test || fail "node_modules/@playwright/test is missing"
  gh auth status >/dev/null 2>&1 || fail "gh is not logged in"
  for f in $HANDFILES "$POR"; do
    same_as_prod "$f" || fail "$f changed since $PROD: the planning session renders the prompt again"
  done
  while read -r _ f; do
    [ -n "$f" ] || continue
    test -f "$SAVE/files/$f" || fail "the supplied file $SAVE/files/$f is missing"
    if [[ " $NEWFILES " == *" $f "* ]]; then
      test ! -e "$f" || fail "$f exists already: the planning session renders the bundle again"
    else
      same_as_prod "$f" || fail "$f changed since $PROD: the planning session renders the bundle again"
    fi
  done <<< "$COPY"
  # the anchors of Task Groups 1 and 2: each old text once, as Task Groups 1 and 2 describe it
  python3 -I - "$C3YAML" "$RS" "$BS1" "$BS2" "$T1" "$T2" "$T3" "$CI" "$AGBAK" <<'PYEOF' || fail "an anchor of Task Group 1 or 2 (see the line above)"
import json, re, sys
c3, rs, b1, b2, t1, t2, t3, ci, ag = [open(p, encoding="utf-8").read() for p in sys.argv[1:10]]
need = [
    ("1.1 the ota block of %s" % sys.argv[1], c3.count("\nota:\n  - platform: esphome\n\n"), 1),
    ("1.1 the key literal of %s" % sys.argv[1], len(re.findall(r'(?m)^  encryption:\n    key: "[A-Za-z0-9+/]{43}="\n', c3)), 1),
    ("1.2 the ota lines of %s" % sys.argv[2], rs.count('    lines.append("ota:")\n    lines.append("  - platform: esphome")\n'), 1),
    ("1.2 the key literal of %s" % sys.argv[2], len(re.findall(r"""    lines\.append\('    key: "[A-Za-z0-9+/]{43}="'\)\n""", rs)), 1),
]
for name, t in ((sys.argv[3], b1), (sys.argv[4], b2)):
    need += [("1.3 the key literal of %s" % name, len(re.findall(r'(?m)^  encryption:\n    key: "[^"]+"\n', t)), 1),
             ("1.3 the ota password literal of %s" % name, len(re.findall(r'(?m)^  - platform: esphome\n    password: "[^"]+"\n', t)), 1),
             ("1.3 the ap password literal of %s" % name, len(re.findall(r'(?m)^  ap:\n    ssid: "[^"]+"\n    password: "[^"]+"\n', t)), 1)]
for name, t, v in ((sys.argv[5], t1, "REBOOT"), (sys.argv[6], t2, "AUTH"), (sys.argv[7], t3, "AUTH")):
    need.append(("2.1 the two login lines of %s" % name, len(re.findall(r'(?m)^%s_USER="[^"$]*"\n%s_PASS="[^"$]*"\n' % (v, v), t)), 1))
need.append(("2.3 the line '          EOF_SECRETS' of %s" % sys.argv[8], ci.count("\n          EOF_SECRETS\n"), 1))
need.append(("2.3 the step 'Create temporary compile secrets' of %s" % sys.argv[8], ci.count("- name: Create temporary compile secrets\n"), 1))
ids = [s.get("id") for s in json.loads(ag).get("satellites", [])]
need.append(("2.2 the satellites sat-c3-4m-189 and sat-esp32-4m-170 in %s" % sys.argv[9], int(ids == ["sat-c3-4m-189", "sat-esp32-4m-170"]), 1))
bad = [n for n, got, want in need if got != want]
if bad:
    sys.exit("not as Task Groups 1 and 2 say: " + "; ".join(bad))
PYEOF
  # the anchors of Task Group 6
  sed -n 3p "$CS" | grep -q '^_Last verified: ' && sed -n 4p "$CS" | grep -q '^_Next action: ' || fail "6.1 anchor: lines 3 and 4 of $CS are '_Last verified: ...' and '_Next action: ...'"
  fence "$P" "Supplied text CS — " "$TMP/cs.txt" || fail "6.1: the prompt has no single supplied text CS"
  for x in '- **Current version:** 7.7.1.4' '## What Just Shipped (last 3 steps)' '| v7.7.1.2 | #246 |' '1. **Produce the v7.7.1.5 bundle, then R18a**' \
           '| The May 2026 Batch 2 files of v7.7.1.3 and v7.7.1.4' '| sat-s3-4m-173 |' '| esp32-c3-multi |' '| agg-s3-16m-1 |' '## Unimplemented Recommendations'; do
    test "$(grep -cF -- "$x" "$CS")" = "1" || fail "6.1 anchor: '$x' once in $CS"
  done
  python3 -I - "$TMP/cs.txt" "$CS" <<'PYEOF' || fail "6.1 anchor (see the line above)"
import sys
cs = open(sys.argv[2], encoding="utf-8").read().split("\n")
def key(l):   # a row: its first cell, or its first two cells where the first cell begins more than one row; else the first 12 characters
    if not l.startswith("| "):
        return l[:12]
    c = l.split(" | ")
    return c[0] + " |" if sum(1 for x in cs if x.startswith(c[0] + " |")) <= 1 else c[0] + " | " + c[1] + " |"
for l in open(sys.argv[1], encoding="utf-8").read().rstrip("\n").split("\n")[2:]:   # the rows and the line Credentials
    k = key(l)
    new = k.startswith("| Process review after R8") or k.startswith("| SEC-ADR-001 amendment 2026-12")
    n = sum(1 for x in cs if x.startswith(k))
    if n != (0 if new else 1):
        sys.exit("'%s' begins %d lines of %s, not %d" % (k[:80], n, sys.argv[2], 0 if new else 1))
PYEOF
  test "$(grep -c '^| 12 | R18a |' "$SAVE/files/$POR")" = "1" || fail "6.2 anchor: row 12 of the ladder in the supplied $POR"
  test "$(grep -c '^## \[v7\.7\.1\.4\]' "$CL")" = "1" || fail "6.3 anchor: '## [v7.7.1.4]' once in $CL"
  for x in "Supplied text CS — " "**2.1** " "**2.3** "; do fence "$P" "$x" "$TMP/f.txt" || fail "the prompt has no single fenced text after '$x'"; done
  ( b_secrets ) || exit 1
  echo "§2 PASS"
}

b_scope() {
  local pr="${1:-}" day="${2:-}" a
  [[ "$pr" =~ ^[0-9]+$ ]] && [[ "$day" =~ ^20[0-9]{2}-[01][0-9]-[0-3][0-9]$ ]] || fail "usage: scope <PR#> <YYYY-MM-DD>"
  a="$(scope_list)" || fail "git rev-parse"
  cat > "$a" <<'EOF'
prompts/phase7/v7.7.1.5-agent-prompt-gpt-codex.md
prompts/phase7/v7.7.1.5-checks.sh
AGENTS.md
Docs/decisions/decision-log.md
Docs/plan-of-record.md
Docs/decisions/SEC-ADR-001-residual-vulnerabilities.md
secrets/secrets-example.yaml
prompts/phase7/v7.7.1.5-review.md
Docs/operator/R18a-board-secrets.md
prompts/handoff/phase7/session-handoff-v7.7.1.5.md
firmware/esp32-c3-multi-sensor.yaml
scripts/render_sensor_config.py
firmware/bootstrap/esp32-n16r8-gw-1.yaml
firmware/bootstrap/esp32-wroom-32d.yaml
scripts/device-test-v7.6.0.1.sh
scripts/device-test-v7.6.0.2.sh
scripts/device-test-v7.6.0.3.sh
config/aggregator-agg-s3-16m-1.json.bak
.github/workflows/ci.yml
CURRENT-STATE.md
Docs/changelog.md
Docs/lessons/index.md
Docs/lessons/firmware.md
VERSION
dashboard/core/app-shell.js
dashboard/dashboard.h
dashboard/dashboard.html
dashboard/dashboard.js
dashboard/sensor_history_multi.h
firmware/core/config.h
firmware/core/data-model.h
src/gateway_manifest.h
tests/fixtures/generate-fixtures.js
tests/fixtures/manifest.json
tests/fixtures/variants/1sensor/manifest.json
tests/fixtures/variants/2sensor/manifest.json
tests/fixtures/variants/3sensor/manifest.json
tests/fixtures/variants/4sensor/manifest.json
tests/fixtures/variants/mixed/manifest.json
tests/fixtures/variants/system/manifest.json
EOF
  printf '%s\n' "Docs/session-log-$day-v7.7.1.5.md" "prompts/phase7/v7.7.1.5-PR$pr-consolidated-audit-and-lessons.md" >> "$a"
  test "$(grep -c . "$a")" = "42" || fail "the scope list does not hold 42 paths"
  echo "scope list written: 42 paths"
}

por_ok() { # the plan of record differs from its supplied text only in the status cell of row 12, as item 6.2 says
  python3 -I - "$SAVE/files/$POR" "$POR" "${1:-}" <<'PYEOF'
import re, sys
a = open(sys.argv[1], encoding="utf-8").read().split("\n")
b = open(sys.argv[2], encoding="utf-8").read().split("\n")
pr = sys.argv[3]
ra = [l for l in a if l.startswith("| 12 | R18a |")]
rb = [l for l in b if l.startswith("| 12 | R18a |")]
if len(rb) != 1:
    sys.exit("row 12 of the ladder is not once in the plan of record")
ca = [c.strip() for c in ra[0].strip().strip("|").split("|")]
cb = [c.strip() for c in rb[0].strip().strip("|").split("|")]
if len(cb) != len(ca) or cb[:-1] != ca[:-1]:
    sys.exit("row 12: only its last cell, Status, may change (item 6.2)")
want = r"Done in PR #%s" % (pr if pr else r"[0-9]+")
if not re.fullmatch(want, cb[-1]):
    sys.exit("row 12: its last cell must read 'Done in PR #<NN>' with the number of this PR (item 6.2); it reads '%s'" % cb[-1][:60])
strip = lambda lines: [l for l in lines if not l.startswith("| 12 | R18a |")]
if strip(a) != strip(b):
    x = next(i for i, (p, q) in enumerate(zip(strip(a) + [""], strip(b) + [""])) if p != q)
    sys.exit("the plan of record differs from its supplied text beyond row 12; first difference: " + (strip(b) + [""])[x][:120])
PYEOF
}

b_copy() { # copy [verify]: Task Group 0 copies the eight supplied files; verify (PRE-PR) checks them again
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
    if [ "$f" = "$POR" ] && por_ok > "$TMP/por.log" 2>&1; then
      n=$((n + 1)); continue   # copied before, then edited as item 6.2 says
    fi
    [ "$mode" != "verify" ] || fail "$f differs from its supplied text: a file that the block copy wrote was edited ($(tail -n 1 "$TMP/por.log" 2>/dev/null))"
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
  test "$n" = "8" || fail "the list of the block copy holds $n files, not 8"
  if [ "$mode" = "verify" ]; then echo "copy verify PASS: 8 files"; return; fi
  echo "copied 8 files"
  echo "CHECKPOINT 0 PASS"
}

copy_tree() { # $1 target: a copy of the working tree of the checkout, without .git, the secrets file, node_modules and build folders
  mkdir -p "$1" || fail "mkdir"
  tar -C "$REPO" --exclude=./.git --exclude=./firmware/secrets.yaml --exclude=./node_modules --exclude=./firmware/.esphome --exclude=./.pio --exclude=./build-logs --exclude=./artifacts \
    -cf - . | tar -C "$1" -xf - || fail "cannot copy the checkout to $1"
}

b_A() {
  local w="$TMP/w" o="$TMP/old"
  # 1.1 and 1.3: each file is the file of main with the lines of Task Group 1 and nothing else (the version string
  # of the C3 YAML is the one that bump-version.sh writes later)
  python3 -I - "$PROD" "$C3YAML" "$BS1" "$BS2" <<'PYEOF' || fail "Task Group 1 (see the line above)"
import re, subprocess, sys
prod = sys.argv[1]
def show(p):
    return subprocess.run(["git", "show", "%s:%s" % (prod, p)], capture_output=True, text=True, check=True).stdout
c3 = show(sys.argv[2])
c3 = c3.replace("\nota:\n  - platform: esphome\n", "\nota:\n  - platform: esphome\n    password: !secret ota_password_esp32_c3_multi\n", 1)
c3 = re.sub(r'(?m)^(  encryption:\n    key: )"[A-Za-z0-9+/]{43}="\n', r"\1!secret api_encryption_key_esp32_c3_multi\n", c3, count=1)
now = open(sys.argv[2], encoding="utf-8").read().replace("7.7.1.5", "7.7.1.4")
if now != c3:
    sys.exit("1.1 %s is not the file of main with the two lines of 1.1 (and nothing else)" % sys.argv[2])
for p, n in ((sys.argv[3], "esp32_n16r8_gw_1"), (sys.argv[4], "esp32_wroom_32d")):
    t = show(p)
    t = re.sub(r'(?m)^(  encryption:\n    key: )"[^"]+"\n', r"\1!secret api_encryption_key_%s\n" % n, t, count=1)
    t = re.sub(r'(?m)^(  - platform: esphome\n    password: )"[^"]+"\n', r"\1!secret ota_password_%s\n" % n, t, count=1)
    t = re.sub(r'(?m)^(  ap:\n    ssid: "[^"]+"\n    password: )"[^"]+"\n', r"\1!secret fallback_ap_password_%s\n" % n, t, count=1)
    if open(p, encoding="utf-8").read() != t:
        sys.exit("1.3 %s is not the file of main with the three !secret lines of 1.3 (and nothing else)" % p)
PYEOF
  grep -qE '"[A-Za-z0-9+/]{43}="' "$RS" && fail "1.2 $RS still holds a key literal"
  # 1.2: the generator, run in a copy of the checkout, writes the lines of 1.2 for .173 and .191; with the generator of main
  # in its place the YAMLs differ only by those lines
  copy_tree "$w"
  cp -a "$w" "$o" || fail "cp"
  git show "$PROD:$RS" > "$o/$RS" || fail "git show $PROD:$RS"
  for d in "$w" "$o"; do
    ( cd "$d" && rm -f config/gateway.json config/aggregator.json && cp config/gateway-sat-s3-4m-173.json.bak config/gateway.json \
      && python3 scripts/render_sensor_config.py --write > /dev/null 2>&1 && cp "$S3YAML" "$TMP/$(basename "$d")-s3.yaml" \
      && cp config/gateway-agg-s3-16m-1.json.bak config/gateway.json && cp config/aggregator-agg-s3-16m-1.json.bak config/aggregator.json \
      && python3 scripts/render_sensor_config.py --write > /dev/null 2>&1 && cp "$AGYAML" "$TMP/$(basename "$d")-agg.yaml" ) \
      || fail "1.2 the generator fails in a copy of the checkout ($(basename "$d"))"
  done
  python3 -I - "$TMP" <<'PYEOF' || fail "1.2 (see the line above)"
import re, sys
d = sys.argv[1]
for b, n in (("s3", "sat_s3_4m_173"), ("agg", "agg_s3_16m_1")):
    new = open("%s/w-%s.yaml" % (d, b), encoding="utf-8").read().replace("7.7.1.5", "7.7.1.4")   # the version that bump-version.sh writes later
    old = open("%s/old-%s.yaml" % (d, b), encoding="utf-8").read().replace("7.7.1.5", "7.7.1.4")
    want = old.replace("\nota:\n  - platform: esphome\n", "\nota:\n  - platform: esphome\n    password: !secret ota_password_%s\n" % n, 1)
    want = re.sub(r'(?m)^(  encryption:\n    key: )"[A-Za-z0-9+/]{43}="\n', r"\1!secret api_encryption_key_%s\n" % n, want, count=1)
    if want == old:
        sys.exit("the generator of main no longer writes the lines that 1.2 replaces")
    if new != want:
        sys.exit("the YAML that the generator writes for %s differs from the one of main by more or less than the two lines of 1.2" % n)
    if re.search(r'(?m)^\s*(key|password):\s*["\']', new):
        sys.exit("the YAML that the generator writes for %s holds a key or password literal" % n)
PYEOF
  python3 scripts/render_sensor_config.py --check > "$TMP/render.log" 2>&1 || fail "python3 scripts/render_sensor_config.py --check: $(tail -n 2 "$TMP/render.log" | tr '\n' ' ')"
  echo "CHECKPOINT A PASS"
}

b_B() {
  local f v w="$TMP/w" out rc
  fence "$P" "**2.1** " "$TMP/guard.txt" || fail "2.1: the prompt has no single fenced text"
  fence "$P" "**2.3** " "$TMP/ciline.txt" || fail "2.3: the prompt has no single fenced text"
  python3 -I - "$PROD" "$TMP/guard.txt" "$TMP/ciline.txt" "$T1" "$T2" "$T3" "$CI" "$AGBAK" <<'PYEOF' || fail "Task Group 2 (see the line above)"
import json, re, subprocess, sys
prod, guard, ciline = sys.argv[1], open(sys.argv[2], encoding="utf-8").read(), open(sys.argv[3], encoding="utf-8").read()
def show(p):
    return subprocess.run(["git", "show", "%s:%s" % (prod, p)], capture_output=True, text=True, check=True).stdout
for p, v in ((sys.argv[4], "REBOOT"), (sys.argv[5], "AUTH"), (sys.argv[6], "AUTH")):
    want = re.sub(r'(?m)^%s_USER="[^"$]*"\n%s_PASS="[^"$]*"\n' % (v, v), lambda m: guard.replace("AUTH_", v + "_"), show(p), count=1)
    if open(p, encoding="utf-8").read() != want:
        sys.exit("2.1 %s is not the script of main with the six lines of 2.1 in place of its two login lines" % p)
ci = show(sys.argv[7])
if open(sys.argv[7], encoding="utf-8").read() != ci.replace("\n          EOF_SECRETS\n", "\n          EOF_SECRETS\n" + ciline, 1):
    sys.exit("2.3 %s is not the file of main with the line of 2.3 after '          EOF_SECRETS'" % sys.argv[7])
old = json.loads(show(sys.argv[8]))
old["satellites"] = [s for s in old["satellites"] if s.get("id") != "sat-esp32-4m-170"]
if open(sys.argv[8], encoding="utf-8").read() != json.dumps(old, indent=2) + "\n":
    sys.exit("2.2 %s is not the list of main without sat-esp32-4m-170, with an indent of 2 spaces and one newline at its end" % sys.argv[8])
PYEOF
  for f in "$T1" "$T2" "$T3"; do   # without the login the script stops at once (it gets addresses where nothing answers)
    out="$(env -u BASH_ENV -u ESP_USER -u ESP_PASS -u ESP_OLD_USER -u ESP_OLD_PASS timeout 20 bash "$f" 127.0.0.1 http://127.0.0.1:9 2>&1 < /dev/null)"; rc=$?
    [ "$rc" = "1" ] && grep -qxF 'ERROR: ESP_USER and ESP_PASS must be set in your shell (SEC-003). This script holds no login.' <<< "$out" \
      || fail "2.1 $f without ESP_USER and ESP_PASS ended with exit $rc, not 1 with the message of 2.1"
  done
  # 2.2: the aggregator's build gets one satellite slot and the list .189 alone
  copy_tree "$w"
  ( cd "$w" && rm -f config/gateway.json config/aggregator.json && cp config/gateway-agg-s3-16m-1.json.bak config/gateway.json \
    && cp config/aggregator-agg-s3-16m-1.json.bak config/aggregator.json && python3 scripts/render_sensor_config.py --write > /dev/null 2>&1 ) \
    || fail "2.2 the generator fails with the aggregator's configuration"
  grep -qx '#define MAX_SATELLITES 1' "$w/src/aggregator_config.h" && grep -qxF 'static const char* SATELLITE_IDS[] = {"sat-c3-4m-189"};' "$w/src/aggregator_config.h" \
    || fail "2.2 src/aggregator_config.h of the aggregator's build does not hold MAX_SATELLITES 1 and sat-c3-4m-189 alone"
  # 2.3: the step of CI, run as CI runs it, writes secrets with which the C3 YAML passes esphome config
  python3 -I - "$CI" "$TMP/ci-run.sh" <<'PYEOF' || fail "2.3 the step 'Create temporary compile secrets' of $CI"
import sys, yaml
y = yaml.safe_load(open(sys.argv[1], encoding="utf-8"))
runs = [s["run"] for j in y["jobs"].values() for s in j.get("steps", []) if s.get("name") == "Create temporary compile secrets"]
if len(runs) != 1:
    sys.exit("not one such step")
open(sys.argv[2], "w", encoding="utf-8").write(runs[0])
PYEOF
  mkdir -p "$TMP/bin" "$TMP/ci/firmware" && ln -s "$(command -v python3)" "$TMP/bin/python" || fail "mkdir"
  ( cd "$TMP/ci" && PATH="$TMP/bin:$PATH" bash -e "$TMP/ci-run.sh" > /dev/null 2>&1 ) || fail "2.3 the step of CI fails when it runs"
  cp "$TMP/ci/firmware/secrets.yaml" "$w/firmware/secrets.yaml" || fail "cp"
  ( cd "$w" && rm -f config/gateway.json config/aggregator.json && esphome config "$C3YAML" > "$TMP/config.log" 2>&1 ) \
    || fail "2.3 esphome config $C3YAML fails with the secrets that the step of CI writes: $(grep -m 3 -iE 'error|invalid|secret' "$TMP/config.log" | tr '\n' ' ')"
  echo "CHECKPOINT B PASS"
}

defines() { # $1 bin: the defines.h of that build holds USE_OTA_PASSWORD
  grep -qx '#define USE_OTA_PASSWORD' "${1%/.pioenvs/*}/src/esphome/core/defines.h" 2>/dev/null
}
b_image() { # image <c3 | s3 | agg>: the image of that build against its OTA slot, and the OTA password compiled in
  local which="${1:-}" bin size slot="$SLOT" line
  case "$which" in c3) bin="$C3BIN" ;; s3) bin="$S3BIN" ;; agg) bin="$AGBIN"; slot="$AGSLOT" ;; *) fail "usage: image <c3 | s3 | agg>" ;; esac
  test -f "$bin" || fail "$bin is missing: compile the $which build first"
  [ "$bin" -nt "$HDR" ] || fail "$bin is older than $HDR: compile again"
  defines "$bin" || fail "the $which build does not define USE_OTA_PASSWORD: its YAML sets no OTA password (Task Group 1)"
  size="$(stat -c %s "$bin")" || fail "stat"
  line="$which image: $size B of the OTA slot of $slot B ($(share "$size" "$slot") %), OTA password compiled in"
  echo "$line"
  [ "$size" -le $((slot * 95 / 100)) ] || fail "the $which image ($size B) is above 95 % of the OTA slot ($slot B), the stop of PLAN-047: STOP and report"
  keep "image-$which" "$line"
  [ "$size" -le $((slot * 90 / 100)) ] || echo "$which image above 90 % of the OTA slot: the planning trigger of PLAN-047; say so in the PR body"
  echo "image PASS"
}

b_C() {
  local mode="${1:-}"
  [ -z "$mode" ] || [ "$mode" = "noimage" ] || fail "usage: C [noimage]"
  test "$(cat VERSION)" = "7.7.1.5" || fail "VERSION is not 7.7.1.5: run bash scripts/bump-version.sh 7.7.1.5 (4.1)"
  grep -q '^VERSION = "7\.7\.1\.5"$' "$RS" || fail "4.1 $RS does not say VERSION = \"7.7.1.5\""
  grep -qF '"v7.7.1.5");' "$C3YAML" || fail "4.1 $C3YAML does not register the handler with v7.7.1.5"
  bash scripts/assemble-sensor-history.sh --check > "$TMP/as.log" 2>&1 || fail "4.1 bash scripts/assemble-sensor-history.sh --check: $(tail -n 2 "$TMP/as.log" | tr '\n' ' ')"
  python3 scripts/render_sensor_config.py --check > "$TMP/render.log" 2>&1 || fail "4.1 python3 scripts/render_sensor_config.py --check: $(tail -n 2 "$TMP/render.log" | tr '\n' ' ')"
  if [ "$mode" != "noimage" ]; then
    ( b_image c3 ) > "$TMP/image.log" 2>&1 || fail "$(grep -m 1 'CHECKPOINT FAILED' "$TMP/image.log" | sed 's/.*FAILED - [^:]*: //')"
    cat "$TMP/image.log"
  fi
  ( b_secrets ) || exit 1
  echo "CHECKPOINT C PASS"
}

# The boards (Task Group 5): one python3 program, written when a block runs, reads them directly, never through a proxy.
# It reads the login variables inside its own process and puts no value in a command argument or an output line.
board_py() {
  cat > "$TMP/board.py" <<'PYEOF'
import base64, hashlib, json, os, re, secrets, socket, sys, time, urllib.error, urllib.request
OPEN = urllib.request.build_opener(urllib.request.ProxyHandler({}))
def auth(which):
    u, p = (("ESP_USER", "ESP_PASS") if which == "new" else ("ESP_OLD_USER", "ESP_OLD_PASS"))
    u, p = os.environ.get(u, ""), os.environ.get(p, "")
    if not u or not p:
        print("ERROR the %s login ($%s, $%s) is not set in this shell" % (which, *(("ESP_USER", "ESP_PASS") if which == "new" else ("ESP_OLD_USER", "ESP_OLD_PASS")))); sys.exit()
    return "Basic " + base64.b64encode(("%s:%s" % (u, p)).encode()).decode()
def get(ip, path, which=None, data=None, timeout=15):
    req = urllib.request.Request("http://%s%s" % (ip, path), data=data, method="POST" if data is not None else "GET")
    if which:
        req.add_header("Authorization", auth(which))
    if data is not None:
        req.add_header("Content-Type", "application/x-www-form-urlencoded")
    try:
        with OPEN.open(req, timeout=timeout) as r:
            return r.status, r.read()
    except urllib.error.HTTPError as e:
        return e.code, b""
    except Exception as e:
        return 0, type(e).__name__.encode()
def clock():
    try:
        hid = open("/proc/sys/kernel/random/boot_id").read().strip() or "-"
    except OSError:
        hid = "-"
    return int(time.clock_gettime(time.CLOCK_BOOTTIME)), hid
def status(ip, which):
    code, body = get(ip, "/api/status/full", which)
    if code != 200:
        return code, None
    try:
        j = json.loads(body)
        return 200, (str(j.get("version")), int(j.get("uptime_seconds")), int(j.get("free_heap")), int(j.get("min_free_heap")))
    except (ValueError, TypeError):
        return -1, None
cmd, ip = sys.argv[1], sys.argv[2]
if cmd == "status":   # status <IP> <new | old>: "<code> <version> <uptime> <free_heap> <min_free_heap> <host clock> <host boot>"
    code, s = status(ip, sys.argv[3])
    bt, hid = clock()
    print("%d %s %d %s" % (code, " ".join(str(x) for x in s) if s else "- - - -", bt, hid))
elif cmd == "public":   # public <IP> <path>: the code of a GET without a login
    print(get(ip, sys.argv[3])[0])
elif cmd == "points":   # points <IP> <path>: how many points the history holds
    code, body = get(ip, sys.argv[3])
    print("%d %d" % (code, len([l for l in body.decode("utf-8", "replace").split("\n") if re.match(r"^[0-9]+,", l)])))
elif cmd == "ota":   # ota <IP> <name>: an ESPHome OTA upload up to the board's answer to the password, then a close; sends no size and no firmware
    try:   # the password ota_password_<name> is read here from firmware/secrets.yaml and leaves this process only as the hash of ESPHome's handshake
        import yaml
        pw = str((yaml.safe_load(open("firmware/secrets.yaml", encoding="utf-8")) or {}).get("ota_password_" + sys.argv[3], ""))
    except Exception as e:
        print("ERROR firmware/secrets.yaml cannot be read (%s)" % type(e).__name__); sys.exit()
    try:
        s = socket.create_connection((ip, 3232), timeout=10)
        s.settimeout(10)
        def recv(n):
            b = b""
            while len(b) < n:
                c = s.recv(n - len(b))
                if not c:
                    raise EOFError
                b += c
            return b
        s.sendall(bytes([0x6C, 0x26, 0xF7, 0x5C, 0x45]))
        ok, ver = recv(2)
        s.sendall(bytes([0x02]))   # features: SHA-256 authentication; no compression
        recv(1)                    # the board's answer to the features
        a = recv(1)[0]             # 0x02 (SHA-256) or 0x01 (MD5): the board asks for a password; 0x41: it asks for none
        r = "-"
        if a in (1, 2) and pw:     # ESPHome's handshake (espota2.py): hash(password + nonce + cnonce) in hex
            n = 64 if a == 2 else 32
            nonce = recv(n).decode()
            cn = secrets.token_hex(n // 2)
            s.sendall(cn.encode())
            s.sendall((hashlib.sha256 if a == 2 else hashlib.md5)((pw + nonce + cn).encode("utf-8")).hexdigest().encode())
            r = str(recv(1)[0])    # 0x41 (65): the password is right; 0x82 (130): it is wrong. The board writes nothing before the size
        s.close()
        print("%d %d %d %s" % (ok, ver, a, r))
    except Exception as e:
        print("ERROR %s" % type(e).__name__)
elif cmd == "gateways":   # gateways <IP>: the satellites of the aggregator, one "id ip firmware_version" per line
    code, body = get(ip, "/api/aggregator/gateways", "new")
    if code != 200:
        print("ERROR HTTP %d" % code); sys.exit()
    try:
        for g in json.loads(body).get("gateways", []):
            print("%s %s %s" % (g.get("id"), g.get("ip"), g.get("firmware_version", "-")))
    except ValueError:
        print("ERROR the answer is not JSON")
elif cmd == "reboot":   # reboot <IP>: POST /api/reboot with the new login and the body a=1; prints its code
    print(get(ip, "/api/reboot", "new", data=b"a=1")[0])
PYEOF
}
board() { board_py; python3 -I "$TMP/board.py" "$@"; }

b_dev() {
  local ip="${1:-}" want="${2:-}" mode="${3:-}" cn v up fh mh bt hid co bv bup bbt bhid line pre code n path
  board_ok "$ip" || fail "usage: dev <192.168.120.173 | 192.168.120.189 | 192.168.120.191> <before | after> [c3heap]: this step reads no other board"
  [[ "$want" =~ ^(before|after)$ ]] || fail "usage: dev <IP> <before | after> [c3heap]"
  case "$mode" in "") ;; c3heap) [ "$ip" = "192.168.120.189" ] && [ "$want" = "after" ] || fail "c3heap applies to 192.168.120.189 after the upload only" ;; *) fail "usage: dev <IP> <before | after> [c3heap]" ;; esac
  read -r cn v up fh mh bt hid <<< "$(board status "$ip" new)"
  [[ "$cn" != ERROR* ]] || fail "$(board status "$ip" new | sed 's/^ERROR //')"
  read -r co _ <<< "$(board status "$ip" old)"
  [[ "$co" =~ ^-?[0-9]+$ ]] || fail "$(board status "$ip" old | sed 's/^ERROR //')"
  if [ "$want" = "before" ]; then
    if [ "$cn" = "401" ] && [ "$co" = "200" ]; then   # the board still runs the old login
      read -r _ v up fh mh bt hid <<< "$(board status "$ip" old)"
      [ "$v" = "v7.7.1.4" ] || fail "$ip reports $v with the old login, not v7.7.1.4"
    elif [ "$cn" = "200" ] && [ "$co" = "401" ] && [ "$v" = "v7.7.1.5" ]; then
      echo "dev $ip before: the board already runs v7.7.1.5 with the new login (Task Group 5 runs again)"
    else
      fail "$ip answers $cn to the new login and $co to the old one: before its upload it must answer 200 to the old one and 401 to the new one. STOP and report"
    fi
    [[ "$up" =~ ^[0-9]+$ ]] && [[ "$fh" =~ ^[0-9]+$ ]] || fail "unexpected answer of $ip"
    rm -f "$SAVE/ev-dev-$ip.txt" "$SAVE/ev-ota-$ip.txt" $([ "$ip" = "192.168.120.189" ] && echo "$SAVE/ev-c3heap.txt") $([ "$ip" = "192.168.120.191" ] && echo "$SAVE/ev-sats.txt $SAVE/ev-reboot.txt")
    mkdir -p "$SAVE" && printf '%s %s %s %s %s\n' "$v" "$up" "$fh" "$bt" "$hid" > "$SAVE/dev-$ip-before.txt" || fail "cannot write $SAVE/dev-$ip-before.txt"
    echo "dev $ip before: version $v, uptime $up s, free_heap $fh B, min_free_heap $mh B; old login $co, new login $cn"
    echo "dev PASS"
    return
  fi
  [ "$cn" = "200" ] || fail "$ip answers $cn to the new login, not 200 (if 0: it does not answer; see 'If a board does not start' of the operator page). STOP and report"
  [ "$co" = "401" ] || fail "$ip answers $co to the old login, not 401. STOP and report"
  [ "$v" = "v7.7.1.5" ] || fail "$ip reports $v, not v7.7.1.5"
  [[ "$up" =~ ^[0-9]+$ ]] && [[ "$fh" =~ ^[0-9]+$ ]] && [[ "$mh" =~ ^[0-9]+$ ]] || fail "unexpected answer of $ip"
  test -s "$SAVE/dev-$ip-before.txt" || fail "no reading before the upload: run dev $ip before, before the upload (Task Group 5)"
  read -r bv bup _ bbt bhid < "$SAVE/dev-$ip-before.txt"
  if [ "$bhid" = "$hid" ] && [ "$bhid" != "-" ]; then   # by the host's boot clock, which a step of its wall clock does not move
    [ "$up" -lt $((bt - bbt)) ] || fail "$ip has not started again since 'dev $ip before' (uptime $up s, $((bt - bbt)) s since that reading): the upload did not happen. STOP and report"
  else
    [ "$bv" = "v7.7.1.4" ] || fail "the host restarted since 'dev $ip before', and that reading was already v7.7.1.5: run dev $ip before and the upload again"
  fi
  code="$(board public "$ip" /api/status)"
  [ "$code" = "200" ] || fail "$ip answers $code to /api/status without a login, not 200"
  case "$ip" in 192.168.120.191) path=/api/v2/history/wan_ping/ping_ms ;; *) path=/history/office/temp ;; esac
  read -r code n <<< "$(board points "$ip" "$path")"
  [ "$code" = "200" ] && [ "${n:-0}" -ge 1 ] || fail "$ip serves no point of $path (HTTP $code): STOP and report"
  line="dev $ip after: version v7.7.1.5, new login 200, old login 401, /api/status 200, $path $n points, uptime $up s, free_heap $fh B, min_free_heap $mh B"
  echo "$line"
  keep "dev-$ip" "$line"
  if [ "$mode" = "c3heap" ]; then   # PLAN-046: at an uptime of 180 s or more, the higher of two readings 30 s apart, against the reading before the upload
    local hi=0 k pfh
    read -r _ _ pfh _ _ < "$SAVE/dev-$ip-before.txt"
    if [ "$up" -lt 180 ]; then echo "c3heap: the uptime is $up s; waiting $((180 - up)) s until 180 s"; sleep $((180 - up)); fi
    for k in 1 2; do
      [ "$k" = "1" ] || sleep 30
      read -r cn v up fh mh _ <<< "$(board status "$ip" new)"
      [ "$cn" = "200" ] && [[ "$fh" =~ ^[0-9]+$ ]] || fail "c3heap reading $k: $ip answers $cn"
      [ "$up" -ge 180 ] || fail "c3heap reading $k: the uptime is $up s: the board started again. STOP and report"
      echo "c3heap reading $k: uptime $up s, free_heap $fh B, min_free_heap $mh B"
      [ "$fh" -gt "$hi" ] && hi="$fh"
    done
    [ "$hi" -ge $((pfh - 2048)) ] || fail "the higher free_heap, $hi B, is more than 2,048 B below $pfh B, the reading before the upload (PLAN-046): STOP and report"
    line="c3heap: the higher free_heap is $hi B; before the upload $pfh B; no more than 2,048 B below it"
    echo "$line"; keep c3heap "$line"
  fi
  echo "dev PASS"
}

b_ota() {
  local ip="${1:-}" out ok ver a r name line
  board_ok "$ip" || fail "usage: ota <192.168.120.173 | 192.168.120.189 | 192.168.120.191>: this step reads no other board"
  test -s "$SAVE/ev-dev-$ip.txt" || fail "run dev $ip after first: the board must run v7.7.1.5 (Task Group 5)"
  case "$ip" in *.173) name=sat_s3_4m_173 ;; *.189) name=esp32_c3_multi ;; *) name=agg_s3_16m_1 ;; esac
  out="$(board ota "$ip" "$name")"
  [[ "$out" != ERROR* ]] || fail "the OTA port 3232 of $ip did not answer as ESPHome: ${out#ERROR }"
  read -r ok ver a r <<< "$out"
  [ "$ok" = "0" ] && [[ "$ver" =~ ^[12]$ ]] || fail "the OTA port 3232 of $ip answered $ok $ver, not an ESPHome OTA version"
  case "$a" in 1|2) ;; 65) fail "$ip asks for no OTA password (RV-09): its build sets none. STOP and report" ;; *) fail "$ip gave the answer $a to the OTA opening" ;; esac
  [ "$r" != "-" ] || fail "firmware/secrets.yaml has no ota_password_$name"
  [ "$r" != "130" ] || fail "$ip refused ota_password_$name of firmware/secrets.yaml: every later upload to it would fail. STOP and report; change no value"
  [ "$r" = "65" ] || fail "$ip gave the answer $r to the OTA password"
  line="ota PASS: $ip asks for a password and accepts ota_password_$name"
  echo "$line"; keep "ota-$ip" "$line"
}

sats_check() { # the aggregator lists sat-c3-4m-189 alone, at .189, with v7.7.1.5 (only the new login can read that version); waits up to 120 s
  local t0 out
  t0="$(date +%s)"
  while :; do
    out="$(board gateways 192.168.120.191)"
    [[ "$out" != ERROR* ]] || fail ".191 /api/aggregator/gateways: ${out#ERROR }"
    [ "$out" = "sat-c3-4m-189 192.168.120.189 v7.7.1.5" ] && return 0
    if [ "$(wc -l <<< "$out")" != "1" ] || [ "$(cut -d' ' -f1,2 <<< "$out")" != "sat-c3-4m-189 192.168.120.189" ]; then
      fail ".191 lists $(tr '\n' ';' <<< "$out"), not sat-c3-4m-189 at 192.168.120.189 alone: STOP and report"
    fi
    [ $(( $(date +%s) - t0 )) -lt 120 ] || fail ".191 lists sat-c3-4m-189 with the version '$(cut -d' ' -f3 <<< "$out")', not v7.7.1.5, after 120 s: .191 cannot read .189 with its login. STOP and report"
    sleep 10
  done
}
b_sats() {
  test -s "$SAVE/ev-dev-192.168.120.191.txt" || fail "run dev 192.168.120.191 after first (Task Group 5)"
  sats_check
  echo "sats PASS: .191 lists sat-c3-4m-189 alone, with v7.7.1.5"; keep sats "sats PASS: .191 lists sat-c3-4m-189 alone, with v7.7.1.5"
}
b_reboot() { # one restart of .191 through POST /api/reboot, then the list again
  local code t0 cn up line
  test -s "$SAVE/ev-sats.txt" || fail "run the block sats first (5.3)"
  code="$(board reboot 192.168.120.191)"
  [ "$code" = "200" ] || fail ".191 answers $code to POST /api/reboot, not 200"
  t0="$(date +%s)"; sleep 20
  while :; do
    read -r cn _ up _ <<< "$(board status 192.168.120.191 new)"
    if [ "$cn" = "200" ] && [[ "$up" =~ ^[0-9]+$ ]] && [ "$up" -lt $(( $(date +%s) - t0 + 5 )) ]; then break; fi
    [ $(( $(date +%s) - t0 )) -lt 180 ] || fail ".191 did not start again and answer within 180 s of POST /api/reboot: see 'If a board does not start' of the operator page. STOP and report"
    sleep 5
  done
  sats_check
  line="reboot PASS: .191 started again (uptime $up s) and lists sat-c3-4m-189 alone, with v7.7.1.5"
  echo "$line"; keep reboot "$line"
}

b_D() {
  local log rec pr x
  log="$(new_paths | grep '^Docs/')" && rec="$(new_paths | grep '^prompts/')" || fail "run the block scope first"
  pr="$(sed -E 's/.*-PR([0-9]+)-.*/\1/' <<< "$rec")"
  fence "$P" "Supplied text CS — " "$TMP/cs.txt" || fail "6.1: the prompt has no single supplied text CS"
  python3 -I - "$TMP/cs.txt" "$CS" "$PROD" "$pr" <<'PYEOF' || fail "6.1 $CS (see the line above)"
import re, subprocess, sys
want = open(sys.argv[1], encoding="utf-8").read().rstrip("\n").split("\n")
cs = open(sys.argv[2], encoding="utf-8").read().split("\n")
prod, pr = sys.argv[3], sys.argv[4]
old = subprocess.run(["git", "show", "%s:CURRENT-STATE.md" % prod], capture_output=True, text=True, check=True).stdout.split("\n")
def key(l):   # as in the block sec2: the first cell, or the first two where the first begins more than one row of main
    if not l.startswith("| "):
        return l[:12]
    c = l.split(" | ")
    return c[0] + " |" if sum(1 for x in old if x.startswith(c[0] + " |")) <= 1 else c[0] + " | " + c[1] + " |"
if cs[3] != want[0]:
    sys.exit("line 4 is not the line '_Next action: ...' of supplied text CS")
for l in want[1:]:
    k = key(l)
    if cs.count(l) != 1 or sum(1 for x in cs if x.startswith(k)) != 1:
        sys.exit("the line of supplied text CS that begins '%s' must be in the file once, in place of the line it replaces" % k[:60])
if any(x.startswith("1. **Produce the v7.7.1.5 bundle, then R18a**") for x in cs):
    sys.exit("item 1 of What's Next still names the production of the v7.7.1.5 bundle")
if any(x.startswith("| The May 2026 Batch 2 files of v7.7.1.3 and v7.7.1.4") for x in cs):
    sys.exit("the row of Stale Documents of the May 2026 Batch 2 files is still there")
if not re.match(r"^_Last verified: 20[0-9]{2}-[0-9]{2}-[0-9]{2} .*v7\.7\.1\.5", cs[2]) or not all(b in cs[2] for b in (".173", ".189", ".191")):
    sys.exit("line 3, '_Last verified: <date> ...', names v7.7.1.5 and .173, .189 and .191")
if "- **Current version:** 7.7.1.5" not in cs:
    sys.exit("'- **Current version:** 7.7.1.5'")
t = "\n".join(cs)
ship = t.split("## What Just Shipped (last 3 steps)", 1)[1].split("\n## ", 1)[0]
rows = [x for x in ship.split("\n") if re.match(r"^\| v7\.", x)]
if [r.split(" | ")[0] for r in rows] != ["| v7.7.1.5", "| v7.7.1.4", "| v7.7.1.3"] or not rows[0].startswith("| v7.7.1.5 | #%s |" % pr):
    sys.exit("What Just Shipped holds the rows v7.7.1.5 (#%s), v7.7.1.4 and v7.7.1.3, in this order" % pr)
for dev in ("sat-s3-4m-173", "esp32-c3-multi", "agg-s3-16m-1"):
    r = [x for x in cs if x.startswith("| %s |" % dev)]
    if len(r) != 1 or "v7.7.1.5" not in r[0]:
        sys.exit("the fleet row of %s names v7.7.1.5 in firmware_now" % dev)
if "<MEASURED>" in t:
    sys.exit("a <MEASURED> is left")
PYEOF
  por_ok "$pr" > "$TMP/por.log" 2>&1 || fail "6.2 $(tail -n 1 "$TMP/por.log")"
  test "$(grep -c '^## \[v7\.7\.1\.5\]' "$CL")" = "1" || fail "6.3 $CL: one heading '## [v7.7.1.5]'"
  [ "$(grep -n '^## \[v7\.7\.1\.5\]' "$CL" | cut -d: -f1)" -lt "$(grep -n '^## \[v7\.7\.1\.4\]' "$CL" | head -n 1 | cut -d: -f1)" ] || fail "6.3 $CL: the entry of v7.7.1.5 comes before the one of v7.7.1.4"
  sed -n '/^## \[v7\.7\.1\.5\]/,/^## \[v7\.7\.1\.4\]/p' "$CL" > "$TMP/entry.txt"
  local miss=""
  for x in api_encryption_key_ ota_password_ fallback_ap_password_ esp32-c3-multi-sensor.yaml render_sensor_config.py bootstrap device-test-v7.6.0 MAX_SATELLITES ci.yml SEC-004 PLAN-050; do
    grep -qF -- "$x" "$TMP/entry.txt" || miss="$miss $x"
  done
  [ -z "$miss" ] || fail "6.3 the changelog entry does not name:$miss (item 6.3 lists them)"
  test -f "$log" || fail "6.4 $log is missing"
  for x in 'RAM:' 'Flash:' 'secrets PASS: 3 boards'; do grep -qF -- "$x" "$log" || fail "6.4 $log has no line with '$x'"; done
  for x in ${EVLINES//|/ }; do   # every PASS line that a block kept, unchanged, on a line of its own (measured, never copied)
    test -s "$SAVE/ev-$x.txt" || fail "6.4 $SAVE/ev-$x.txt is missing: run the block of Task Group 4 or 5 that keeps it first"
    python3 -I - "$SAVE/ev-$x.txt" "$log" <<'PYEOF' || fail "6.4 $log has no line '$(head -c 80 "$SAVE/ev-$x.txt")' as the block printed it: copy the line unchanged"
import sys
line = open(sys.argv[1], encoding="utf-8").readline().rstrip("\n")
sys.exit(0 if line in [x.strip().strip("`").strip() for x in open(sys.argv[2], encoding="utf-8").read().split("\n")] else 1)
PYEOF
  done
  ! grep -nF '<MEASURED>' "$log" > /dev/null || fail "6.4 a <MEASURED> is left in $log"
  test -f "$rec" || fail "6.5 $rec is missing"
  python3 -I - "$rec" "$CS" <<'PYEOF' || fail "6.5 the record (see the line above)"
import re, sys
t = open(sys.argv[1], encoding="utf-8").read()
cs = open(sys.argv[2], encoding="utf-8").read()
sec = cs.split("\n## Unimplemented Recommendations", 1)[1].split("\n## ", 1)[0] if "\n## Unimplemented Recommendations" in cs else ""
rows = {l.strip().strip("|").split("|")[0].strip() for l in sec.split("\n") if l.startswith("| ")}
for name in re.findall(r'CURRENT-STATE\.md, row "([^"\n]+)"', t):
    if name.strip() not in rows:
        sys.exit('the record routes a recommendation to CURRENT-STATE.md, row "%s", which is no row of Unimplemented Recommendations' % name[:80])
heads = re.findall(r"(?m)^## (§[1-7]) ", t)
if heads != ["§1", "§2", "§3", "§4", "§5", "§6", "§7"]:
    sys.exit("the record needs the headings ## §1 to ## §7 of the template, each once, in order; found " + " ".join(heads))
for m in ("Producer sessions for this step's prompt", "Audit sessions for this step's prompt",
          "Fix-cycle commits after the first review round", "Defects that escaped the prompt gates into agent execution",
          "Defects that escaped to devices"):
    r = [l for l in t.split("\n") if l.lower().startswith("| " + m.lower())]
    if len(r) != 1 or len(r[0].strip().strip("|").split("|")) < 2 or not r[0].strip().strip("|").split("|")[1].strip():
        sys.exit("one row with a value for the metric '%s'" % m)
if "[NN]" in t or "v7.7.X.Y" in t or "<MEASURED>" in t:
    sys.exit("a fill-in of the template is left: [NN], v7.7.X.Y or <MEASURED>")
PYEOF
  echo "CHECKPOINT D PASS"
}

# The screen of the added lines (PRE-PR): a key, password or token literal, as the key screen of review B finds it, and any
# value of firmware/secrets.yaml or of the login variables. It prints the file and the line number, never the value.
screen_added() { # $1 base
  secrets_py
  python3 -I "$TMP/secrets.py" values "$PROD" "$BOARDS" "$TMP/values.txt" > "$TMP/values.log" 2>&1
  grep -q '^OK ' "$TMP/values.log" || fail "the values of the secrets: $(sed 's/^ERROR //' "$TMP/values.log")"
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

# The block screen (audit round 1, L4): before each push, the screen of the added lines of the branch; with a file, before
# the agent posts it (the PR body or a comment), any value of firmware/secrets.yaml or of the login variables in that file.
b_screen() { # screen [<file>]
  local base
  if [ -n "${1:-}" ]; then
    test -f "$1" || fail "usage: screen [<file>]: $1 is not a file"
    secrets_py
    python3 -I "$TMP/secrets.py" values "$PROD" "$BOARDS" "$TMP/values.txt" > "$TMP/values.log" 2>&1
    grep -q '^OK ' "$TMP/values.log" || fail "the values of the secrets: $(sed 's/^ERROR //' "$TMP/values.log")"
    python3 -I - "$1" "$TMP/values.txt" <<'PYEOF' || fail "$1 (see the line above): do not post it; remove the value from the file"
import sys
vals = [v for v in open(sys.argv[2], encoding="utf-8").read().split("\n") if v]
bad = [str(i) for i, l in enumerate(open(sys.argv[1], encoding="utf-8", errors="replace").read().split("\n"), 1) if any(v in l for v in vals)]
if bad:
    sys.exit("a value of firmware/secrets.yaml or of the login variables on line " + ", ".join(bad[:5]))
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
  test -z "$(git diff --name-only "$base" HEAD -- firmware/boards firmware/local_components partitions)" || fail "a file of firmware/boards, firmware/local_components or partitions changed"
  x="$(git diff --no-color -U0 "$base" HEAD -- firmware/core | grep -E '^[-+][^-+]' | grep -v '7\.7\.1\.[45]' | head -n 2)"
  test -z "$x" || fail "firmware/core changed beyond the version lines of bump-version.sh: $(head -c 160 <<< "$x" | tr '\n' ' ')"
  cmp -s "$P" "$SAVE/v7.7.1.5-agent-prompt-gpt-codex.md" || fail "the prompt differs from the saved one"
  cmp -s "$CF" "$SAVE/v7.7.1.5-checks.sh" || fail "the check file differs from the saved one"
  ( b_copy verify ) || exit 1
  ( b_A ) || exit 1
  ( b_B ) || exit 1
  ( b_C noimage ) || exit 1
  ( b_D ) || exit 1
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
# --- review round: the blocks inline and body (PLAN-043 to PLAN-049; as in the check file of v7.7.1.4, with the rounds of this step) ---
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
  : > "$TMP/log.md"; : > "$TMP/ev.txt"
  secrets_py
  python3 -I "$TMP/secrets.py" values "$PROD" "$BOARDS" "$TMP/values.txt" > "$TMP/values.log" 2>&1
  grep -q '^OK ' "$TMP/values.log" || fail "the values of the secrets: $(sed 's/^ERROR //' "$TMP/values.log")"
  if [ "$mode" = "final" ]; then
    local log x
    head="$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["head"]["sha"])' "$TMP/pull.json")" || fail "the head of PR #$pr"
    gh api "repos/$GHREPO/commits/$head/check-runs?per_page=100" > "$TMP/checks.json" 2>> "$TMP/gh.err" \
      || fail "gh api cannot read the check runs of $head: $(head -c 200 "$TMP/gh.err" | tr '\n' ' ')"
    log="$(new_paths | grep '^Docs/')" || fail "run the block scope first"
    git cat-file -e "$head^{commit}" 2> /dev/null || fail "the head $head is not in this clone: git fetch origin, then run this block again"
    git show "$head:$log" > "$TMP/log.md" 2> /dev/null || fail "the head $head has no session log $log"
    for x in ${EVLINES//|/ }; do   # the PASS lines of Task Groups 4 and 5 that the blocks kept
      test -s "$SAVE/ev-$x.txt" || fail "$SAVE/ev-$x.txt is missing: run the block of Task Group 4 or 5 that keeps it first"
      head -n 1 "$SAVE/ev-$x.txt" >> "$TMP/ev.txt"
    done
  fi
  out="$(python3 -I - "$TMP" "$mode" "$ROUNDS" "$CHECKS" "$CRITERIA" "$CLOSING" "$P" <<'PYEOF'
import json, re, sys
d, mode, rounds, checks = sys.argv[1], sys.argv[2], sys.argv[3].split("|"), sys.argv[4].split("|")
criteria, closing, prompt = int(sys.argv[5]), sys.argv[6], sys.argv[7]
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
if mode == "final":   # the kept PASS lines of Task Groups 4 and 5, in the session log at the head (6.4)
    loglines = [x.strip().strip("`").strip() for x in open(d + "/log.md", encoding="utf-8").read().replace("\r\n", "\n").split("\n")]
    for line in [l.rstrip("\n") for l in open(d + "/ev.txt", encoding="utf-8") if l.strip()]:
        if line not in loglines:
            bad.append("the session log at the head holds no line '%s', as the block printed and kept it (6.4)" % line[:70])
    if "<MEASURED>" in body:
        bad.append("the PR body still holds <MEASURED>: write the value that a block printed")
# no at-mention of a bot (PLAN-049, decision 3): the body, and each comment and review whose author is no bot
MENTION = re.compile(r"(?i)(?<![\w.])@(?:codex|copilot|claude|gemini)(?!\w)")
reviews = json.load(open(d + "/reviews.json", encoding="utf-8"))
rcomments = json.load(open(d + "/rcomments.json", encoding="utf-8"))   # the comments of review threads (internal round 1, M6)
if len(reviews) >= 100 or len(rcomments) >= 100:
    bad.append("the PR has 100 or more reviews or review-thread comments: this block reads only the first 100")
if MENTION.search(body):
    bad.append("the PR body holds an at-mention of a bot: %s; name the bot without the at sign (PLAN-049)" % MENTION.search(body).group(0))
for x in comments + reviews + rcomments:
    u = x.get("user") or {}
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
posted = {"Inline": not pull.get("draft"), "Review A": bool(reviews_of("Review A")), "Review B": bool(reviews_of("Review B")),
          "Review C": bool(reviews_of("Review C"))}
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
        bad.append("the Round Summary row of %s is filled, but %s" % (r, "the PR is still a draft" if r == "Inline" else "no comment begins '## %s - '" % r))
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
# --- review B in Google Antigravity (PLAN-047): the operator runs this block on the build host ---
b_reviewb() { # reviewb <PR#>: checks the PR and writes the one line for review B, with the head commit, to $SAVE/reviewb-<PR#>/message.txt
  # reviewb <PR#> answer: checks the saved answer.md (header, head, login and key screen, length) and writes comment.md, cleaned as the runner cleans its comment
  local pr="${1:-}" mode="${2:-}" out want_rf want_p
  [[ "$pr" =~ ^[0-9]+$ ]] && [[ "$mode" =~ ^(|answer)$ ]] || fail "usage: reviewb <PR#> [answer]"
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
  want_p="$(sha "$SAVE/v7.7.1.5-agent-prompt-gpt-codex.md" 2>/dev/null)"
  [[ "$want_rf" =~ ^[0-9a-f]{64}$ ]] && [[ "$want_p" =~ ^[0-9a-f]{64}$ ]] || fail "the SHA-256 of the supplied review file or of $SAVE/v7.7.1.5-agent-prompt-gpt-codex.md"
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
  secrets) b_secrets ;;
  scope) b_scope "${2:-}" "${3:-}" ;;
  copy) b_copy "${2:-}" ;;
  A|B|D) "b_$NAME" ;;
  C) b_C "${2:-}" ;;
  image) b_image "${2:-}" ;;
  dev) b_dev "${2:-}" "${3:-}" "${4:-}" ;;
  ota) b_ota "${2:-}" ;;
  sats) b_sats ;;
  reboot) b_reboot ;;
  screen) b_screen "${2:-}" ;;
  prepr) b_prepr ;;
  inline) b_inline "${2:-}" ;;
  body) b_body "${2:-}" "${3:-}" ;;
  reviewb) b_reviewb "${2:-}" "${3:-}" ;;
  *) echo "usage: bash $0 <sec2 | secrets | scope <PR#> <YYYY-MM-DD> | copy [verify] | A | B | C [noimage] | image <c3|s3|agg> | dev <IP> <before | after> [c3heap] | ota <IP> | sats | reboot | D | screen [<file>] | prepr | inline <PR#> | body <PR#> [final] | reviewb <PR#> [answer]>"; exit 2 ;;
esac
