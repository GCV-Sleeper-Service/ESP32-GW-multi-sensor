# Plan of Record

_The order and the scope of the steps from v7.7.1.1 to v1.0, and the work after v1.0._
_Written 2026-11-16 by the planning session of the restart, for the step R3c (PLAN-021, PLAN-024). It changes only through pull requests._

---

## 1. How to read this file

This file answers one question: which step comes next, and what is in it.

| Question | The source that wins |
|---|---|
| What was decided, and why? | `Docs/decisions/decision-log.md` |
| What is true now: version, boards, open issues? | `CURRENT-STATE.md` |
| Which step is next, what is its scope, when is it done? | This file |
| How is a step executed? | `Docs/development-routine.md`; the guards are in `AGENTS.md` (PLAN-132) |

Rules for this file:

- This file changes at planning or closure; a step edits it only to change the fact it records (`Docs/development-routine.md`, section 7; PLAN-132).
- A change of the order or of the scope of a step writes a decision row first, then changes this file (HowTo §3.4).
- No planned date and no forecast date is stored here. Section 4 says how a forecast is computed.
- Nothing private is stored here: no MAC address, no hub port, no login.
- The fleet table is not here. It is in `CURRENT-STATE.md` (BOARD-002).
- The planning notes outside this repository are working notes in the private planning repository. They are not a source (PLAN-024, PLAN-035).

Who starts where: every session at `Docs/development-routine.md`, with `AGENTS.md`; a coding agent also at its task under `tasks/` (PLAN-132).

## 2. You are here

The last merged firmware step is **R17**, PR #329: v7.7.3.3, which closes the firmware work of Phase 7 (HIGH; PLAN-124 to PLAN-131). The oldest store, its migration and the v2 rings' writer, restore and reader are gone; a read-only census counts every key; #302, #303 and the reader part of #259 are in. The boards .184, .173, .191 and .189 run v7.7.3.3; their readings are in this step's session log. The keys of the last eight rings stay in flash, unread, until a delete of their device (PLAN-127). The WROOM .170 is retired on v7.7.1.3 (PLAN-050) and leaves the LAN before any Internet route (PLAN-069). The tag `v1.0` is on R17's merge, `166b4bb`. The pull request of `Docs/development-routine.md` took the place of R20, and R19 is no step (PLAN-133). Next are the tooling units of `Docs/development-routine.md`, the screen first, then the six steps of section 9, in the order that stands there. R15b and R21 need no board and run beside them.

## 3. The ladder

The steps in the order they run, but row 21: the tag came before rows 20a to 20c, and R15b follows it too (PLAN-133). Step names are kept from earlier plans, so they are not in numeric order; the first column is. SP is the standard procedure of the steps up to R17: `git show 166b4bb:Docs/plan-of-record.md`, sections 6 and 7. Estimates follow section 4.

