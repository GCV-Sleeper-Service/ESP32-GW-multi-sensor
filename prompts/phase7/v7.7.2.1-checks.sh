#!/usr/bin/env bash
# v7.7.2.1 check file: every gate and checkpoint of prompts/phase7/v7.7.2.1-agent-prompt-gpt-codex.md, so that the
# agent types no check (PLAN-031). It also writes the scope list, copies the supplied files, builds and runs the host test
# H3, reads the four boards of the step, writes item 6.2 of the plan of record, records the operator's one Codex request,
# and writes the inputs of review B.
# Written 2026-12-11 by the planning session for R10 (v7.7.2.1, MEDIUM), at its pre-dispatch gate (PLAN-082); do not edit it.
# Amendment 1 (2026-12-11, PR #256): the line of the block image for the aggregator build names the header of the head.
# Fenced texts of the prompt are taken from the prompt by a tool (the function fence below), never retyped.
#
#   bash /root/v7721/v7.7.2.1-checks.sh <sec2 | scope <PR#> <YYYY-MM-DD> | copy [verify] | host | A | B | C [noimage]
#        | image <c3 | c6 | s3 | agg> | dev <IP> <before | after> [c3heap] | restore <IP> | hist <IP> | proxy | plan <PR#> | D
#        | screen [<file>] | prepr | inline <PR#> | codex <PR#> | body <PR#> [final] | reviewb <PR#> [answer]>
#
# Each block ends with one PASS line, or prints "⛔ CHECKPOINT FAILED - <block>: <reason>" and exits 1; inline and codex may
# also print a WAIT line and exit 0. The blocks sec2, dev, restore, hist, proxy, screen, prepr and body read firmware/secrets.yaml or
# the login variables ($ESP_USER, $ESP_PASS) inside one python3 process and print no value of them; no other block reads
# them. Temporary files go when the block ends.
set -u
REPO=/root/config/ESP32-GW-multi-sensor
SAVE=/root/v7721
BRANCH=feature/v7.7.2.1-engine-switchover
PROD=231cd31
GHREPO=GCV-Sleeper-Service/ESP32-GW-multi-sensor
ROUNDS="Inline|Review A|Review C|Review B|Codex"
CODEXBOT="chatgpt-codex-connector[bot]"   # the login of the Codex review in GitHub (PR #253, PR #255)
CHECKS="preflight-and-compile|prompt-lint|pr-body-check|browser-tests (3sensor)|browser-tests (1sensor)|browser-tests (2sensor)|browser-tests (4sensor)|browser-tests (mixed)|browser-tests (aggregator)|browser-tests (system)"   # the exact names of the required jobs; the latest run of each must end in success
CRITERIA=19   # the criteria of section 7 of the prompt
CLOSING="Fixes #217"   # the last line of the PR body (section 8)
EVLINES="image-c3|image-c6|image-s3|image-agg|dev-192.168.120.184|dev-192.168.120.173|dev-192.168.120.189|dev-192.168.120.191|c3heap|restore-192.168.120.184|restore-192.168.120.173|restore-192.168.120.189|restore-192.168.120.191|hist-192.168.120.184|hist-192.168.120.173|hist-192.168.120.189|hist-192.168.120.191|proxy|host"   # the PASS lines of Task Groups 2, 4 and 5 that the blocks keep in $SAVE/ev-<name>.txt; each in the session log
P=prompts/phase7/v7.7.2.1-agent-prompt-gpt-codex.md
CF=prompts/phase7/v7.7.2.1-checks.sh
RF=prompts/phase7/v7.7.2.1-review.md
NV=firmware/core/nvs-persistence.h
WH=firmware/core/web-handler.h
DM=firmware/core/data-model.h
C3YAML=firmware/esp32-c3-multi-sensor.yaml
C6YAML=firmware/esp32-c6-supermini-4m-gw.yaml
S3YAML=firmware/esp32-s3-supermini-4m-gw.yaml
AGYAML=firmware/esp32-s3-devkitc1-n16r8-gw.yaml
RS=scripts/render_sensor_config.py
C6BAK=config/gateway-sat-c6-4m-184.json.bak
S3BAK=config/gateway-sat-s3-4m-173.json.bak
CS=CURRENT-STATE.md
POR=Docs/plan-of-record.md
CL=Docs/changelog.md
HDR=dashboard/sensor_history_multi.h
C3BIN=firmware/.esphome/build/esp32-c3-multi/.pioenvs/esp32-c3-multi/firmware.bin
C6BIN=firmware/.esphome/build/sat-c6-4m-184/.pioenvs/sat-c6-4m-184/firmware.bin
S3BIN=firmware/.esphome/build/sat-s3-4m-173/.pioenvs/sat-s3-4m-173/firmware.bin
AGBIN=firmware/.esphome/build/agg-s3-16m-1/.pioenvs/agg-s3-16m-1/firmware.bin
SLOT=1769472      # ota_0 of the C3, C6 and S3 4 MB partition tables, 0x1B0000
AGSLOT=3145728    # ota_0 of the S3 16 MB partition table of .191, 0x300000
BOARDS="sat_c6_4m_184 sat_s3_4m_173 esp32_c3_multi agg_s3_16m_1"   # the <name> of ota_password_<name> of the four boards
NAME="${1:-}"
case "$NAME" in sec2) LABEL="§2" ;; prepr) LABEL="PRE-PR" ;; A|B|C|D) LABEL="CHECKPOINT $NAME" ;; *) LABEL="$NAME" ;; esac
TMP="$(mktemp -d)" || { echo "⛔ CHECKPOINT FAILED - ${LABEL}: mktemp"; exit 1; }
trap 'rm -rf "$TMP"' EXIT
fail() { echo "⛔ CHECKPOINT FAILED - ${LABEL}: $1"; exit 1; }
sha() { sha256sum < "$1" | cut -d' ' -f1; }
share() { local pm=$(( ($1 * 1000 + $2 / 2) / $2 )); echo "$((pm / 10)).$((pm % 10))"; }   # $1 of $2 in percent, rounded to one decimal
COPY="57e5a242394b32bd61e168060bb1ac1a9c2085a8c5a718b9a32a1b924303e871 prompts/phase7/v7.7.2.1-review.md
45f147e232e3703886414b255fff8517a2fe13bf33bb2b4ea04df897131e43f0 Docs/operator/R10-engine-switchover.md
4507ece09fcda3a4b6a60c8757e00352b53a34c590995fac2081e8cc61577c95 prompts/handoff/phase7/session-handoff-v7.7.2.1.md
6e17679a587e2d384b5f685057fe4d83243fc8cab3e769c81ab802509b63b9fa prompts/phase7/v7.7.2.1-audit.md
0aa946f30ab7f58b8ef3c740886471b09021d993025026e840a9ab6dc354f1c0 Docs/decisions/decision-log.md"   # the files of Task Group 0: <SHA-256> <path>, one per line
NCOPY=5
NEWFILES="prompts/phase7/v7.7.2.1-review.md Docs/operator/R10-engine-switchover.md prompts/handoff/phase7/session-handoff-v7.7.2.1.md prompts/phase7/v7.7.2.1-audit.md"
HANDFILES="AGENTS.md $NV $WH $RS $C6BAK $CS $POR $CL"   # the files that Task Groups 1 to 3 and 6 change by hand
H3SHA=bbfd51228cc6c81d0b4800ccb4af4b66303528b946ca11eb90a0ed94d6cd86ca   # the SHA-256 of the supplied test H3 as the function fence takes it from the prompt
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
  grep -E '^Docs/session-log-[0-9]{4}-[0-9]{2}-[0-9]{2}-v7\.7\.2\.1\.md$|^prompts/phase7/v7\.7\.2\.1-PR[0-9]+-consolidated-audit-and-lessons\.md$' "$a"
}
same_as_prod() { test "$(git show "$PROD:$1" 2>/dev/null | sha256sum | cut -d' ' -f1)" = "$(sha "$1")"; }
keep() { # $1 name, $2 line: keeps a PASS line of Task Group 2, 4 or 5 in $SAVE/ev-$1.txt; D and body <PR#> final find it in the session log
  mkdir -p "$SAVE" && printf '%s\n' "$2" > "$SAVE/ev-$1.txt" || fail "cannot write $SAVE/ev-$1.txt"
}
board_ok() { [[ "$1" =~ ^192\.168\.120\.(184|173|189|191)$ ]]; }   # the four boards of this step; never .170 (PLAN-050)

# The secrets (SEC-003): firmware/secrets.yaml and the login variables, read in one process. "check" prints one PASS line or
# the first failure, naming the entry and never its value. "values" writes, one per line with no name, every value that must
# never appear in a text of the PR: every value of the file but the Wi-Fi name and the user name, and $ESP_PASS, 8 characters
# or longer; the file goes when the block ends.
secrets_py() {
  cat > "$TMP/secrets.py" <<'PYEOF'
import os, re, sys
mode, boards = sys.argv[1], sys.argv[3].split()   # argv[2]: the production commit (unused here)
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
env = {k: os.environ.get(k, "") for k in ("ESP_USER", "ESP_PASS")}
if mode == "values":
    # every value of the file except the names (the Wi-Fi name and the user name are no secret, and a user name can be a
    # word of the text), and the password of the login; 8 characters or more
    vals = [str(v) for k, v in y.items() if v is not None and str(k) not in ("wifi_ssid", "gateway_mgmt_username") and len(str(v)) >= 8]
    vals += [env["ESP_PASS"]] if len(env["ESP_PASS"]) >= 8 else []
    vals = sorted(set(vals), key=len, reverse=True)
    open(sys.argv[4], "w", encoding="utf-8").write("\n".join(vals) + ("\n" if vals else ""))
    print("OK %d" % len(vals)); sys.exit()
for k in env:
    if not env[k]:
        print("ERROR $%s is not set in this shell: the operator page, 'Before you start'" % k); sys.exit()
if str(y.get("gateway_mgmt_username", "")) != env["ESP_USER"] or str(y.get("gateway_mgmt_password", "")) != env["ESP_PASS"]:
    print("ERROR gateway_mgmt_username and gateway_mgmt_password of firmware/secrets.yaml differ from $ESP_USER and $ESP_PASS"); sys.exit()
for b in boards:
    o = y.get("ota_password_" + b)
    if o is None or len(str(o)) < 16:
        print("ERROR firmware/secrets.yaml has no ota_password_%s of 16 characters or more (PLAN-054)" % b); sys.exit()
print("secrets PASS: %d boards" % len(boards))
PYEOF
}
secrets_check() {
  local out
  secrets_py
  out="$(python3 -I "$TMP/secrets.py" check "$PROD" "$BOARDS" 2>&1)"
  [[ "$out" == "secrets PASS: 4 boards" ]] || fail "${out#ERROR }"
  echo "$out"
}

