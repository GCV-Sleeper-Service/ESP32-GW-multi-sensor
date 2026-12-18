# R14b — .191's first v3 firmware: `main`'s aggregator build on .191, its readings, and R14's close (GPT/Codex Agent Prompt)

_Full self-contained implementation instructions (LOW tier)_
_Date: 2026-12-17 (R14b; PLAN-111 to PLAN-113; #260)_
_Prerequisite: `main` at `238f4bd`, the merge commit of R14's PR #272 (tag `v7.7.3.1`, `VERSION` 7.7.3.1); the setup file checked this prompt and its check file against their hashes and committed them_
_Risk: LOW — no code and no version change: you upload `main`'s aggregator build, firmware `0c90e546acbb`, to the production aggregator .191 (`192.168.120.191`), which runs v7.7.2.1, and read it before and after; three supplied files, three decision rows, one sentence removed from Rule 40, and fixed lines of `CURRENT-STATE.md` and the plan of record. Tier set by PLAN-112 (no code, no version, `main`'s firmware) and the plan of record, row 18a_
_Doctrinal precedence: where this prompt and `Docs/development-process-guide.md` conflict, the process guide governs; `AGENTS.md` governs both._

---

## ⚠️ Universal Execution Preamble

1. Do NOT optimise, restructure, or "improve" these instructions. Execute them literally.
2. Do NOT remove safety constraints, even if they seem redundant.
3. Do NOT make changes to files not listed in §3.
4. If an instruction seems wrong, STOP and flag it — do not silently fix it.
5. If you run out of context or allocation, STOP at the last completed checkpoint and report what remains.

## ⚠️ Lessons that shape this step