| # | Step | What happens | Operator's part | Needs | `VERSION` on `main` after (tag) | Estimate (sessions) | Actual (sessions) | Status |
|---|---|---|---|---|---|---|---|---|
| – | R0 | HowTo guide fixed and tagged | None | – | 7.7.1.1 (HowTo `v2.3.1`) | – | – | Done |
| 1 | R3a | Method-adoption PR: binds HowTo v2.3.1 and starts the pre-dispatch gate | Dispatch, review, merge | – | 7.7.1.1 | 2 to 3 | planning 3, operator 1 | Done 2026-11-14, PR #234 (`8062726`) |
| 2 | R1 | Environment check and history backups on the build host | Agent check, backups | – | 7.7.1.1 | 1 | not recorded | Done 2026-11-14 |
| 3 | R2 | Decisions | None left | – | 7.7.1.1 | – | – | Done 2026-11-11 |
| 4 | R3b | Housekeeping PR: documents match the code, fleet table, login out of the files agents read | Dispatch, review, merge, tracker bookkeeping | R3a | 7.7.1.1 | 2 to 3 | planning 5, operator 1 | Done 2026-11-15, PR #235 (`160e90c`) |
| 4a | R3c | Plan into the repository: this file, entry points by role, the archive of `Docs/`, the instruction files, the stop rules | Dispatch, review, merge | R3b | 7.7.1.1 | 2 to 3 | planning 4, operator 1 | Done 2026-11-16, PR #236 (`84e8569`) |
| 5 | R5 | Tooling PR (LOW): scope gate, lint rules, CI fast path for documentation PRs, visible browser-test report, PR-body check, stress-test login, reproducible dashboard header | SP without the device moves | R3c | Unchanged | 2 to 3 | planning 2, operator 2 | Done 2026-11-16, PR #237 (`1a7bf84`) |
| 5a | R5c | CI runner pin (LOW): the four workflows on `ubuntu-24.04`, lint baseline mode in the C locale, two planner rules, the start prompt for a planning session | SP without the device moves | R5 | Unchanged | 1 to 2 | planning 2, operator 1 | Done: the pull request that pinned the runners to `ubuntu-24.04` |
| 5b | R5r | Review-runner PR (MEDIUM): review B in three turns, started by hand from `main`, no stored key (PLAN-022) | Google Cloud project and federation provider; one auditor session; SP without the device moves; the dry run | R5c | Unchanged | 2 to 4 | planning 5, operator 2 | Merged; dry run (2026-11-20) and posting run (2026-11-21) passed (runs 44828100924 and 44861784463); done when the next code step uses the runner for review B |
| 6 | R5a | Producer contract and batch-production prompt v3.0 | Dispatch, review and merge one documentation PR | R5r | Unchanged | 1 to 2 | planning 2, operator 1 | Done: the pull request that added what is now `Docs/archive/method-2026-12/producer-contract.md` |
| 6a | R5a.1 | Producer-contract fixes from the reviews of R5a, issue #242 (LOW, PLAN-042) | Dispatch, review and merge one documentation PR | R5a | Unchanged | 1 to 2 | planning 2, operator 1 | Done: the pull request that fixes issue #242 |
| 6b | R5a.2 | Method fixes from the reviews of R5a.1 (LOW, PLAN-043): an internal round at every tier, dispatch by a setup file, the checks `inline` and `body` of the review round | Dispatch, review and merge one documentation PR | R5a.1 | Unchanged | 1 to 2 | planning 2, operator 1 | Done: the pull request that adds PLAN-043 |
| 7 | R5b | Batch 2, rolling (PLAN-044): the method fixes from the reviews of PR #244, the assumption audit and the bundle of v7.7.1.2; the bundles of v7.7.1.3 and v7.7.1.4 follow after R4 and R6 | Dispatch, review and merge one documentation PR | R5a.2 | Unchanged | 4 to 6 | planning 2, operator 1 | Done: the pull request that adds PLAN-044 |
| 8 | R4 | v7.7.1.2: per-device structs, keys, hash (LOW) | SP | R5b | 7.7.1.2 (`v7.7.1.2`) | 2 to 3 | planning 3, operator 1 | Done 2026-11-24, PR #246 (`a33a5cc`) |
| 9 | R6 | v7.7.1.3: persist write path (MEDIUM), dual-write into a one-day ring; the test board .173 first; the new MAC of the sensor "outside" (PLAN-046) | SP; before dispatch, erase .173 and flash it over USB | R4; its bundle, produced after R4 merges, and one auditor session | 7.7.1.3 (`v7.7.1.3`) | 3 to 5 | planning 3, operator 3 | Done 2026-11-27, PR #247 (`aa77d9e`) |
| 10 | R7 | Compile gate for v7.7.1.4; backups | Backups copied off the build host; USB cable ready | R6 | 7.7.1.3 | 1 to 2 | – | Done 2026-12-03 Pacific (gate comment on #216: 2026-12-04 01:40 UTC, comment 7398103438; correction 7398357665) |
| 11 | R8 | v7.7.1.4: restore engine and retention budgets (HIGH); .173 first, then the production boards | SP; stand by for USB recovery | R7; its bundle, produced after R6 merges, and two auditor sessions | 7.7.1.4 (`v7.7.1.4`) | 3 to 5 | planning 6, operator 3 | Done in PR #249; .170 rolled back to v7.7.1.3 and excluded from further firmware updates (amendment 1) |
| 12 | R18a | v7.7.1.5: new board secrets, per-board API key and OTA password (LOW) | New values in `firmware/secrets.yaml` and the login variables; stand by while the agent flashes .173, .189 and .191 in one sitting | R8 | 7.7.1.5 (`v7.7.1.5`) | 1 to 2 | planning 3, operator 1 | Done in PR #251 |
| 12a | R8r | Return PR of the process review after R8 (LOW, documentation only, PLAN-056): the budget per bundle and its end, the first internal round, the shipped-package check, the metric line, the wait hand-back, the reality check, the planner's venue, audit template v2.0, the Gemini inputs, the rolling order | Dispatch, review and merge one documentation PR | R18a | 7.7.1.5 | 1 to 2 | planning 2, operator 1 | Done: the pull request that adds PLAN-056 |
| 13 | R9 | Batch 3, rolling (PLAN-066): the assumption audit, the design page of v7.7.2.2 and R10's bundle | Approve the design page; the auditor session; dispatch, review and merge one documentation PR | R8r | 7.7.1.5 | 2 to 3 | planning 4, operator 1 | Done: the pull request that adds PLAN-067 |
| 14 | R10 | v7.7.2.1: engine switchover and the history reader (MEDIUM; PLAN-068) | SP; before dispatch, new secrets and v7.7.1.5 on .184 over USB | R9 | 7.7.2.1 (`v7.7.2.1`) | 3 to 5 | planning 3, operator 2 | Done in PR #256 |
| 14a | R15 | Documentation PR (LOW) right after R10 (PLAN-079): the evaluation of `AGENTS.md` for obsolete content, with the parts that `.gemini/styleguide.md` copies, and the rules of PLAN-078, PLAN-080 and PLAN-081 in every text that states them; the rows PLAN-083 to PLAN-086 | Dispatch, review and merge one documentation PR | R10 | 7.7.2.1 | 1 to 2 | planning 1, operator 1 | Done: the pull request that adds PLAN-083 |
| 15 | R11 | Compile gate, rehearsal on .173 and .184, v7.7.2.2 migration to the format of option D (HIGH; PLAN-067) | The rehearsal and the backups; SP | R15; its bundle, produced after R15 merges from the design page approved in R9, and two auditor sessions | 7.7.2.2 (`v7.7.2.2`) | 4 to 6 | planning 5, operator 1 | Done in PR #261 |
| 16 | R12 | v7.7.2.3: per-device delete and socket cap (MEDIUM) | SP; tag `v1.0-rc1` | R11; its bundle, produced after R11 merges, and one auditor session | 7.7.2.3 (`v7.7.2.3`, `v1.0-rc1`) | 2 to 3 | planning 2 (4 producer sessions), operator 2 | Done in PR #262 |
| 17 | R13 | Batch 4, rolling (PLAN-066): the assumption audit, the design page of v7.7.3.3 and R14's bundle | Approve the design page; the auditor session; dispatch, review and merge one documentation PR | R12 | 7.7.2.3 | 1 to 2 | planning 2, operator 1 | Done: the pull request that adds PLAN-098 |
| 18 | R14 | v7.7.3.1: per-device export and import (MEDIUM), on the satellites .184, .173 and .189 (PLAN-099) | SP | R13 | 7.7.3.1 (`v7.7.3.1`) | 3 to 5 | planning 2 (2 producer sessions), operator 2 | Done in PR #272 |
| 18a | R14b | .191's first v3 firmware: `wan_ping` exported, .191 flashed with v7.7.3.1, its migration state recorded (PLAN-113; the row said "its migration and the 503 during it seen and recorded"); no code and no version change (PLAN-099, PLAN-112, #260) | Stand by while the agent exports `wan_ping`, uploads and reads .191 (PLAN-112; the cell said "The export, the upload and the readings on .191") | R14 | 7.7.3.1 | 1 to 2 | planning 2, operator 2 | Done in PR #297 |
| – | R15b | Critical-rule retirement PR, documentation only; it follows the tag v1.0, against the rules of `Docs/development-routine.md` and `AGENTS.md` (PLAN-079, PLAN-133) | Dispatch, review and merge | R20 | Unchanged | 1 to 2 |  | Waiting |
| 19 | R16 | v7.7.3.2: multi-device bundle export and import, with the fixes of #273 to #279 and the 503 test (MEDIUM; PLAN-119), on .184, .173, .191 and .189 (PLAN-120) | SP | R14b; its bundle, produced after R14b merges, and one auditor session | 7.7.3.2 (`v7.7.3.2`) | 3 to 5 | planning 3, operator 2 | Done in PR #319 |
| 19a | R16b | Script-only fixes before R17 (LOW; PLAN-121): the manifest validators (#300), `scripts/history_backup.py` with a `--device` that matches nothing (#301), `scripts/change_sensor_number.py` (#270) and the script part of #271; no firmware, no flash, no version change | Dispatch, review and merge one pull request; no device moves | R16 | 7.7.3.2 | 1 to 2 | planning 1, operator 1 | Done in PR #321 |
| 20 | R17 | v7.7.3.3: closure of Phase 7's firmware (HIGH; PLAN-124 to PLAN-131) | SP, the two auditor sessions and the board run | R16b; the design page (approved 2026-12-22) | 7.7.3.3 (`v7.7.3.3`) | 3 to 5 |  | Done in PR #329 |
| 20a | R19 | Phase 7 closure review (PLAN-124): not run as a step; what it was to review became one table in the private planning repository (PLAN-133) | None | R17 | 7.7.3.3 | 1 to 2 |  | No step (PLAN-133) |
| 20b | R20 | Method PR (PLAN-124), replaced by the pull request that adds `Docs/development-routine.md` (PLAN-133) | Merge | R18 | 7.7.3.3 | 2 to 3 |  | Replaced |
| 20c | R21 | Documentation audit: every older document in `Docs/`, and `README.md` (PLAN-150) | Dispatch, review and merge | R18, the screen | 7.7.3.3 | 7 to 10 |  | Waiting |
| 21 | R18 | Tag v1.0 | Tag and release | R17 | 7.7.3.3 (`v1.0`) | 1 to 2 |  | Done 2026-12-27 (UTC), on `166b4bb` (PLAN-133) |

v1.0 is v7.7.3.3 (PLAN-015). ESPHome stays at 2026.4.1 through v1.0 (PLAN-016).

## 4. Estimates

Quality, functionality and security come before speed. No estimate justifies skipping a check, shortening a review or merging early (PLAN-018).

- The unit is one session: one sitting of the operator in which one pull request is dispatched, reviewed and merged, or one operator task is done.
- An estimate is a range. Its low end is the planned length of the step. Its high end adds 40 %, rounded up.
- Sessions to go to a milestone: add the estimates of the rows that are not done, up to the row of the milestone. v1.0 is reached; R15b and R21 come after it (PLAN-133).
- "Actual (sessions)" records what a step took, as "planning N, operator M" (PLAN-045). Planning: from R12 on, the planning sessions of the step, the one that closed it included; its producer sessions (PLAN-057) and its auditor sessions are in its metric line (PLAN-061, PLAN-098). Up to R11: the producer sessions of the step's gate record, plus the session that closed the step. Operator: the sittings from dispatch to merge, read from the PR's timeline; the operator corrects it. The PR of the next step writes it, from a line that the planning session gives. The rows before R4 were filled from the records and the PR timelines on 2026-11-22: a sitting there is a run of activity on the PR without a gap of 3 hours. PLAN-139 ends the count: the cells from R17 on stay empty.
- A forecast is computed, never typed in: the day of the last completed step, plus the sessions to go divided by the operator's pace in sessions a week. It is computed again when a step completes. This file stores no forecast date, because it would be stale after every step.

## 5. Steps: scope and done-when

One block for each step from R3c on. A prompt may narrow a scope. Only a decision row may widen it.

### R3c: plan into the repository (documentation, LOW)

- Scope: this file; `Docs/archive/method-2026-12/planner-start-here.md`; the archive moves of PLAN-025 with `Docs/archive/README.md`; the instruction files (PLAN-029); the fallback coding agent (PLAN-026); the review round and the stop rules (PLAN-027); the decision rows PLAN-022 to PLAN-030; the operator pages for R3c and R5.
- Done when: the pull request is merged.
- State after: `VERSION` 7.7.1.1. A planner or an agent of any vendor can work from the repository alone.

### R5: tooling PR (LOW)

- Who: the planning session writes the prompt and runs its gate; the coding agent executes it. All five reviews of PLAN-019, as for any code PR at that time.
- Scope, and nothing else (PLAN-017, PLAN-020, PLAN-028, PLAN-031):
  1. `scripts/scope-gate.py`, copied from the HowTo at tag `v2.3.1` (`templates/scope-gate.py`), with the two integration cases of its `tests/run-tests.sh` adapted to this repository.
  2. Lint rule L8 in `scripts/lint-prompts.sh`: a `pdMS_TO_TICKS(N)` value within 3 lines of "Rule 61" in `prompts/**` that differs from the live value in `maybe_yield_nvs_scan_()` (`firmware/core/nvs-persistence.h`) is an ERROR.
  3. Two recurrence rules (ERROR): a step agent prompt whose PR body has no closing line `Fixes #N`; and any agent prompt that runs `git checkout main` or `git switch main`.
  4. A credential-literal rule (ERROR) for a literal login after `-u` or `--user`, and for `Authorization: Basic` with a value. The rule holds no real value.
  5. `scripts/stress-test-httpd-stack.sh`: no default login; it takes `ESP_USER` and `ESP_PASS` from the environment and stops when one is unset.
  6. `.github/workflows/ci.yml`: the required job `preflight-and-compile` still starts on every pull request. Its first step lists the changed paths. When every path is documentation, it runs preflight only and skips the ESPHome install and the compile. Any other path, and any path the list does not know, runs the full job (PLAN-028). The R5 prompt fixes the list of documentation paths and tests it in its rehearsal.
  7. `scripts/preflight.sh` prints the report of the browser test when that test fails (PLAN-020).
  8. A PR-body check that fails when a pull request that touches `prompts/**` has no "Pre-Implementation Verification" heading.
  9. `scripts/generate-header.sh` compresses with `gzip -n`, so `dashboard/dashboard.h` changes only when the dashboard changes; R5 writes the header once with the pipeline (PLAN-031).
- Each lint rule gets one passing and one failing fixture under `tests/lint-prompts/`, with made-up values only, and works in `--baseline` mode, so old prompts report EXISTING and do not block.
- The workflow `prompt-lint` also runs these fixtures and the two scope-gate cases (PLAN-031).
- Decided in R5 (PLAN-033): the planning tools (the prompt builder and the rehearsal script) and the operator's helper file stay outside the repository.
- Done when: merged; `bash scripts/lint-prompts.sh` runs the new rules, each with its two fixtures; `scripts/scope-gate.py` passes its two cases; the stress-test script stops without a login in the environment; a documentation-only pull request skips the compile; a second run of the pipeline leaves `dashboard/dashboard.h` unchanged; issue #228 §C is closed.
- State after: version unchanged.

### R5c: CI runner pin (LOW)

- Who: the planning session writes the prompt and runs its gate; the coding agent executes it. All five reviews of PLAN-019, as for any code PR at that time.
- Why: GitHub moves `ubuntu-latest` to Ubuntu 26.04, where Playwright 1.56.0 cannot install its browsers, so Browser Tests failed on PR #237 and on `main`. After the R5 merge the lint fixtures failed in the operator's shell, which runs in `en_US.UTF-8`.
- Scope, and nothing else (PLAN-034):
  1. The four workflows run on `ubuntu-24.04`; `browser-tests.yml` also starts when its own file changes.
  2. `scripts/lint-prompts.sh` runs `comm` with `LC_ALL=C` in baseline mode.
  3. `Docs/archive/method-2026-12/planner-start-here.md`: the two planner rules of PLAN-034 and the start prompt for a planning session; process guide section 7.1 says which workflows can be started by hand.
  4. This file, the decision log and `CURRENT-STATE.md`.
- Done when: merged; Browser Tests is green on the pull request and on `main`; the lint fixtures pass in `C.UTF-8` and in `en_US.UTF-8`.
- State after: version unchanged. Before each dispatch, the planning session checks the runs of the workflows that the step starts (PLAN-034).

### R5r: review-runner PR (MEDIUM)

- Who: the planning session writes the prompt; one independent auditor checks it before dispatch; the coding agent executes it. All five reviews. The runner cannot review the pull request that installs it.
- Scope: the workflow `.github/workflows/external-review.yml` and its script, as PLAN-022 states them; and every place that states the review pipeline, as PLAN-023 lists them.
- Decided before R5r (PLAN-036, PLAN-037): one profile, `default`, as variables of the GitHub environment `external-review`, with a documented way to add one; the turn texts in `Docs/templates/external-review-template.md`; the script on the Python standard library only; the dry run on PR #239 with its agent prompt and review file, because the diff of PR #235 holds deleted login literals. R5r also carries the planning repository (PLAN-035) and routes the PR #239 review A finding on `esphome run` advice.
- Decided by the dry run of 2026-11-20 and the posting run of 2026-11-21 (runs 44828100924 and 44861784463): Agent Platform accepts the federated identity directly, with no service account; the condition on `refs/heads/main` and `workflow_dispatch` accepts a run started from the Actions tab; the Python calls to the model work. Before the operator relies on credits from more than one Google subscription, Google's terms are checked.
- Done when: merged; a dry run on PR #239 posts nothing and writes a three-turn review to the run summary; one posting run posts one comment; the next code step uses the runner for review B.
- State after: version unchanged. PLAN-023 is in force: reviews A and C, then review B by the runner.

### R5a: producer contract and batch-production prompt v3.0 (documentation)

- Who: a prompt-producing session writes two files; the coding agent commits them in one documentation PR.
- Scope: `Docs/archive/method-2026-12/producer-contract.md`, at most 150 lines, binding rules only, each tagged with the lint rule, the gate or the judgment that enforces it; and `Docs/archive/method-2026-12/phase7-batch-production-prompt-v3.md`, a minimal change of v2.0 that must be shorter than v2.0 (PLAN-012). The contract covers: the live-extract table, symbol anchors, `<MEASURED>` placeholders, self-containedness, compile before dispatch for prescriptive prompts, the tier table with the prompt style of each tier, the pre-dispatch gate, the section skeleton of the HowTo agent-prompt template, the setup block and the review file, and the handoff template.
- R5a also decides: the form of the review file with its common part and the parts A, B and C; how a prompt hands over a long insertion; whether the Gemini inline reviewer gets a `.gemini/styleguide.md` (PLAN-029); and it takes the tracking rules of `Docs/archive/planning-2026-05/phase7-github-tracking-supplement.md` into the contract (PLAN-025).
- Decided in R5a (PLAN-038 to PLAN-041): the contract also holds the planner rules from review findings and from the audit of R5r; a long text reaches the agent as a supplied file; the review file has a common part, the checks of the step and the parts A, B and C; the Gemini inline reviewer gets `.gemini/styleguide.md`; the tracking supplement moves to the archive; an internal sub-agent audit comes before each external audit; the bundle goes to the planning repository; Gemini 4 Neon is the second auditor of a HIGH prompt. R5a is LOW: an internal sub-agent audit and no external auditor; reviews A and B on its PR.
- Done when: both files are on `main` and lint passes on them.

### R5a.1: producer-contract fixes (documentation, LOW)

- Why: reviews A and B of PR #241 found seven defects in the fixed texts of R5a. The operator routed them to issue #242 and put this step before R5b (PLAN-042).
- Scope: the findings of issue #242 and of its comment 7060767358 in `Docs/archive/method-2026-12/producer-contract.md`, batch prompt v3.0 and the start prompt of `Docs/archive/method-2026-12/planner-start-here.md`; compile before dispatch for every prompt that carries code, in contract rules 3.4 and 9.7, process guide §2.1 and §3.1, the audit template, the blocks R5b, R9 and R13 and section 6 of this file; the reading of the escaped-defects metric in the consolidated-audit template and in §8 of the record of R5a; the routing of the Gemini style-guide sync in a row of `CURRENT-STATE.md` and in §9 of the record of R5a.
- Who: the planning session writes the prompt, with one internal sub-agent audit (PLAN-040); the coding agent executes it; the inline round and review A run, reviews B and C do not.
- Done when: merged, and issue #242 is closed.
- State after: version unchanged. R5b is produced under the fixed contract.

### R5a.2: method fixes from the reviews of R5a.1 (documentation, LOW)

- Why: the reviews of PR #243 and the planner's process review of R5a.1 found that no check makes the agent wait for the inline round or keeps the PR body current, that the operator moves data that the planning session has already fixed, and four open questions of review A (PLAN-043).
- Scope: the coding agent of PLAN-019; one internal sub-agent round at every tier; dispatch by a setup file in the planning repository; the producer and audit numbers in the gate record; the Round Summary, the end-of-round step and the check blocks `inline` and `body`; the gate record as the operator's first comment; the after-merge check by the planning session; the filled start prompt at the end of "Read first"; review A's Q1 to Q4 of PR #243; the counts of the record of R5a.1; three rows of `CURRENT-STATE.md`.
- Who: the planning session writes the prompt, with one internal sub-agent round; the coding agent executes it; the inline round and review A run, reviews B and C do not.
- Done when: merged. It is the last method PR before R5b (risks 7 and 10).
- State after: version unchanged. R5b is produced under the changed contract, and its dispatch is the first by a setup file.

### R5b: Batch 2 re-produced (documentation)

- Who: a prompt-producing session; the coding agent commits the files. R5b itself is LOW: one internal round and no independent auditor; each bundle of the batch gets the auditors of its tier before its own dispatch (PLAN-044).
- Scope, rolling (PLAN-044): R5b's PR holds the method fixes from the reviews of PR #244, `AGENTS.md` included, PLAN-044, the bundle of v7.7.1.2 that replaces its May 2026 files under the same names, and `prompts/handoff/phase7/phase7-batch2-assumption-audit.md` with the live-extract table of v7.7.1.2; it deletes the three two-step files of May 2026. The bundle of v7.7.1.3 is produced after R4 merges and the bundle of v7.7.1.4 after R6 merges, each from the code then on `main`; each reaches `main` in its own step's PR, with its section of the assumption audit. The May prompts are source material, not text to copy.

| Step | Tier | Prompt style | Audit before dispatch |
|---|---|---|---|
| v7.7.1.2 | LOW | Intent and acceptance criteria | Lint and one internal round; the compile of any embedded code (PLAN-042) |
| v7.7.1.3 | MEDIUM | Intent and acceptance criteria; interface contracts prescribed | Lint, one internal round (a further one optional when a round or an external audit finds a new HIGH or MEDIUM; at most three per planning session, PLAN-048) and one independent auditor; the compile of any embedded code (PLAN-042) |
| v7.7.1.4 | HIGH | Prescriptive | Lint, one internal round (a further one when a round or an external audit finds a new HIGH or MEDIUM; at most three per planning session, PLAN-048), two auditors from different model families reconciled in one file, and the compile gate in R7 |

- The assumption audit settles each leftover:
  - the third-audit findings of PR #233: H-1 (declaration order in v7.7.1.4), L-1 (boot test on both satellites), M-1 (pre-filled sizes), M-2 (line-number anchors);
  - the version is read from `/api/status/full`, because the public `/api/status` holds no version;
  - `Fixes #214`, `#215` and `#216` as closing lines; no pre-filled struct size; a branch check in place of `git checkout main`;
  - a test board first: v7.7.1.3 names .189, .170 and .173; v7.7.1.4 names .173 first, then .189, .170 and .191;
  - no login literal: `-u "$ESP_USER:$ESP_PASS"` only (SEC-003);
  - `dashboard/dashboard.h` is in the regenerated outputs of every code prompt that bumps the version, because the version is in the dashboard (R5 made the header reproducible);
  - a `.bin` size checkpoint against the OTA slot from v7.7.1.3 on; the WROOM's `min_free_heap` after a fresh boot and a day later.
- Compile before dispatch (PLAN-042): a prompt of any tier that carries code ending in a compiled artifact has that code compiled on a scratch branch first. If the prompt of v7.7.1.3 carries such code, its compile runs in its pre-dispatch gate, once v7.7.1.2 is on `main`; the compile of v7.7.1.4 runs in R7.
- Budget: one producer session for R5b and one for each later bundle, plus the audits. If the audit sessions pass twice the producer sessions, stop and decide (process guide §4.3 item 7).
- Done when: R5b is merged. The batch metrics of Batch 2 are recorded in the reconciliation file of v7.7.1.4, the last bundle of the batch (audit template §9, PLAN-044).
- State after: version unchanged. v7.7.1.2 is cleared for its pre-dispatch gate.

### R4: v7.7.1.2, per-device structs, key scheme, hash (LOW)

- Extra checks before the merge: the changelog shows measured `sizeof()` values; the C3 heap, read at an uptime of 180 s or more as the higher of two readings 30 s apart, is no more than 2 KB below the v7.7.1.1 baseline (PLAN-045); the `.bin` size is in the PR body; the WROOM's `min_free_heap` after a fresh boot and 24 hours later is in the PR body (PLAN-044). It is the first intent-style prompt, so its review findings and fix cycles are recorded with care. Its PR also commits the corrected texts of PLAN-045 (the R4 bundle, the process guide, the contract, the audit template, the planner page, this file and the decision row).
- Done when: tag `v7.7.1.2` exists and #214 is closed.
- State after: the new structs, key scheme and hash are in the code. Nothing uses them yet. Only the boards that the prompt's device tests flashed run 7.7.1.2; the fleet table in `CURRENT-STATE.md` records it.

### R6: v7.7.1.3, per-device persist write path (MEDIUM)

- Scope (PLAN-046): every hourly persist also writes one `DeviceSegment` per persistent device (dual-write) into a ring of 24 slots per device, one day; a v2 write is skipped when the history partition has fewer than 252 free NVS entries, so the old engine keeps its room; `/api/storage-stats` reports each device's ring from RAM; the sensor "outside" takes the MAC of its replacement. Nothing reads the new blobs yet.
- Before dispatch: the operator erases .173 and flashes v7.7.1.2 over USB, because .173 runs an older ESPHome default partition table without a history partition (PLAN-046).
- Extra checks: the host test of the write path; dual-write verified on the test board .173 first, then on .189 and .170, each after a persist cycle; the history partition's `used_entries` before and after; `c3heap` against .189's own reading just before the upload; the WROOM's `min_free_heap` at least 1,024 B at every reading of the step: fresh, after the first persist cycle and 24 hours later; the `.bin` size against the OTA slot; the Rule 40 and Rule 61 checks in the PR.
- Reviews: inline, A and C (Muse), then B: Gemini 4 Neon in Google Antigravity with part B of the review file, another surface of the AI Pro subscription as fallback; the runner cannot take R6's PR (PLAN-046, PLAN-047).
- Bundle: produced after R4 merged, from the code on `main`; one internal round, a second optional when the first finds a new HIGH or MEDIUM, and one auditor; after the auditor's second re-audit, a third internal round in place of a third re-audit (PLAN-048); it reaches `main` in this step's PR (PLAN-044).
- Done when: tag `v7.7.1.3` exists and #215 is closed.
- State after: every persist cycle writes the old blob and the new per-device blobs. Nothing reads the new ones yet. The operator watches the WROOM's NVS use and heap for a few days.

### R7: compile gate and backups before v7.7.1.4

- Why: v7.7.1.4 is prescriptive, and its restore code runs on boot. The tier rule has its embedded code compiled before dispatch. The coding agent gets this instruction; the check file of the bundle holds the gate as its block `gate` (PLAN-049):

```text
In the checkout /root/config/ESP32-GW-multi-sensor on main (VERSION 7.7.1.3), with the bundle of v7.7.1.4 unpacked in
/root/v7714 by step 0 of its setup file only (no branch, no PR, no other step of the setup file):
1. bash /root/v7714/v7.7.1.4-checks.sh gate
   It applies the code of prompts/phase7/v7.7.1.4-agent-prompt-gpt-codex.md (B1, R1, T4 and the ten edits, taken from
   the prompt by a tool) to a copy of origin/main, runs the host test H2, and compiles the C3, the WROOM, the S3 (.173)
   and the aggregator (.191) builds in that copy. It changes nothing in the checkout and pushes nothing.
2. Report its whole output: the line gate PASS with the four image sizes, or the failure with the first 40 lines of a
   compiler error. Do not fix anything. Do not open a PR. Push nothing.
```

- If the gate fails, the prompt is wrong: it is fixed in a documentation PR, and the gate runs again. If the fix changes more than the failing lines, the two auditors check the changed part again.
- The operator backs up the history of every project board and copies the backups off the build host. A USB cable and the serial port for .173, .189, .170 and .191 are ready.
- Done when: the gate passed and is recorded on #216, and the backups are off the build host.

### R8: v7.7.1.4, restore engine and retention budgets (HIGH)

- Flash over OTA. The partition tables do not change in this step (PLAN-015).
- Bundle: produced after R6 merges, from the code on `main`; one internal round, a further one when a round or an external audit finds a new HIGH or MEDIUM (at most three per planning session, PLAN-048), and two auditors; its compile gate is R7; it reaches `main` in this step's PR, and its reconciliation file records the batch metrics of Batch 2 (audit template §9, PLAN-044).
- Scope (PLAN-049): the retention budget at boot, the ring size of each device from it (24 slots on a board without PSRAM, up to 360 with PSRAM) and the order of a ring when its size changes; a layout mark in each meta and in each segment's header (a fresh ring takes only segments of its mark); the boot restore after the old engine's, which compares the devices that the old engine keeps and fills the others (wan_ping), read-only; the budget and the restore of each device in `/api/storage-stats`; a failed `nvs_get_stats()` in the write path is an error (PR #247, Copilot C1); the at-mention rule in `AGENTS.md`.
- Extra checks: boot restore works on .173 first; only after .173 has booted and served its history, on .189, .170 and .191; the budget of each device is in `/api/storage-stats`, which the block `restore` checks on .173, .189 and .191 (on .170 it checks the total budget, the device list and the histories, never the restore report: PLAN-049, decision 11) (the boot log line of the budget is gone before a client can read the log); .191 restarts once by `/api/reboot` after its first persist cycle, so that its restore is seen; the declaration-order check is in the PR body; the `.bin` size of the four builds is recorded; `c3heap` on .189 and the floor of .170 at every reading, with the 24-hour reading (PLAN-046, PLAN-049).
- Recovery: if a board boot-loops, flash the build of the version that it ran before (v7.7.1.3; v7.7.1.1 for .191) over USB, with `esptool` and the factory image of that version, as the operator page `Docs/operator/R8-restore-budget.md` gives it, post the boot log to the PR, and stop the step. The factory image ends before the history partition, which keeps its data; it writes 0xFF over the system NVS, `otadata` and `phy_init` (0x9000 to 0x10000 on the C3), so the board starts the app in `ota_0` with the system settings of a new board. If a board comes back with empty history, import its history again from the R7 backup with `scripts/history_backup.py import`; the login comes from the operator's environment. A board that went back to the version before after v7.7.1.4 ran on it gets v7.7.1.4 again only from a new bundle, which first handles the rings that the older firmware wrote (issue #248, item A1; PLAN-049 (20)).
- Done when: tag `v7.7.1.4` exists, #216 is closed, the three production boards report 7.7.1.4, each dashboard shows its history, and wan_ping's history survives a restart.
- State after: Batch 2 is complete. The old engine is still the one the dashboard reads, until R10.

### R18a: v7.7.1.5, new board secrets (LOW)

- Scope and conditions: section 8. The commands for the operator come with the operator page of the step and are tested on its day.
- Boards: .173 first, then .189, then .191 (PLAN-054). .170 is excluded by name (PLAN-050). The test boards .180 and .184 get the new secrets when they next get project firmware (PLAN-054).
- Done when: merged and tagged; .173, .189 and .191 answer 200 to the new management login and 401 to the old one, and ask for a password on OTA; .191 polls .189 alone; SEC-004 is in the decision log.

### R8r: return PR of the process review after R8 (documentation, LOW)

- Why: R8 took six producer sessions, and its audit loop had no exit. The operator decided the changes on 2026-12-08, from the master plan of the process review in the planning repository.
- Scope: items (a) to (j) of its record `prompts/handoff/phase7/method-return-2026-12-08.md` and the rows PLAN-056 to PLAN-066, nothing more; it only removes text or turns text into checks. In the planning repository: the shipped-package check and its self-test.
- Who: the planning session writes the prompt, with one internal round; the coding agent copies the supplied texts; the inline round, review C and review B run, review A does not.
- Done when: merged; the five method files lose more lines and more words than they gain; the gate record shows the self-test of the shipped-package check.
- State after: version unchanged. R9 is produced under the changed method.

### R9 and R13: Batch 3 and Batch 4 prompts

- Rolling, as Batch 2 was (PLAN-044, PLAN-066). R9's documentation PR holds the batch's assumption audit, with the one-page design of v7.7.2.2 that the operator approves before that bundle is written (process guide §4.1 item 7, PLAN-063), and R10's bundle. R11's bundle is produced after R15 merges (PLAN-079) and R12's after R11 merges; each reaches `main` in its own step's PR. R13 does the same for Batch 4: the design of v7.7.3.3 and R14's bundle, then the bundles of R16 and R17. Batch 3: v7.7.2.1 (MEDIUM), v7.7.2.2 (HIGH), v7.7.2.3 (MEDIUM). Batch 4: v7.7.3.1 and v7.7.3.2 (MEDIUM), v7.7.3.3 (HIGH). Each bundle has the budget of contract rule 5.4 and the auditors of its tier (PLAN-057). The compile gate of a HIGH step waits until the step before it is on `main`; a prompt of another tier that carries code compiles it in its pre-dispatch gate (PLAN-042). Each step's record holds its metric line (PLAN-061).
- From R9 to v1.0 the method does not change (PLAN-012, PLAN-017); the exceptions are R8r (PLAN-056), the routine PR of PLAN-072, with the rows PLAN-073 to PLAN-077 that it carries, R10's PR, with the rows PLAN-078 to PLAN-082 that it carries and that R15 writes into the texts, R15's PR, with the rows PLAN-083 to PLAN-086, R13's PR, with PLAN-098, PLAN-101, PLAN-102 and PLAN-106 and the texts of PLAN-093, and R17's PR with rule 3.4 of the contract (PLAN-125). PLAN-124 also excepted R19, R20, R15b and R21; the freeze ended with the tag before them (PLAN-133).
- R9 reads issue #248, the defects that the audits of R8's bundle routed: R10's bundle fixes its items A and B, or moves one with a reason (PLAN-049 (20)).
- Between R9 and R10, one routine documentation PR adds review rules for Codex to `AGENTS.md` and tests one Codex review of the final head of that PR and of R10's (PLAN-072).

### R10: v7.7.2.1, engine switchover and storage-stats v2 (MEDIUM)

- Input: issue #248, the defects and limits that the audits of R8's bundle routed (PLAN-049 (20)). R10 fixes B1 in part, B8, B10 and B12 to B15; A1, B2 to B7, B9, B11 and C1 move to R11, whose migration reads each ring once and erases it (PLAN-068).
- Scope (PLAN-068): both writers stay; the ring is the source of each device's RAM at boot, after the old engine's restore, which stays the fallback; `/api/v2/history` streams the old segments, the ring, then RAM, with `?hours=N`; the aggregator's proxy asks for 24 hours; `/api/history` and the CSV import do not change until R14. .184 is the first test board, built without the native API, then .173, .191 and .189.
- If the C6 build for .184 is above 90 % of its OTA slot, .184 leaves the fleet and R10 stops at that check; `sat-c6-8m-185` (.185, 8 MB) takes its place once the planning session has given it a board profile and amended R10, with a re-audit (PLAN-077). The operator asks Codex for one review of the head after R10's round of review B (PLAN-072, PLAN-074).
- Done when: tag `v7.7.2.1`, #217 closed, the ring fills RAM at boot on .184, .173, .189 and .191, `/api/v2/history` serves each device's whole history, and `/api/storage-stats` reports per device.
- With R4 and R6, this step gives the data that compares the intent style with the prescriptive steps of May 2026.

### R11: compile gate, rehearsal, v7.7.2.2 migration (HIGH)

- First: the compile-gate instruction of R7 with the code blocks of v7.7.2.2, on `main` at 7.7.2.1; backups and the export of each device; a rehearsal on .173 and .184 with imported real data.
- Design: option D, approved by the operator (PLAN-067, assumption audit of Batch 3, §7): one v3 blob for each device and 6 hours; a resumable migration in a deferred task converts the old engine's keys (`hist_meta`, `seg_NNN`), oldest window first, and erases them; the v2 rings stay (PLAN-089).
- Extra checks: each device's export after the migration equals its export before the upload, point by point (wan_ping, which has no CSV export before R14, by `/api/v2/history`; a rollback loses its history after the upload); `/api/storage-stats` before and after on .189; the rollback by export and import was exercised once on .173; .184's `min_free_heap` after the migration and 24 hours later decides the cap without PSRAM (PLAN-067).
- Its Gemini audit runs in the `agy` CLI on the planner LXC under a second user, at effort Extra, and trials the fan-out bundle of 2026-12-11 (PLAN-080); the operator tests that user's sandbox in the LXC before the audit.
- Its coding agent posts the one Codex request through its check file (PLAN-078); reviews A and B get the staged GitHub data (PLAN-086); review A has its backup venue (PLAN-084).
- Decided while the bundle was written (PLAN-087; operator, 2026-12-11 and 2026-12-12): `/history/<id>/<type>` reads the v3 store, so the CSV export keeps its source (issue #254); where the old engine and a ring hold the same time, the old engine's point wins, and nothing is erased before its points are in v3 and compared; the CSV import answers 409 until R14; .189 is flashed once .184 and .173 passed, the rollback on .173 included, and .184's reading right after its migration was at least 1,024 B, and .184's 24-hour reading is recorded before the merge; the settings panel's old numbers go to R12. R11 may use a fourth and a fifth producer session (PLAN-088). R11 is narrowed (PLAN-089, operator 2026-12-12): the migration converts the old engine only and the v2 rings stay (#258); nothing is erased or overwritten by the clock, and v3 gets room by erasing a device's oldest window (#259); .191 stays on v7.7.2.1 until R14 (#260); no external audit of the narrowed bundle (PLAN-091).
- Done when: tag `v7.7.2.2` exists, and #218 and #254 are closed.
- State after: the production boards hold migrated data in the v3 format; the old engine's keys are erased; the v2 rings stay, read-only, until a device's delete (R12) or their retirement (R17) erases them (PLAN-089, #258).

### R12: v7.7.2.3, per-device delete and socket cap (MEDIUM)

- Extra checks: `scripts/stress-test-httpd-stack.sh` at `--concurrent=8` passes its own watermark gate (10,000 B) on .184 and .189 at the new socket cap, with no restart (PLAN-092; the line said 2,000 B, the script holds 10,000 B).
- Also: the dashboard's settings panel shows the v3 store in place of the old engine's numbers, which read "0 / 1080" segments and "45 days" after v7.7.2.2 (PLAN-087); a device's delete erases its v3 windows, its meta and its whole v2 ring (#258).
- Decided while the bundle was written (PLAN-092; operator, 2026-12-14): R12 erases only on request, a named device's keys; the socket cap is 4 on boards without PSRAM, and boards with PSRAM keep 7; an open event stream counts as used every 250 ms on every board (Patch 4, after internal round 1); the delete's test runs on .173 with `first_floor`; the comparison of a device's series with R11's backups after its ring's erase goes to R17 (#258).
- Done when: tag `v7.7.2.3` exists, #219 and #224 are closed, and the same commit carries the tag `v1.0-rc1`.

### R14 and R16: v7.7.3.1 and v7.7.3.2, export and import (MEDIUM)

- R14 extra check: a round trip on .173 with `first_floor` and R12's backups, then on .189 with `wan_ping` after its export: export the device, delete it, import it, compare (PLAN-099, PLAN-103; the line said "on the C3").
- Decided (PLAN-098, PLAN-099, PLAN-103; operator, 2026-12-15): R14 is split into R14 and R14b. R14, v7.7.3.1, runs on the satellites .184, .173 and .189. Before the upload, every device of every board is exported to a dated file (PLAN-094). `/api/v2/history/<id>/<metric>` does not change; `scripts/history_backup.py` exports every persistent device and metric through it, `wan_ping` included, in a long format, one point per line under the header `device,metric,epoch,value`, the value as `/api/v2/history` prints it, and a host check refuses an export that v3 cannot hold; its import reads that format and the login from `$ESP_USER` and `$ESP_PASS`, posts `a=1` form-encoded and still reads R12's backups. The dashboard's import reads that format for every metric of the manifest and still reads the dashboard's own export and R12's backups; the dashboard's export does not change. The import merges into v3 with `replace=false` and erases nothing: the erasing `POST /api/import/begin` goes, and finish writes no `hist_meta`. Its data handlers parse and queue points in a bounded RAM queue, with the URL-path batches of today, each data request and the finish carrying the session number that the begin answered (PLAN-105, 2026-12-16); one import task, created after the begin's answer, writes them under the v3 lock (Rule 40). Import, delete and migration share one admission. A write whose window would reach 4,096 windows from a device's oldest is refused and counted, never erased (PLAN-089 (c) holds). NF-4's batch fitting is in v7.7.3.1, with host tests. R14 also takes #263 (a device's delete clears and reloads that device only; one delete at a time), #264 and #265 (a timed-out RAM clear is retried; the delete task's stack watermark; the key count in a task; the delete reads more keys a pass; Patch 4 restarts after a lost work item; the `<atomic>` include). Its stress test runs at the script's 10,000 B on .184 and .189, and the C6 image is checked against 90 % (PLAN-077).
- R14b, after R14, changes no code and no version (PLAN-099, PLAN-112): `wan_ping` is exported on v7.7.2.1, .191 is flashed with v7.7.3.1, and its migration state and counters are recorded; .191 builds with one sensor, `wan_ping`, so no build of it wrote `hist_meta`, and the state `none` counts as the migration done (PLAN-113; the line said "its migration and the 503 during it are seen and recorded"). It also takes a stress reading of .191, a reading only, and one read of the proxy's 502 for an unknown metric, and removes the stale last sentence of Rule 40 from `AGENTS.md` and `.gemini/styleguide.md` (PLAN-112). Its v2 ring stays until R17.
- Decided while R14's bundle was written (PLAN-099, PLAN-103, PLAN-104; planning session and operator, 2026-12-15): a window is written when its device's range with it holds at most 4,096 windows, and refused and counted from 4,097 on (the line "Decided" above says "would reach 4,096"); an empty value in the import's data is a NaN point, as `/api/v2/history` prints NaN; finish answers 202; each point is counted in one of `written`, `kept`, `invalid`, `span`, `full` and `room`, and after the first `room` every later point of the session is `room`; an open session without data for 60 s ends `expired`; the key count runs in a task of 8,192 B and answers 202; Patch 4 queues a refresh again that has not run 1 s after it was queued; `MigrationState`'s last field counts `span`, with its size, its magic and `DEV3_VERSION` unchanged; the import writes only while `dev3_min_free_()` + `DEV3_IMPORT_ROOM` (`DEV3_EVICT_ROOM` and one new window and its meta for every other persistent device) + its write's entries stay free, so it stops while the store still has room for every device's next window above the writer's eviction reserve and the import alone does not make the next window's cycle evict (later growth evicts the oldest windows as on any full store), and `check` and `import` print each device's range after the import with a WARNING under 1,460 windows (365 days) left before the span limit, refusing nothing more (PLAN-104).
- State after R14: .184, .173 and .189 run v7.7.3.1, and every device of each was exported to a dated file in `/root/v7731` before its upload; `first_floor` on .173 holds again the points of R12's backups, and `wan_ping` on .189 its own after the round trip; .191 stays on v7.7.2.1 until R14b (#260).
- State after R14b: .191 runs v7.7.3.1 since 2026-12-17, with the migration state `none` after the upload (PLAN-113); `wan_ping` was exported to a dated file in `/root/r14b` before the upload; its stress reading was 9,880 B, without a restart (R17's gate on .191 is 8,192 B, read after one request through its proxy, PLAN-128). Every board of the plan runs v7.7.3.1.
- R16 also takes the 503 that `/api/v2/history/<id>/<metric>` answers while a migration runs (`Migration in progress`, `Retry-After: 30`): a test of the handlers through the real response path (PLAN-101), in place of a reading on .191, where no migration ran (PLAN-113, #260 comment 7681007201, item 2).
- Decided for R16 (PLAN-114 to PLAN-121; operator, 2026-12-17 and 2026-12-18): the bundle of #221 is client-side, on v7.7.3.1's import sessions, with no new firmware route. The script and the dashboard's import panel send a begin answered 409 `Import in progress` again every 10 s, at most 7 times, send no finish after a failed data request, end PASS with a WARNING and the totals when points were refused as `invalid`, `span` or `full`, and stop with FAIL at the first session with `room`; the dashboard's button "Backup (all devices)" writes the script's long format byte for byte, and "Export All" stays; a rerun is the way to resume. The cut line: if the budget of two producer sessions ends with a confirmed HIGH open in that button, the button, its tests and its criteria leave the prompt and go to an issue, and #221 still closes with the rest (PLAN-119). The import refuses a point more than 900 s ahead of the board's clock (PLAN-114). R16 flashes the boards in this order: **.184, .173, .191, .189**. The upload to .191 waits for the first hourly save of .184 and .173 on v7.7.3.2, the upload to .189 for that of .191 and for the operator's two minutes on .191's dashboard. Every flashed board gets a non-destructive import, compared within 0.005 (PLAN-115); a destructive trip runs on .173 only, and no delete goes to .191 or .189; a stalled `/events` client runs on .184 and .173 only, with no night with a sleeping browser (PLAN-120). The C6 image for .184 is at most 90 % of its OTA slot (1,592,524 B): above it .184 leaves the fleet on v7.7.3.1, R16 stops at that check, and .185 takes its place after a board profile and a re-audit (PLAN-077, restated in PLAN-120). The audit of 2026-12-18 changed nothing of R16's code scope (PLAN-121).
- State after R16: .184, .173, .191 and .189 run v7.7.3.2 since 2026-12-20, 2026-12-20, 2026-12-20 and 2026-12-20; every device of each was exported to a dated file in `/root/v7732` before its upload, with tag `v7.7.3.1`'s script and with the branch's; on each board the non-destructive import ended every session `done`, and the first hourly saves after the upload wrote every cycle; on .173, `first_floor` and `wan_ping` are back from one file; .191's migration state is `none` (PLAN-113).
- Done when: R14, tag `v7.7.3.1` exists and #220, #263, #264 and #265 are closed; R14b, .191 runs v7.7.3.1 with its migration done, or the state `none` with no `hist_meta` (PLAN-113), and #260 is closed; R16, tag `v7.7.3.2` exists and #221, #273, #274, #275, #276, #277, #278, #279 and #298 are closed.

### R15: `AGENTS.md` and the rule texts of R10's rows (documentation, LOW)

- Right after R10, and before R11's bundle is produced (PLAN-079). It evaluates `AGENTS.md` for obsolete content and removes what no agent needs; the parts that `.gemini/styleguide.md` copies change with it (PLAN-039), and the file stays under 200 lines (PLAN-029).
- It writes the rules of PLAN-078 (from R11 on the coding agent posts the Codex request through a block of its check file), PLAN-080 (the Gemini audit of a HIGH bundle in the `agy` CLI, at effort Extra) and PLAN-081 (the transport of reviews A and B) into every text that states them.
- Decided for R15 (PLAN-083 to PLAN-086, operator, 2026-12-11): what the evaluation removes, moves and shortens; the coding agent of R9; the inline round, review C and review B, no review A; two trials before R11, the Codex request through the agent's check block and the staged GitHub data of review B; review A's backup venue; Claude's automatic code review off.
- Done when: the PR is merged; R11's bundle is then produced against that `main`.

### R15b: critical-rule retirement (documentation, after v1.0)

- Map each of the 67 Critical Rules in `prompts/prompt-index-and-workflow.md` to a lint rule, `AGENTS.md`, or history. A retired rule is marked, never renumbered, because prompts cite rule numbers.
- Done when: fewer than 67 rules are active and lint still passes on every prompt. It no longer counts towards v1.0: PLAN-133 is the new row that took it off the path (PLAN-124).

### R16b: script-only fixes before R17 (LOW)

- Scope (PLAN-121; operator, 2026-12-18): one pull request with no firmware change, no flash and no version change. It takes #300 (the manifest validators accept a ThermoPro sensor listed after a ping or system device, a second ping device, two ids with one export prefix, unvalidated texts and a satellite id of 32 characters), #301 (`compare` and `import` of `scripts/history_backup.py` end PASS when `--device` matches no series), #270 (`scripts/change_sensor_number.py` cannot run; its repair comes after #300's rule) and the script part of #271 (the `esphome run` hints of `scripts/provision.sh` and `scripts/render_sensor_config.py`, and the stale comment of `scripts/bump-version.sh`). The choices that #300 and #301 leave to the operator are made when the step's prompt is produced.
- Decisions (operator, 2026-12-21; PLAN-122): every BLE sensor first, as a rule of the manifest (A3); a second ping device refused, and more than one probe a feature after v1.0 (A5, section 9); `compare` fails on a before file without a point, and an import whose every series is skipped keeps exit 0 (A4). State after R16b: done in PR #321; #271 stays open for its dashboard part and NF-4's log line, and #318 for the method pull request, R20 (PLAN-124), since replaced (PLAN-133).
- Done when: the pull request is merged, #300, #301 and #270 are closed, and the script part of #271 is done.

### R17: v7.7.3.3, Phase 7 closure (HIGH)

- First the operator runs `esphome version` on the build host before the dispatch, and §2 of the step stops when it is not the producer's pin; the producer compiled the code of v7.7.3.3 before the dispatch, and the operator has no compile gate (PLAN-125). Do not start this step on the day before a break.
- The PR holds the closure set (process guide §4.3): the removal of the old engine's code (its keys went in R11, PLAN-067) and the full regression suite; the stress test on each board of the run, at the script's own watermark gate (10,000 B) on .184, .173 and .189 and at 8,192 B on .191, read after one request through its proxy, because .191 read 9,876 B before any upload (PLAN-128, which amends PLAN-100); the full-length WROOM history export of the BUG-082 acceptance line is a recorded coverage gap, because no WROOM board stays in the plan (PLAN-053); the issue sweep (PLAN-130). The KPI row, the early-warning numbers and reality check 1 with #266 moved to R19, which became no step (PLAN-133), and the merge of the board guide to R21 (PLAN-124).
- Also from R12 (PLAN-092; operator, 2026-12-14): the keys that nothing erases (the `d3_`, `m3_` and `ds_` keys of a device that left a board's manifest, and `seg_` keys without `hist_meta`) are counted by the census and kept (PLAN-100 amends this clause, which said "classified with the rings and erased with them"); the comparison of each device's series with the backups that R11's `dev <IP> before` saved, after each ring's retirement or check, over the stored range, evicted windows counted as expected gaps, and `first_floor` on .173 against R14's import (#258, PLAN-100). Replaced by PLAN-127 and PLAN-128 (2026-12-22): no ring is retired or checked by the firmware; the census counts, and the baselines are the design page's. The same two rows replace what the lines of R11, R12 and R14b above say of R17: no retirement erases a ring, no compare follows a ring's erase, and .191's ring stays after R17, unread.
- Decided (PLAN-100; operator, 2026-12-15; the design of v7.7.3.3, PLAN-063): each action runs on an authenticated request, through the one admission, in a task that the handler creates after its answer and that holds the v3 lock. A read-only census counts every key by family and owner, the owner proven by the meta's `device_id`, its FNV hash, magic and version, and `/api/storage-stats` shows it; before the upload every board has `m3_mig` done and no `hist_meta` (on .191 the state `none` with no `hist_meta`, PLAN-113). A device's v2 ring is erased, slots first and its meta last, only on request, and only when the ring is usable, every slot reads and every ring point is in v3 at the same epoch with the same value (within 0.005, PLAN-115), after that device's export taken on v7.7.3.2 was imported; a ring that fails stays with its meta, and the ring reader stays while any ring stays. Left-overs (keys of a device outside the manifest, `seg_` without `hist_meta`, keys without their meta, unknown keys) are kept and reported, and erased only by a later decision per board. The reader and the boot restore take the persisted range, never a range from the clock; #259's clock rule goes after v1.0, with its own milestone. A ring retirement is tested on a board with live v2 keys (.173 or .191). Amended by the design's version 3 (PLAN-126, PLAN-127; `prompts/phase7/v7.7.3.3-design.md`): import only on v7.7.3.2, no ring erase and no ring reader in v7.7.3.3; the ring keys stay, unread, until a delete of their device.
- Also from the audit of 2026-12-18 (PLAN-121): R17's firmware items from that audit are #302 (the history routes send no terminating chunk after a failed chunk send) and #303 (the import session number does not restart at 1 after a boot); in R17 they come after the removal of the old engine and the census. The three items of #258's comment 7863095663 (the comparison of a ring with v3 compares the two-decimal texts or carries a float margin, a host test has the case of a ring that does not match, and the design says what the operator does with a ring that stays) fell with the ring comparison (PLAN-127). Every per-device compare of its check file needs at least one point (#301). Until #302 is flashed, an export taken before a destructive step is taken twice and the two files are compared; the rule outlived that flash (PLAN-127, and PLAN-140 for a protected board). The issue sweep decided (PLAN-129, PLAN-130): #304 is documentation only; #311, #320, #322, #324, #325, item 1 of #316 and #271 are in R17, unless the cut list took #322 or the dashboard group out; #312 and #313 go to Phase 8.
- Done when: tag `v7.7.3.3` exists, #222 is closed, and the open issues of milestone "Phase 7" are exactly the list that R17's pull request names (PLAN-130). The milestone closes after the tag (PLAN-133).

### R19: Phase 7 closure review

- Planned as planning sessions with no pull request (PLAN-124): the closure analysis of process guide §4.3 with the phase's lessons, reality check 1 (PLAN-062) with #266, the KPI row and the early-warning numbers, the open part of #269 and #228, and a proposal for section 9.
- Not run (PLAN-133): it became one table in the private planning repository; the results of Phase 7 reach `main` with the state file's update for the closure.

### R20: method pull request (documentation, MEDIUM)

- Planned (PLAN-124): the process guide, the contract and the HowTo were to take the results of R19, #318 and what is left of #326, and it was to carry the phase results and the reality-check row onto `main`.
- Replaced by the pull request that adds `Docs/development-routine.md` (PLAN-133).

### R21: documentation audit and `README.md` (documentation, after v1.0)

- Scope: every document in `Docs/` and its subfolders that is older than November 2026, also one that only got a small edit since, and `README.md`. Each fact, each number and each opinion is checked against the code, the boards and the plan of today. Then the document is rewritten, worked into another, or archived. Only what the current plan needs stays, with true data (PLAN-150). `Docs/archive/`, the changelog and the decision log are records and are not read again.
- Five pull requests, studies, architecture and research first:
  1. What is finished, or was ended by PLAN-132, moves into the archive as it is, also when it is newer: the session logs, the operator pages of finished steps, the writing guide for agent prompts, the plan of Phase 7 and `Docs/llm-assisted-development-guide.md`.
  2. The persistence architecture, the capacity study, AGG-ADR-001 and `Docs/architecture-overview.md` become one page on how it is built and what it can hold. It closes #210.
  3. The documents on boards become one guide (PLAN-025). The audit of ESPHome's defaults and the record of accepted risks with its amendment are corrected.
  4. `README.md`, the set-up guides, the plans of Phases E and 10, and the lessons: what still holds goes into one page, the rest into the archive. `Docs/README.md` names every live document in one line and takes the place of `Docs/decisions/README.md`.
  5. A small task without a board: preflight checks that list, and that each path exists which a live document names. `scripts/split-lessons.py` goes: run today, it would empty the lessons.
- How: a statement is proven by the code on `main`, by a command with its output, or by a value that a board gave, with its day. What cannot be checked goes out, or says so. Nobody contacts a board for it. Where a document and a decision row differ, the operator is asked.
- A move is `git mv` without an edit, and live files get the new path. These keep their name and place, because a program or a rule reads them: `Docs/changelog.md`, `Docs/templates/external-review-template.md`, `Docs/operator/R5r-review-runner.md`, `Docs/development-routine.md`, `Docs/development-process-guide.md`, `Docs/decisions/decision-log.md`, and the heading "Source Structure" of `Docs/architecture-overview.md`; `Docs/bugs-and-lessons-learned.md` until number 5.
- Done when: each live document names the commit against which it was checked; each pull request lists for each document what was false and what proves the new words; #210 is closed; `README.md` presents no future capability as present (section 12). It comes after the tag (PLAN-133) and after the screen.

### R18: tag v1.0

- Done 2026-12-27 (UTC): the tag `v1.0` is on `166b4bb`, firmware 7.7.3.3, and the release is published.
- Milestone "Phase 7" closes after the tag, and R21 rewrites `README.md` after it (PLAN-133, which amends PLAN-130 and PLAN-124).

## 8. Security track

- Today (SEC-003, SEC-004, SEC-ADR-001 amendments 2026-11 and 2026-12): the boards are reachable on the LAN only. The operator's shell and the scripts run from it take the management login from `$ESP_USER` and `$ESP_PASS`; the firmware reads it, and each board's API key and OTA password, from the git-ignored `firmware/secrets.yaml`. The old values stay in git history and in historical records; R9 removed them from `Docs/board-measurement-protocol-v7.6.10.md`, which no longer polls the retired .170, and from `Docs/archive/method-2026-12/methodology-audit-findings-for-planning.md`. R18a makes them useless on the boards that it flashes, .173, .189 and .191 (PLAN-054).
- R18a, v7.7.1.5, right after R8. One LOW pull request moves the native API key and the OTA password to per-board `!secret` entries: the render template, the C3 YAML and both bootstrap YAMLs, whose fallback-AP passwords move too; the live test scripts take the login from `$ESP_USER` and `$ESP_PASS`. The operator creates the new values in `firmware/secrets.yaml`; the agent flashes .173, .189 and .191 in one sitting and puts the status codes into the PR (PLAN-054). The management login changes in the same sitting on these three boards, because the aggregator sends its own login to every satellite. .170 is excluded (PLAN-050), and .191 stops polling it. SEC-004 records the result, and RV-08 and RV-09 of SEC-ADR-001 are resolved for these boards.
- D-1, per-board management logins: no step now. They come when the operator asks for them (section 9).
- D-2, a login for the ESPHome page and its OTA form: it comes with the new ESPHome (section 9).
- The re-publish gate. No Internet route is created before all four hold, and a decision row records them:
  1. R18a is merged, the old password gets 401 on every project board on the LAN, and the retired .170 has left the LAN (PLAN-069).
  2. A Cloudflare Access application with an Allow policy covers the hostname before the route exists.
  3. Only the aggregator is published. Satellites stay on the LAN.
  4. SEC-002 is decided again for readers on the Internet: Access is the only gate for history, or a firmware step puts a login on history.
- Outbound connections of the alerts and of the copy (Telegram or ntfy, the bucket in the cloud) are not routes. Only the aggregator and the script on the build host open them. Their tokens and keys follow SEC-003: `firmware/secrets.yaml`, or for the script its environment, which is filled from one file on the build host outside every checkout, never a tracked file.

## 9. After v1.0

Six steps, one after the other. The last one is the closure, with one tag (PLAN-141). Simple comes first: few parts that can fail, and no more than needed. What is not needed now waits for its trigger, in the list at the end.

`AGENTS.md`, "Device Testing", names the protected boards, .191 (aggregator) and .189 (satellite), and the test boards, .192 (aggregator) with its satellites .173 and .184. "Upload" always means new firmware; the copy is "sent". The "store" is the flash that holds the history of a board.

| # | Step | What it brings | Tier | New firmware on, in this order | Closes |
|---|---|---|---|---|---|
| **1** | The copy | A script on the build host copies the whole history of each protected board into the cloud, and again each hour | standard | none; it only reads .189 and .191 | – |
| **2** | The aggregator tells the truth | A satellite that is away shows as away. .191 can open its history also when it has grown. Each image names its commit | standard | .192, .191 | #282, #283, #284, #308 (poll task) |
| **3** | Honest values | What is not measured shows as missing, and the dashboard says how old each value is. No false time gets into the store. A planned restart saves first | high; only its last task | .184, .173, .192, .191, .189 | #280, #281, #289, #293, #294, #306, #307, #308, #309, #312, #313 |
| **4** | Alerts | The aggregator sends a message when a rule says so, again at an interval as long as the rule is met, and once more when the trouble is over. A rule has one or several sensors, one or several conditions, and when wanted a time: hours of the day, minutes of the hour, days. The operator writes the rules on the page of the aggregator, where they are stored. The begin and the end of each alert are logged. A changed rule needs no new firmware, no repository and no Internet | standard | .192, .191 | – |
| **5** | The aggregator sends the copy itself | An aggregator sends its own history and that of all its satellites, to any of the three big clouds. The build host is no longer needed for the hourly copy; its script stays for "all days", for a long pause and as the way back | standard | .192, .191 | – |
| **6** | The closure | The promises are checked, a model of another vendor reads the whole code, one tag | standard | .184, .192; no protected board | – |

- **When a step is done,** and what its way back does not undo: steps 1 and 5 in `Docs/phase-9-cloud-upload-plan.md`, steps 2 to 4 in `Docs/phase-8-notifications-plan.md`, step 6 below.
- **Tier,** by section 3 of `Docs/development-routine.md`. **Step 3 is high in its last task, and only that task may bring the rule on the clock and the save before a planned restart:** both change when a point is stored, on test boards too. The repair of the ping (#289) belongs to that task as well, because it changes what is stored. The others change no stored value of a sensor. A file, a message and the public tag cannot be called back, but they touch no board and no stored value of a sensor. The token and the key stay in the flash of the aggregator; the operator can end them at the vendor. No password of the Wi-Fi or of an upload changes. What the aggregator keeps for steps 4 and 5, the rules, the settings, the open alerts, the mutes, the log of the alerts and the note on crashes, the minute of the copy and the table of ids, is written only over itself, in a partition that holds nothing else. The new code erases no partition, and a host test has to show that no byte outside its own changes. None of this makes a step high, and the operator gives the go before the first real file or message of each aggregator. PLAN-141 makes this exception, and the task quotes it.
- A step goes back to the architect if its design changes a stored form or a time stamp, writes the list of satellites, or erases a stored window outside the normal rotation.
- **Tasks.** A step of this table can be more than one task of the routine, each with its own pull request. Only its last task names .191 or .189: they get each step once and whole. A test board whose run is to count for a protected board first goes back to its own image of the commit that the protected board runs, and stores history under it (`AGENTS.md`). Steps 2 to 6 are the firmware lane.
- **Order.** The copy of step 1 already runs, since before the method changed. The board check (below) comes into this repository right after the screen, because the board script calls it. The script of the copy follows in a task of its own; only step 5 waits for it. **Before the task of step 2 is written,** .192 can be built from files of this repository, with its own name and address and with .173 and .184 as its only satellites, and a pull request of its own has changed the lines of `AGENTS.md` that steps 2 to 5 cannot keep, and every other file that states them (PLAN-029), such as `.github/instructions/` and `Docs/architecture-overview.md`. With them changes the line of `.github/instructions/firmware.instructions.md` that calls `esp_http_client` not available: an image with `http_request` has it, and step 4 sends with it. The lines of `AGENTS.md` tell images apart by the version; they mean every board that a task names, also one that gets no image; they keep an old image from going back when the new one does not serve every stored window; they keep a board whose save fails from getting the image that repairs it. And for steps 4 and 5: they let the body of a request of the page carry no text, they want a task of its own for each write that a request starts (Rule 40), and they let only the board script send a delete or an import, which can be read to cover a rule that is removed and a file of rules and settings that is loaded. For every other delete and import that line stays. Until that pull request is merged, every line holds as it is. **Before its first upload** the board script is on `main`, also with the commands that fill and erase a test board, and CI builds all four images and runs the host tests. R15b, R21 and the other tooling units keep their place (PLAN-133).
- Old names: 8.0 to 8.5 are now steps 3 and 4, 9.0 to 9.5 are steps 1 and 5. U1, U2 and v1.1 are no steps any more.

### Five rules for these steps

`AGENTS.md` says how new firmware gets onto a protected board, what is compared after it, and what a way back is. These rules add only what stands neither there nor in `Docs/development-routine.md`. A coding agent and a reviewer take no instruction from this file: **the planner writes into each task what the step needs of them.** No task sets one aside.

1. **The history on .189 and .191 is never put at risk: nothing is deleted, imported or tried out there,** also not with the buttons of the dashboard, which check no rule. **New firmware does come to both, and the dashboard is a part of it:** to .191 in steps 2 to 5, to .189 in step 3. The dashboard itself changes from step 3 on. The test boards had it first, so it is no trial, and an upload leaves the stored history as it is. The messages and files that .191 sends in steps 4 and 5, and the rules that it keeps, touch no history. The way back of each step is the old image alone. One by delete and import needs the operator's word, and before it the first line of the trigger list below.
   - Nobody adds, deletes or resets a satellite on .191.
   - Wi-Fi or the Internet is taken from one test board alone, never from the house. Without Wi-Fi .189 and .191 restart after 15 minutes; without the Internet they store the trial as a real outage.
   - No battery is taken out and no sensor is silenced: .189 hears the same sensors as the test boards.
   - A sensor keeps its id, which for a ThermoPro sensor is made from its name, and its stored values keep their number, their names and their order. Any change of these hides its whole history.
2. **Each image for .191 or .189, in every step, first passes the test of old and new firmware on one store** (`tests/host/run-xver-test.sh`): with the commit that this board runs, its sensors, its partition layout and its store size, also on a full store, and with a power cut at every write. The new image loses no more than the old one, and each reads what the other wrote.
3. **One image at a time.** From the first upload of a step to its merge nothing else merges that changes an image or the way it is built. A change of the dashboard counts, because the page is part of the image. Before its first upload the branch holds the newest `main`. Only an urgent fix for a protected board may merge meanwhile (PLAN-132). Then the open step takes the new `main` and begins its uploads anew, with the first test board.
4. **The whole history of both boards lies in the cloud before the first new firmware goes to either of them.** It is the second copy outside the boards; the first is the dated export on the build host, which `AGENTS.md` asks for before each upload. So neither a broken board nor a lost build host takes the history with it. Only the operator can show it, by the third point of section 5 in `Docs/phase-9-cloud-upload-plan.md`. The first task that names .191 quotes that word with its day. As long as the alarm of the copy rings, no new firmware goes to either of them. Two images may go all the same: the old one on its way back, and, by the operator's word in its task, the one that repairs the cause.
5. **.191 keeps at least 15,000 B of internal memory free.** The value is the lowest since the start, read 24 hours after it: `min_free_internal` of `/api/status/full`, which step 2 brings, and before that `min_free` in the log line `HEALTH:`. It is never `min_free_heap`, which counts the external memory too. It is read on .192 first, and the operator gives no go for .191 before it is good there. A low value on .192 is read once more with one satellite, as .191 has; if it is low again, the step stops. Under 15,000 B on .191 the old image goes back, in the way that `AGENTS.md` asks for. Before the task of step 2 is written, the value of today's image on .191 is read once: nobody knows it yet. If it is under 15,000 B already, the operator sets the limit anew, by a decision row.

**A power cut can come at any moment.** It costs the values since the last good save, normally up to 70 minutes, the time without power, and the time until the board has its clock from the Internet again. What is stored stays, with one rare exception that the firmware of today has too: a cut in the very instant of a save can take the last hours of one sensor out of the store, less than six. From step 3 on a board also saves before a planned restart. No alarm rings for it: the page shows a gap that the other sensors do not have. Their last good file in the cloud can be brought back (`Docs/phase-9-cloud-upload-plan.md`, section 4). A power cut during an upload leaves the old image or the whole new one: a board never starts one that did not arrive whole. Rule 2 tests each image against a cut at every write.

### The board check

One program that only reads, with one form of call. It starts in any minute from 12 to 55 of an hour, so its key count stays off the save of minute 10. It makes the export, the key count and the comparison that `AGENTS.md` asks for around an upload to .189 or .191. The board script calls it before the upload, after it, and once more after the first hourly save on the new firmware. The operator runs it after each alarm of the copy, and once a month. It proves three things, and around an upload it is stricter than the guard lines:

- the last hourly save ran for each device, wrote, and refused no point. A board gives no time for its last save, so the check counts: since an earlier run, or since the start of the board, each minute 10 has brought one save;
- each device has exactly one record and as many stored 6-hour windows as its export shows, and no window belongs to an unknown device;
- **each point that an earlier export of this board had stored is still served with its value.** Only whole oldest windows may be missing, no more than the counter `evicted` explains, and none while the store has room.

**A loss stays in sight until it is repaired,** because each run compares with every earlier export of the board for which the first two points held. So the check after a way back shows whether the old image alone brought everything back. When a second run passes after one that failed, the step still waits until the operator knows the cause. One thing no run can see: what a full store dropped between the last run and a restart, because the board then counts anew. For a day the check calls that a loss. Then it allows the most that the firmware can drop, two windows for each save between that run and the restart. If five days lie between the two, that is as much as a full store holds, and the check says nothing about its oldest windows. The copy keeps their days. In the two runs after an upload this allowance is zero, because a run came right before the upload.

An upload in its minutes costs each sensor at most the one value of minute 15. The operator accepts that, and nothing more.

### Step 6 is done when

- the phase is closed as section 9 of `Docs/development-routine.md` says. The read of the whole code ends before the tag, because the closure uploads to no protected board;
- each promise and each "done when" of the two phase plans has its proof, or is named as open. If step 5 stopped, the words are: "A script on a host sends the copy. No board sends it.";
- one whole day in the cloud equals the exports of both boards;
- the image with the new version has run on .184 and .192 through one hourly save, with the page open.

**.191 and .189 get no upload only for a number.** They get the version with their next real step, and `CURRENT-STATE.md` says what each board runs.

### What waits, and what wakes it

| Trigger | The work | What must then hold |
|---|---|---|
| **The first delete or import on .189 or .191** | #328, #299: a program first says how many entries the board needs and has, and names what will not come back | The operator's word; what `AGENTS.md` asks for a delete and an import; one trial on the test board that counts, .184 for .189 and .192 for .191. `AGENTS.md` asks for 1,500 free entries for each 512 KiB of the store. A full store never has them: then this guard is decided anew first |
| **A lost record is seen,** by the board check, the alarm or the page (#331) | The repair, as the next step. High | Until then the board is exported every day: on a full store such a device keeps only about its newest 30 hours (tried on a computer) |
| A second satellite for .191, or any other change of its list. #287 also before any route from the Internet | #285, #286, #287, #288, #290, #305; the parent #295 closes with them. High. After it, when the operator wants them, the new board names (BOARD-002) | A power cut leaves the old list or the new one, never half of one. A start never writes over a list that it cannot read. With new names the rules of the alerts and the settings of the copy change in the same step |
| An alert to a dead address restarts .192 also from a task of its own, and not with the newest ESPHome. Or a fault that others can use from the home network cannot be repaired by one part. Or a board stands where no USB cable reaches it: the rescue mode of 2026.4.1 takes no new image over the air (read in the source). Or the operator wants a chip or a function of it | The new ESPHome: #314, #315, and a login for ESPHome's own page (D-2). High | Its pin stands in a workflow, so it moves in a task that uploads to no board. All test boards first, and all go back once over the air. A spare ESP32-C3 board runs the image before .189 |
| A stored point lies in the future, seen in an export or in `newest` of a device in `GET /api/storage-stats` | #259, with the part of #299 on the open 6-hour window | – |
| A further sensor for a board whose store is full, as that of .189 soon is. Or a sensor is to leave .189 or .191 | The save shares the room anew between the sensors. The windows of a sensor that leaves are deleted, by the first line of this list. High | Today a new sensor on a full store keeps about one day, because each sensor drops only its own oldest windows, and the others drop a few of theirs to make room; the copy keeps all days. No window is dropped while the store has room. No window of a sensor that has left stays in the store, or the board check fails. A board can delete the windows of one sensor only while its image knows this sensor, and after that only the whole history: so the way is decided before the image is built |
| A board without external memory runs short of it, or a step needs more than is free | A shorter window in memory (PLAN-011), together with #291, #292 and #296, which change the same buffers (PLAN-118): 2 hours in place of 24 free about 5,600 B on .189 (calculated). High | From 24 hours a board makes good up to 23 failed saves in a row, from 2 hours only one |
| The operator asks for it | A page for keys and tokens; a rule for a change, such as "3 degrees in 15 minutes" or "the washing machine is done"; a button "all days" for a home without a build host; one owner for each sample (#291, #292, #296); a login for each board (D-1); a second ping target (#300 A5, PLAN-122) | The page takes a key only over an encrypted connection, and today it speaks plain http. The button replaces no file |
| Any free hour, without a board; #310 before the first rule of an alert that names a value of an exporter | #310, the exporters; #137, the drawings of the boards | #310: an unreadable value is skipped, and a failed push ends with an error |
| After step 6, the next step that changes the image of every board | Small wishes: #190, #205, #207, #330 | Each is part of the image: rule 3 |

The partition step and the deduplication study stand in the table below: they come, together, and once for all boards. Not planned: e-mail from a board, and messages from a satellite.

### After step 6: the way to the first public firmware

The tag of step 6 closes Phases 8 and 9. **The first firmware that is offered to others has all of these two phases, and what stands here** (PLAN-149). Nothing here is a step yet: after step 6, or earlier when the operator asks, an architect's cut gives each part its steps and its order. Others build the firmware themselves, as with every ESPHome project, because ESPHome compiles the sensors in. The statistics of Phase 11 come later; `Docs/phase-11-statistics-plan.md` says what they cover.

| Work | What it must bring | What comes first |
|---|---|---|
| **Any sensor of ESPHome** | The project is a platform: it takes pretty much any sensor that ESPHome supports. A sensor whose values are numbers is added with its own ESPHome block and an entry in the manifest, without new code. It is shown, stored, exported and copied, and it can raise alerts, like any other. **The first three:** a door or leak contact; an energy meter that is a device of its own, such as a Sonoff S31 over Wi-Fi, later also one with Zigbee: an ESP32 board gets its power, voltage and energy; a weather station. Today a board takes five sensors of three kinds, with at most two stored values each | A design note: how many sensors a board may have and how many values a sensor, with which units, ranges and decimals, how a text such as "windy" gets in, what the page shows, and what needs another form than one average for a quarter hour, such as the single openings of a door (PLAN-002). How a device in the network hands its values to a gateway without holding the login that can delete a history. Today the export and the copy keep two decimals, and an import brings back only what was printed. Until then the last point of rule 1 holds |
| **The store, once for all boards** | One study for a denser form of the stored points (PLAN-010) and the partition tables (PLAN-004), also of the 4 MB ESP32-C6 (#332). When it is proven on test boards, the way back too, every board in use gets both in one upgrade: two equal exports, the new table over USB, the import, the comparison. An aggregator keeps a place for its rules and settings, and gets them back from their file. After that no board goes back to older firmware, unless a severe fault asks for it; the way back is then the export | The sensors, because the stored form must hold what a sensor can have, and must find each value by its name and not by its place. Then the first line of the list above. With it a second guard of `AGENTS.md` is decided anew, that a flash over USB never erases: a new table alone leaves the old windows in the store, and then the import finds no room |
| **MQTT and other ways out** | A study: which ways beside the cloud are feasible and of use, MQTT first (it takes the place of PLAN-007) | Step 5 |
| **Easy to set up, good to look at** | The set-up page of Phase E with the search for sensors, and the Zigbee spike before it (PLAN-014); the time zone and a time server of the home as settings, because today every image has one fixed zone and asks servers on the Internet, and a board without a clock stores nothing; the dashboard of Phase 10 for small screens and in other languages, with a form for the rules of the alerts | – |

## 10. Open findings

Only findings that a ladder step owns, and that no issue and no row of `CURRENT-STATE.md` tracks.

| Finding | Owner |
|---|---|
| .180 may also run a partition table without a history partition, as .173 and .184 did | No step: a test board holds nothing that must be kept (PLAN-140) |

## 11. Risks

Ordered by expected effect on the schedule.

| # | Risk | How you will know | Mitigation |
|---|---|---|---|
| 1 | The operator has fewer sessions a week than planned | Two planned sessions in a row slip | No date is promised; the critical path never has two firmware steps in parallel; R15b left the path to v1.0 by a new row (PLAN-133) |
| 2 | The v7.7.2.2 migration loses retained history | A device's export after the migration differs from its export before the upload; a boot loop | Backups in R7 and R11; the export of each device before the upload, and the import as the rollback, exercised on .173; rehearsal on .173 and .184 with real data; two auditors and a compile gate (PLAN-067) |
| 3 | Review rounds grow on the HIGH steps (R8, R11, R17) | A PR reaches review round 3 | The producer's compile before dispatch and the check of the build host's ESPHome version (PLAN-125); intent style on MEDIUM steps; checkpoints that stop and do not fix, apart from one repair of the agent's own edit (PLAN-045) |
| 4 | The v7.7.1.4 restore crashes on boot | A board boot-loops after the OTA update | .173 first; USB cable ready; the v7.7.1.3 build kept for recovery; history re-import from the R7 backups |
| 5 | The C6 with 4 MB flash exceeds its OTA slot | An image for .184 above 90 % of its slot, 1,592,524 B (`AGENTS.md`) | `.bin` size recorded at every step; a size checkpoint in every prompt from Batch 2 on |
| 6 | ESPHome drifts: the container is updated, or an upgrade is tried inside a phase | An ESPHome on the build host that is not the pin of `.github/workflows/ci.yml` (`AGENTS.md`, "Device Testing") | PLAN-016 and PLAN-146; no newer ESPHome without a reason that section 9 names, and then on the test boards first |
| 7 | The method grows into a methodology project | A rule file above its limit; an added rule past its merges that nobody renewed | PLAN-139: one limit in bytes over the rule files, and an added rule expires (`Docs/development-routine.md`, sections 1 and 8) |
| 8 | An encrypted connection does not fit into the internal memory of the aggregator | `min_free_internal` of `/api/status/full`, which step 2 brings, is under 15,000 B in step 4 or 5 | It is read on .192 first; the old image goes back. In step 4 the step stops and the operator decides; in step 5 the script on the build host stays the sender |
| 9 | The copy in the cloud grows into a product | A pull request adds a program in the cloud, a list of sent files or a second try | `Docs/phase-9-cloud-upload-plan.md`: no program of the project runs in the cloud, and the next run is the second try. Only a decision row changes this |
| 10 | Planning produces documents and no merged steps | A session between two steps writes a methodology document; a step takes more than three planning sessions | PLAN-139: at most three planning sessions per step (`Docs/development-routine.md`, section 8) |
| 11 | A board without PSRAM runs out of heap: the WROOM .170 did in R8; the C3 .189 has no PSRAM either | `min_free_heap` below 1,024 B at a reading of a step | The floor stops the step (PLAN-046); from v7.7.2.2 the v3 store has no cap of slots without PSRAM, and R11 merges only when .184's minimum free heap is at least 1,024 B right after its migration and 24 hours later (PLAN-067); memory changes measured later (BLE connection slots, the socket cap of #224, the RAM window of PLAN-011). In R8 .170 fell to 880 B at 101,194 s: it went back to v7.7.1.3 and is retired (PLAN-050); a board that lacks the resources for the plan retires on its last working firmware (PLAN-051) |

## 12. What still holds of the feature roadmap

`Docs/archive/planning-2026-05/feature-roadmap.md` is history. Its phase order, its cloud target and the place of Phase E are superseded by PLAN-014, PLAN-015 and section 9 of this file. These parts still hold:

- The five principles: solve real problems; preserve stability; keep deployment simple; avoid over-engineering on a constrained target; adopt only what improves things step by step.
- Phase 10, dashboard UI (low to medium priority): responsive sizing and a multi-language interface. Translation sets cost flash on 4 MB boards. Plan: `Docs/phase-10-dashboard-ui-plan.md`.
- Phase 11, statistics (later, by the operator): in the browser, never on the ESP32. What they cover: `Docs/phase-11-statistics-plan.md`.
- Deferred: a heat-index value in the browser (low effort, in a dashboard phase); dashboard panes for a second sensor type (when one exists); an encrypted secrets partition (not a priority for a home deployment); Cloudflare Access as a deployment guide only, not a firmware feature (see the re-publish gate in section 8).
- `README.md` never presents a future capability as shipped.
- Phase names: a number for a feature phase, a letter for an infrastructure or refactoring phase.