# A function of a fragment: its text from the line that begins with $2 to its closing brace at the same indent.
func_py() {
  cat > "$TMP/func.py" <<'PYEOF'
import sys
def body(path, start):
    lines = open(path, encoding="utf-8").read().split("\n")
    hits = [i for i, l in enumerate(lines) if l.startswith(start)]
    if len(hits) != 1:
        sys.exit("%d lines of %s begin with %r" % (len(hits), path, start))
    i = hits[0]
    ind = len(lines[i]) - len(lines[i].lstrip(" "))
    j = i + 1
    while j < len(lines) and lines[j] != " " * ind + "}":
        j += 1
    if j >= len(lines):
        sys.exit("no closing brace of %r in %s" % (start, path))
    return "\n".join(lines[i:j + 1])
if __name__ == "__main__":
    print(body(sys.argv[1], sys.argv[2]))
PYEOF
}

b_sec2() {
  local f x
  test "$(git branch --show-current)" = "$BRANCH" || fail "the branch is not $BRANCH"
  git fetch -q origin || fail "git fetch"
  test "$(git rev-parse origin/main)" = "$(git rev-parse "$PROD^{commit}")" || fail "origin/main is not $PROD: main moved; the planning session renders the prompt again"
  test "$(git merge-base origin/main HEAD)" = "$(git rev-parse origin/main)" || fail "the branch does not start at origin/main: branch again from origin/main"
  x="$(git diff --name-only origin/main HEAD | sort | tr '\n' ' ')"
  [ -z "$x" ] || [ "$x" = "$(printf '%s\n' "$P" "$CF" | sort | tr '\n' ' ')" ] || fail "the branch may change only $P and $CF (the commit of the setup file); it changes: $(head -c 200 <<< "$x")"
  test "$(cat VERSION)" = "7.7.1.5" || fail "VERSION is not 7.7.1.5"
  test -z "$(git status --porcelain)" || fail "the working tree is not clean"
  cmp -s "$P" "$SAVE/v7.7.2.1-agent-prompt-gpt-codex.md" || fail "$P differs from $SAVE/v7.7.2.1-agent-prompt-gpt-codex.md"
  cmp -s "$CF" "$SAVE/v7.7.2.1-checks.sh" || fail "$CF differs from $SAVE/v7.7.2.1-checks.sh"
  for f in python3 g++ node npx git gh curl esphome sha256sum; do command -v "$f" >/dev/null || fail "the tool $f is missing"; done
  python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3, 12) else 1)' || fail "python3 is older than 3.12"
  python3 -c 'import yaml' 2>/dev/null || fail "python3 has no yaml module (python3-yaml)"
  esphome version 2>/dev/null | grep -qx 'Version: 2026.4.1' || fail "esphome is not 2026.4.1 (PLAN-016)"
  test -d node_modules/@playwright/test || fail "node_modules/@playwright/test is missing"
  gh auth status >/dev/null 2>&1 || fail "gh is not logged in"
  for f in $HANDFILES firmware/core/registration.h "$DM"; do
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
  # the anchors of Task Groups 1 to 3, each as often as the prompt says
  func_py
  python3 -I - "$NV" "$WH" "$RS" "$C6BAK" "$DM" "$TMP/func.py" <<'PYEOF' || fail "an anchor of Task Group 1, 2 or 3 (see the line above)"
import importlib.util, json, sys
spec = importlib.util.spec_from_file_location("func", sys.argv[6]); fn = importlib.util.module_from_spec(spec); spec.loader.exec_module(fn)
nv, wh, rs, c6, dm = [open(p, encoding="utf-8").read() for p in sys.argv[1:6]]
need = [
    ("1.1 dev_buffer_newest_ in %s" % sys.argv[1], nv.count("static uint32_t dev_buffer_newest_(const HistoryBuffer *history) {"), 1),
    ("1.2 struct DeviceRestoreReport in %s" % sys.argv[1], nv.count("struct DeviceRestoreReport {"), 1),
    ("1.3 restore_device_v2_ in %s" % sys.argv[1], nv.count("static void restore_device_v2_(nvs_handle_t handle, int persist_index, DeviceSegment *seg, DeviceRestoreReport *report,"), 1),
    ("1.3 restore_all_devices_v2 in %s" % sys.argv[1], nv.count("static void restore_all_devices_v2() {"), 1),
    ("1.4 persist_device_segment_ in %s" % sys.argv[1], nv.count("static uint8_t persist_device_segment_(nvs_handle_t handle, int persist_index, uint32_t saved_at_epoch, DeviceSegment *seg) {"), 1),
    ("1.4 the hold of the write path in %s" % sys.argv[1], nv.count("    if (dev_ring_held_(persist_index)) break;"), 1),
    ("1.5 the status lines in %s" % sys.argv[1], nv.count("    status.valid_segments = meta.valid_segments;"), 1),
    ("2.3 dev_restore_json_ part 0 in %s" % sys.argv[1], nv.count('return snprintf(buf, len, "\\"budget_slots\\":%u,\\"restore\\":\\"%s\\"'), 1),
    ("the section of the write path of v7.7.1.3 in %s" % sys.argv[1], nv.split("\n").count("// Phase 7 — per-device persist write path (v7.7.1.3, PLAN-046)"), 1),
    ("2.2 handle_api_v2_history_ in %s" % sys.argv[2], wh.count("  void handle_api_v2_history_(AsyncWebServerRequest *request, const char *rest) const {"), 1),
    ("2.3 handle_storage_stats_ in %s" % sys.argv[2], wh.count("  void handle_storage_stats_(AsyncWebServerRequest *request) const {"), 1),
    ("2.3 its open in %s" % sys.argv[2], fn.body(sys.argv[2], "  void handle_storage_stats_(").count("    if (open_history_nvs_(&handle, NVS_READONLY)) {"), 1),
    ("2.4 the proxy URL in %s" % sys.argv[2], wh.count('"%s/api/v2/history/%s/%s", base_url, device, metric);'), 1),
    ("3.1 the api lines in %s" % sys.argv[3], rs.count('    lines.append("api:")\n'), 1),
    ("the struct HistoryMeta in %s" % sys.argv[1], nv.split("\n").count("struct HistoryMeta {"), 1),
]
need.append(("3.2 %s" % sys.argv[4], int(json.loads(c6) == {"board": "esp32-c6-supermini-4m", "esphome_name": "sat-c6-4m-184",
            "friendly_name": "C6 SuperMini satellite - 4MB flash", "wifi_address": "192.168.120.184"}), 1))
bad = [n for n, got, want in need if got != want]
if bad:
    sys.exit("not as Task Groups 1 to 3 say: " + "; ".join(bad))
PYEOF
  # the anchors of Task Group 6
  sed -n 3p "$CS" | grep -q '^_Last verified: ' && sed -n 4p "$CS" | grep -q '^_Next action: ' || fail "6.1 anchor: lines 3 and 4 of $CS are '_Last verified: ...' and '_Next action: ...'"
  for x in '- **Current version:** 7.7.1.5' '## What Just Shipped (last 3 steps)' '| sat-c6-4m-184 |' '| sat-s3-4m-173 |' '| esp32-c3-multi |' '| agg-s3-16m-1 |' \
           '| PR #249 review A Q2 |' '| PR #249 review C Q1 |' '| Operator decision 2026-11-24 (PLAN-047) |' '## Unimplemented Recommendations'; do
    test "$(grep -cF -- "$x" "$CS")" = "1" || fail "6.1 anchor: '$x' once in $CS"
  done
  test "$(grep -c '^| 13 | R9 |' "$POR")" = "1" && test "$(grep -c '^| 14 | R10 |' "$POR")" = "1" && test "$(grep -c '^## 2\. You are here$' "$POR")" = "1" || fail "6.2 anchor: rows 13 and 14 and section 2 of $POR"
  por_run anchors 0 > "$TMP/por.log" 2>&1 || fail "6.2 anchor: $(tail -n 1 "$TMP/por.log")"
  test "$(wc -l < AGENTS.md)" -le 198 || fail "6.6 anchor: AGENTS.md has more than 198 lines on main, and one more line must keep it under 200 (PLAN-029)"
  test "$(grep -c '^## \[v7\.7\.1\.5\]' "$CL")" = "1" || fail "6.3 anchor: '## [v7.7.1.5]' once in $CL"
  test "$(grep -cx -- '- S3 aggregator: `192.168.120.191`' AGENTS.md)" = "1" || fail "6.6 anchor: the line '- S3 aggregator: \`192.168.120.191\`' once in AGENTS.md"
  for x in "Supplied text CS — " "Supplied text PR — " "Supplied text PL — " "Supplied text AG — " "Supplied text H3 — " "**3.2** "; do fence "$P" "$x" "$TMP/f.txt" || fail "the prompt has no single fenced text after '$x'"; done
  secrets_check
  echo "§2 PASS"
}

b_scope() {
  local pr="${1:-}" day="${2:-}" a
  [[ "$pr" =~ ^[0-9]+$ ]] && [[ "$day" =~ ^20[0-9]{2}-[01][0-9]-[0-3][0-9]$ ]] || fail "usage: scope <PR#> <YYYY-MM-DD>"
  a="$(scope_list)" || fail "git rev-parse"
  cat > "$a" <<'EOF'
prompts/phase7/v7.7.2.1-agent-prompt-gpt-codex.md
prompts/phase7/v7.7.2.1-checks.sh
prompts/phase7/v7.7.2.1-review.md
Docs/operator/R10-engine-switchover.md
prompts/handoff/phase7/session-handoff-v7.7.2.1.md
prompts/phase7/v7.7.2.1-audit.md
Docs/decisions/decision-log.md
AGENTS.md
firmware/core/nvs-persistence.h
firmware/core/web-handler.h
scripts/render_sensor_config.py
config/gateway-sat-c6-4m-184.json.bak
CURRENT-STATE.md
Docs/plan-of-record.md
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
firmware/esp32-c3-multi-sensor.yaml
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
  printf '%s\n' "Docs/session-log-$day-v7.7.2.1.md" "prompts/phase7/v7.7.2.1-PR$pr-consolidated-audit-and-lessons.md" >> "$a"
  test "$(grep -c . "$a")" = "37" || fail "the scope list does not hold 37 paths"
  echo "scope list written: 37 paths"
}

b_copy() { # copy [verify]: Task Group 0 copies the supplied files; verify (PRE-PR) checks them again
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
    [ "$mode" != "verify" ] || fail "$f differs from its supplied text: a file that the block copy wrote was edited"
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
  test "$n" = "$NCOPY" || fail "the list of the block copy holds $n files, not $NCOPY"
  if [ "$mode" = "verify" ]; then echo "copy verify PASS: $NCOPY files"; return; fi
  echo "copied $NCOPY files"
  echo "CHECKPOINT 0 PASS"
}