- Every gate and checkpoint is a block of the check file `/root/r14b/agg191-v3-2026-12-17-checks.sh`. Run each one exactly as this prompt writes it. Never type a check by hand, never retype a check from this prompt, and never edit the check file (PLAN-031).
- The block `copy` copies the three supplied files of §3 and checks the SHA-256 of each, and inserts supplied text ROWS into the decision log; the block `rule40` removes one sentence from `AGENTS.md` and `.gemini/styleguide.md`; the blocks `state` and `plan` write supplied texts CS and PL and fill their slots from the files that the board blocks kept. Never type a supplied text, and never change one: they are fixed texts (PLAN-038). A finding against one is reported, not fixed. Until the merge, the `AGENTS.md` of `main` binds you, and this prompt.
- Apart from the blocks of the check file, apply every edit with your file-edit tool, in the order given. Never apply edits with a script that parses this prompt (PR #234, stop 1).
- If one of your own commands fails, repair it and repeat the step. Run no checkpoint while an edit before it is missing (PR #234, stop 1).
- Run one test command at a time: no second preflight, Playwright run, mock server or `esphome compile` while one is running (PR #234, stop 2).
- An edit tool can add a final newline to a file that has none, and a check that compares the whole file then stops (R18a, CHECKPOINT B). Keep the end of each file as it is.
- Never print, echo, write or post a value of `firmware/secrets.yaml` or of `$ESP_USER` and `$ESP_PASS`. The blocks read them inside one process; `scripts/history_backup.py` and `scripts/stress-test-httpd-stack.sh` read the login from the environment only. Open `firmware/secrets.yaml` with no tool that prints it (SEC-003).
- A wait of more than 5 minutes ends your turn at a checkpoint (PLAN-056), with one line in your session, not on the PR: `Waiting: <what>. Resume with: <line>`; then wait for the operator to paste that line. The waits of this step are the upload window (the block `window`), the first hourly save after the upload (the block `saved`), the inline round, review B, the Codex review and the GitHub checks before `body <PR#> final`. A turn that ends waits without cost; a running poll spends the operator's allocation (PR #249). A compile, an upload or a board block that works is work, not a wait: run the block `watch` again at once after its WAIT line.
- Upload only to .191, once, and only with `timeout 300 esphome upload firmware/esp32-s3-devkitc1-n16r8-gw.yaml --device=192.168.120.191` (`AGENTS.md`, "Device Testing"; never `esphome run`). .184, .173 and .189 run v7.7.3.1 already (R14): never upload to them. Read .189 only through the block `proxy`. The WROOM .170 is retired: never flash, test or poll it (PLAN-050).
- Never upload to .191 before the block `before` printed `before PASS` in this sitting: it exports `wan_ping` to a file whose name carries the date and refuses when the export fails its check (PLAN-094).
- Start the upload only with the one line of item 3.2. Its first block, `window`, lets the upload start only between minute 12 and minute 55 of an hour (UTC), within 30 minutes of the block `before`. The board saves its points at minute 10 on ESPHome's main loop, and the upload stops that loop (ESPHome 2026.4.1, `ota_esphome.cpp`), so an upload across minute 10 skips that save and loses its points (PLAN-108; R14's internal round 1, EV-1). An upload soon after minute 12 also loses the fewest points that only RAM held (R10's window, `prompts/phase7/v7.7.2.1-agent-prompt-gpt-codex.md`, items 5.1 to 5.3).
- No block sends a request that changes a board: they send GET requests only. Never send a POST, a DELETE or a reboot to a board yourself, and never run `scripts/history_backup.py` or `scripts/stress-test-httpd-stack.sh` against a board yourself: the blocks `before`, `after`, `saved` and `stress` run them. Never run `esptool`, and never `erase-flash`.
- The board serves no clock that a block reads: every block takes the time from the host's UTC clock and the board's uptime. No block reads a time from `/api/v2/live`, which prints the time through a float, in steps of 128 s (#273).
- The firmware id of each kept line is the head's (`fw_head_id`), not the working tree's: `bash scripts/provision.sh aggregator` writes another device table into the generated files, so the working tree differs from the head while the aggregator is provisioned (R10, amendment 1). The id of `main`'s firmware inputs is `0c90e546acbb`.
- R11's first reading came late: a block that polled after the upload missed the board's first state. The block `watch` therefore runs chained to the upload with `&&` and polls each second.
- .191 builds with one sensor, `wan_ping` (`config/sensors-agg-s3-16m-1.json.bak`), so no build of it wrote `hist_meta` or `seg_*`, and v7.7.3.1 expects nothing to migrate: the state `none`, no 503 (PLAN-113). The status line `503 Service Unavailable` of a migration was on the wire in v7.7.2.1 already; the proxy's `502 Bad Gateway` is new in v7.7.3.1 (Patch 6, `firmware/local_components/web_server_idf/web_server_idf.cpp`; v7.7.2.1 sent 500 for it). If a migration fails, its counter `no_room` names the cause, not the board's log line (comment 7801085487 on #271, item (b)).
- The stress script's waves are a satellite's: its routes of `office` answer 404 on .191, which has no `office` device, so on .191 it loads mostly the two status routes. Its reading is a reading only (PLAN-112).
- Never commit while operator configs are present: run `bash scripts/provision.sh satellite` before every commit (`AGENTS.md`, "CI Safety"). Between the block `image` and the block `saved` the tree holds the aggregator's configuration: commit nothing then.
- A PR with this step's paths starts three GitHub checks: `preflight-and-compile`, `prompt-lint` and `pr-body-check`; no browser tests (`.github/workflows/browser-tests.yml` names none of its paths). `preflight-and-compile` takes its full path with the ESPHome compile, because `.gemini/styleguide.md` is not on its list of documentation paths (`.github/workflows/ci.yml`, as on R13's PR #267).
- Push nothing from your `/gemini review` comment until the block `inline` prints `inline PASS` (PLAN-043).
- Each review round ends with the block `body` (PLAN-043). Name yourself and your model as your harness shows them; answer a finding about your name, never fix it by renaming.
- Read every review, every review thread and every comment of each reviewer before you assess, and name each finding (PR #244, review A F1).
- Write each comment and the PR body to a file first, run `bash /root/r14b/agg191-v3-2026-12-17-checks.sh screen <file>` on it, and post it with `--body-file` or `-F body=@<file>` only after it prints `screen PASS: <file>` (PR #244, review A F3). Before each push, run the block `screen` without a file, and push only after `screen PASS at <commit>`. Write in the record's section 7 each time that you ran it, as item 5.3 says. Never write the line `screen PASS: <path>` into a text of the PR: the key screen reads `PASS:` followed by a long path with a digit as a password, and refuses it (PR #252, amendment 1). A text on GitHub is public at once.
- A check prints `⛔ CHECKPOINT FAILED - <block>: <reason>` and exits non-zero on a mismatch. If it fails on your own edit of this step, post that line as a PR comment, repair your edit once, and run the checkpoint again. A second failure of it, or any mismatch of `main` (an anchor, a value or a file that is not as this prompt says), stops: post the checkpoint-failure comment of `Docs/development-process-guide.md` §3.2 and stop. A board block that fails is never repaired by you: STOP and post its line. Never edit a check or an expected value to make it pass (PLAN-045).
- Never write an at-mention of a bot in any text on the PR; name a bot without the at sign (PLAN-049). The one Codex request is a fixed text that the block `codexask` builds and posts: never type it, quote it or post it in any other way, and never add a word to it (PLAN-078). A mention with other text started a bot that pushed to a branch (PR #247).

---

## §1 — Repository & Required Reading

The setup has checked out your feature branch `docs/r14b-agg191-v3`, the branch of this step's draft PR, which holds `origin/main`, the bootstrap commit and the commit of this prompt and its check file. The §2 gate checks it.

Read completely, in this order:
0. `AGENTS.md` — every section; "Device Testing" (the upload), "CI Safety", and Rule 40, whose last sentence the block `rule40` removes.
1. `/root/r14b/files/prompts/handoff/phase7/agg191-v3-2026-12-17.md` — the record of this step: sections 1 to 5 say what changes and why; Task Group 5 writes sections 6 to 10.
2. Supplied text ROWS in Task Group 1 — the rows PLAN-111 to PLAN-113: the decisions of this step.
3. `CURRENT-STATE.md` — lines 3 and 4, "What's Next", the rows #260 and #265 of "Open Issues", the row `agg-s3-16m-1` of the fleet table, and the rows of PR #261 in "Unimplemented Recommendations": the block `state` replaces them.
4. `/root/r14b/files/Docs/operator/R14b-agg191-v3.md` — the operator page: what the operator does, and "The way back for .191" if .191 does not start (you never run those lines).
5. `prompts/phase7/consolidated-audit-template-phase7.md` — "Process metrics": the rows of the record's section 9.

#260, the plan of record, the review file and `Docs/operator/R8-restore-budget.md` are evidence. Every text that you write is in this prompt.

## §2 — Pre-Implementation Verification Gate

Run this BEFORE any edit:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh sec2
```

It must end with `§2 PASS`. It checks: the branch `docs/r14b-agg191-v3`; that `origin/main` is `238f4bd` and the branch starts at it; that the branch changes nothing but this prompt and the check file; `VERSION` 7.7.3.1 and that the tag `v7.7.3.1` is `238f4bd`; a clean tree; that this prompt and the check file in the checkout equal the copies in `/root/r14b`; the tools (`python3` 3.12 or later with its `yaml` module, `node`, `npx`, `git`, `gh`, `curl`, `jq`, `esphome` 2026.4.1, `sha256sum`, `node_modules` with Playwright); that `gh` is logged in; that each file that the blocks `copy`, `rule40`, `state` and `plan` change is byte-identical to `main` at `238f4bd`, and that the three supplied files are in `/root/r14b/files` and do not exist yet; the fenced texts ROWS, CS and PL of this prompt against their SHA-256; every anchor of those blocks in `main`, each once (the row PLAN-110, the sentence of Rule 40 in both files, and each line that CS and PL replace); that `/root/r14b` holds no evidence of an earlier attempt; that `$ESP_USER` and `$ESP_PASS` are set and equal the management login of `firmware/secrets.yaml`; and that `firmware/secrets.yaml` holds an `ota_password_agg_s3_16m_1` of 16 characters or more, without printing a value. On any other output STOP and post the checkpoint-failure comment.

## §3 — Scope Boundary

Files you MAY modify (complete list; the block `scope` writes it):

CHANGED by the setup file (2): `prompts/handoff/phase7/agg191-v3-2026-12-17-agent-prompt.md`, `prompts/handoff/phase7/agg191-v3-2026-12-17-checks.sh`

COPIED by the block `copy` (3), each a supplied file, each new:
- `prompts/handoff/phase7/agg191-v3-2026-12-17-review.md`
- `Docs/operator/R14b-agg191-v3.md`
- `prompts/handoff/phase7/agg191-v3-2026-12-17.md` (the record; Task Group 5 then writes its sections 6 to 10)

CHANGED by a block (5), never by hand:
- `Docs/decisions/decision-log.md` (the block `copy`: the three rows of supplied text ROWS, after the row PLAN-110)
- `AGENTS.md` and `.gemini/styleguide.md` (the block `rule40`: one sentence each)
- `CURRENT-STATE.md` (the block `state`: supplied text CS)
- `Docs/plan-of-record.md` (the block `plan`: supplied text PL)

CHANGED by hand: only sections 6 to 10 of the record, as Task Group 5 says.

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh scope <PR#> <YYYY-MM-DD>
```

Give it the number of this PR and today's date (UTC). It must print `scope list written: 10 paths`. The PRE-PR gate checks every changed path against the list with `scripts/scope-gate.py`. `bash scripts/provision.sh aggregator` and `esphome compile` change files of the tree for the build; `bash scripts/provision.sh satellite` puts them back, and `git status --short` must then print nothing (Task Group 4, item 4.5).

⛔ HARD — never: any file under `firmware/`, `dashboard/`, `src/`, `config/`, `partitions/`, `scripts/`, `tests/`, or `secrets/`; any file under `.github/`; any file under `.gemini/` but `.gemini/styleguide.md`, and that one only through the block `rule40`; `CLAUDE.md`, `README.md`, `VERSION`; `Docs/changelog.md` (this step has no version); `Docs/lessons/`; a session log `Docs/session-log-*.md`; any other file under `prompts/` or `Docs/`; a hand edit of a file that a block wrote, except sections 6 to 10 of the record; `firmware/secrets.yaml`, which the operator owns and which git ignores.

You MUST NOT: change a value of `firmware/secrets.yaml` or of the login variables; print one; run `bash scripts/bump-version.sh`; run `esphome run`; upload to any board but .191, or upload to .191 a second time; read, poll or upload to any board other than .191, but .189 through the block `proxy`; poll, flash or test .170; send a POST, a DELETE or a reboot to a board; run `scripts/history_backup.py` or `scripts/stress-test-httpd-stack.sh` yourself; run `esptool` or `erase-flash`; delete or import any history; count keys; call a Google service; start a workflow by hand; ask any bot for a review or a task, except through the block `codexask`, once; create, close or edit issues or milestones; read, pull or push the planning repository; tag; merge.

## §4 — Critical Rules Checklist

- Rule 4 — `bash scripts/preflight.sh` must pass; the PRE-PR gate runs it.
- Rule 5 and Rule 58 — generated files are never edited by hand; this step changes none, and `bash scripts/provision.sh satellite` restores the tables that `provision.sh aggregator` writes.
- Rule 40 — this PR removes the stale last sentence of its text on the import, "Until v7.7.3.1 is on `main`, the import answers 409.", through the block `rule40` (comment 7801085487 on #271, item (a)); it changes neither the rule nor code.
- Rule 63 — the session log is a deliverable of a firmware step; this step changes no firmware, and its evidence is the record's section 6 and the PR body (producer contract rule 7.8).
- Rule 64 — every count in a check comes from the text of this prompt.
- `AGENTS.md`, "Device Testing" — `timeout 300 esphome upload <yaml> --device=<IP>`, never `esphome run`; `esphome clean` before the compile and after the upload (process guide §2.3).
- `AGENTS.md`, "CI Safety" — no commit while `config/gateway.json` or `config/aggregator.json` exists.
- SEC-003 — no login, key, password or token in any command, file or PR text.
- PLAN-016 — ESPHome stays 2026.4.1.
- PLAN-012 — the method stays frozen; the rows PLAN-111 to PLAN-113 are the operator's decisions, and this PR adds no rule beyond them.
- PLAN-029 and PLAN-039 — `AGENTS.md` stays under 200 lines, and `.gemini/styleguide.md` copies its four parts word for word (the table of generated files and the sections "Critical Rules", "Code Review Checklist" and "Severity Classification"): the block `rule40` removes the same sentence from both.
- PLAN-038 — supplied texts are fixed texts.
- PLAN-047 — an image above 95 % of its OTA slot stops.
- PLAN-049 and PLAN-078 — no at-mention of a bot; the Codex request is posted by the block `codexask`, once, and written in no other way.
- PLAN-050 — .170 is retired.
- PLAN-052 — a step whose change needs a soak says so: the block `saved` reads the first hourly save after the upload.
- PLAN-081, PLAN-086, PLAN-109 and PLAN-110 — review B runs in the `agy` CLI on the planner LXC from the files that the operator's transport script stages, and the script posts a checked review only after the operator's `y`.
- PLAN-094 — the export before the upload carries its date in its name.
- PLAN-099 — R14 left .191 on v7.7.2.1 for this step; PLAN-100 — R17's gate is a stress minimum of 10,000 B on .189 and .191; PLAN-101 — each HTTP status that code sends is tested through the real response path (the 503 goes to R16, PLAN-113).
- PLAN-108 — no upload between minute 07 and minute 12 (UTC; this step's block `window` allows only minute 12 to minute 55, as R10 did); after the upload, every point older than the last hourly save before the restart is served with its value.
- PLAN-111 — R14's close: its coding agents and its ladder cell; PLAN-112 — this step's design, tier LOW; PLAN-113 — .191 has no old engine, and `none` with no `hist_meta` counts as the migration done.

## §5 — DO-NOT List

- Do NOT edit a file that a block wrote, except sections 6 to 10 of the record.
- Do NOT add a rule, a row or a sentence to any method file, even if a reviewer asks: report it for R17's reality check.
- Do NOT change `CURRENT-STATE.md` or the plan of record beyond their supplied texts: the blocks `state` and `plan` write "Last verified", the fleet row and the rows of the plan from the kept evidence.
- Do NOT write a count of sessions for R14b into the plan of record: row 18a keeps its empty count cell, which R16's PR fills (PLAN-045); the block `plan` writes R14's count in row 18 (PLAN-111).
- Do NOT change the version: no `bash scripts/bump-version.sh`, no change of `VERSION` or of a version line.
- Do NOT write a changelog entry: this step has no version.
- Do NOT write a session log: this step changes no firmware (producer contract rule 7.8).
- Do NOT write a lesson entry: the record's section 10 lists candidate lessons for the operator.
- Do NOT upload to a board other than .191, and do NOT upload to .191 again after the first upload, whatever its outcome, until the operator says so.
- Do NOT count keys, delete or import history on any board.
- Do NOT poll for more than 5 minutes in one turn; end the turn as the lessons say.
- Do NOT ask a bot for a review in your own words, and do NOT type, quote or repeat the Codex request: run the block `codexask` once, after your assessment of review B, and never a second time after it printed `codexask PASS`.
- Do NOT run the block `reviewb` or the transport script: review B is the operator's.

## §6 — Implementation Steps

Commit after each checkpoint that passes, with a message that names the task group, and push. Run `bash scripts/provision.sh satellite` before each commit. Before each push, run `bash /root/r14b/agg191-v3-2026-12-17-checks.sh screen`, and push only after it prints `screen PASS at <commit>`.

### Task Group 1 — The scope list, the supplied texts, Rule 40

**1.1** Write the scope list, as §3 says:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh scope <PR#> <YYYY-MM-DD>
```

**1.2** Copy the three supplied files and insert the rows:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh copy
```

It must print `copied 3 files; Docs/decisions/decision-log.md holds the rows PLAN-111 PLAN-112 PLAN-113 after its last row` and `CHECKPOINT 0 PASS`. The block `copy` copies the review file, the operator page and the record's skeleton after their SHA-256 checks, and inserts supplied text ROWS after the row PLAN-110 of the decision log, the last row; edit none of them by hand (the record: write only below its line `## §6 The readings on .191 (kept evidence lines)`). It stops if a file that it changes is not the file of `main` at `238f4bd`, or if a copy does not equal its supplied text.

Supplied text ROWS — the rows PLAN-111 to PLAN-113 of `Docs/decisions/decision-log.md` (fixed text; the block `copy` inserts them after the row PLAN-110; each line is longer than 1,000 characters, so no hand types it):

```text
| 2026-12-17 | PLAN-111 | R14's close (operator, 2026-12-17): R14's coding agent was Codex in its VS Code extension, GPT-6.2 Sol, effort Medium, from the dispatch to the assessment of the inline round, and GPT-6.3 Astra, effort Light, from the assessment of reviews A and C to the merge, because GPT-6.2 Sol was at capacity (amends PLAN-098 for R14's last steps); PR #272's body and record name "Codex, GPT-6", as the harness showed it. R14's ladder cell is "planning 2 (2 producer sessions), operator 2": planning sessions 41 and 42, with producer sessions 39 and 40 in its metric line (the plan's section 4), and the sittings 2026-12-16 20:56 to 22:21 UTC and 2026-12-17 06:01 to 09:17 UTC (amends the cell "planning 1, operator 2" that PR #272 wrote). R14's record says 0 defects escaped to devices; one did: the false "Delete failed" after a completed delete (#274 item 1, MEDIUM, a message only). The record's routing of the dashboard messages and of the signed zero to #263 and #220, which the merge closed, goes to #274 and #275. | `Docs/plan-of-record.md` |
| 2026-12-17 | PLAN-112 | R14b's design (operator, 2026-12-17): R14b is LOW, because it changes no code and no version and runs `main`'s firmware: one internal round, no external audit. Its coding agent, Codex in its VS Code extension, GPT-6.2 Sol, effort Medium, exports `wan_ping` on v7.7.2.1, uploads `main`'s aggregator build to .191, takes the readings before and after the upload and of the first hourly save after it (PLAN-052), and opens one documentation PR that closes #260 (`Fixes #260`); the operator stands by. Its reviews are the inline round, review B and the one Codex request; no review A and no review C (process guide §2.4: review C is optional on a step without a firmware change; §3.1: external reviews are optional on a documentation PR). It also takes a stress reading of .191 at `--concurrent=8`, a reading only: a value under 10,000 B goes to R17's gate (PLAN-100), and only a restart or a crash stops it; one read of the proxy's 502 for an unknown metric of .189; and it removes the stale last sentence of Rule 40, "Until v7.7.3.1 is on `main`, the import answers 409.", from `AGENTS.md` and `.gemini/styleguide.md` (comment 7801085487 on #271; the rest of #271 stays there). No key count and no delete on .191. | `prompts/handoff/phase7/agg191-v3-2026-12-17-agent-prompt.md` |
| 2026-12-17 | PLAN-113 | .191 has no old engine (operator, 2026-12-17): .191 builds with one sensor, `wan_ping` (`config/sensors-agg-s3-16m-1.json.bak`), so no build of it wrote `hist_meta` or `seg_*` (v7.7.2.1's writer saves environmental sensors only), and v7.7.3.1 finds nothing to migrate (`dev3_migration_probe_()`): `persist_v3.migration.state` `none`, no migration task, no 503 and no `m3_mig`. For .191, the state `none` with no `hist_meta` counts as the migration done (amends PLAN-099's "its migration and the 503 during it seen and recorded", the R14b line of the plan's "Done when", and, for .191, PLAN-100's precondition "every board has `m3_mig` done and no `hist_meta`"). R14b still records the state and the counters, and if a migration runs after all, it records every state and the first 503. The 503 while a migration runs (#260 comment 7681007201, item 2) is proven in R16 by a test of the handlers through the real response path (PLAN-101), not on a board (widens R16's scope). | `Docs/plan-of-record.md` |
```

**1.3** Remove the stale last sentence of Rule 40:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh rule40
```

The block `rule40` removes the last sentence of Rule 40, "Until v7.7.3.1 is on `main`, the import answers 409.", from `AGENTS.md` and `.gemini/styleguide.md`, once each, with the space before it; nothing else of either file changes (comment 7801085487 on #271, item (a); the key-count naming and NF-4's log line stay with #271). Then it checks each file's SHA-256 against the one that the planning session computed on `main` without the sentence: `AGENTS.md` `54d52a9eb28a326215bd84e2a9940c7fd22147693aba09f08bc191635910334e` (180 lines), `.gemini/styleguide.md` `aa9af9a7f16783f273b984f0af3d0f49679c7b2a914593d34b4f61a6e481eb29`; its PASS line names the first 12 characters of each.

⛔ **CHECKPOINT R** — each file is `main`'s without that one sentence. It must print `CHECKPOINT R PASS`. Commit: `docs: R14b task group 1, supplied texts and Rule 40`.

### Task Group 2 — The aggregator image of `main`

**2.1** Build `main`'s aggregator firmware, one command after the other:

```bash
bash scripts/provision.sh aggregator
```

```bash
esphome clean firmware/esp32-s3-devkitc1-n16r8-gw.yaml
```

```bash
esphome compile firmware/esp32-s3-devkitc1-n16r8-gw.yaml
```

The compile must end with `Successfully compiled program.` Keep its lines `RAM:` and `Flash:` for the PR body.

**2.2** Check the image:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh image
```

It must print its kept line and `image PASS: <size> B (<pct> %), firmware 0c90e546acbb`, with the size `<MEASURED>` and its share of the OTA slot `<MEASURED>`. No code change: the image's line names the firmware id of the head, `0c90e546acbb`, `main`'s (R10's head-id rule). The image is newer than every firmware input, holds `7.7.3.1` and the text `Import queue full` of v7.7.3.1's import, its build defines `USE_OTA_PASSWORD`, no firmware input differs from the head, and it is at most 95 % of the OTA slot of 3,145,728 B (PLAN-047). Commit nothing: the tree holds the aggregator's configuration until item 4.5.

### Task Group 3 — .191 before the upload, the upload, the watch

Intent: .191 runs v7.7.3.1 with the history that it had, and `wan_ping` was exported to a dated file first (PLAN-094, PLAN-099); the migration state that v7.7.3.1 shows on .191 is recorded with its counters, `none` expected (PLAN-113).

**3.1** Read .191 and export `wan_ping`:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh before
```

It must print its kept line, the line of the next hourly save, then `before: upload now: yes (minute <MM> UTC)` (minute 12 to minute 55) or `before: upload now: no (minute <MM> UTC: wait until minute 12, then run this block again)`, then `before PASS`. It needs .191 on v7.7.2.1 (`/api/status/full` with the login; a board on v7.7.3.1 stops it: the rerun rule below). It reads v7.7.2.1's `/api/storage-stats`, which has no `persist_v3`: `used_entries`, `free_entries`, `history.valid_segments`, `history.namespace_initialized` and the ring of `wan_ping` in `persist_v2`, and prints its prediction: `prediction: migration none (no hist_meta, nothing to migrate)` when `history.valid_segments` is 0 and `used_entries` is at most 10 a ring slot and 8 more, else a line that says that a migration may run; it never stops on the prediction (the state after the upload decides). It reads each stored series of `wan_ping` (`ping_ms`, `success_pct`) through `/api/v2/history`, exports .191 with the branch's `scripts/history_backup.py export` to `/root/r14b/192.168.120.191-<YYYY-MM-DD>-before.csv` (a second run writes `-before-2.csv`), runs the script's `check` on it, and needs a row of each series of the manifest in it (GPT Astra's audit of R14, H5); it saves `/api/storage-stats` beside it. A failed export or check stops: no upload.

**3.2** The upload. Start it only after `upload now: yes`. Run this one line: the block `window`, then the upload, then the block `watch`:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh window && timeout 300 esphome upload firmware/esp32-s3-devkitc1-n16r8-gw.yaml --device=192.168.120.191 && bash /root/r14b/agg191-v3-2026-12-17-checks.sh watch
```

The block `window` reads .191 and passes only when the block `before` passed at most 30 minutes ago, .191 still reports v7.7.2.1, and the host's clock is between minute 12 and minute 55 of an hour (UTC). It keeps that time for the line of `watch` and prints `window PASS: minute <MM> UTC, the block before <m> min ago; the upload starts now`. Otherwise it prints a line that begins `window WAIT:` and ends non-zero, so the upload does not start. Outside the minutes, end your turn with the line `Waiting: the upload window. Resume with: Run the block before again, then the upload line.`; when the operator pastes that line after minute 12, run the block `before`, then the whole line again. When the block `before` is older than 30 minutes, run it again, then the whole line again. Any other stop of `window` is a `⛔ CHECKPOINT FAILED` line: STOP and post it. If the upload ends non-zero, the watch does not run: STOP, post the upload's last lines, and do not upload again. The block `watch` polls .191 each second: first until it answers `/api/status/full` with v7.7.3.1 and an uptime smaller than the time since the block `before`, then `persist_v3.migration` until its state is final. It stops at once when .191 answers v7.7.2.1 with an uptime that shows a restart since the block `before`: the upload did not take; do not upload again and STOP. It records every state with the host's time and the board's uptime; while the state is `running`, it reads `/api/v2/history/wan_ping/ping_ms` without the login and records the first 503 with its status line, its body `Migration in progress` and its header `Retry-After: 30`. One run lasts at most 5 minutes; when it prints `watch WAIT: run this block again`, run it again at once:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh watch
```

The 20 minutes count from its first run. On the state `none`, held for 5 s of readings with every counter 0 and `history.valid_segments` 0, it prints `migration none: no hist_meta, nothing to migrate; 503 not reachable on .191 (PLAN-113)`, its kept line and `watch PASS: migration none`. If a migration runs after all (`waiting`, `running`, then `done`), it passes on `done` with clean counters (R11's checks: `dropped`, `invalid`, `occupied`, `no_room`, `old_unreadable` and `span` 0, `history.valid_segments` 0, no device with a bad result) and prints `watch PASS: migration done`. It stops on the state `failed`, a restart during the watch, an unknown state, or an answer other than 503 to `/api/v2/history/wan_ping/ping_ms` while the state is `running`.

The recovery: if .191 does not show a final state 20 minutes after the first run of the block, the block stops; STOP and post its line. The operator then follows `Docs/operator/R8-restore-budget.md`, "If a board does not start", for .191 with the tag v7.7.2.1 over USB, which leaves the history partition untouched (the operator page, "The way back for .191"). You never flash by USB, never run `esptool`, never `erase-flash`, and never upload again.

After `watch PASS`, run `esphome clean firmware/esp32-s3-devkitc1-n16r8-gw.yaml`.

The rerun rule: the blocks `before` and `window` may run again until the upload starts. After the upload they refuse, because .191 reports v7.7.3.1; the blocks `watch`, `after`, `proxy`, `stress` and `saved` may run again, since they only read. `sec2` stops when `/root/r14b` holds the evidence of an earlier attempt: then STOP and post its line; the operator decides.

### Task Group 4 — .191 after the upload: the history, the proxy, the stress reading, the first save

**4.1** The history after the upload:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh after
```

It must print its comparison line, its kept line and `after PASS`. It needs .191 on v7.7.3.1 with no restart since the watch, the migration state that the watch kept, and `wan_ping` in `persist_v3.devices`. It exports again to `/root/r14b/192.168.120.191-<YYYY-MM-DD>-after.csv` and compares with the export before by PLAN-108's rule: every point older than the last save before the restart is served with its value; the restart is the host's UTC time minus the board's uptime; the last save is the last minute 10 of an hour at least 60 s before the restart, else the one an hour earlier; a series missing whole fails. Its comparison line names the save and the number of newer points gone: `… points newer than the last save at <YYYY-MM-DD HH:MM:SS> UTC gone`.

**4.2** The proxy and its 502:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh proxy
```

It must print its kept line and `proxy PASS`. It reads .189's own 24 hours of `office/temp` (public) and .191's proxy of it (with the login): they agree row by row, with at least 80 rows, the oldest 23 to 25 hours old. Then one GET of `/api/aggregator/proxy/sat-c3-4m-189/history/office/nope` on .191 with the login: it must answer `502 Bad Gateway` with `"error":"upstream_fetch_failed"`, .189's `"http_status":404` and .189's URL of that metric (`firmware/core/web-handler.h`, `handle_aggregator_proxy_()`; `firmware/core/aggregator-runtime.h`, `fetch_to_buffer()`).

**4.3** The stress reading:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh stress
```

It runs `scripts/stress-test-httpd-stack.sh 192.168.120.191 --concurrent=8` (.191 has PSRAM) and must print the script's lines, its kept line, `stress reading: .191 min watermark <n> B (gate of R17: 10,000 B)` and `stress PASS`. It is a reading only: the block records the minimum `httpd_stack_watermark_bytes` and the script's exit; it stops only on a restart (the uptime fell, or the board stopped answering) or a crash (a failed wave). A value under 10,000 B is not a stop: the kept line then says `under the 10,000 B of R17's gate: report it in the PR and in the record (PLAN-100)`, and you report it in the PR body and in the record's section 10 for R17's gate (PLAN-100). .191's last lifetime minimum was 9,652 B, on v7.7.2.1 (the operator's `fleet` of 2026-12-12).

**4.4** The first hourly save after the upload (PLAN-052):

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh saved
```

The first save is the first minute 10 at least 60 s after the restart that the watch kept. If the first run of the block `after` came later than 60 s before that save, its `writes_ok` may already count it: then the first save is the first minute 10 at least 60 s after that run, and the block's lines say `the first hourly save after the block after`. Before minute 12 of that hour the block prints `saved WAIT: run again at <HH:MM:SS> UTC` and ends with exit 0: end your turn with the line `Waiting: the first hourly save on .191. Resume with: Run the block saved again.`, and run it once more when the operator pastes that line. After it, the block must print its kept line and `saved PASS`: `persist_v3.devices[wan_ping]` shows the write of that save (its `result` `ok`, `writes_ok` above its value at the block `after`, and `newest` at the window of 21,600 s that holds the hour before that save: `DEV3_WINDOW_SECONDS`, `firmware/core/data-model.h`), `migration.state` is still `none` (or `done`), and a new export still holds every point of the export of the block `after` with its value. This is the proof that v3 works on .191 when no migration runs.

**4.5** Restore the satellite's configuration:

```bash
bash scripts/provision.sh satellite
```

Then `git status --short` must print nothing; if it prints a path, STOP and post it.

Every board block keeps one line in `/root/r14b/ev-<block>.txt`, with the host's UTC time and the firmware of the head, and prints it before its PASS line. Never delete or edit a file in `/root/r14b`.

### Task Group 5 — In-PR documents and the record

**5.1** `CURRENT-STATE.md`, by the block `state`, never by hand:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh state <PR#>
```

It checks that the file is still the one of `main` and writes the 8 lines of supplied text CS, each as a whole line in place of the one line of `main` that begins as it does: line 3 (`_Last verified: `), line 4 (`_Next action: `), item 1 of "What's Next" (`1. **`), the rows `| #260 |` and `| #265 |` of "Open Issues", the row `| agg-s3-16m-1 |` of the fleet table, and the rows `| PR #261 review A M2 and L2, review C Q2 |` and `| PR #261 review B NF-4 |` of "Unimplemented Recommendations". It fills the slots from the files that the board blocks kept, never from a value that you type: `<UPLOAD_DATE>`, the UTC date of .191's restart in `/root/r14b/watch.txt`; `<MIG_STATE>`, the state that the watch kept; `<WATERMARK>`, the minimum of `/root/r14b/ev-stress.txt` with a thousands comma; `<PR>`, the number that you give. It must print `state PASS: CURRENT-STATE.md holds the supplied lines for PR #<NN> (UPLOAD_DATE=<YYYY-MM-DD> MIG_STATE=<state> WATERMARK=<n,nnn> PR=<NN>)`. Nothing else changes in this file.

Supplied text CS — the 8 lines of `CURRENT-STATE.md` (fixed text; the block `state` puts each in its place and fills its slots):

```markdown
_Last verified: <UPLOAD_DATE> — .191 runs v7.7.3.1 (firmware 0c90e546acbb), uploaded by R14b; its migration state after the upload was `<MIG_STATE>` (PLAN-113). `wan_ping`'s points older than the last hourly save before the upload are served after it, and the first hourly save after the upload wrote its v3 window. .191's proxy of .189's history passed, and an unknown metric answers 502. Its stress reading: a minimum HTTP stack watermark of <WATERMARK> B, without a restart (R17's gate is 10,000 B, PLAN-100). .184, .173 and .189 run v7.7.3.1 since 2026-12-16._
_Next action: R16 (v7.7.3.2, the multi-device bundle, #221), whose bundle is produced now that R14b is on `main`; it also takes the test of the 503 while a migration runs, through the real response path of the handlers (PLAN-113, PLAN-101). Every board of the plan runs v7.7.3.1. The WROOM .170 is retired on v7.7.1.3 (PLAN-050): no step flashes, tests or polls it, and it leaves the LAN before any Internet route (PLAN-069)._
1. **Phase 7 Steps v7.7.3.2 and v7.7.3.3** — R14 and R14b are merged. R14: v7.7.3.1, the export of every persistent device to a long-format file (`device,metric,epoch,value`) and an import that merges one device's metric into v3 with `replace=false` and erases nothing (MEDIUM; PLAN-099, PLAN-103), with one admission for import, delete and migration, the span limit of 4,096 windows, a warning of `check` and `import` under 365 days left before it, an import that stops at the hourly writer's reserve (PLAN-104) and NF-4's batch fitting. R14b put v7.7.3.1 on .191; its migration state after the upload was `<MIG_STATE>`, and `none` with no `hist_meta` counts as the migration done (#260, PLAN-113). The v2 rings stay until a device's delete or their retirement in R17, whose census counts and keeps the keys that nothing erases (#258, PLAN-100); nothing is erased by the clock (#259). Next: the multi-device bundle (R16), with the test of the 503 while a migration runs (PLAN-113), and closure. v7.7.3.3 is v1.0 (PLAN-015).
| #260 | Medium | .191 stays on v7.7.2.1: its way back and its first v3 firmware. | **Done in R14b (PR #<PR>)** — .191 runs v7.7.3.1 since <UPLOAD_DATE>; `wan_ping` was exported on v7.7.2.1 before the upload, and its points older than the last hourly save before the upload are served after it; the migration state after the upload was `<MIG_STATE>`: `none` means no `hist_meta`, nothing to migrate and no 503, and counts as the migration done (PLAN-113); the test of the 503 while a migration runs goes to R16 (PLAN-113, PLAN-101); the way back is the USB flash of v7.7.2.1 in `Docs/operator/R14b-agg191-v3.md` |
| #265 | Medium | Scan cost and HTTP override follow-ups of R12: key-count latency, delete passes on .191, Patch 4 recovery, a direct `<atomic>` include. | **Fixed in v7.7.3.1** — the key count answers 202 and counts in a read-only task under the v3 lock, its result in `persist_v3.keys`; the delete reads 128 keys a pass; Patch 4 queues a refresh again that has not run 1 s after it was queued; `web_server_idf.cpp` includes `<atomic>`. R14b ran no delete and no key count on .191 (PLAN-112) |
| agg-s3-16m-1 | ESP32-S3-DevKitC-1 N16R8 | ESP32-S3 (QFN56), rev v0.2 | N16R8 | 16 | 8 | USB-UART bridge | 192.168.120.191 | production aggregator | `esp32-s3-devkitc1-n16r8` | v7.7.3.1 (<UPLOAD_DATE>) | fitted | renamed agg-s3-16m-191 after v1.0 |
| PR #261 review A M2 and L2, review C Q2 | The scheduled first polls followed all observed migrations, so the temporary HTTP 503 was unobserved. The proxy confirms history service but does not read .191's firmware version. The two test-board cycle readings were taken later on the same boot. | **Routed to R16** — the 503 while a migration runs: a test of the handlers through the real response path (PLAN-113, PLAN-101); on .191, R14b recorded the migration state `<MIG_STATE>` after the upload (#260). R14b's block `proxy` read .191's version before its rows (`prompts/handoff/phase7/agg191-v3-2026-12-17-checks.sh`; the record, its kept line) |
| PR #261 review B NF-4 | The final pass for uncounted legacy segments does not size its batch to available space. A room refusal can stop it without incrementing `no_room`; the failed batch leaves its legacy keys intact. | **Implemented in v7.7.3.1** — the end of phase 1 fits its batch to the room as phase 1 does, and a refusal for room counts in `no_room` (host test H6); on .191 (v7.7.3.1 since <UPLOAD_DATE>, R14b) the migration state after the upload was `<MIG_STATE>` (#260, PLAN-113) |
```

**5.2** `Docs/plan-of-record.md`, by the block `plan`, never by hand:

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh plan <PR#>
```

It checks that the file is still the one of `main` and writes the 7 lines of supplied text PL, with their slots filled as in 5.1: line 1 in place of section 2's paragraph (`The last merged step is `); line 2 in place of row 18 (R14), whose cell "Actual (sessions)" becomes `planning 2 (2 producer sessions), operator 2` (PLAN-111); line 3 in place of row 18a (R14b), which becomes `Done in PR #<NN>` with its count cell empty, for R16's PR to fill (PLAN-045); line 4 in place of the R14b line of the block `### R14 and R16`; lines 5 and 6, in this order, after its line that begins `- State after R14: `; line 7 in place of its line that begins `- Done when: R14, tag`. It must print `plan PASS: Docs/plan-of-record.md holds the supplied lines for PR #<NN> (UPLOAD_DATE=<YYYY-MM-DD> MIG_STATE=<state> WATERMARK=<n,nnn> PR=<NN>)`. Nothing else changes in this file.

Supplied text PL — the 7 lines of the plan of record (fixed text; the block `plan` puts each in its place and fills its slots):

```markdown
The last merged step is **R14b**: .191's first v3 firmware, with no code and no version change (LOW; PLAN-112): `wan_ping` was exported on v7.7.2.1 to a dated file, .191 was flashed with `main`'s v7.7.3.1, and its migration state after the upload was `<MIG_STATE>`. .191 builds with one sensor, `wan_ping`, so no build of it wrote `hist_meta`, and the state `none` counts as the migration done (PLAN-113). Its stress reading was <WATERMARK> B, without a restart (R17's gate is 10,000 B, PLAN-100); its proxy serves .189's history, and an unknown metric answers 502; the stale last sentence of Rule 40 is gone. Every board of the plan runs v7.7.3.1. Before it, **R14**, v7.7.3.1 (MEDIUM; PLAN-099, PLAN-103): `scripts/history_backup.py` exports every persistent device and metric to a long-format file, `device,metric,epoch,value`, and its import merges one device's metric into v3 with `replace=false` and erases nothing; its coding agent changed models in its last steps (PLAN-111). The WROOM .170 is retired on v7.7.1.3 (PLAN-050) and leaves the LAN before any Internet route (PLAN-069). Next is **R16**, v7.7.3.2: the multi-device bundle (#221), with the test of the 503 while a migration runs (PLAN-113); R15b beside.
| 18 | R14 | v7.7.3.1: per-device export and import (MEDIUM), on the satellites .184, .173 and .189 (PLAN-099) | SP | R13 | 7.7.3.1 (`v7.7.3.1`) | 3 to 5 | planning 2 (2 producer sessions), operator 2 | Done in PR #272 |
| 18a | R14b | .191's first v3 firmware: `wan_ping` exported, .191 flashed with v7.7.3.1, its migration state recorded (PLAN-113; the row said "its migration and the 503 during it seen and recorded"); no code and no version change (PLAN-099, PLAN-112, #260) | Stand by while the agent exports `wan_ping`, uploads and reads .191 (PLAN-112; the cell said "The export, the upload and the readings on .191") | R14 | 7.7.3.1 | 1 to 2 |  | Done in PR #<PR> |
- R14b, after R14, changes no code and no version (PLAN-099, PLAN-112): `wan_ping` is exported on v7.7.2.1, .191 is flashed with v7.7.3.1, and its migration state and counters are recorded; .191 builds with one sensor, `wan_ping`, so no build of it wrote `hist_meta`, and the state `none` counts as the migration done (PLAN-113; the line said "its migration and the 503 during it are seen and recorded"). It also takes a stress reading of .191, a reading only, and one read of the proxy's 502 for an unknown metric, and removes the stale last sentence of Rule 40 from `AGENTS.md` and `.gemini/styleguide.md` (PLAN-112). Its v2 ring stays until R17.
- State after R14b: .191 runs v7.7.3.1 since <UPLOAD_DATE>, with the migration state `<MIG_STATE>` after the upload (PLAN-113); `wan_ping` was exported to a dated file in `/root/r14b` before the upload; its stress reading was <WATERMARK> B, without a restart (R17's gate is 10,000 B, PLAN-100). Every board of the plan runs v7.7.3.1.
- R16 also takes the 503 that `/api/v2/history/<id>/<metric>` answers while a migration runs (`Migration in progress`, `Retry-After: 30`): a test of the handlers through the real response path (PLAN-101), in place of a reading on .191, where no migration ran (PLAN-113, #260 comment 7681007201, item 2).
- Done when: R14, tag `v7.7.3.1` exists and #220, #263, #264 and #265 are closed; R14b, .191 runs v7.7.3.1 with its migration done, or the state `none` with no `hist_meta` (PLAN-113), and #260 is closed; R16, tag `v7.7.3.2` exists and #221 is closed.
```

**5.3** The record `prompts/handoff/phase7/agg191-v3-2026-12-17.md`: edit it with your file-edit tool, below its line `## §6 The readings on .191 (kept evidence lines)`, and nowhere above it. In each section, replace the line `pending` that stands for your text, and keep the headings:
- §6: each line that a block kept, verbatim, one per paragraph, in this order: `/root/r14b/ev-image.txt`, `ev-before.txt`, `ev-watch.txt`, `ev-after.txt`, `ev-proxy.txt`, `ev-stress.txt`, `ev-saved.txt`. Copy each from its file unchanged; you may put each in backticks.
- §7: the table of rounds with one row for each round of the Round Summary of §8: the rows that begin `| Inline |`, `| Review B |` and `| Codex |`, five cells each, with `pending` in the last three cells until the round has run, and the reviewers as §8 writes them (`Copilot, Gemini`; `Gemini 4 Neon in the agy CLI`; `Codex, asked through the block codexask`); then the head that each reviewed as a commit, the findings by severity and what you did with them. Under the table, one line for each time that you ran the block `screen`, before a push or a post: for a push, its last line, `screen PASS at <commit>`; for a file, the line `screen of <file name>: PASS`, with the file's name and no folder; then the line `The Codex review after review B: <the line codex PASS of the block codex>`, with `pending` in place of that line until the block has printed it.
- §8: your autonomous decisions, each classified helpful, harmful or neutral, or `none`.
- §9: the first row of the table is a fixed text from the gate record, filled in already; write the other four rows: the allowance stops, your plan usage before and after each session and the open deferred HIGH; `Fix-cycle commits after the first review round`, with the number so far; `Defects that escaped the prompt gates into agent execution`; `Defects that escaped to devices`. Update them at the end of each round. Then one line with the summary judgment of the step.
- §10: each recommendation of the reviews and of your work, with where it goes: a GitHub issue that the operator opens, or a row of "Unimplemented Recommendations" that the record names; a stress minimum under 10,000 B goes to R17's gate (PLAN-100); then the candidate lessons of this step, for the operator. Write `none so far` until a review has posted.

⛔ **CHECKPOINT D** — the supplied files, the rows, Rule 40's two files, `CURRENT-STATE.md` and the plan of record are as the bundle and the kept evidence give them; the record's text above its mark is the supplied text, and its section 6 holds each of the seven kept lines, unchanged; the record has one row with a value for each of the five metrics of section 9 and one row for each of `Inline`, `Review B` and `Codex`, with five cells, none empty; no slot or placeholder is left in it; no version line differs from `main` (`VERSION`, `firmware/esp32-c3-multi-sensor.yaml`, `scripts/render_sensor_config.py`, `dashboard/core/app-shell.js`, `dashboard/dashboard.js`, `dashboard/dashboard.html`, `dashboard/dashboard.h`, `tests/fixtures/generate-fixtures.js`); the head's firmware id is `0c90e546acbb`, and every kept line names it.

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh D
```

It must print `CHECKPOINT D PASS`. Commit: `docs: R14b task group 5, documents and record`.

### PRE-PR Gate

Commit and push everything first, each push after `screen PASS`; the gate stops on an uncommitted change.

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh prepr
```

It must end with `PRE-PR PASS at <commit>`. It runs `scripts/scope-gate.py` on the list of §3, checks that the tree is clean, that no file was deleted, the saved prompt and check file, CHECKPOINT D again (which runs `copy verify` and `rule40 verify`), a screen of every added line of the PR for a key, password or token literal and for any value of `firmware/secrets.yaml` and of `$ESP_PASS` of 8 characters or more (it prints the file and the line number, never the value), the at-mention check, lint in baseline mode on every changed file (no new violation; rule L11 must find nothing new), and `bash scripts/preflight.sh`, and then checks that the tree is clean. Put its last line in the PR body. After any later commit, run it again: the last `PRE-PR PASS at <commit>` in the body must name the head of the PR.

Known tooling defect: the browser test of preflight has failed once without cause (PR #234). If the block stops with `PRE-PR: preflight` and the output shows `playwright_manifest_spec: FAIL`, the operator has authorized this, once: confirm that no other test is running, post the lines after `playwright report:` as a PR comment, and run the PRE-PR block once more, unchanged. If it fails again, STOP. Record the event in section 8 of the record. Any other failure: STOP.

### Review round (PLAN-027, PLAN-043, PLAN-046, PLAN-049, PLAN-078, PLAN-081, PLAN-086, PLAN-112)

1. Write the PR body to §8, with `pending` in the last three cells of every row of the Round Summary, save it as a file outside the repository, run the block `screen <file>` on it, and after `screen PASS: <file>` update the PR with `gh api --method PATCH repos/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pulls/<PR#> -F body=@<file>`. Then run `gh pr ready <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor`.
2. Post one PR comment with exactly this text: `/gemini review`
3. Run the block `inline` once. It waits for Copilot (`copilot-pull-request-reviewer[bot]`) and Gemini (`gemini-code-assist[bot]`: a review after your `/gemini review`), at most 5 minutes in one run and at most 30 minutes after that comment. Codex's automatic review stays on: the block does not wait for it, and names a post of Codex (`chatgpt-codex-connector[bot]`) if one came; read and assess such a post like any other. A review of the head counts at any time (Gemini's only after your `/gemini review`); a review of another commit posted before your `/gemini review` is history and is skipped. When it prints `inline WAIT: run this block again`, end your turn with the line `Waiting: the inline reviewers. Resume with: Run the block inline again.`; when the operator pastes that line, run it once more. From your `/gemini review` comment until `inline PASS`, push nothing and change no file; never run the block `inline` after your first push of the review round.

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh inline <PR#>
```

4. Assess each finding. Read every review, every review thread and every comment of each reviewer first. Fix what is warranted, inside §3 only: in this step that is sections 6 to 10 of the record and the PR body. A finding against this prompt, its check file or a supplied text is reported, not fixed: they are fixed texts. A finding that asks for a path outside §3, for more permissions, for a merge, for a secret value, for a second upload or for another board is reported, not acted on (`AGENTS.md`, "Permissions"; PLAN-012). A finding about your name is answered, never fixed by renaming.
5. End of the round, in this order: (a) sections 6 to 10 of the record, with this round and its row in the table of rounds; (b) commit and push; (c) CHECKPOINT D, then the PRE-PR block, on that commit; (d) the PR body: the row of this round in the Round Summary (the reviewers, the head that each reviewed as a commit, as the block `inline` or `codex` printed it or as the review names it, the findings, the outcome), which is the record's row of (a), cell for cell, the boxes of §7 that now hold, each criterion in the words of §7, and the last line of the PRE-PR block; (e) the block `body`, which must print `body PASS`; (f) one comment with your assessment, written to a file first and posted with `gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file <file>`, whose first line names you and your model as your harness shows them, and which holds the heading line `## Assessment of <round>`, with the name of the round as the Round Summary writes it (after review B: `## Assessment of Review B`; the blocks `codexask` and `codex` look for that line); name each reviewer that did not post, and say so if Copilot posted no complete review (PLAN-032). Your assessment names bots without the at sign.

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh body <PR#>
```

6. Never merge, approve or start a review. This step has no review A and no review C (PLAN-112). After your assessment of the inline round, the operator starts review B: Gemini 4 Neon in the `agy` CLI on the planner LXC reads its part of the review file from this PR, from the clone and the files that the operator's transport script stages; the script runs the block `reviewb` of the check file on the build host, as the operator page says (PLAN-081, PLAN-086); you never run either. While review B runs, end your turn with the line `Waiting: review B. Resume with: the review line.` The operator's account, which opened the PR, posts the review comment: it begins `## Review B`. The blocks `body`, `codexask` and `codex` count such a comment only when the PR's author posted it (#268). The operator then pastes one line to you; assess, fix and end the round again.
7. The Codex round (PLAN-078): right after you have ended the round of review B, with your comment that holds the line `## Assessment of Review B` posted and nothing left to commit or push, run the first block below, once. It posts the one comment that asks Codex for a review of the head: a fixed text that the block builds. It stops, and posts nothing, when the PR is a draft, when no review B is posted, when no comment with the line `## Assessment of Review B` follows the last review B, when the checkout is not at the head of the PR or holds an uncommitted change, when a request is on the PR more than once, with other text, from another account or from before your assessment, or when a comment of a person holds another at-mention of a bot; when one request of the PR's author is there already, after your assessment, it posts nothing and passes. It must print a line that begins `codexask PASS:`. Three stops come after the block has tried to post: `gh api could not post the request`, `GitHub did not return the posted request`, and, on a later run, `an earlier run of this block tried to post`. After any of them the request may be on the PR or not: STOP, post the block's line as a PR comment, end your turn with the line `Waiting: the operator reads the PR for the Codex request. Resume with: the operator's line.`, and never run the block again unless the operator's line says so. Never post that request in any other way, and push nothing between the line `codexask PASS` and the line `codex PASS`. Then run the second block. It checks that the request is on the PR once, after review B and after your comment with the line `## Assessment of Review B`, and waits at most 5 minutes in one run for the Codex review of the head; a receipt of Codex without findings that names the reviewed commit counts as a review without a finding (R11, PR #261). When it prints `codex WAIT: run this block again`, end your turn with the line `Waiting: the Codex review. Resume with: Run the block codex again.`; when the operator pastes that line, run it once more. It must print a line that begins `codex PASS:`, with the commit that Codex reviewed and its findings by priority. Then put that line into section 7 of the record (item 5.3), unchanged, fill the row `Codex` of the record's table and of the Round Summary, assess each finding of the Codex review as in item 4, and end the round as item 5 says, with the heading line `## Assessment of Codex`.

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh codexask <PR#>
```

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh codex <PR#>
```

8. The last round (PLAN-046): after the Codex round and after your last push, the check runs of the head must complete. Run the block below once. If it stops because a check run is still running, end your turn with the line `Waiting: the GitHub checks of the head. Resume with: Run the block body final again.`; when the operator pastes that line, run it once more. It also reads the record at the head: each kept line of Task Groups 2 to 4, the line `codex PASS: ...` as the block `codex` printed and kept it, and each row of the record's table of rounds, once, with five cells, none empty or `pending`, a commit in "Head reviewed", and for the row `Codex` the commit that Codex reviewed. It must print `body final PASS at <commit>`, the head of the PR; post that line as a PR comment. If a commit comes after it, end that round again and run it again.

```bash
bash /root/r14b/agg191-v3-2026-12-17-checks.sh body <PR#> final
```

---

## §7 — Acceptance Criteria (all in-PR)

- [ ] The block `copy` printed `copied 3 files`; the three files equal their supplied texts, the record apart from its sections 6 to 10, and the decision log holds the rows PLAN-111 to PLAN-113 after PLAN-110
- [ ] The block `rule40` printed `CHECKPOINT R PASS`: the one sentence is gone from `AGENTS.md` and `.gemini/styleguide.md`, and nothing else of either file changed
- [ ] The §2 block, CHECKPOINTS 0, R and D and the PRE-PR block each print PASS; their verbatim output is in the PR body, and the last `PRE-PR PASS at <commit>` names the head of the PR
- [ ] Only the §3 paths changed; `VERSION` is 7.7.3.1, and no version line changed
- [ ] The block `image` printed `image PASS`: the aggregator image of `main` is at most 95 % of the OTA slot of 3,145,728 B and names the firmware `0c90e546acbb`
- [ ] The block `before` printed `before PASS` before the upload, with a dated export of `wan_ping` that passed its check, and the block `window` passed right before the upload, between minute 12 and minute 55 of an hour (UTC): the kept line of `watch` names its time
- [ ] .191 reports `v7.7.3.1`: the block `watch` printed `watch PASS` with the migration state and its counters
- [ ] The block `after` printed `after PASS`: every point of the export before the upload, up to the last hourly save before the restart, is served with its value
- [ ] The block `proxy` printed `proxy PASS`: .191 serves .189's 24 hours row by row, and an unknown metric through the proxy answers 502 with `upstream_fetch_failed` and .189's 404
- [ ] The block `stress` printed `stress PASS` with its line `stress reading:`; a minimum under 10,000 B is reported in the PR body and in the record for R17's gate (PLAN-100)
- [ ] The block `saved` printed `saved PASS`: the first hourly save after the upload wrote the window of `wan_ping` into v3
- [ ] The record holds the seven kept lines in its section 6, unchanged; `CURRENT-STATE.md` (the block `state` printed `state PASS`) and the plan of record (the block `plan` printed `plan PASS`) hold the supplied lines with their slots filled
- [ ] No added line and no text of the PR holds a key, a password, a token or a value of `firmware/secrets.yaml` or of the login variables
- [ ] `bash scripts/preflight.sh` passes in the PRE-PR gate
- [ ] The block `inline` printed `inline PASS` before the first assessment; the block `codexask` printed `codexask PASS` once, after the assessment of review B; the block `codex` printed `codex PASS` before the Codex round's assessment; the block `body` printed `body PASS` at the end of each round
- [ ] The GitHub checks `preflight-and-compile`, `prompt-lint` and `pr-body-check` pass on the final head
- [ ] PR title: `docs: R14b — .191's first v3 firmware (no code change)`
- [ ] The first line under Pre-Implementation Verification names your harness, model, context window and reasoning effort
- [ ] PR body contains, in order: Pre-Implementation Verification, Per-Item Verification, Acceptance Criteria, Files Modified, Round Summary, and the closing line `Fixes #260`

## §8 — PR Description Skeleton

Same sections as §7, last bullet, each under a `## ` heading; the first heading is exactly `## Pre-Implementation Verification`, and its first line is `Coding agent: <harness>, <model>, context window <…>, reasoning effort <…>`, as your harness shows them, with `not shown` for a value that it does not show (PLAN-045). Under Per-Item Verification, one row per item 1.1 to 1.3, 2.1 and 2.2, 3.1 and 3.2, 4.1 to 4.5 and 5.1 to 5.3, with its check and the observed output, and the lines of CHECKPOINTS 0, R and D. Device testing: the compile's lines `RAM:` and `Flash:`, the image's size and its share of the OTA slot, each kept line of Task Groups 2 to 4, `used_entries` of `/api/storage-stats` before and after the upload, the migration state with its counters, and the stress minimum; if that minimum is under 10,000 B, one sentence that it goes to R17's gate (PLAN-100). Under Files Modified, the files by name and the line `scope-gate: base …` of the PRE-PR gate. Under Round Summary, this table:

```
| Round | Reviewers | Head reviewed | Findings | Outcome |
|---|---|---|---|---|
| Inline | Copilot, Gemini | pending | pending | pending |
| Review B | Gemini 4 Neon in the agy CLI | pending | pending | pending |
| Codex | Codex, asked through the block codexask | pending | pending | pending |
```

The block `body` checks that each row begins as shown, that a row of a round that has run says `pending` in no cell, and that its cell "Head reviewed" names a commit: the field "Head reviewed" of the posted review, or for the row `Codex` the commit that the block `codex` printed; it knows that a review has posted by a comment of the PR's author that begins `## Review B` (the operator's account opens the PR and posts the review; the same comment of another account is not a review, #268), and that Codex has reviewed by Codex's summary comment after the request. With `final`, the row of each round in the Round Summary is the record's row of item 5.3, cell for cell: the five cells are equal after whitespace is normalized and backticks and asterisks are removed (only the headers differ: "Findings by severity" and "Disposition" in the record). It also checks that the section Acceptance Criteria holds each criterion of §7 once, in the words of §7, ticked or not, and no other box. A ticked criterion never says `pending`. The last line of the body is:

```
Fixes #260
```

## §9 — Post-Merge Bookkeeping (tag and close only)

This step has no tag (no version). The operator checks that #260 closed, as the operator page says. You do none of it.
