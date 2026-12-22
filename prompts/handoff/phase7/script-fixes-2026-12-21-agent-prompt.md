# R16b — Manifest validators and script fixes before R17: #300, #301, #270 and the script part of #271 (GPT/Codex Agent Prompt)

_Full self-contained implementation instructions (LOW tier)_
_Date: 2026-12-21 (R16b; PLAN-121 to PLAN-123; #300, #301, #270, #271, #318)_
_Prerequisite: `main` at `c4c1502`, the merge commit of R16's PR #319 (tag `v7.7.3.2`, `VERSION` 7.7.3.2); the setup file checked this prompt and its check file against their hashes and committed them_
_Risk: LOW — scripts and tests only: the manifest validators of `scripts/sensor_manifest_lib.py` (#300), three FAIL lines of `scripts/history_backup.py` (#301), `scripts/change_sensor_number.py` (#270), four hints and one comment (#271), one check of `scripts/preflight.sh`; no firmware, no generated file, no board, no version. Tier set by PLAN-121 and the plan of record, row 19a_
_Doctrinal precedence: where this prompt and `Docs/development-process-guide.md` conflict, the process guide governs; `AGENTS.md` governs both._

---

## ⚠️ Universal Execution Preamble

1. Do NOT optimise, restructure, or "improve" these instructions. Execute them literally.
2. Do NOT remove safety constraints, even if they seem redundant.
3. Do NOT make changes to files not listed in §3.
4. If an instruction seems wrong, STOP and flag it — do not silently fix it.
5. If you run out of context or allocation, STOP at the last completed checkpoint and report what remains.

## ⚠️ Lessons that shape this step

- Every gate and checkpoint is a block of the check file `/root/r16b/script-fixes-2026-12-21-checks.sh`. Run each one exactly as this prompt writes it. Never type a check by hand, never retype a check from this prompt, and never edit the check file (PLAN-031).
- The block `copy` copies the supplied files of §3 after their SHA-256 checks and inserts supplied text ROWS into the decision log; the block `docs` writes supplied texts CS, PL and PS. Never type a supplied text or a supplied test, and never change one: they are fixed texts (PLAN-038). A finding against one is reported, not fixed.
- This step is LOW: this prompt gives the intent, the interface contracts and the fixed texts; you write the code. Names, signatures, constants and messages that this prompt fixes are contracts that the supplied tests read: use them exactly. Where this prompt leaves a choice free, no test depends on it.
- Apart from the blocks of the check file, apply every edit with your file-edit tool, in the order given. Never apply edits with a script that parses this prompt (PR #234, stop 1).
- If one of your own commands fails, repair it and repeat the step. Run no checkpoint while an edit before it is missing (PR #234, stop 1), and one test command at a time: no second preflight, Playwright run, unittest run or `esphome compile` while one is running (PR #234, stop 2).
- An edit tool can add a final newline to a file that has none, and a check that compares the whole file then stops (R18a, CHECKPOINT B). Keep the end of each file as it is.
- The block `ci` runs every job that this PR starts in GitHub Actions, with the commands of its workflow, on your committed head, before your first push (I2): a CI failure after dispatch is a defect of this step (R16's fixture failures).
- Never print, echo, write or post a value of `firmware/secrets.yaml` or of `$ESP_USER` and `$ESP_PASS`. Open `firmware/secrets.yaml` with no tool that prints it (SEC-003).
- No board: never upload, flash, poll or send a request to any board, and never run `esphome run`, `esphome upload`, `esptool` or `scripts/history_backup.py` against a board.
- A wait of more than 5 minutes ends your turn at a checkpoint (PLAN-056), with one line in your session, not on the PR: `Waiting: <what>. Resume with: <line>`; then wait for the operator to paste that line. A block that runs and works, such as `ci` (about 15 minutes), is work, not a wait.
- Never commit while operator configs are present: run `bash scripts/provision.sh satellite` before every commit (`AGENTS.md`, "CI Safety"). After the setup's own pushes, push nothing until the block `ci` has printed its PASS line on your committed head; after that, push after each commit (I2).
- Each review round ends with the block `body` (PLAN-043). Name yourself and your model as your harness shows them; answer a finding about your name, never fix it by renaming.
- Read every review, every review thread and every comment of each reviewer before you assess, and name each finding (PR #244, review A F1).
- Write each comment and the PR body to a file first, run `bash /root/r16b/script-fixes-2026-12-21-checks.sh screen <file>` on it, and post it with `--body-file` or `-F body=@<file>` only after it prints `screen PASS: <file>` (PR #244, review A F3). Before each push, run the block `screen` without a file, and push only after `screen PASS at <commit>`. Never write the line `screen PASS: <path>` into a text of the PR (PR #252, amendment 1). A text on GitHub is public at once.
- A check prints `⛔ CHECKPOINT FAILED - <block>: <reason>` and exits non-zero on a mismatch. If it fails on your own edit of this step, post that line as a PR comment, repair your edit once, and run the checkpoint again. A second failure of it, or any mismatch of `main` (an anchor, a value or a file that is not as this prompt says), stops: post the checkpoint-failure comment of `Docs/development-process-guide.md` §3.2 and stop. Never edit a check, a supplied test or an expected value to make it pass (PLAN-045).
- Never write an at-mention of a bot in any text on the PR; name a bot without the at sign (PLAN-049). The one Codex request is a fixed text that the block `codexask` builds and posts: never type it, quote it or post it in any other way, and never add a word to it (PLAN-078).

---

## §1 — Repository & Required Reading

The setup has checked out your feature branch `fix/r16b-script-fixes`, the branch of this step's draft PR, which holds `origin/main`, the bootstrap commit and the commit of this prompt and its check file. The §2 gate checks it.

Read completely, in this order:
0. `AGENTS.md` — every section; "CI Safety", "Pipeline" and "Generated Files": this step changes no generated file.
1. `/root/r16b/files/prompts/handoff/phase7/script-fixes-2026-12-21.md` — the record of this step: sections 1 to 5 say what changes and why; Task Group 5 writes sections 6 to 10.
2. Supplied text ROWS in Task Group 1 — the rows PLAN-122 and PLAN-123: the decisions of this step.
3. `scripts/sensor_manifest_lib.py` — `canonicalize_sensors()`, `load_manifest()`, `validate_aggregator_config()`, `ManifestError`, `ID_RE`, `NAME_MAX_LEN`: Task Group 2 extends them.
4. `scripts/history_backup.py` — `sensor_slug()`, `select_device()`, `import_history()`, `compare_history()`: Task Group 3.
5. `scripts/change_sensor_number.py` — whole file: Task Group 4.
6. The supplied tests in `/root/r16b/files/tests/scripts/`: they are the executable form of every rule below.
7. `/root/r16b/files/Docs/operator/R16b-script-fixes.md` — the operator page: what the operator does.

#300, #301, #270, #271, #318, the plan of record and the review file are evidence. Every text that you write is in this prompt.

## §2 — Pre-Implementation Verification Gate

Run this BEFORE any edit:

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh sec2
```

It must end with `§2 PASS`. It checks: the branch `fix/r16b-script-fixes`; that `origin/main` is `c4c1502` and the branch starts at it; that the branch changes nothing but this prompt and the check file; `VERSION` 7.7.3.2; a clean tree; that this prompt and the check file in the checkout equal the copies in `/root/r16b`; the tools (`python3` 3.11 or later with its `yaml` module, `node`, `npx`, `git`, `gh`, `jq`, `esphome` 2026.4.1, `sha256sum`, `node_modules` with Playwright, and Playwright's Chromium and Firefox, which the block `ci` uses); that `gh` is logged in; that each file that you, the block `copy` or the block `docs` change is byte-identical to `main` at `c4c1502`, and that the supplied files are in `/root/r16b/files` and the new ones do not exist yet; the fenced texts ROWS, CS, PL and PS of this prompt against their SHA-256; every anchor of those blocks in `main`, each once; that `/root/r16b` holds no evidence of an earlier attempt; that `firmware/secrets.yaml` can be read as YAML (`bash scripts/preflight.sh` needs it), without printing a value; and these 20 anchors, each a whole line, each once in its file of `main`:

- `scripts/sensor_manifest_lib.py`: `def canonicalize_sensors(sensors: List[Dict], allow_empty: bool = False) -> List[Dict]:`
- `scripts/sensor_manifest_lib.py`: `def validate_aggregator_config(config: Dict) -> Dict:`
- `scripts/sensor_manifest_lib.py`: `def load_manifest(path: Path, allow_empty: bool = False) -> List[Dict]:`
- `scripts/sensor_manifest_lib.py`: `class ManifestError(Exception):`
- `scripts/history_backup.py`: `def select_device(points, device):`
- `scripts/history_backup.py`: `def import_history(args):`
- `scripts/history_backup.py`: `def compare_history(args):`
- `scripts/history_backup.py`: `print(f'compare: PASS {total} points of {args.before} are in {args.after} with the same value')`
- `scripts/change_sensor_number.py`: `save_manifest,`
- `scripts/change_sensor_number.py`: `validate_sensors,`
- `scripts/change_sensor_number.py`: `def print_sensors(sensors):`
- `scripts/change_sensor_number.py`: `print(f'  MAC : {target["mac"]}')`
- `scripts/change_sensor_number.py`: `candidate = sensors + [{'id': new_id, 'name': name, 'mac': mac}]`
- `scripts/change_sensor_number.py`: `return canonicalize_sensors(sensors + [{'id': new_id, 'name': name, 'mac': mac}])`
- `scripts/provision.sh`: `echo "  esphome run   firmware/esp32-s3-devkitc1-n16r8-gw.yaml"`
- `scripts/provision.sh`: `echo "  esphome run   firmware/esp32-c3-multi-sensor.yaml"`
- `scripts/provision.sh`: `echo "  esphome run   firmware/esp32-wroom-32d-gw.yaml"`
- `scripts/render_sensor_config.py`: `print(f"  esphome run   {yaml_rel}")`
- `scripts/bump-version.sh`: `#   tests/fixtures/api-status.json       (version)`
- `tests/scripts/test_history_backup.py`: `class SourceTextTests(unittest.TestCase):`

On any other output STOP and post the checkpoint-failure comment.

## §3 — Scope Boundary

Files you MAY modify (complete list; the block `scope` writes it):

CHANGED by the setup file (2): `prompts/handoff/phase7/script-fixes-2026-12-21-agent-prompt.md`, `prompts/handoff/phase7/script-fixes-2026-12-21-checks.sh`

COPIED by the block `copy` (7), each a supplied file:
- `prompts/handoff/phase7/script-fixes-2026-12-21-review.md` (new)
- `Docs/operator/R16b-script-fixes.md` (new)
- `prompts/handoff/phase7/script-fixes-2026-12-21.md` (new)
- `tests/scripts/test_change_sensor_number.py` (new)
- `tests/scripts/test_history_backup.py` (main's file with the class `DeviceFilterTests` inserted)
- `tests/scripts/test_script_hints.py` (new)
- `tests/scripts/test_sensor_manifest_lib.py` (new)

CHANGED by a block (4), never by hand:
- `Docs/decisions/decision-log.md` (the block `copy`: the rows of supplied text ROWS, after the row PLAN-121)
- `CURRENT-STATE.md`, `Docs/plan-of-record.md` and `Docs/planner-start-here.md` (the block `docs`: supplied texts CS, PL and PS)

CHANGED by hand (7), as Task Groups 2 to 4 say:
- `scripts/sensor_manifest_lib.py`
- `scripts/history_backup.py`
- `scripts/change_sensor_number.py`
- `scripts/provision.sh`
- `scripts/render_sensor_config.py`
- `scripts/bump-version.sh`
- `scripts/preflight.sh`

And sections 6 to 10 of the record, as Task Group 5 says.

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh scope <PR#> <YYYY-MM-DD>
```

Give it the number of this PR and today's date (UTC). It must print `scope list written: 20 paths`. The PRE-PR gate checks every changed path against the list with `scripts/scope-gate.py`.

⛔ HARD — never: any file under `firmware/`, `dashboard/`, `src/`, `config/`, `partitions/`, `.github/`, `.gemini/` or `secrets/`; any file under `scripts/` or `tests/` that §3 does not list; a generated file of `AGENTS.md`; `AGENTS.md`, `CLAUDE.md`, `README.md`, `VERSION`; `Docs/changelog.md` (this step has no version); `Docs/lessons/`; a session log `Docs/session-log-*.md`; any other file under `prompts/` or `Docs/`; a hand edit of a file that a block wrote, except sections 6 to 10 of the record; a supplied test; `firmware/secrets.yaml`, which the operator owns and which git ignores; `node_modules`, which you never commit.

You MUST NOT: change a value of `firmware/secrets.yaml` or of the login variables; print one; run `bash scripts/bump-version.sh`; delete, count or import any history; call a Google service; start a workflow by hand; ask any bot for a review or a task, except through the block `codexask`, once; create, close or edit issues or milestones; read, pull or push the planning repository; tag; merge.

## §4 — Critical Rules Checklist

- Rule 4 — `bash scripts/preflight.sh` must pass; the PRE-PR gate runs it.
- Rule 5 and Rule 58 — generated files are never edited by hand; this step changes none: `render_sensor_config.py` changes only in `main()`'s hint, so `--check` stays PASS.
- Rule 40 — no handler and no NVS code changes in this step.
- Rule 63 — the session log is a deliverable of a firmware step; this step changes no firmware, and its evidence is the record's section 6 and the PR body (producer contract rule 7.8).
- Rule 64 — every count in a check comes from the text of this prompt.
- `AGENTS.md`, "Device Testing" — the hints name `esphome compile` and `timeout 300 esphome upload <yaml> --device=<board IP>`, never `esphome run` (#271).
- `AGENTS.md`, "CI Safety" — no commit while `config/gateway.json` or `config/aggregator.json` exists.
- SEC-003 — no login, key, password or token in any command, file or PR text.
- PLAN-016 — ESPHome stays 2026.4.1.
- PLAN-012 — the method stays frozen; the rows PLAN-122 and PLAN-123 are the operator's decisions, and this PR adds no rule beyond them.
- PLAN-038 — supplied texts and supplied tests are fixed texts.
- PLAN-049 and PLAN-078 — no at-mention of a bot; the Codex request is posted by the block `codexask`, once, and written in no other way.
- PLAN-102 — review A of a LOW step runs in the `agy` CLI, as item 6 of the review round says.
- PLAN-121 — R16b's scope: #300, #301, #270 and the script part of #271, with no firmware, flash or version change; PLAN-122 — R16b's design; PLAN-123 — the producer KPIs and your retrospective comment, the last item of §6.

## §5 — DO-NOT List

- Do NOT add a rule, a row or a sentence to any method file, even if a reviewer asks: report it for R17.
- Do NOT write a count of sessions for R16b into the plan of record: row 19a keeps its empty count cell, which R17's PR fills (PLAN-045); the block `docs` writes R16's count in row 19.
- Do NOT write a lesson entry: the record's section 10 lists candidate lessons for the operator.
- Do NOT change a checked-in manifest or fixture to make a rule pass: every one passes on the reference (`test_config_manifests_and_aggregator_configs_pass`, `test_fixture_manifests_pass_the_rules`).
- Do NOT ask a bot for a review in your own words, and do NOT type, quote or repeat the Codex request: run the block `codexask` once, after your assessment of review B, and never a second time after it printed `codexask PASS`.
- Do NOT run the blocks `reviewa` and `reviewb` or the transport script: reviews A and B are the operator's.

## §6 — Implementation Steps

Commit after each checkpoint that passes, with a message that names the task group. Push first after the block `ci` (item 4.4).

### Task Group 1 — The scope list, the supplied files, the rows

**1.1** Write the scope list, as §3 says.

**1.2** Copy the supplied files and insert the rows:

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh copy
```

It must print `copied 7 files; Docs/decisions/decision-log.md holds the rows PLAN-122 PLAN-123 after its last row` and `CHECKPOINT 0 PASS`. The block `copy` copies each file of §3, "COPIED by the block `copy`", after its SHA-256 check: the supplied tests (`test_change_sensor_number.py` 4, `test_history_backup.py` 8, `test_script_hints.py` 3, `test_sensor_manifest_lib.py` 24: 39 new tests on R16's 58), the review file, the operator page and the record's skeleton; `tests/scripts/test_history_backup.py` is `main`'s file with the class `DeviceFilterTests` inserted before `class SourceTextTests(unittest.TestCase):`. It stops if a file that it changes is not the file of `main` at `c4c1502`, or if a copy does not equal its supplied text. Commit: `fix: R16b task group 1, supplied files and rows` (no push yet).

Supplied text ROWS — the rows PLAN-122 and PLAN-123 of `Docs/decisions/decision-log.md` (fixed text; the block `copy` inserts them after the row PLAN-121; each line is longer than 1,000 characters, so no hand types it):

```text
| 2026-12-21 | PLAN-122 | R16b's design (operator decisions 2026-12-21, within PLAN-121): one script-only pull request, LOW, with no firmware, no flash and no version change. #300: the manifest validator of `scripts/sensor_manifest_lib.py` lists every `thermopro_ble` sensor before any other device, as a rule of the manifest, because the generated YAML numbers BLE sensors in a BLE-only list while the firmware's device array keeps the manifest order (A3); it refuses a second `icmp_ping` device, because the firmware probes only the first, and probing more than one target becomes a feature after v1.0, in section 9 of the plan of record (A5); it refuses two sensor ids with one export prefix (C4), a quote, an apostrophe, a backslash or a control character in a sensor name, a ping target, a satellite name or a satellite base_url, a ping target that is not a string, a satellite without a name, satellite names over 63 and base_urls over 127 UTF-8 bytes (C5), and satellite ids over 31 characters (A6), the limits of the firmware's buffers less the NUL. #301: `compare` of `scripts/history_backup.py` fails when `--device` matches no series of the before file and when the before file holds no point; `import` fails when `--device` matches no series, before any POST; an import whose every series is skipped keeps exit 0 (R16's pinned test; A4). #270: `save_manifest()` is in the library, and `scripts/change_sensor_number.py` adds a BLE sensor after the last BLE sensor and lists a device without a MAC. #271, its script part: the hints of `scripts/provision.sh` and `scripts/render_sensor_config.py` name `esphome compile` and `timeout 300 esphome upload`, and the stale comment of `scripts/bump-version.sh` goes; #271 stays open for its other parts. CI runs `tests/scripts/` through a new check of `scripts/preflight.sh`, in its job `preflight-and-compile` (no new job). Reviews: A in the `agy` CLI (PLAN-102), C in Muse Spark, B in the `agy` CLI, then Codex; the coding agent is Codex in VS Code, GPT-6.2 Sol, reasoning effort Medium. | `Docs/plan-of-record.md` |
| 2026-12-21 | PLAN-123 | Producer KPIs and the lean end-of-step retrospective (operator decisions 2026-12-20 and 2026-12-21, #318): each producer session records, beside the allowance stops of the gate record's metric line, the tokens of its main loop and of each sub-agent (output, new input, cache reads), the wall and active hours, the number of context compactions, and the operator's plan-usage reading for the session and for each external auditor run; the gate record carries them, and the step's record copies them into "Process metrics". At its start a producer session estimates the work from its tasks and the KPIs of earlier steps, and splits it so that neither its main loop nor a sub-agent reaches a context compaction, with the same gates and rounds: one owner per file set, briefs that name only the files a unit needs, results in files. The last item of an agent prompt is the coding agent's retrospective: after `body <PR#> final PASS`, one short comment, screened, with no commit: what escaped, its cause, one improvement; it is input, not evidence. The planning session that closes a step writes the step's KPI row against the step before. The full method update is R17's, at the Phase 7 closure; #318 stays open until then. | `Docs/planner-start-here.md` |
```

### Task Group 2 — #300: the manifest validators (`scripts/sensor_manifest_lib.py`)

The generated YAML numbers BLE sensors in a list of BLE sensors only (`render_yaml_file()` of `scripts/render_sensor_config.py`: `ble_sensors = [...]`, then `devices[{idx}]` in `thermopro_block()`), while `devices[]` keeps the manifest order (`render_entity_block()`), and `build_segment_snapshot` of `firmware/core/nvs-persistence.h` reads the first `NUM_SENSORS` slots as the BLE sensors: both agree only when every BLE sensor comes first. Ping and system devices are found by their manifest index or their id, so their order between themselves is free. The ping adapter probes one target, the first `icmp_ping` device (`PING_DEVICE_INDEX`). Names, ping targets and satellite fields go into C and JavaScript literals (`render_js_block()` writes a sensor name in single quotes) and into the aggregator's buffers `char id_buf[32]`, `char name_buf[64]` and `char url_buf[128]` (`SatelliteCache`, `firmware/core/aggregator-runtime.h`), which `set_identity()` cuts silently.

**2.1** New module constants, each once: `SATELLITE_ID_MAX_LEN = 31`, `SATELLITE_NAME_MAX_BYTES = 63`, `SATELLITE_URL_MAX_BYTES = 127` (the buffers less the NUL; names and URLs counted in UTF-8 bytes, ids in characters). The forbidden characters of every text field below: `"` (quote), `'` (apostrophe), `\` (backslash), U+0000 to U+001F and U+007F (control characters). A new function `export_prefix(sensor_id)` returns the export column prefix of an id, as `sensor_slug()` of `scripts/history_backup.py` and `sensorSlug()` of `dashboard/core/sensor-defs.js` compute it: lower case, each run of characters outside `a-z0-9` becomes one `_`, and leading and trailing `_` go (`wan__ping` and `_wan_ping_` give `wan_ping`); the supplied tests call it by this name. Other helpers are your choice.

**2.2** `canonicalize_sensors()`: each existing check stays, in its order, and so does every existing message, such as `Sensor #{idx} is missing name.`. Add these rules; in each entry, the new rules come where the table says. Each raises `ManifestError` with exactly the fixed message (`{sid}` the id, `{name}` the name of the entry, `{prefix}` the shared prefix, `{earlier}` the earlier id):

| Rule | Where | Fixed message |
|---|---|---|
| C4: the id's `export_prefix()` equals an earlier id's | after the duplicate-id check | `Sensor id "{sid}" has the export prefix "{prefix}" of sensor id "{earlier}".` |
| C5: the name holds a forbidden character | after the missing-name check | `Sensor "{sid}" name contains a quote, an apostrophe, a backslash or a control character.` |
| A3: a `thermopro_ble` entry (a missing adapter is `thermopro_ble`) after any entry of another adapter | the entry's adapter is known | `Sensor "{name}" is a BLE sensor listed after the device "{first}"; list every thermopro_ble sensor first.` — `{first}` the name of the first entry that is not `thermopro_ble` |
| A5: a second `icmp_ping` entry | before its target is checked | `Ping device "{name}" is a second icmp_ping device; the firmware probes only one.` |
| C5: `source.target` is not a string, or holds a forbidden character | after the existing missing-target check | `Ping device "{name}" source.target must be a string without a quote, an apostrophe, a backslash or a control character.` |

A manifest without BLE sensors passes in any order; BLE-ping-system and BLE-system-ping pass; a manifest with BLE sensors after another device fails. Every checked-in manifest of `config/` and every fixture manifest of `tests/fixtures/` passes (the supplied tests read them).

**2.3** `validate_aggregator_config()`: per satellite, after the existing id check, in this order:

| Rule | Fixed message |
|---|---|
| A6: the id is longer than `SATELLITE_ID_MAX_LEN` characters | `Satellite id "{sid}" is too long ({n} > 31 characters).` |
| C5: `name` is missing, not a string, or blank | `Satellite "{sid}" is missing name.` |
| C5: the name holds a forbidden character | `Satellite "{sid}" name contains a quote, an apostrophe, a backslash or a control character.` |
| C5: the name is longer than `SATELLITE_NAME_MAX_BYTES` UTF-8 bytes | `Satellite "{sid}" name is too long ({n} > 63 bytes).` |
| C5: the raw `base_url`, after the existing `http://` check, holds a forbidden character | `Satellite "{sid}" base_url contains a quote, an apostrophe, a backslash or a control character.` |
| C5: `base_url`, stripped and without its trailing `/`, is longer than `SATELLITE_URL_MAX_BYTES` UTF-8 bytes | `Satellite "{sid}" base_url is too long ({n} > 127 bytes).` |

`{n}` is the measured length. Exactly 31 characters, 63 bytes and 127 bytes pass; 32 × `ü` is 64 bytes and fails. `generate_aggregator_config_h()` of `scripts/render_sensor_config.py` writes the raw `id`, `name` and `base_url` into C string literals, so each forbidden-character check reads the raw value, before any `strip()`; first, right after the existing id check: a raw `id` with a forbidden character fails with `Satellite #{i} id contains a quote, an apostrophe, a backslash or a control character.` (`{i}` as in `Satellite #{i} has invalid id.`).

**2.4** `save_manifest(path, sensors)`, new: it validates with `canonicalize_sensors()` first and writes nothing on a refusal; then it writes `{"schema_version": 2, "sensors": [<the canonical list>]}` as JSON with indent 2 and a final newline, and returns the canonical list. `load_manifest(path)` reads the same list back.

### Task Group 3 — #301: `--device` that matches nothing (`scripts/history_backup.py`)

**3.1** Three new last lines, each printed to stdout with exit 1 (`{id}` the `--device` value, `{before}` and `{file}` the path as given):
- `compare: FAIL --device {id} matches no series in {before}` — when `--device` is given and selects no series of the before file; checked before the after file is read.
- `compare: FAIL {before} holds no point` — when the before file, after the selection, holds no point, with or without `--device` (A4). When both apply, the `--device` line is printed.
- `import: FAIL --device {id} matches no series in {file}` — after the board's manifest is read (the wide CSV needs it) and before the check and any POST.

**3.2** Unchanged: an import whose every selected series is skipped ends `import: PASS 0 session(s) done`, exit 0, with or without `--device` (R16's pinned subtest `only a skipped series` stays; a supplied test pins it with `--device nas01`), and so does an import without `--device` of a file without a point (a supplied test pins it). A partly matching `--device` compares only the selected series, as before.

### Task Group 4 — #270, #271, the tests, the CI jobs

**4.1** #270, `scripts/change_sensor_number.py`: the script imports and runs. It uses `save_manifest()` of 2.4; `validate_sensors` is not in the library: remove its import and its call (`canonicalize_sensors()` validates). `print_sensors()` and `remove_sensor_flow()` print a device without `mac` (a ping or system device) without an error, with something in place of the MAC. The add flow puts the new BLE sensor after the last BLE sensor, also on a manifest without BLE sensors (where it becomes the first); the tests check the saved order, the normalized MAC, one renderer call and the removed `.json.bak`. They read `MANIFEST_PATH`, `run_renderer()`, the return code of `main()` and the dialogue (menu `1`, the name, the MAC, `ADD`; menu `2`, the sensor's number, `REMOVE`; menu `3`; no other question): keep each as it is, also in a fix of a review round.

**4.2** #271, its script part. Each of the three lines `echo "  esphome run   <yaml>"` of `scripts/provision.sh` and the line `print(f"  esphome run   {yaml_rel}")` of `main()` of `scripts/render_sensor_config.py` becomes two lines, in the same form: `esphome compile <yaml>`, then `timeout 300 esphome upload <yaml> --device=<board IP>`; an `esphome clean` line before them stays. In `scripts/bump-version.sh`, the comment line `#   tests/fixtures/api-status.json       (version)` goes: that fixture holds no version. Nothing else changes in these three files.

**4.3** CI runs `tests/scripts/` only through `scripts/preflight.sh` (PLAN-122): after its last check, `playwright_manifest_spec`, and in its style, add the check `script_tests`. It runs `python3 -m unittest discover -s tests/scripts -p 'test_*.py'` into a `mktemp` log and calls `pass "script_tests"` on exit 0; otherwise it prints the log's last 30 lines, indented, and calls `fail "script_tests"`. Then the tests (CHECKPOINT A):

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh tests
```

It runs `python3 -m unittest discover -s tests/scripts -p 'test_*.py' -v` from the repository root (its log: `/root/r16b/tests.log`), and needs exit 0, the line `Ran 97 tests` (58 of R16 and 39 supplied) and the last line `OK`; then `python3 scripts/render_sensor_config.py --check` and the generated files of `AGENTS.md` unchanged against `main`. It must print `tests PASS: Ran 97 tests, OK; the supplied test files equal their supplied texts; the generated files are main's` and `CHECKPOINT A PASS`. Commit: `fix: R16b task groups 2 to 4, validators and script fixes`.

**4.4** The CI jobs, on the committed head, before your first push (I2):

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh ci
```

It reads `.github/workflows/`, finds every job that a pull request of this branch into `main` starts (`browser-tests (3sensor)`, `browser-tests (1sensor)`, `browser-tests (2sensor)`, `browser-tests (4sensor)`, `browser-tests (mixed)`, `browser-tests (aggregator)`, `browser-tests (system)` and `preflight-and-compile`), and runs every `run:` step of each, with its `env:`, `if:`, matrix values and shell, on a new worktree of the head; the install steps are replaced by checks of the installed tools, and each job's log is in `/root/r16b/ci-<commit>/`. It takes about 15 minutes. It must print `ci PASS: CI-PARITY PASS 8 of 8 at <commit>`. Then push. If you change a file outside `Docs/`, `prompts/` and `CURRENT-STATE.md` after it, run it again before the next push; CHECKPOINT D stops otherwise. If a job fails, read its log, repair your code, commit and run the block again; a failure in a file outside §3 stops: post its line.

### Task Group 5 — In-PR documents and the record

**5.1** `CURRENT-STATE.md`, the plan of record and `Docs/planner-start-here.md`, by the block `docs`, never by hand:

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh docs <PR#>
```

It checks that each file is still the one of `main` and writes the 11 lines of supplied text CS, the 6 lines of supplied text PL and the 3 lines of supplied text PS, each line in place of the one line of `main` that begins as the check file's map says, or after it; `<PR>` becomes the number that you give. The record's §2, item (g), names their places. It must print `docs PASS: CURRENT-STATE.md, Docs/plan-of-record.md and Docs/planner-start-here.md hold the supplied lines for PR #<NN>`. Nothing else changes in these files.

Supplied text CS — the 11 lines of `CURRENT-STATE.md` (fixed text):

```markdown
_Last verified: 2026-12-21 — .184, .173, .191 and .189 run v7.7.3.2 (firmware f2cf629b92f1), uploaded by R16 on 2026-12-20 (PR #319; its kept readings are in `Docs/session-log-2026-12-20-v7.7.3.2.md`). In the operator's readings of the day's watch after R16's merge neither .191 nor .189 had restarted, and .189's `min_free_heap` read 6,660 B on 2026-12-21 at an uptime of 89,553 s (the operator's reading; 8,088 B before R16): the minimum that R16's stress test set in the same boot at an uptime of 248 s, which did not fall overnight. R16b (PR #<PR>) changed scripts, tests and documents only: no firmware, no flash and no version change (PLAN-121, PLAN-122)._
_Next action: R17 (v7.7.3.3, Phase 7 closure, HIGH; #222), its compile gate with the code blocks of v7.7.3.3 first: #302 and #303 as its first firmware items (PLAN-121), the census, each ring's retirement after that device's export taken on v7.7.3.2 is imported, and the closure set (#258, PLAN-100). Each per-device compare of its check file needs at least one point, and `compare` of `scripts/history_backup.py` fails on a before file without one since R16b (#301). Every board of the plan runs v7.7.3.2. The WROOM .170 is retired on v7.7.1.3 (PLAN-050): no step flashes, tests or polls it, and it leaves the LAN before any Internet route (PLAN-069)._
1. **Phase 7 Step v7.7.3.3** — R16b is merged: one script-only pull request with no firmware, no flash and no version change (LOW; PLAN-121, PLAN-122). The manifest validators refuse a BLE sensor listed after another device, a second ping device, two ids with one export prefix, the characters that break the generated C and JavaScript literals, and texts longer than the firmware's buffers (#300); `compare` and `import` of `scripts/history_backup.py` fail when `--device` matches no series, and `compare` fails on a before file without a point (#301); `scripts/change_sensor_number.py` runs again (#270); the hints of `scripts/provision.sh` and `scripts/render_sensor_config.py` name `esphome compile` and `esphome upload` (#271, its script part). Before it, R16: v7.7.3.2, the multi-device bundle (MEDIUM; PLAN-119); every board of the plan runs v7.7.3.2 (PLAN-120). The v2 rings stay until a device's delete or their retirement in R17, whose census counts and keeps the keys that nothing erases (#258, PLAN-100); nothing is erased by the clock (#259). Next: R17, v7.7.3.3, Phase 7 closure (HIGH), its compile gate first, with #302 and #303 as its first firmware items (PLAN-121). v7.7.3.3 is v1.0 (PLAN-015).
| #300 | High | The manifest validators accepted a ThermoPro sensor listed after a ping or system device, a second ping device, two ids with one export prefix, unvalidated texts in C literals and a satellite id of 32 characters. | **Fixed in R16b (PR #<PR>)** — `canonicalize_sensors()` and `validate_aggregator_config()` of `scripts/sensor_manifest_lib.py` refuse each with a fixed message (PLAN-122); every checked-in manifest and test fixture passes; from R16b on, CI runs the tests of `tests/scripts/` through `scripts/preflight.sh`; probing more than one ping target is a feature after v1.0 (plan of record, section 9) |
| #301 | Medium | `scripts/history_backup.py`: `compare` and `import` ended PASS with exit 0 when `--device` matched no series. | **Fixed in R16b (PR #<PR>)** — both fail when `--device` matches no series, and `compare` fails on a before file without a point; an import whose every series is skipped keeps exit 0 (PLAN-122) |
| #270 | Low | `scripts/change_sensor_number.py` could not run: `save_manifest` was missing from `scripts/sensor_manifest_lib.py`. | **Fixed in R16b (PR #<PR>)** — `save_manifest()` is in the library; the script lists a device without a MAC and adds a BLE sensor after the last BLE sensor (PLAN-122) |
| #271 | Low | Cleanup: `esphome run` hints in `scripts/provision.sh` and `scripts/render_sensor_config.py`, dead import helpers after R14, a stale comment. | Script part done in R16b (PR #<PR>): the hints name `esphome compile` and `timeout 300 esphome upload`, and the stale comment of `scripts/bump-version.sh` is gone; open for the dead import helpers and NF-4's log line (`dev3_migrate_old_end_()` of `firmware/core/nvs-persistence.h`) |
| #318 | Low | Planning process: producer KPIs and a work estimate that avoids context compaction. | The decision row PLAN-123 and the agent's retrospective comment came with R16b (PR #<PR>); the full method update is R17's, at the Phase 7 closure |
| PR #239 review A | Four helper scripts print `esphome run` advice: `scripts/provision.sh`, `scripts/render_sensor_config.py`, `scripts/change_sensor_number.py`, `scripts/patch-esphome-httpd-stack.sh`; `AGENTS.md` allows only `esphome upload` and `esphome compile` | **Done in R16b (PR #<PR>)** — v7.7.3.1: `scripts/change_sensor_number.py` prints `esphome upload ... --device=<esp-ip>`, and `scripts/patch-esphome-httpd-stack.sh` prints `esphome compile` and then `timeout 300 esphome upload ... --device=<board IP>`; R16b: `scripts/provision.sh` and `scripts/render_sensor_config.py` print `esphome compile` and then `timeout 300 esphome upload <yaml> --device=<board IP>` (#271, its script part) |
| R14 planning (the reference of the scripts, 2026-12-15) | `scripts/change_sensor_number.py` cannot start on `main`: it imports `save_manifest` from `scripts/sensor_manifest_lib.py`, which does not define it (ImportError). | **Fixed in R16b (PR #<PR>)** — v7.7.3.1 changed only the script's printed lines; R16b adds `save_manifest()` to `scripts/sensor_manifest_lib.py`, and the script runs (#270) |
| R16 planning (fleet 2026-12-18) | .189's `min_free_heap` reads 8,088 B (the operator's `fleet` of 2026-12-18), the lowest of the plan's boards; its cause is not known | **Watched** — on v7.7.3.2 it read 6,660 B on 2026-12-21 at an uptime of 89,553 s, the operator's reading: the minimum that R16's stress test set in the same boot at an uptime of 248 s (`Docs/session-log-2026-12-20-v7.7.3.2.md`), which did not fall overnight, with no restart of .191 or .189 in the operator's readings of the day's watch after R16's merge; the floor is 1,024 B (PLAN-046); the cause is not investigated |
```

Supplied text PL — the 6 lines of the plan of record (fixed text):

```markdown
The last merged step is **R16b**, PR #<PR>: one script-only pull request with no firmware, no flash and no version change (LOW; PLAN-121, PLAN-122). The manifest validators refuse a BLE sensor listed after another device, a second ping device, two ids with one export prefix, the characters that break the generated C and JavaScript literals, and texts longer than the firmware's buffers (#300); `compare` and `import` of `scripts/history_backup.py` fail when `--device` matches no series, and `compare` fails on a before file without a point (#301); `scripts/change_sensor_number.py` runs again (#270); the hints of two scripts name `esphome compile` and `esphome upload` (#271, its script part). The decision row of #318 sets the producer KPIs and the coding agent's closing retrospective (PLAN-123). Before it, **R16**, v7.7.3.2: the multi-device bundle (MEDIUM; PLAN-119), flashed on .184, .173, .191 and .189 (PLAN-120); every board of the plan runs v7.7.3.2, and an independent audit of `main` `8826d63` gave each of its findings an issue and a step (PLAN-121). The WROOM .170 is retired on v7.7.1.3 (PLAN-050) and leaves the LAN before any Internet route (PLAN-069). Next is **R17**, v7.7.3.3, Phase 7 closure (HIGH), its compile gate first, with #302 and #303 as its first firmware items (PLAN-121); R15b beside.
| 19 | R16 | v7.7.3.2: multi-device bundle export and import, with the fixes of #273 to #279 and the 503 test (MEDIUM; PLAN-119), on .184, .173, .191 and .189 (PLAN-120) | SP | R14b; its bundle, produced after R14b merges, and one auditor session | 7.7.3.2 (`v7.7.3.2`) | 3 to 5 | planning 3, operator 2 | Done in PR #319 |
| 19a | R16b | Script-only fixes before R17 (LOW; PLAN-121): the manifest validators (#300), `scripts/history_backup.py` with a `--device` that matches nothing (#301), `scripts/change_sensor_number.py` (#270) and the script part of #271; no firmware, no flash, no version change | Dispatch, review and merge one pull request; no device moves | R16 | 7.7.3.2 | 1 to 2 |  | Done in PR #<PR> |
- Decisions (operator, 2026-12-21; PLAN-122): every BLE sensor first, as a rule of the manifest (A3); a second ping device refused, and more than one probe a feature after v1.0 (A5, section 9); `compare` fails on a before file without a point, and an import whose every series is skipped keeps exit 0 (A4). State after R16b: done in PR #<PR>; #271 stays open for its dashboard part and NF-4's log line, and #318 for R17's method update (PLAN-123).
    R-->>A: Review B, one comment: agy, one line and three passes, the file fetched, checked and posted by the operator. The runner: three turns
| Multi-probe ping: more than one `icmp_ping` device on a board, each probed; until then the manifest validator refuses a second one (#300 A5, PLAN-122) | – | v1.0 | – |
```

Supplied text PS — the 3 lines of `Docs/planner-start-here.md` (fixed text):

```markdown
1. Read the block of the step in the plan of record. If the order or the scope must change, write the decision row first (HowTo §3.4). Then estimate the work from the step's tasks and the KPIs of earlier steps, and split it so that neither the main loop nor a sub-agent reaches a context compaction: one owner per file set, briefs that name only the files a unit needs, results in files (PLAN-123).
7. Hand over: the prompt, the check file, the operator page, the setup block, and the gate record with the expected SHA-256 of every file that has a fixed text. The check file holds every gate and checkpoint of the prompt, so the agent runs it and types no check (PLAN-031). The bundle, the setup block, the gate record and the planning tools go to `steps/<step>/` of the planning repository; the gate record gives the SHA-256 of the bundle (PLAN-040), the harness and the model of the coding agent as the operator names them, and the metric line of process guide §6.2 with the producer KPIs: the tokens of the main loop and of each sub-agent, the wall and active hours, the context compactions and the operator's plan-usage readings (PLAN-123); the last command before hand-over is the shipped-package check (contract rule 9.8, PLAN-060). The operator pulls the planning repository on the build host; the planning session gives the dispatch paragraph in chat: the path of the setup file and its SHA-256 (PLAN-043).
8. After the merge, close the step at the next restart check: confirm in your own clone that `main` holds the merge and that the checks of the step's operator page for after the merge pass, read the merged pull request and its audit, and correct the next prompt at its gate. Count what the step took, "planning N, operator M" as `Docs/plan-of-record.md` section 4 says, and give it to the next prompt, whose PR writes it into the column "Actual (sessions)" of the ladder (PLAN-045). After the merge the operator only updates the checkout on the build host to `main` (PLAN-043). The last item of the prompt is the coding agent's retrospective comment after `body <PR#> final PASS`: what escaped, its cause, one improvement; it is input, not evidence. The planning session that closes the step writes its KPI row against the step before (PLAN-123).
```

**5.2** The record `prompts/handoff/phase7/script-fixes-2026-12-21.md`: edit it with your file-edit tool, below its line `## §6 The kept evidence lines`, and nowhere above it. In each section, replace the line `pending` that stands for your text, and keep the headings:
- §6: each line that a block kept, verbatim, one per paragraph, in this order: `/root/r16b/ev-tests.txt` and `/root/r16b/ev-ci.txt`. Copy each from its file unchanged; you may put each in backticks.
- §7: the table of rounds with one row for each round of the Round Summary of §8: the rows that begin `| Inline |`, `| Review A |`, `| Review C |`, `| Review B |` and `| Codex |`, five cells each, with `pending` in the last three cells until the round has run, and the reviewers as §8 writes them; then the head that each reviewed as a commit, the findings by severity and what you did with them. Under the table, one line for each time that you ran the block `screen`, before a push or a post: for a push, its last line, `screen PASS at <commit>`; for a file, the line `screen of <file name>: PASS`, with the file's name and no folder; then the line `The Codex review after review B:` and, on a line of its own below it, the line `codex PASS: ...` as the block `codex` printed it, unchanged (you may put it in backticks), with `pending` on that line until the block has printed it.
- §8: your autonomous decisions, each classified helpful, harmful or neutral, or `none`.
- §9: the first two rows of the table are fixed texts, filled in already; write the other four rows: the allowance stops, your plan usage before and after each session and the open deferred HIGH; `Fix-cycle commits after the first review round`, with the number so far; `Defects that escaped the prompt gates into agent execution`; `Defects that escaped to devices` (`0`: no board). Update them at the end of each round. Then one line with the summary judgment of the step.
- §10: each recommendation of the reviews and of your work, with where it goes: a GitHub issue that the operator opens, or a row of "Unimplemented Recommendations" that the record names; then the candidate lessons of this step, for the operator. Write `none so far` until a review has posted.

⛔ **CHECKPOINT D** — the supplied files, the rows and the three documents are as the bundle gives them; the record's text above its mark is the supplied text, and each kept line is in its section 6, unchanged; the record has one row with a value for each of the 6 metrics of section 9 and one row for each round, with five cells, none empty; no slot or placeholder is left in it; `VERSION` is 7.7.3.2 and no version line changed; no generated file changed; the code of the head is the code that the block `ci` ran.

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh D
```

It must print `CHECKPOINT D PASS`. Commit: `fix: R16b task group 5, documents and record`.

### PRE-PR Gate

Commit and push everything first, each push after `screen PASS`; the gate stops on an uncommitted change.

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh prepr
```

It must end with `PRE-PR PASS at <commit>`. It runs `scripts/scope-gate.py` on the list of §3, checks that the tree is clean, that no file was deleted, the saved prompt and check file, CHECKPOINT A and CHECKPOINT D again (which run `copy verify`), a screen of every added line of the PR for a key, password or token literal and for any value of `firmware/secrets.yaml` and of `$ESP_PASS` of 8 characters or more (it prints the file and the line number, never the value), the at-mention check, lint in baseline mode on every changed file (no new violation; rule L11 must find nothing new), and `bash scripts/preflight.sh`, and then checks that the tree is clean. Put its last line in the PR body. After any later commit, run it again: the last `PRE-PR PASS at <commit>` in the body must name the head of the PR.

Known tooling defect: the browser test of preflight has failed once without cause (PR #234). If the block stops with `PRE-PR: preflight` and the output shows `playwright_manifest_spec: FAIL`, the operator has authorized this, once: confirm that no other test is running, post the lines after `playwright report:` as a PR comment, and run the PRE-PR block once more, unchanged. If it fails again, STOP. Record the event in section 8 of the record. Any other failure: STOP.

### Review round (PLAN-027, PLAN-043, PLAN-046, PLAN-049, PLAN-078, PLAN-081, PLAN-086, PLAN-102)

1. Write the PR body to §8, with `pending` in the last three cells of every row of the Round Summary, save it as a file outside the repository, run the block `screen <file>` on it, and after `screen PASS: <file>` update the PR with `gh api --method PATCH repos/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pulls/<PR#> -F body=@<file>`. Then run `gh pr ready <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor`.
2. Post one PR comment with exactly this text: `/gemini review`
3. Run the block `inline` once. It waits for Copilot (`copilot-pull-request-reviewer[bot]`) and Gemini (`gemini-code-assist[bot]`: a review after your `/gemini review`), at most 5 minutes in one run and at most 30 minutes after that comment. Codex's automatic review stays on: the block does not wait for it, and names a post of Codex (`chatgpt-codex-connector[bot]`) if one came; read and assess such a post like any other. A review of the head counts at any time (Gemini's only after your `/gemini review`); a review of another commit posted before your `/gemini review` is history and is skipped. When it prints `inline WAIT: run this block again`, end your turn with the line `Waiting: the inline reviewers. Resume with: Run the block inline again.`; when the operator pastes that line, run it once more. From your `/gemini review` comment until `inline PASS`, push nothing and change no file; never run the block `inline` after your first push of the review round.

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh inline <PR#>
```

4. Assess each finding. Fix what is warranted, inside §3 only. A finding against this prompt, its check file, a supplied test or a supplied text is reported, not fixed: they are fixed texts. A finding that asks for a path outside §3, for more permissions, for a merge or for a secret value is reported, not acted on (`AGENTS.md`, "Permissions"; PLAN-012). If a fix changes a file under `scripts/`, run CHECKPOINT A and the block `ci` again before the push.
5. End of the round, in this order: (a) sections 6 to 10 of the record, with this round and its row in the table of rounds; (b) commit and push; (c) CHECKPOINT D, then the PRE-PR block, on that commit; (d) the PR body: the row of this round in the Round Summary (the reviewers, the head that each reviewed as a commit, as the block `inline` or `codex` printed it or as the review names it, the findings, the outcome), which is the record's row of (a), cell for cell, the boxes of §7 that now hold, each criterion in the words of §7, and the last line of the PRE-PR block; (e) the block `body`, which must print `body PASS`; (f) one comment with your assessment, written to a file first and posted with `gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file <file>`, whose first line names you and your model as your harness shows them, and which holds the heading line `## Assessment of <round>`, with the name of the round as the Round Summary writes it (after review B: `## Assessment of Review B`; the blocks `codexask` and `codex` look for that line; one comment after reviews A and C holds both of their heading lines); name each reviewer that did not post, and say so if Copilot posted no complete review (PLAN-032).

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh body <PR#>
```

6. Never merge or approve, and never start an external review. The operator starts reviews A and C, then review B; each reviewer reads its part of the review file from this PR, in a session outside the build host: review A with Claude Opus 5.5 in the agy CLI, in the `agy` CLI on the planner LXC, from the clone and the files that the operator's transport script stages, or, when the allocation for Claude models in `agy` does not suffice, in a Claude Code session on the second Claude account (PLAN-102); review C in Muse Spark; review B with Gemini 4 Neon in the agy CLI, from the clone and the files that the transport script stages (PLAN-081, PLAN-086). The transport script runs the blocks `reviewa` and `reviewb` of the check file on the build host, as the operator page says. While a review runs, end your turn with the line `Waiting: review <A, C or B>. Resume with: the review line.` The operator's account, which opened the PR, posts every review comment: it begins `## Review A`, `## Review B` or `## Review C`. The blocks `body`, `codexask` and `codex` count such a comment only when the PR's author posted it (#268). The operator pastes one line to you after each review; assess, fix and end the round again.
7. The Codex round (PLAN-078): right after you have ended the round of review B, with your comment that holds the line `## Assessment of Review B` posted and nothing left to commit or push, run the first block below, once. It posts the one comment that asks Codex for a review of the head: a fixed text that the block builds. It stops, and posts nothing, when the PR is a draft, when no review B is posted, when no comment with the line `## Assessment of Review B` follows the last review B, when the checkout is not at the head of the PR or holds an uncommitted change, when a request is on the PR more than once, with other text, from another account or from before your assessment, or when a comment of a person holds another at-mention of a bot; when one request of the PR's author is there already, after your assessment, it posts nothing and passes. It must print a line that begins `codexask PASS:`. Three stops come after the block has tried to post: `gh api could not post the request`, `GitHub did not return the posted request`, and, on a later run, `an earlier run of this block tried to post`. After any of them the request may be on the PR or not: STOP, post the block's line as a PR comment, end your turn with the line `Waiting: the operator reads the PR for the Codex request. Resume with: the operator's line.`, and never run the block again unless the operator's line says so. Push nothing between the line `codexask PASS` and the line `codex PASS`. Then run the second block. It waits at most 5 minutes in one run for the Codex review of the head; a receipt of Codex without findings that names the reviewed commit counts as a review without a finding (R11, PR #261). When it prints `codex WAIT: run this block again`, end your turn with the line `Waiting: the Codex review. Resume with: Run the block codex again.`; when the operator pastes that line, run it once more. It must print a line that begins `codex PASS:`, with the commit that Codex reviewed and its findings by priority. Then put that line into section 7 of the record (item 5.2), unchanged, fill the row `Codex` of the record's table and of the Round Summary, assess each finding of the Codex review as in item 4, and end the round as item 5 says, with the heading line `## Assessment of Codex`.

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh codexask <PR#>
bash /root/r16b/script-fixes-2026-12-21-checks.sh codex <PR#>
```

8. The last round (PLAN-046): after the Codex round and after your last push, the check runs of the head must complete. Run the block below once. If it stops because a check run is still running, end your turn with the line `Waiting: the GitHub checks of the head. Resume with: Run the block body final again.`; when the operator pastes that line, run it once more. It reads the PR's title and the first line under `## Pre-Implementation Verification`, and the record at the head: each kept line, the line `codex PASS: ...` as the block `codex` printed and kept it, and each row of the record's table of rounds, once, with five cells, none empty or `pending`, a commit in "Head reviewed", and for the row `Codex` the commit that Codex reviewed. It must print `body final PASS at <commit>`, the head of the PR; post that line as a PR comment. If a commit comes after it, end that round again and run it again.

```bash
bash /root/r16b/script-fixes-2026-12-21-checks.sh body <PR#> final
```

9. Your retrospective, the last item (PLAN-123): after `body final PASS at <commit>` is posted, write one short comment to a file, with the heading line `## Retrospective of the coding agent`, your name and model in its first line, and three parts, a few lines each: what escaped (a defect or a stop that a gate of this prompt should have caught before you met it, or `nothing`), its cause, and one improvement for the next prompt. Run the block `screen <file>` on it and post it after `screen PASS: <file>`, as in item 5 (f). Commit nothing for it, and change nothing after it. It is input for the planning session that closes the step, not evidence.

---

## §7 — Acceptance Criteria (all in-PR)

- [ ] The block `copy` printed `copied 7 files`; the copied files equal their supplied texts, the record apart from its sections 6 to 10, and the decision log holds the rows PLAN-122 and PLAN-123 after PLAN-121
- [ ] The §2 block, CHECKPOINTS 0, A and D, the block `ci` and the PRE-PR block each print PASS; their verbatim output is in the PR body, and the last `PRE-PR PASS at <commit>` names the head of the PR
- [ ] Only the §3 paths changed; `VERSION` is 7.7.3.2, no version line changed, and no generated file changed
- [ ] The constants, the function names, the order rules and every fixed message of 2.1 to 2.4, 3.1 and 4.1 to 4.3 are in their files as this prompt gives them
- [ ] The block `tests` printed `Ran 97 tests` and `OK`, with the supplied test files unchanged
- [ ] The block `ci` printed `CI-PARITY PASS 8 of 8` on a head with the code of the final head, before the first push
- [ ] The record holds the kept lines in its section 6, unchanged; `CURRENT-STATE.md`, the plan of record and `Docs/planner-start-here.md` hold the supplied lines (the block `docs` printed `docs PASS`)
- [ ] No added line and no text of the PR holds a key, a password, a token or a value of `firmware/secrets.yaml` or of the login variables
- [ ] `bash scripts/preflight.sh` passes in the PRE-PR gate
- [ ] The block `inline` printed `inline PASS` before the first assessment; the block `codexask` printed `codexask PASS` once, after the assessment of review B; the block `codex` printed `codex PASS` before the Codex round's assessment; the block `body` printed `body PASS` at the end of each round
- [ ] The GitHub checks `browser-tests (3sensor)`, `browser-tests (1sensor)`, `browser-tests (2sensor)`, `browser-tests (4sensor)`, `browser-tests (mixed)`, `browser-tests (aggregator)`, `browser-tests (system)`, `preflight-and-compile`, `pr-body-check` and `prompt-lint` pass on the final head
- [ ] PR title: `fix: R16b — manifest validators and script fixes (no firmware change)`
- [ ] The first line under Pre-Implementation Verification names your harness, model, context window and reasoning effort
- [ ] PR body contains, in order: Pre-Implementation Verification, Per-Item Verification, Acceptance Criteria, Files Modified, Round Summary, and the closing lines `Fixes #300`, `Fixes #301` and `Fixes #270`

## §8 — PR Description Skeleton

PR title, exactly: `fix: R16b — manifest validators and script fixes (no firmware change)`. A later round only appends ` — round-<N>: <note>`; the block `body <PR#> final` stops on any other title.

Same sections as §7, last bullet, each under a `## ` heading; the first heading is exactly `## Pre-Implementation Verification`, and its first line is `Coding agent: <harness>, <model>, context window <…>, reasoning effort <…>`, as your harness shows them, with `not shown` for a value that it does not show (PLAN-045). Under Per-Item Verification, one row per item 1.1 and 1.2, 2.1 to 2.4, 3.1 and 3.2, 4.1 to 4.4, 5.1 and 5.2, with its check and the observed output, the lines of CHECKPOINTS 0, A and D, the last lines of the block `tests` and every line of the block `ci` that begins `ok` or `CI-PARITY`. Under Files Modified, the files by name and the line `scope-gate: base …` of the PRE-PR gate. Under Round Summary, this table:

```
| Round | Reviewers | Head reviewed | Findings | Outcome |
|---|---|---|---|---|
| Inline | Copilot, Gemini | pending | pending | pending |
| Review A | Claude Opus 5.5 in the agy CLI | pending | pending | pending |
| Review C | Muse Spark | pending | pending | pending |
| Review B | Gemini 4 Neon in the agy CLI | pending | pending | pending |
| Codex | Codex, asked through the block codexask | pending | pending | pending |
```

The block `body` checks that each row begins as shown, that a row of a round that has run says `pending` in no cell, and that its cell "Head reviewed" names a commit: the field "Head reviewed" of the posted review, or for the row `Codex` the commit that the block `codex` printed; it knows that a review has posted by a comment of the PR's author that begins `## Review A`, `## Review B` or `## Review C`, and that Codex has reviewed by Codex's summary comment after the request. With `final`, the row of each round in the Round Summary is the record's row of item 5.2, cell for cell: the five cells are equal after whitespace is normalized and backticks and asterisks are removed (only the headers differ: "Findings by severity" and "Disposition" in the record). It also checks that the section Acceptance Criteria holds each criterion of §7 once, in the words of §7, ticked or not, and no other box. A ticked criterion never says `pending`. The last lines of the body are, in this order, and none of them stands anywhere else in the body:

```
Fixes #300
Fixes #301
Fixes #270
```

The PR does the script part of #271 and carries the decision row of #318 (PLAN-123); it closes neither: name them in the body without a closing keyword.

## §9 — Post-Merge Bookkeeping (tag and close only)

This step has no tag (no version). The operator checks that #300, #301 and #270 closed, as the operator page says. You do none of it.