# The host test H3 (Task Groups 1 and 2): the types and functions are cut from the fragments of the checkout by quoted lines,
# the test is taken from the prompt by the function fence and checked against its SHA-256, then g++ builds and runs it.
h3_cut_py() {
  cat > "$TMP/h3cut.py" <<'PYEOF'
# The cuts of the host test H3 (v7.7.2.1): types and functions taken from the fragments of the checkout, by quoted lines.
# Usage: python3 -I h3_cut.py <data-model.h> <nvs-persistence.h> <out prefix>
import sys
dm = open(sys.argv[1], encoding="utf-8").read().split("\n")
nv = open(sys.argv[2], encoding="utf-8").read().split("\n")
def cut(lines, start, end, include_end=True):
    a = [i for i, l in enumerate(lines) if l == start]
    if len(a) != 1:
        sys.exit("%d lines equal %r" % (len(a), start))
    i = a[0]
    j = i
    while j < len(lines) and lines[j] != end:
        j += 1
    if j >= len(lines):
        sys.exit("no line %r after %r" % (end, start))
    return lines[i:j + 1] if include_end else lines[i:j]
types = ["#define MAX_METRICS_PER_DEVICE 4"]
types += cut(dm, 'static constexpr uint32_t HISTORY_META_MAGIC = 0x48535636UL;      // "HSV6"', "static constexpr uint16_t HISTORY_META_VERSION = 1;")
types += cut(dm, "struct HistEntry {", "};")
types += cut(dm, "class HistoryBuffer {", "};")
types += cut(dm, "struct MetricDef {", "};")
types += cut(dm, "struct MetricState {", "};")
types += cut(dm, "struct SensorEntity {", "};")
types += cut(dm, 'static constexpr uint32_t DEV_HIST_MAGIC = 0x44485632UL;  // "DHV2"', "struct EventEntry {", False)
old = cut(nv, "struct HistoryMeta {", "static bool g_history_restored_from_nvs = false;", False)
old += cut(nv, "static void make_segment_key_(int slot, char *key, size_t key_len) {", "}")
old += cut(nv, "static HistoryMeta default_history_meta_() {", "static bool save_history_meta_(nvs_handle_t handle, const HistoryMeta &meta) {", False)
old += cut(nv, "static bool load_snapshot_from_handle_(nvs_handle_t handle, int slot,", "static int export_latest_entries_(const HistoryBuffer &buf,", False)
funcs = cut(nv, "static int export_latest_entries_(const HistoryBuffer &buf,", "}")
funcs += cut(nv, "static constexpr uint32_t device_id_hash_(const char *id) {", "static void clear_runtime_histories_() {", False)
s2 = [i for i, l in enumerate(nv) if l == "// Phase 7 — per-device persist write path (v7.7.1.3, PLAN-046)"]
if len(s2) != 1:
    sys.exit("the section of the write path of v7.7.1.3 is not in the fragment once")
funcs += nv[s2[0] - 1:]
open(sys.argv[3] + "_types.h", "w", encoding="utf-8").write("\n".join(types) + "\n")
open(sys.argv[3] + "_old.h", "w", encoding="utf-8").write("\n".join(old) + "\n")
open(sys.argv[3] + "_funcs.h", "w", encoding="utf-8").write("\n".join(funcs) + "\n")
PYEOF
}
b_host() {
  local line
  command -v g++ >/dev/null || fail "g++ is missing on this host (operator page, 'Before you start')"
  h3_cut_py
  python3 -I "$TMP/h3cut.py" "$DM" "$NV" "$TMP/h3" || fail "the code of the host test cannot be taken from the fragments (an anchor of the prompt moved, or a name of 1.2 or 2.1 is missing)"
  fence "$P" "Supplied text H3 — " "$TMP/h3_test.cpp" || fail "the prompt has no single supplied text H3"
  test "$(sha "$TMP/h3_test.cpp")" = "$H3SHA" || fail "H3: the supplied text in $P differs from the bundle"
  ( cd "$TMP" && g++ -std=gnu++20 -O0 -Wall -Wno-unused-function -Wno-unused-variable -o h3_run h3_test.cpp ) > "$TMP/h3.log" 2>&1 || { head -n 30 "$TMP/h3.log"; fail "the host test does not compile: a name or a signature of 1.2, 1.4 or 2.1 differs from the prompt"; }
  "$TMP/h3_run" > "$TMP/h3.out" 2>&1 || { grep -E '^H3' "$TMP/h3.out" | head -n 20; fail "the host test failed: the code does not do what Task Groups 1 and 2 say"; }
  grep -E '^H3' "$TMP/h3.out"
  grep -qx 'H3 PASS: every case' "$TMP/h3.out" || fail "the host test printed no 'H3 PASS: every case'"
  line="host PASS: H3, $(grep -c 'CHECK(' "$TMP/h3_test.cpp") checks"
  keep host "$line"
  echo "$line"
}

b_A() {
  bash scripts/assemble-sensor-history.sh --check > "$TMP/as.log" 2>&1 || fail "the assembled header is not current: run bash scripts/assemble-sensor-history.sh --write: $(tail -n 2 "$TMP/as.log" | tr '\n' ' ')"
  ( b_host ) || exit 1
  func_py
  # checks that read the source (named so): what 2.1 to 2.4 say of the handlers, and the code of main that stays
  python3 -I - "$NV" "$WH" "$TMP/func.py" "$PROD" <<'PYEOF' || fail "a check that reads the source (see the line above)"
import importlib.util, re, subprocess, sys
spec = importlib.util.spec_from_file_location("func", sys.argv[3]); fn = importlib.util.module_from_spec(spec); spec.loader.exec_module(fn)
nv, wh, prod = sys.argv[1], sys.argv[2], sys.argv[4]
nocomment = lambda t: re.sub(r"/\*.*?\*/", "", re.sub(r"//[^\n]*", "", t), flags=re.S)   # comments may name what the code must not call
st = nocomment(fn.body(wh, "  void handle_storage_stats_("))
rd = nocomment(fn.body(nv, "static int dev_stream_history_("))
v2 = nocomment(fn.body(wh, "  void handle_api_v2_history_("))
bad = []
for name, text in (("handle_storage_stats_()", st), ("dev_stream_history_()", rd)):
    for call in ("open_history_nvs_(", "ensure_history_nvs_ready_(", "nvs_flash_init_partition(", "nvs_flash_erase_partition(", "nvs_set_blob(", "nvs_erase_key(", "nvs_commit("):
        if call in text:
            bad.append("source: %s calls %s" % (name, call))
for path, label in ((nv, "nvs-persistence.h"), (wh, "web-handler.h")):   # no new caller of the two, also through a helper (round 2, F7)
    old_t = nocomment(subprocess.run(["git", "show", "%s:firmware/core/%s" % (prod, label)], capture_output=True, text=True, check=True).stdout)
    new_t = nocomment(open(path, encoding="utf-8").read())
    for call in ("open_history_nvs_(", "ensure_history_nvs_ready_("):
        if new_t.count(call) > old_t.count(call):
            bad.append("source: %s names %s %d times, main %d: no new caller, also not through a helper (2.1, 2.3)" % (label, call, new_t.count(call), old_t.count(call)))
if "nvs_open_from_partition(" not in st or "NVS_READONLY" not in st:
    bad.append("source: handle_storage_stats_() opens the partition read-only with nvs_open_from_partition() (2.3)")
if "ram_source" not in st:
    bad.append("source: handle_storage_stats_() writes no ram_source (2.3)")
if "dev_stream_history_(" not in v2 or "400" not in v2:
    bad.append("source: handle_api_v2_history_() calls dev_stream_history_() and answers 400 for a bad hours (2.2)")
if open(wh, encoding="utf-8").read().count('/api/v2/history/%s/%s?hours=24"') != 1:
    bad.append("source: the proxy's URL ends in ?hours=24 once (2.4)")
def show(path):
    return subprocess.run(["git", "show", "%s:%s" % (prod, path)], capture_output=True, text=True, check=True).stdout
def region(text, start, end):
    i = text.index(start); j = text.index(end, i); return text[i:j]
old_nv = show("firmware/core/nvs-persistence.h")
cur_nv = open(nv, encoding="utf-8").read()
SEC3 = "// Phase 7 — per-device persist write path (v7.7.1.3, PLAN-046)"
try:   # the old engine, its keys, its writer, its restore and its helpers: everything before the section of v7.7.1.3
    if region(old_nv, "struct HistoryMeta {", SEC3) != region(cur_nv, "struct HistoryMeta {", SEC3):
        bad.append("source: the old engine's code before the section of v7.7.1.3 changed (§3 HARD)")
except ValueError:
    bad.append("source: the old engine's region is not in the fragment")
vline = re.compile(r"7\.7\.[0-9]+\.[0-9]+")
old_dm = [l for l in show("firmware/core/data-model.h").split("\n") if not vline.search(l)]
cur_dm = [l for l in open(nv.replace("nvs-persistence.h", "data-model.h"), encoding="utf-8").read().split("\n") if not vline.search(l)]
if old_dm != cur_dm:
    bad.append("source: firmware/core/data-model.h changed beyond its version lines (the blob formats stay)")
def tests(text):
    out, lines = [], text.split("\n")
    for i, l in enumerate(lines):
        if l.startswith("// ── Phase 7 compile-time test"):
            j = i + 1
            while j < len(lines) and (lines[j].startswith("static_assert") or lines[j].startswith(" ") or lines[j].startswith("static constexpr PersistPriority P7_") or lines[j].startswith("#")):
                j += 1
            out.append("\n".join(lines[i:j]))
    return out
old_wh, cur_wh = show("firmware/core/web-handler.h"), open(wh, encoding="utf-8").read()
for f in ("  void handle_history_(", "  void handle_import_data_(", "  void handle_import_finish_("):   # the export and the import stay (§3)
    try:
        import os, tempfile   # under $TMP, which goes when the block ends (PR #253, review B NF-6)
        with tempfile.NamedTemporaryFile("w", suffix=".h", delete=False, dir=os.path.dirname(sys.argv[3])) as t:
            t.write(old_wh)
        if fn.body(t.name, f) != fn.body(wh, f):
            bad.append("source: %s changed; the export and the import stay as on main" % f.strip())
    except SystemExit as e:
        bad.append("source: %s" % e)
if tests(old_nv) != tests(cur_nv) or not tests(old_nv):
    bad.append("source: a compile-time test of v7.7.1.3 or v7.7.1.4 changed (§3 HARD)")
if bad:
    sys.exit("; ".join(bad))
PYEOF
  echo "CHECKPOINT A PASS"
}

b_B() {
  local t="$TMP/t"
  fence "$P" "**3.2** " "$TMP/c6.json" || fail "the prompt has no single fenced text after '**3.2** '"
  [ "$(cat "$C6BAK")" = "$(cat "$TMP/c6.json")" ] || fail "3.2 $C6BAK does not read exactly as the fence of 3.2"
  python3 -I - "$PROD" "$RS" <<'PYEOF' || fail "3.1 $RS (see the line above)"
import subprocess, sys
old = subprocess.run(["git", "show", "%s:%s" % (sys.argv[1], sys.argv[2])], capture_output=True, text=True, check=True).stdout.split("\n")
new = open(sys.argv[2], encoding="utf-8").read().split("\n")
import difflib
rem = [l for l in difflib.ndiff(old, new) if l.startswith("- ")]
add = [l for l in difflib.ndiff(old, new) if l.startswith("+ ")]
rs = [l[2:].strip() for l in rem]
extra = [l[2:] for l in add if l[2:].strip() not in rs]
ver = [l for l in rem + add if l[2:].startswith("VERSION = ")]
if len([l for l in rem if not l[2:].startswith("VERSION = ")]) > 8 or len([l for l in extra if not l.startswith("VERSION = ")]) > 3:
    sys.exit("only the api block of generate_board_yaml() may change: %d lines removed, %d new lines" % (len(rem), len(extra)))
if not any("native_api" in l for l in extra):
    sys.exit("no new line reads native_api")
PYEOF
  copy_tree "$t"
  cp "$C6BAK" "$t/config/gateway.json" || fail "cp"
  ( cd "$t" && python3 "$RS" --write ) > "$TMP/r6.log" 2>&1 || fail "3.1 the generator with $C6BAK: $(tail -n 2 "$TMP/r6.log" | tr '\n' ' ')"
  test -f "$t/$C6YAML" || fail "3.1 the generator wrote no $C6YAML"
  ! grep -qE '^api:|api_encryption_key_' "$t/$C6YAML" || fail "3.1 with \"native_api\": false the generator still writes the native API"
  cp "$S3BAK" "$t/config/gateway.json" || fail "cp"
  ( cd "$t" && python3 "$RS" --write ) > "$TMP/r3.log" 2>&1 || fail "3.1 the generator with $S3BAK: $(tail -n 2 "$TMP/r3.log" | tr '\n' ' ')"
  python3 -I - "$t/$S3YAML" <<'PYEOF' || fail "3.1 without native_api the generator writes the api block as main does (see the line above)"
import sys
t = open(sys.argv[1], encoding="utf-8").read()
block = "api:\n  encryption:\n    key: !secret api_encryption_key_sat_s3_4m_173\n  reboot_timeout: 0s\n"
if t.count(block) != 1:
    sys.exit("the api block of %s" % sys.argv[1])
PYEOF
  python3 scripts/render_sensor_config.py --check > "$TMP/render.log" 2>&1 || fail "python3 scripts/render_sensor_config.py --check: $(tail -n 2 "$TMP/render.log" | tr '\n' ' ')"
  echo "CHECKPOINT B PASS"
}

copy_tree() { # $1 target: a copy of the working tree of the checkout, without .git, the secrets file, node_modules and build folders
  mkdir -p "$1" || fail "mkdir"
  tar -C "$REPO" --exclude=./.git --exclude=./firmware/secrets.yaml --exclude=./node_modules --exclude=./firmware/.esphome --exclude=./.pio --exclude=./build-logs --exclude=./artifacts \
    -cf - . | tar -C "$1" -xf - || fail "cannot copy the checkout to $1"
}

defines() { # $1 bin, $2 name: the defines.h of that build holds #define <name>
  grep -qx "#define $2" "${1%/.pioenvs/*}/src/esphome/core/defines.h" 2>/dev/null
}
b_image() { # image <c3 | c6 | s3 | agg>: the image of that build against its OTA slot; c6 also: no native API, at most 90 % (PLAN-051)
  local which="${1:-}" bin size slot="$SLOT" line id
  case "$which" in c3) bin="$C3BIN" ;; c6) bin="$C6BIN" ;; s3) bin="$S3BIN" ;; agg) bin="$AGBIN"; slot="$AGSLOT" ;; *) fail "usage: image <c3 | c6 | s3 | agg>" ;; esac
  test -f "$bin" || fail "$bin is missing: compile the $which build first"
  [ "$bin" -nt "$HDR" ] || fail "$bin is older than $HDR: compile again"
  defines "$bin" USE_OTA_PASSWORD || fail "the $which build does not define USE_OTA_PASSWORD: its YAML sets no OTA password"
  if [ "$which" = "c6" ]; then ! defines "$bin" USE_API || fail "the c6 build has the native API: its gateway config must hold \"native_api\": false (3.2)"; fi
  size="$(stat -c %s "$bin")" || fail "stat"
  id="$(fw_id)"
  if [ "$which" = "agg" ]; then   # amendment 1 (PR #256): provision.sh aggregator writes another device table into the header of
    # the working tree, so the aggregator's line names the header that the head holds; nothing of the firmware inputs is uncommitted
    git diff --quiet HEAD -- firmware/core "$RS" || fail "a fragment or the generator holds an uncommitted change: commit it before the aggregator build, whose line names the firmware inputs of the head"
    git cat-file -e "HEAD:$HDR" 2> /dev/null || fail "the head holds no $HDR"
    id="$( { git show "HEAD:$HDR" && cat "$RS"; } | sha256sum | cut -c1-12)"
  fi
  [[ "$id" =~ ^[0-9a-f]{12}$ ]] || fail "the firmware id of the $which build"
  line="$which image: $size B of the OTA slot of $slot B ($(share "$size" "$slot") %), firmware $id"   # the firmware inputs of the build (round 2, F8)
  echo "$line"
  [ "$size" -le $((slot * 95 / 100)) ] || fail "the $which image ($size B) is above 95 % of the OTA slot ($slot B), the stop of PLAN-047: STOP and report"
  if [ "$which" = "c6" ]; then
    [ "$size" -le $((slot * 90 / 100)) ] || fail "the c6 image ($size B) is above 90 % of the OTA slot without the native API: STOP for .184 alone; the operator decides (PLAN-051)"
  fi
  keep "image-$which" "$line"
  [ "$size" -le $((slot * 90 / 100)) ] || echo "$which image above 90 % of the OTA slot: the planning trigger of PLAN-047; say so in the PR body"
  echo "image PASS"
}

b_C() {
  local mode="${1:-}"
  [ -z "$mode" ] || [ "$mode" = "noimage" ] || fail "usage: C [noimage]"
  test "$(cat VERSION)" = "7.7.2.1" || fail "VERSION is not 7.7.2.1: run bash scripts/bump-version.sh 7.7.2.1 (4.1)"
  grep -q '^VERSION = "7\.7\.2\.1"$' "$RS" || fail "4.1 $RS does not say VERSION = \"7.7.2.1\""
  grep -qF '"v7.7.2.1");' "$C3YAML" || fail "4.1 $C3YAML does not register the handler with v7.7.2.1"
  bash scripts/assemble-sensor-history.sh --check > "$TMP/as.log" 2>&1 || fail "4.1 bash scripts/assemble-sensor-history.sh --check: $(tail -n 2 "$TMP/as.log" | tr '\n' ' ')"
  python3 scripts/render_sensor_config.py --check > "$TMP/render.log" 2>&1 || fail "4.1 python3 scripts/render_sensor_config.py --check: $(tail -n 2 "$TMP/render.log" | tr '\n' ' ')"
  if [ "$mode" != "noimage" ]; then
    ( b_image c3 ) > "$TMP/image.log" 2>&1 || fail "$(grep -m 1 'CHECKPOINT FAILED' "$TMP/image.log" | sed 's/.*FAILED - [^:]*: //')"
    cat "$TMP/image.log"
  fi
  echo "CHECKPOINT C PASS"
}

# The boards (Task Group 5): one python3 program, written when a block runs, reads them directly, never through a proxy.
# It reads the login variables inside its own process and puts no value in a command argument or an output line.
board_py() {
  cat > "$TMP/board.py" <<'PYEOF'
import base64, json, os, re, sys, time, urllib.error, urllib.request
OPEN = urllib.request.build_opener(urllib.request.ProxyHandler({}))
def auth():
    u, p = os.environ.get("ESP_USER", ""), os.environ.get("ESP_PASS", "")
    if not u or not p:
        print("ERROR the login ($ESP_USER, $ESP_PASS) is not set in this shell"); sys.exit()
    return "Basic " + base64.b64encode(("%s:%s" % (u, p)).encode()).decode()
def get(ip, path, login=False, timeout=60):
    req = urllib.request.Request("http://%s%s" % (ip, path))
    if login:
        req.add_header("Authorization", auth())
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
cmd, ip = sys.argv[1], sys.argv[2]
if cmd == "status":   # status <IP>: "<code> <version> <uptime> <free_heap> <min_free_heap> <host clock> <host boot>"
    code, body = get(ip, "/api/status/full", True, 15)
    bt, hid = clock()
    s = None
    if code == 200:
        try:
            j = json.loads(body)
            s = (str(j.get("version")), int(j.get("uptime_seconds")), int(j.get("free_heap")), int(j.get("min_free_heap")))
        except (ValueError, TypeError):
            code = -1
    print("%d %s %d %s" % (code, " ".join(str(x) for x in s) if s else "- - - -", bt, hid))
elif cmd == "public":   # public <IP> <path>: the code of a GET without a login
    print(get(ip, sys.argv[3])[0])
elif cmd == "save":   # save <IP> <path> <file> [login]: writes the body; prints the code
    code, body = get(ip, sys.argv[3], len(sys.argv) > 5)
    open(sys.argv[4], "wb").write(body)
    print(code)
elif cmd == "manifest":   # manifest <IP>: "<id> <metric>" of each metric with history, from /api/manifest (its history_url: /api/v2/history/<id>/<metric> or /history/<id>/<metric>)
    code, body = get(ip, "/api/manifest")
    if code != 200:
        print("ERROR /api/manifest HTTP %d" % code); sys.exit()
    try:
        m = json.loads(body)
        for s in m.get("sensors", m.get("devices", [])):
            for x in s.get("measurements", []):
                u = x.get("history_url") or ""
                for pre in ("/api/v2/history/", "/history/"):
                    if u.startswith(pre):
                        print(" ".join(u[len(pre):].split("/", 1)))
                        break
    except (ValueError, AttributeError):
        print("ERROR /api/manifest is not JSON")
PYEOF
}
board() { board_py; python3 -I "$TMP/board.py" "$@"; }
fw_id() { # the firmware inputs of this head: the assembled header and the generator (GPT Astra, H9)
  cat "$HDR" "$RS" | sha256sum | cut -c1-12
}
env_devices() { # $1 IP: the devices that the old engine keeps on that board (the export of /history/<id>/<type>)
  case "$1" in 192.168.120.191) echo "" ;; *) echo "office first_floor outside" ;; esac
}

b_dev() {
  local ip="${1:-}" want="${2:-}" mode="${3:-}" cn v up fh mh bt hid bv bup bbt bhid line code d t n
  board_ok "$ip" || fail "usage: dev <192.168.120.184 | 192.168.120.173 | 192.168.120.189 | 192.168.120.191> <before | after> [c3heap]: this step reads no other board"
  [[ "$want" =~ ^(before|after)$ ]] || fail "usage: dev <IP> <before | after> [c3heap]"
  case "$mode" in "") ;; c3heap) [ "$ip" = "192.168.120.189" ] && [ "$want" = "after" ] || fail "c3heap applies to 192.168.120.189 after the upload only" ;; *) fail "usage: dev <IP> <before | after> [c3heap]" ;; esac
  read -r cn v up fh mh bt hid <<< "$(board status "$ip")"
  [[ "$cn" != ERROR* ]] || fail "$(board status "$ip" | sed 's/^ERROR //')"
  [ "$cn" = "200" ] || fail "$ip answers $cn to /api/status/full with the login, not 200 (0: it does not answer). STOP and report"
  [[ "$up" =~ ^[0-9]+$ ]] && [[ "$fh" =~ ^[0-9]+$ ]] && [[ "$mh" =~ ^[0-9]+$ ]] || fail "unexpected answer of $ip"
  mkdir -p "$SAVE/dev-$ip" || fail "mkdir"
  if [ "$want" = "before" ]; then
    case "$v" in v7.7.1.5) ;; v7.7.2.1) echo "dev $ip before: the board already runs v7.7.2.1 (Task Group 5 runs again)" ;; *) fail "$ip reports $v, not v7.7.1.5" ;; esac
    rm -f "$SAVE/ev-dev-$ip.txt" "$SAVE/ev-restore-$ip.txt" "$SAVE/ev-hist-$ip.txt" $([ "$ip" = "192.168.120.189" ] && echo "$SAVE/ev-c3heap.txt") $([ "$ip" = "192.168.120.191" ] || [ "$ip" = "192.168.120.189" ] && echo "$SAVE/ev-proxy.txt") "$SAVE/dev-$ip"/export-*
    for d in $(env_devices "$ip"); do
      for t in temp hum; do
        code="$(board save "$ip" "/history/$d/$t" "$SAVE/dev-$ip/export-$d-$t.csv")"
        [ "$code" = "200" ] || fail "$ip answers $code to /history/$d/$t, not 200"
      done
    done
    [ "$(board save "$ip" /api/storage-stats "$SAVE/dev-$ip/storage-before.json")" = "200" ] || fail "$ip answers no 200 to /api/storage-stats"
    python3 -I -c 'import json,sys; print(int(json.load(open(sys.argv[1]))["history"]["last_persist_epoch"]))' "$SAVE/dev-$ip/storage-before.json" > "$SAVE/dev-$ip/lpe.txt" 2> /dev/null || fail "$ip: /api/storage-stats has no history.last_persist_epoch"
    board manifest "$ip" > "$SAVE/dev-$ip/manifest.txt"; ! grep -q '^ERROR' "$SAVE/dev-$ip/manifest.txt" || fail "$(sed 's/^ERROR //' "$SAVE/dev-$ip/manifest.txt")"
    while read -r d t; do
      [ -n "$d" ] || continue
      code="$(board save "$ip" "/api/v2/history/$d/$t" "$SAVE/dev-$ip/v2-$d-$t.csv")"
      [ "$code" = "200" ] || fail "$ip answers $code to /api/v2/history/$d/$t, not 200"
    done < "$SAVE/dev-$ip/manifest.txt"
    printf '%s %s %s %s %s\n' "$v" "$up" "$fh" "$bt" "$hid" > "$SAVE/dev-$ip-before.txt" || fail "cannot write $SAVE/dev-$ip-before.txt"
    echo "dev $ip before: version $v, uptime $up s, free_heap $fh B, min_free_heap $mh B; exports of: $(env_devices "$ip" | tr ' ' ',')"
    echo "dev PASS"
    return
  fi
  [ "$v" = "v7.7.2.1" ] || fail "$ip reports $v, not v7.7.2.1"
  test -s "$SAVE/dev-$ip-before.txt" || fail "no reading before the upload: run dev $ip before, before the upload (Task Group 5)"
  read -r bv bup _ bbt bhid < "$SAVE/dev-$ip-before.txt"
  if [ "$bhid" = "$hid" ] && [ "$bhid" != "-" ]; then   # by the host's boot clock, which a step of its wall clock does not move
    [ "$up" -lt $((bt - bbt)) ] || fail "$ip has not started again since 'dev $ip before' (uptime $up s, $((bt - bbt)) s since that reading): the upload did not happen. STOP and report"
  else
    [ "$bv" = "v7.7.1.5" ] || fail "the host restarted since 'dev $ip before', and that reading was already v7.7.2.1: run dev $ip before and the upload again"
  fi
  code="$(board public "$ip" /api/status)"
  [ "$code" = "200" ] || fail "$ip answers $code to /api/status without a login, not 200"
  n=0
  for d in $(env_devices "$ip"); do
    for t in temp hum; do
      code="$(board save "$ip" "/history/$d/$t" "$TMP/after.csv")"
      [ "$code" = "200" ] || fail "$ip answers $code to /history/$d/$t, not 200"
      python3 -I - "$SAVE/dev-$ip/export-$d-$t.csv" "$TMP/after.csv" "$(cat "$SAVE/dev-$ip/lpe.txt")" <<'PYEOF' || fail "the export /history/$d/$t of $ip changed (see the line above): STOP and report"
import sys
def pts(p):
    out = []
    for l in open(p, encoding="utf-8", errors="replace").read().split("\n"):
        f = l.split(",")
        if len(f) >= 2 and f[0].isdigit():
            out.append((int(f[0]), l))
    return out
a, b = pts(sys.argv[1]), pts(sys.argv[2])
lpe = int(sys.argv[3])   # the old engine's last persisted epoch before the upload: newer points were in RAM only
if not b:
    sys.exit("the export after the upload holds no point")
if a and min(e for e, _ in b) > min(e for e, _ in a) + 7200:
    sys.exit("the export after begins %d s later than the export before: more than the 2 hours that the old ring moves" % (min(e for e, _ in b) - min(e for e, _ in a)))
lo = min(e for e, _ in b)
ab = [l for e, l in a if lo <= e <= lpe]
bl = iter([l for _, l in b])
missing = [l for l in ab if not any(x == l for x in bl)]   # in order and as often: a subsequence of the export after
if missing:
    sys.exit("%d saved lines of the export before are not in the export after, in order; the first: %s" % (len(missing), missing[0][:60]))
PYEOF
      n=$((n + 1))
    done
  done
  [ "$n" != "0" ] || n="no exports (N/A: the old engine keeps no device here),"
  [[ "$n" == no* ]] || n="$n exports unchanged,"
  line="dev $ip after: version v7.7.2.1, login 200, /api/status 200, $n uptime $up s, free_heap $fh B, min_free_heap $mh B, firmware $(fw_id)"
  echo "$line"
  keep "dev-$ip" "$line"
  if [ "$mode" = "c3heap" ]; then   # PLAN-046: at an uptime of 180 s or more, the higher of two readings 30 s apart, against the reading before the upload
    local hi=0 k pfh
    read -r _ _ pfh _ _ < "$SAVE/dev-$ip-before.txt"
    if [ "$up" -lt 180 ]; then echo "c3heap: the uptime is $up s; waiting $((180 - up)) s until 180 s"; sleep $((180 - up)); fi
    for k in 1 2; do
      [ "$k" = "1" ] || sleep 30
      read -r cn v up fh mh _ <<< "$(board status "$ip")"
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

b_restore() { # restore <IP>: /api/storage-stats with and without ?restore=1, after the upload
  local ip="${1:-}" out
  board_ok "$ip" || fail "usage: restore <IP>: this step reads no other board"
  test -s "$SAVE/ev-dev-$ip.txt" || fail "run dev $ip after first (Task Group 5)"
  [ "$(board save "$ip" /api/storage-stats "$TMP/st.json" login)" = "200" ] || fail "$ip answers no 200 to /api/storage-stats"
  [ "$(board save "$ip" '/api/storage-stats?restore=1' "$TMP/sr.json" login)" = "200" ] || fail "$ip answers no 200 to /api/storage-stats?restore=1"
  out="$(python3 -I - "$TMP/st.json" "$TMP/sr.json" "$ip" "$(env_devices "$ip")" <<'PYEOF'
import json, sys
try:
    def nodup(pairs):
        keys = [k for k, _ in pairs]
        if len(keys) != len(set(keys)):
            raise ValueError("a key repeats")
        return dict(pairs)
    st, sr = json.load(open(sys.argv[1]), object_pairs_hook=nodup), json.load(open(sys.argv[2]), object_pairs_hook=nodup)
except ValueError:
    print("ERROR /api/storage-stats is not JSON, or a key repeats in an object"); sys.exit()
ip, kept = sys.argv[3], sys.argv[4].split()
d1, d2 = st.get("persist_v2", {}).get("devices", []), sr.get("persist_v2", {}).get("devices", [])
if not d1 or [d.get("id") for d in d1] != [d.get("id") for d in d2]:
    print("ERROR persist_v2 lists no device, or other devices with ?restore=1"); sys.exit()
filled, parts = 0, []
for a, b in zip(d1, d2):
    i = a["id"]
    if "budget_slots" not in a or a.get("ram_source") not in ("v2", "old", "none"):
        print("ERROR %s: no budget_slots or ram_source without ?restore (2.3)" % i); sys.exit()
    if list(b).count("budget_slots") != 1 or b.get("ram_source") != a.get("ram_source"):
        print("ERROR %s: budget_slots or ram_source differs with ?restore=1" % i); sys.exit()
    r = b.get("restore")
    if r == "error":
        print("ERROR %s: the restore is error" % i); sys.exit()
    if r == "filled":
        filled += 1
        if b["ram_source"] != "v2":
            print("ERROR %s: filled, but ram_source is %s" % (i, b["ram_source"])); sys.exit()
        if i in kept and (int(b.get("restore_common", 0)) == 0 or b.get("restore_matched") != b.get("restore_common")):
            print("ERROR %s: %s of %s compared points match; every point must" % (i, b.get("restore_matched"), b.get("restore_common"))); sys.exit()
    parts.append("%s %s %s %s/%s" % (i, r, b["ram_source"], b.get("restore_matched", "-"), b.get("restore_common", "-")))
if filled == 0:
    print("ERROR no device was filled from its ring"); sys.exit()
for a, b in zip(d1, d2):
    if int(b.get("restore_segments", 0)) > 0 and (b.get("restore") != "filled" or b.get("ram_source") != "v2"):   # the boot report, not the live count (GPT Astra, M4)
        print("ERROR %s: the boot restore used %s segments, but is %s with ram_source %s" % (a["id"], b.get("restore_segments"), b.get("restore"), b.get("ram_source"))); sys.exit()
print("restore PASS: %s: %s" % (ip, "; ".join(parts)))
PYEOF
)"
  [[ "$out" == "restore PASS:"* ]] || fail "${out#ERROR }"
  echo "$out"; keep "restore-$ip" "$out"
}

b_hist() { # hist <IP>: /api/v2/history of each metric of the board's manifest, without and with ?hours=24, and two bad values
  local ip="${1:-}" out
  board_ok "$ip" || fail "usage: hist <IP>: this step reads no other board"
  test -s "$SAVE/ev-restore-$ip.txt" || fail "run restore $ip first (Task Group 5)"
  board manifest "$ip" > "$TMP/m.txt"
  ! grep -q '^ERROR' "$TMP/m.txt" || fail "$(sed 's/^ERROR //' "$TMP/m.txt")"
  test -s "$TMP/m.txt" || fail "the manifest of $ip names no history"
  board_py
  out="$(python3 -I - "$TMP/board.py" "$ip" "$TMP/m.txt" "$SAVE/dev-$ip" <<'PYEOF'
import sys
import math, os
src = open(sys.argv[1]).read().split("cmd, ip = sys.argv[1]")[0]   # the functions of board.py, without its commands
sv = sys.argv[4]   # dev <IP> before's saves
b = {}
exec(src, b)
ip = sys.argv[2]
def pts(body):
    out = []
    for l in body.decode("utf-8", "replace").split("\n"):
        if not l:
            continue
        f = l.split(",")
        if len(f) != 2 or not f[0].isdigit():
            return None
        if f[1] != "":   # a gap is "<epoch>,"; any other value is a finite number
            try:
                if not math.isfinite(float(f[1])):
                    return None
            except ValueError:
                return None
        out.append((int(f[0]), f[1]))
    return out
parts = []
for line in open(sys.argv[3]).read().split("\n"):
    if not line:
        continue
    dev, met = line.split(" ", 1)
    c2, day = b["get"](ip, "/api/v2/history/%s/%s?hours=24" % (dev, met))   # first: a new point may come between the two
    c1, full = b["get"](ip, "/api/v2/history/%s/%s" % (dev, met))
    if c1 != 200 or c2 != 200:
        print("ERROR %s/%s answers %d and %d with ?hours=24, not 200" % (dev, met, c1, c2)); sys.exit()
    a, d = pts(full), pts(day)
    if a is None or d is None:
        print("ERROR %s/%s: a line is not <epoch>,<value>" % (dev, met)); sys.exit()
    if any(a[i][0] >= a[i + 1][0] for i in range(len(a) - 1)):
        print("ERROR %s/%s: the epochs do not rise strictly" % (dev, met)); sys.exit()
    if d:
        k = next((i for i, x in enumerate(a) if x == d[0]), None)
        if k is None or a[k:k + len(d)] != d or len(a) - k - len(d) > 1:
            print("ERROR %s/%s: the answer with ?hours=24 is not the tail of the whole answer" % (dev, met)); sys.exit()
        if a[-1][0] - a[0][0] > 25 * 3600 and not (23 * 3600 <= d[-1][0] - d[0][0] <= 24.5 * 3600):
            print("ERROR %s/%s: ?hours=24 reaches back %.1f h, not 23 to 24.5" % (dev, met, (d[-1][0] - d[0][0]) / 3600.0)); sys.exit()
    elif a and a[-1][0] - a[0][0] > 25 * 3600:
        print("ERROR %s/%s: ?hours=24 returns nothing" % (dev, met)); sys.exit()
    span = (a[-1][0] - a[0][0]) / 86400.0 if a else 0.0
    if dev == "office" and met == "temp" and ip in ("192.168.120.189", "192.168.120.173") and span < 7:
        print("ERROR office/temp of %s reaches back %.1f days, fewer than 7" % (ip, span)); sys.exit()
    pre = os.path.join(sv, "v2-%s-%s.csv" % (dev, met))   # before the upload (v7.7.1.5: RAM only)
    if os.path.exists(pre):
        p0 = pts(open(pre, "rb").read()) or []
        if p0 and (not a or a[0][0] > p0[0][0] + 3600):
            print("ERROR %s/%s reaches back less far than before the upload" % (dev, met)); sys.exit()
    ex = os.path.join(sv, "export-%s-%s.csv" % (dev, met))   # the old engine's export before the upload
    if os.path.exists(ex):
        e0 = pts(open(ex, "rb").read()) or []
        old = sorted({e for e, _ in e0 if e < (d[0][0] if d else 2**32)})
        got = {e for e, _ in a}
        if old and (a[0][0] > old[0] + 7200 or sum(1 for e in old if e in got) < 0.9 * sum(1 for e in old if e >= a[0][0])):
            print("ERROR %s/%s: the whole answer does not hold the old engine's history" % (dev, met)); sys.exit()
        first = {}
        for e, v in e0:
            first.setdefault(e, v)   # the export's first occurrence of a time (a repeated time goes out once)
        av = dict(a)
        common = [e for e in old if e in av]
        if common and sum(1 for e in common if first[e] == av[e]) < 0.9 * len(common):   # internal round 2, F15
            print("ERROR %s/%s: the values of the whole answer differ from the old engine's export at %d of %d times" % (dev, met, sum(1 for e in common if first[e] != av[e]), len(common))); sys.exit()
    parts.append("%s/%s %d points %.1f d (24 h: %d)" % (dev, met, len(a), span, len(d)))
for bad in ("0", "x"):
    c, _ = b["get"](ip, "/api/v2/history/%s?hours=%s" % (open(sys.argv[3]).read().split("\n")[0].replace(" ", "/"), bad))
    if c != 400:
        print("ERROR ?hours=%s answers %d, not 400" % (bad, c)); sys.exit()
print("hist PASS: %s: %s" % (ip, "; ".join(parts)))
PYEOF
)"
  [[ "$out" == "hist PASS:"* ]] || fail "${out#ERROR }"
  echo "$out"; keep "hist-$ip" "$out"
}

b_proxy() { # proxy: .191 serves 24 hours of .189's office/temp through its proxy
  local code out
  test -s "$SAVE/ev-hist-192.168.120.189.txt" || fail "run hist 192.168.120.189 first (5.4)"
  code="$(board save 192.168.120.189 '/api/v2/history/office/temp?hours=24' "$TMP/sat.csv")"
  [ "$code" = "200" ] || fail ".189 answers $code to /api/v2/history/office/temp?hours=24, not 200"
  code="$(board save 192.168.120.191 /api/aggregator/proxy/sat-c3-4m-189/history/office/temp "$TMP/px.csv" login)"
  [ "$code" = "200" ] || fail ".191 answers $code to its proxy of .189's office/temp, not 200 (502: the satellite's answer does not fit; 2.4)"
  out="$(python3 -I - "$TMP/px.csv" "$TMP/sat.csv" <<'PYEOF'
import math, sys
def rows(p):
    out = []
    for l in open(p, encoding="utf-8", errors="replace").read().split("\n"):
        if not l:
            continue
        f = l.split(",")
        ok = len(f) == 2 and f[0].isdigit()
        if ok and f[1] != "":
            try:
                ok = math.isfinite(float(f[1]))
            except ValueError:
                ok = False
        if not ok:
            print("ERROR a line of the proxy's or the satellite's answer is not <epoch>,<value>"); sys.exit()
        out.append(l)
    return out
px, sat = rows(sys.argv[1]), rows(sys.argv[2])
if len(set(px) ^ set(sat)) > 2:   # the satellite's own 24 hours, read just before: at most one sample moved in and one out
    print("ERROR the proxy's answer differs from .189's own 24 hours by %d lines" % len(set(px) ^ set(sat))); sys.exit()
e = [int(l.split(",")[0]) for l in px]
if not e:
    print("ERROR the proxy's answer holds no point"); sys.exit()
if min(e) < max(e) - 25 * 3600 or max(e) - min(e) < 23 * 3600 or len(e) < 90:
    print("ERROR the proxy's answer holds %d points over %.1f h: at least 90 points over 23 to 25 h" % (len(e), (max(e) - min(e)) / 3600.0)); sys.exit()
print("proxy PASS: .191 serves %d points of .189's office/temp, %.1f h" % (len(e), (max(e) - min(e)) / 3600.0))
PYEOF
)"
  [[ "$out" == "proxy PASS:"* ]] || fail "${out#ERROR }"
  echo "$out"; keep proxy "$out"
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
# the agent posts it (the PR body or a comment), any value of firmware/secrets.yaml or of the login variables, a key,
# password or token literal, or an at-mention of a bot in that file (PR #252, review B NF-6).
b_screen() { # screen [<file>]
  local base
  if [ -n "${1:-}" ]; then
    test -f "$1" || fail "usage: screen [<file>]: $1 is not a file"
    secrets_py
    python3 -I "$TMP/secrets.py" values "$PROD" "$BOARDS" "$TMP/values.txt" > "$TMP/values.log" 2>&1
    grep -q '^OK ' "$TMP/values.log" || fail "the values of the secrets: $(sed 's/^ERROR //' "$TMP/values.log")"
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
# Item 6.2: the plan of record of this step, computed from the file of main and the supplied texts PR and PL of the prompt. The
# block plan writes it; CHECKPOINT D compares the file with it. One code for both, so that they cannot differ.
por_py() {
  cat > "$TMP/por.py" <<'PYEOF'
import subprocess, sys
mode, prod, path, pr, sec, plf, r9 = sys.argv[1:8]
old_t = subprocess.run(["git", "show", "%s:%s" % (prod, path)], capture_output=True, text=True, check=True).stdout
para = open(sec, encoding="utf-8").read().rstrip("\n")
L = open(plf, encoding="utf-8").read().rstrip("\n").split("\n")
if len(L) != 14:
    sys.exit("supplied text PL holds %d lines, not 14" % len(L))
def cells(l):
    return [c.strip() for c in l.strip().strip("|").split("|")]
def part(l, a, b, what):   # one substring of a line of main
    if l.count(a) != 1:
        sys.exit("the %s of main does not hold '%s' once: main is not as the prompt says" % (what, a[:60]))
    return l.replace(a, b)
old, want, seen, i = old_t.split("\n"), [], [], 0
while i < len(old):
    l = old[i]
    if l.startswith("| 13 | R9 |"):
        c = cells(l); c[7] = r9; want.append("| " + " | ".join(c) + " |"); seen.append("row 13")
    elif l.startswith("| 14 | R10 |"):
        head = l.rstrip()[:-1].rsplit("|", 1)[0]   # every cell but the last, as main writes it
        want += [head + "| Done in PR #%s |" % pr, L[1]]; seen.append("row 14")
    elif l.startswith("| 15 | R11 |"):
        want.append(part(l, "| R10; its bundle, produced after R10 merges from the design page approved in R9,",
                         "| R15; its bundle, produced after R15 merges from the design page approved in R9,", "row 15")); seen.append("row 15")
    elif l.startswith("| – | R15 |"):
        want.append(L[2]); seen.append("the row of R15")
    elif l.startswith("The steps in the order they run. Every step is on the path to v1.0, except R15, which runs beside Batch 4."):
        want.append(L[0]); seen.append("the first line of section 3")
    elif l == "- Sessions to go to a milestone: add the estimates of the rows that are not done, up to the row of the milestone. R15 is not counted.":
        want.append(L[3]); seen.append("the line of section 4")
    elif l.startswith("- Rolling, as Batch 2 was (PLAN-044, PLAN-066)."):
        want.append(part(l, "R11's bundle is produced after R10 merges and", "R11's bundle is produced after R15 merges (PLAN-079) and", "block of R9 and R13")); seen.append("the rolling line")
    elif l.startswith("- From R9 to v1.0 the method does not change (PLAN-012, PLAN-017);"):
        want.append(L[4]); seen.append("the line of the exceptions")
    elif l == "### R15: critical-rule retirement (documentation, beside Batch 4)":
        want += L[5:12]; seen.append("the heading of R15")
    elif l == "- Done when: tag `v7.7.2.2` exists and #218 is closed.":
        want += [L[12], l]; seen.append("the block of R11")
    elif l.startswith("| 1 | The operator has fewer sessions a week than planned |"):
        want.append(part(l, "R15 can be dropped without moving v1.0", "R15b can be dropped without moving v1.0", "risk row 1")); seen.append("risk row 1")
    elif l.startswith("| .180 and .184 may also run a partition table without a history partition,"):
        want.append(L[13]); seen.append("the open finding of .184")   # .184 had none; the operator flashed it before this step
    elif l == "## 2. You are here":
        want += [l, "", para]; i += 2; seen.append("section 2")   # the blank line and the old paragraph
    else:
        want.append(l)
    i += 1
if len(seen) != 13 or len(set(seen)) != 13:
    sys.exit("the plan of record of main holds %d of the 13 anchors of item 6.2, each once (%s): main is not as the prompt says" % (len(set(seen)), ", ".join(seen)))
if mode == "anchors":   # the §2 gate: main holds every anchor of item 6.2
    sys.exit(0)
new_t = open(path, encoding="utf-8").read()
if mode == "write":
    if new_t == "\n".join(want):
        print("already written"); sys.exit(0)
    if new_t != old_t:
        sys.exit("%s is neither the file of main nor the text of item 6.2: restore it with 'git restore --source origin/main %s' and run this block again" % (path, path))
    open(path, "w", encoding="utf-8").write("\n".join(want))
    sys.exit(0)
ends = lambda t: len(t) - len(t.rstrip("\n"))
if ends(new_t) != ends(old_t):   # an edit tool can change the end of a file (R18a, CHECKPOINT B)
    sys.exit("the end of the plan of record changed: main ends with %d newline(s), the file with %d; keep the end of the file as main has it" % (ends(old_t), ends(new_t)))
new = new_t.split("\n")
for n, (a, b) in enumerate(zip(want, new), 1):
    if a != b:
        sys.exit("the plan of record differs from item 6.2 on line %d, which reads: %s" % (n, b[:120]))
if len(new) != len(want):
    sys.exit("the plan of record has %d lines, not %d: it changes only as item 6.2 says, through the block plan" % (len(new), len(want)))
PYEOF
}
por_run() { # $1 write | check, $2 PR number
  fence "$P" "Supplied text PR — " "$TMP/por2.txt" || { echo "the prompt has no single supplied text PR"; return 1; }
  fence "$P" "Supplied text PL — " "$TMP/pl.txt" || { echo "the prompt has no single supplied text PL"; return 1; }
  por_py
  python3 -I "$TMP/por.py" "$1" "$PROD" "$POR" "$2" "$TMP/por2.txt" "$TMP/pl.txt" "planning 4, operator 1"
}
b_plan() { # plan <PR#>: writes item 6.2 into the plan of record, from the file of main and the supplied texts PR and PL
  local pr="${1:-}"
  [[ "$pr" =~ ^[0-9]+$ ]] || fail "usage: plan <PR#>"
  por_run write "$pr" > "$TMP/por.log" 2>&1 || fail "6.2 $(tail -n 1 "$TMP/por.log")"
  por_run check "$pr" > "$TMP/por.log" 2>&1 || fail "6.2 $(tail -n 1 "$TMP/por.log")"
  echo "plan PASS: $POR holds item 6.2 for PR #$pr"
}

b_D() {
  local log rec pr x miss=""
  log="$(new_paths | grep '^Docs/')" && rec="$(new_paths | grep '^prompts/')" || fail "run the block scope first"
  pr="$(sed -E 's/.*-PR([0-9]+)-.*/\1/' <<< "$rec")"
  fence "$P" "Supplied text CS — " "$TMP/cs.txt" || fail "6.1: the prompt has no single supplied text CS"
  python3 -I - "$TMP/cs.txt" "$CS" "$PROD" "$pr" <<'PYEOF' || fail "6.1 $CS (see the line above)"
import re, subprocess, sys
want = open(sys.argv[1], encoding="utf-8").read().rstrip("\n").split("\n")
cs = open(sys.argv[2], encoding="utf-8").read().split("\n")
prod, pr = sys.argv[3], sys.argv[4]
if cs[3] != want[0]:
    sys.exit("line 4 is not the line '_Next action: ...' of supplied text CS")
for l in want[1:]:
    k = l.split(" | ")[0] + " |" if l.startswith("| ") else l[:5]   # a row by its first cell; item 1 of What's Next by "1. **"
    if cs.count(l) != 1 or sum(1 for x in cs if x.startswith(k)) != 1:
        sys.exit("the line of supplied text CS that begins '%s' must be in the file once, in place of the line it replaces" % k[:60])
if not re.match(r"^_Last verified: 20[0-9]{2}-[0-9]{2}-[0-9]{2} .*v7\.7\.2\.1", cs[2]) or not all(b in cs[2] for b in (".184", ".173", ".189", ".191")):
    sys.exit("line 3, '_Last verified: <date> ...', names v7.7.2.1 and .184, .173, .189 and .191")
if "- **Current version:** 7.7.2.1" not in cs:
    sys.exit("'- **Current version:** 7.7.2.1'")
t = "\n".join(cs)
ship = t.split("## What Just Shipped (last 3 steps)", 1)[1].split("\n## ", 1)[0]
rows = [x for x in ship.split("\n") if re.match(r"^\| v7\.", x)]
if [r.split(" | ")[0] for r in rows] != ["| v7.7.2.1", "| v7.7.1.5", "| v7.7.1.4"] or not rows[0].startswith("| v7.7.2.1 | #%s |" % pr):
    sys.exit("What Just Shipped holds the rows v7.7.2.1 (#%s), v7.7.1.5 and v7.7.1.4, in this order" % pr)
for dev in ("sat-c6-4m-184", "sat-s3-4m-173", "esp32-c3-multi", "agg-s3-16m-1"):
    r = [x for x in cs if x.startswith("| %s |" % dev)]
    if len(r) != 1 or "v7.7.2.1" not in r[0]:
        sys.exit("the fleet row of %s names v7.7.2.1 in firmware_now" % dev)
r = [x for x in cs if x.startswith("| sat-c6-4m-184 |")][0]
if not r.rstrip().endswith("| the build without the native API (v7.7.2.1); new secrets (PLAN-054); a test board of R10 and R11 |"):
    sys.exit("the last cell of the fleet row of sat-c6-4m-184 (6.1)")
if "<MEASURED>" in t:
    sys.exit("a <MEASURED> is left")
PYEOF
  por_run check "$pr" > "$TMP/por.log" 2>&1 || fail "6.2 $(tail -n 1 "$TMP/por.log")"
  test "$(grep -c '^## \[v7\.7\.2\.1\]' "$CL")" = "1" || fail "6.3 $CL: one heading '## [v7.7.2.1]'"
  [ "$(grep -n '^## \[v7\.7\.2\.1\]' "$CL" | cut -d: -f1)" -lt "$(grep -n '^## \[v7\.7\.1\.5\]' "$CL" | head -n 1 | cut -d: -f1)" ] || fail "6.3 $CL: the entry of v7.7.2.1 comes before the one of v7.7.1.5"
  sed -n '/^## \[v7\.7\.2\.1\]/,/^## \[v7\.7\.1\.5\]/p' "$CL" > "$TMP/entry.txt"
  for x in ram_source budget_slots '?hours' native_api B1 B8 B10 B12 B13 B14 B15 .184; do
    grep -qF -- "$x" "$TMP/entry.txt" || miss="$miss $x"
  done
  [ -z "$miss" ] || fail "6.3 the changelog entry does not name:$miss (item 6.3 lists them)"
  test -f "$log" || fail "6.4 $log is missing"
  for x in 'RAM:' 'Flash:' 'H3 PASS: every case'; do grep -qF -- "$x" "$log" || fail "6.4 $log has no line with '$x'"; done
  for x in ${EVLINES//|/ }; do   # every PASS line that a block kept, unchanged, on a line of its own (measured, never copied)
    test -s "$SAVE/ev-$x.txt" || fail "6.4 $SAVE/ev-$x.txt is missing: run the block of Task Group 2, 4 or 5 that keeps it first"
    python3 -I - "$SAVE/ev-$x.txt" "$log" <<'PYEOF' || fail "6.4 $log has no line '$(head -c 80 "$SAVE/ev-$x.txt")' as the block printed it: copy the line unchanged"
import sys
line = open(sys.argv[1], encoding="utf-8").readline().rstrip("\n")
sys.exit(0 if line in [x.strip().strip("`").strip() for x in open(sys.argv[2], encoding="utf-8").read().split("\n")] else 1)
PYEOF
  done
  ! grep -nF '<MEASURED>' "$log" > /dev/null || fail "6.4 a <MEASURED> is left in $log"
  test -f "$rec" || fail "6.5 $rec is missing"
  python3 -I - "$rec" <<'PYEOF' || fail "6.5 the record (see the line above)"
import re, sys
t = open(sys.argv[1], encoding="utf-8").read()
heads = re.findall(r"(?m)^## (§[1-7]) ", t)
if heads != ["§1", "§2", "§3", "§4", "§5", "§6", "§7"]:
    sys.exit("the record needs the headings ## §1 to ## §7 of the template, each once, in order; found " + " ".join(heads))
for m in ("Producer sessions for this step's prompt", "Allowance stops", "Fix-cycle commits after the first review round",
          "Defects that escaped the prompt gates into agent execution", "Defects that escaped to devices"):
    r = [l for l in t.split("\n") if l.lower().startswith("| " + m.lower())]
    if len(r) != 1 or len(r[0].strip().strip("|").split("|")) < 2 or not r[0].strip().strip("|").split("|")[1].strip():
        sys.exit("one row with a value for the metric '%s'" % m)
if "[NN]" in t or "v7.7.X.Y" in t or "<MEASURED>" in t:
    sys.exit("a fill-in of the template is left: [NN], v7.7.X.Y or <MEASURED>")
PYEOF
  x="$(fw_id)"   # the board evidence was taken with the firmware of this head (GPT Astra, H9)
  for ip in 192.168.120.184 192.168.120.173 192.168.120.191 192.168.120.189; do
    grep -q " firmware $x\$" "$SAVE/ev-dev-$ip.txt" 2>/dev/null || fail "the line of dev $ip after was not taken with the firmware of this head ($x): a change of the firmware inputs needs the upload and the board blocks again, with the operator's word"
  done
  for ip in c3 c6 s3 agg; do   # the images too (internal round 2, F8)
    grep -q " firmware $x\$" "$SAVE/ev-image-$ip.txt" 2>/dev/null || fail "the line of image $ip was not taken from a build of this head ($x): compile it again and run the block image $ip; a change of the firmware inputs needs the upload and the board blocks again, with the operator's word"
  done
  fence "$P" "Supplied text AG — " "$TMP/ag.txt" || fail "6.6: the prompt has no single supplied text AG"
  python3 -I - "$PROD" "$TMP/ag.txt" > "$TMP/ag.log" 2>&1 <<'PYEOF' || fail "6.6 $(tail -n 1 "$TMP/ag.log")"
import subprocess, sys
old_t = subprocess.run(["git", "show", "%s:AGENTS.md" % sys.argv[1]], capture_output=True, text=True, check=True).stdout
new_t = open("AGENTS.md", encoding="utf-8").read()
ends = lambda t: len(t) - len(t.rstrip("\n"))
if ends(new_t) != ends(old_t):   # an edit tool can change the end of a file (R18a, CHECKPOINT B)
    sys.exit("the end of AGENTS.md changed: main ends with %d newline(s), the file with %d; keep the end of the file as main has it" % (ends(old_t), ends(new_t)))
old = old_t.split("\n")
ag = open(sys.argv[2], encoding="utf-8").read().rstrip("\n").split("\n")
i = old.index("- S3 aggregator: `192.168.120.191`")
if len(ag) != 1:
    sys.exit("supplied text AG holds %d lines, not 1" % len(ag))
if open("AGENTS.md", encoding="utf-8").read().split("\n") != old[:i + 1] + ag + old[i + 1:]:
    sys.exit("AGENTS.md differs from main by more or other than the line of supplied text AG after the line of .191")
if len(new_t.rstrip("\n").split("\n")) >= 200:
    sys.exit("AGENTS.md has %d lines; it stays under 200 (PLAN-029)" % len(new_t.rstrip("\n").split("\n")))
PYEOF
  echo "CHECKPOINT D PASS"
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
  test -z "$(git diff --name-only "$base" HEAD -- firmware/boards firmware/local_components partitions firmware/core/registration.h firmware/core/aggregator-runtime.h)" || fail "a file of firmware/boards, firmware/local_components or partitions, registration.h or aggregator-runtime.h changed"
  x="$(git diff --no-color -U0 "$base" HEAD -- firmware/core ':!firmware/core/nvs-persistence.h' ':!firmware/core/web-handler.h' | grep -E '^[-+][^-+]' | grep -v '7\.7\.[12]\.[15]' | head -n 2)"
  test -z "$x" || fail "firmware/core changed beyond nvs-persistence.h, web-handler.h and the version lines of bump-version.sh: $(head -c 160 <<< "$x" | tr '\n' ' ')"
  cmp -s "$P" "$SAVE/v7.7.2.1-agent-prompt-gpt-codex.md" || fail "the prompt differs from the saved one"
  cmp -s "$CF" "$SAVE/v7.7.2.1-checks.sh" || fail "the check file differs from the saved one"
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
# --- review round: the blocks inline, codex and body (PLAN-043 to PLAN-049; the Codex round, PLAN-074) ---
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

b_codex() { # codex <PR#>: the operator's one Codex request (PLAN-074), after the agent's assessment of review B, and the Codex review of the head that it asked for
  local pr="${1:-}" out i
  [[ "$pr" =~ ^[0-9]+$ ]] || fail "usage: codex <PR#>"
  rm -f "$SAVE/ev-codex.txt"   # a run that does not pass keeps no line of an earlier run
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
if not rb or max(c["created_at"] for c in rb) > req["created_at"]:
    print("FAIL the Codex request came before review B was posted: PLAN-074 asks for it after the assessment of review B; send this line to the planning session"); sys.exit()
last_rb = max(c["created_at"] for c in rb)   # the assessment of the last review B comes before the request (PR #255, the automatic Codex review's P1)
ass = [c for c in comments if not isbot(c.get("user")) and re.search(r"(?m)^## Assessment of Review B\s*$", (c.get("body") or "").replace("\r\n", "\n"))
       and last_rb <= c["created_at"] <= req["created_at"]]
if not ass:
    print("FAIL no comment with the line '## Assessment of Review B' lies between review B and the Codex request: PLAN-074 asks for the request after the assessment of review B; send this line to the planning session"); sys.exit()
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
      "codex PASS:"*) keep codex "$(head -n 1 <<< "$out")"; echo "$out"; return ;;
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
  : > "$TMP/log.md"; : > "$TMP/ev.txt"; : > "$TMP/rec.md"; : > "$TMP/codexline.txt"
  secrets_py
  python3 -I "$TMP/secrets.py" values "$PROD" "$BOARDS" "$TMP/values.txt" > "$TMP/values.log" 2>&1
  grep -q '^OK ' "$TMP/values.log" || fail "the values of the secrets: $(sed 's/^ERROR //' "$TMP/values.log")"
  if [ "$mode" = "final" ]; then
    local log rec x
    head="$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["head"]["sha"])' "$TMP/pull.json")" || fail "the head of PR #$pr"
    gh api "repos/$GHREPO/commits/$head/check-runs?per_page=100" > "$TMP/checks.json" 2>> "$TMP/gh.err" \
      || fail "gh api cannot read the check runs of $head: $(head -c 200 "$TMP/gh.err" | tr '\n' ' ')"
    log="$(new_paths | grep '^Docs/')" || fail "run the block scope first"
    git cat-file -e "$head^{commit}" 2> /dev/null || fail "the head $head is not in this clone: git fetch origin, then run this block again"
    git show "$head:$log" > "$TMP/log.md" 2> /dev/null || fail "the head $head has no session log $log"
    rec="$(new_paths | grep '^prompts/')" || fail "run the block scope first"
    git show "$head:$rec" > "$TMP/rec.md" 2> /dev/null || fail "the head $head has no record $rec"
    test -s "$SAVE/ev-codex.txt" || fail "$SAVE/ev-codex.txt is missing: the block codex has not printed its PASS line; run the Codex round of the prompt first"
    head -n 1 "$SAVE/ev-codex.txt" > "$TMP/codexline.txt"
    for x in ${EVLINES//|/ }; do   # the PASS lines of Task Groups 4 and 5 that the blocks kept
      test -s "$SAVE/ev-$x.txt" || fail "$SAVE/ev-$x.txt is missing: run the block of Task Group 4 or 5 that keeps it first"
      head -n 1 "$SAVE/ev-$x.txt" >> "$TMP/ev.txt"
    done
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
anybox = [norm(re.sub(r"^\s*[-*] \[[ xX]\]", "", l)) for l in (ac.group(1) if ac else "").split("\n") if re.match(r"^\s*[-*] \[[ xX]\]", l)]
for c in canon:   # each criterion of section 7, as the prompt writes it, once, ticked or not; evidence may follow it (PR #255, review B)
    n = sum(1 for b in anybox if b.startswith(c))
    if n != 1:
        bad.append("the section Acceptance Criteria holds the criterion %d time(s), not once, in the words of section 7: %s" % (n, c[:100]))
for b in anybox:   # and no box that is not a criterion of section 7
    if not any(b.startswith(c) for c in canon):
        bad.append("the section Acceptance Criteria holds a box that is no criterion of section 7: %s" % b[:100])
if mode == "final":
    for c in canon:   # in the final form each is ticked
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
    rec = open(d + "/rec.md", encoding="utf-8").read().replace("\r\n", "\n").split("\n")
    reccodex = []
    for r in rounds:   # the record's table of rounds (6.5): each round once, with a commit, its findings and its disposition
        rr = [l for l in rec if l.startswith("| %s |" % r)]
        if len(rr) != 1:
            bad.append("the record at the head holds %d rows that begin '| %s |', not one (6.5)" % (len(rr), r)); continue
        c = [x.strip() for x in rr[0].strip().strip("|").split("|")]
        if len(c) != 5 or not all(c):
            bad.append("the record's row of %s needs five cells, none empty: the round, the reviewers, the head reviewed, the findings by severity, the disposition (6.5)" % r)
        elif any(x.lower() == "pending" for x in c):
            bad.append("the record's row of %s still says pending" % r)
        elif not [x for x in re.findall(r"\b[0-9a-f]{7,40}\b", c[2]) if not (x.isdigit() and len(x) >= 9)]:
            bad.append("the record's row of %s names no commit in its cell 'Head reviewed'" % r)
        elif r == "Codex":
            reccodex = [x for x in re.findall(r"\b[0-9a-f]{7,40}\b", c[2]) if not (x.isdigit() and len(x) >= 9)]   # compared with the commit that Codex reviewed, below
    codexline = open(d + "/codexline.txt", encoding="utf-8").read().strip()   # the PASS line that the block codex kept (item 7)
    if codexline not in [x.strip().strip("`").strip() for x in rec]:
        bad.append("the record at the head holds no line '%s', as the block codex printed and kept it (item 7)" % codexline[:70])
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
if mode == "final" and codex_sha:   # the kept line and the record's row name the commit that Codex reviewed (internal round 3, M1 and L5)
    if ("Codex reviewed %s " % codex_sha) not in codexline:
        bad.append("the line that the block codex kept does not name %s, the commit that Codex reviewed after the request: run the block codex again" % codex_sha[:12])
    if len(reccodex) != 1 or not codex_sha.startswith(reccodex[0]):
        bad.append("the record's row of Codex names %s in 'Head reviewed'; it must name one commit, %s, which Codex reviewed after the request" % (", ".join(reccodex) or "no commit", codex_sha[:12]))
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
# --- review B in the agy CLI on the planner LXC (PLAN-047, PLAN-076): the operator runs this block on the build host ---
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
if len(expect) != 4 or not re.fullmatch(r"[0-9a-f]{40}", expect[0]) or not re.fullmatch(r"[0-9a-f]{40}", expect[1]) or not re.fullmatch(r"[0-9a-f]{64}", expect[3]):
    # the four fields that reviewb <PR#> wrote: head, base, base branch, digest (PR #255, inline Gemini)
    print("ERROR %s/expect.txt is not the file that 'reviewb %s' wrote (%d fields): run 'reviewb %s' again, and give its line to a new session" % (outdir, pr, len(expect), pr)); sys.exit()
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
  want_p="$(sha "$SAVE/v7.7.2.1-agent-prompt-gpt-codex.md" 2>/dev/null)"
  [[ "$want_rf" =~ ^[0-9a-f]{64}$ ]] && [[ "$want_p" =~ ^[0-9a-f]{64}$ ]] || fail "the SHA-256 of the supplied review file or of $SAVE/v7.7.2.1-agent-prompt-gpt-codex.md"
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
        "Return your review as one Markdown file named review-b.md." % (pr, repo, head, url))
open("%s/message.txt" % outdir, "w", encoding="utf-8").write(line + "\n")
open("%s/expect.txt" % outdir, "w", encoding="utf-8").write("%s %s %s %s\n" % (head, base, base_ref, ks.digest(data)))
print("reviewb PR #%s: head %s, base %s (%s)" % (pr, head, base, base_ref))
print("agent prompt at the head: SHA-256 %s, the prompt of the setup file" % sha(prompt))
print("review file at the head: SHA-256 %s, its supplied text" % sha(review))
print("no login and no key literal in the added lines of the diff, the PR text, the reviews and the comments; the %d deleted and unchanged context lines of the diff are not screened: they are the text of main, public in git history (the placeholder values of CI among them)" % dropped)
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
  scope) b_scope "${2:-}" "${3:-}" ;;
  copy) b_copy "${2:-}" ;;
  host) b_host ;;
  A|B|D) "b_$NAME" ;;
  C) b_C "${2:-}" ;;
  image) b_image "${2:-}" ;;
  dev) b_dev "${2:-}" "${3:-}" "${4:-}" ;;
  restore) b_restore "${2:-}" ;;
  hist) b_hist "${2:-}" ;;
  proxy) b_proxy ;;
  plan) b_plan "${2:-}" ;;
  screen) b_screen "${2:-}" ;;
  prepr) b_prepr ;;
  inline) b_inline "${2:-}" ;;
  codex) b_codex "${2:-}" ;;
  body) b_body "${2:-}" "${3:-}" ;;
  reviewb) b_reviewb "${2:-}" "${3:-}" ;;
  *) echo "usage: bash $0 <sec2 | scope <PR#> <YYYY-MM-DD> | copy [verify] | host | A | B | C [noimage] | image <c3|c6|s3|agg> | dev <IP> <before | after> [c3heap] | restore <IP> | hist <IP> | proxy | plan <PR#> | D | screen [<file>] | prepr | inline <PR#> | codex <PR#> | body <PR#> [final] | reviewb <PR#> [answer]>"; exit 2 ;;
esac
