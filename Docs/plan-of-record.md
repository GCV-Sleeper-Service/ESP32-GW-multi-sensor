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
| How is a step executed? | `Docs/development-process-guide.md`; the method itself is the HowTo it pins |
| What does the operator do in a step? | The page of the step in `Docs/operator/` |

Rules for this file:

- A step's pull request marks its own row in the ladder (section 3) and moves "You are here" (section 2). Process guide §2.5 item 2 asks for this.
- A change of the order or of the scope of a step writes a decision row first, then changes this file (HowTo §3.4).
- No planned date and no forecast date is stored here. Section 4 says how a forecast is computed.
- Nothing private is stored here: no MAC address, no hub port, no login.
- The fleet table is not here. It is in `CURRENT-STATE.md` (BOARD-002).
- The planning notes outside this repository are working notes in the private planning repository that `Docs/planner-start-here.md` names. They are not a source (PLAN-024, PLAN-035).

Who starts where: a planning or prompt-producing session starts at `Docs/planner-start-here.md`; a coding agent at `AGENTS.md`; the operator at `Docs/operator/`.

## 2. You are here

The last merged step is **R17**, PR #329: v7.7.3.3, which closes the firmware work of Phase 7 (HIGH; PLAN-124 to PLAN-131). The oldest store, its migration and the v2 rings' writer, restore and reader are gone; a read-only census counts every key; #302, #303 and the reader part of #259 are in. The boards .184, .173, .191 and .189 run v7.7.3.3; their readings are in this step's session log. The keys of the last eight rings stay in flash, unread, until a delete of their device (PLAN-127). .180 goes through v7.7.3.2 before any later firmware (PLAN-126). The WROOM .170 is retired on v7.7.1.3 (PLAN-050) and leaves the LAN before any Internet route (PLAN-069). Next is **R19**, the Phase 7 closure review; then R20, R15b, R21 and R18 (PLAN-124).

## 3. The ladder

The steps in the order they run. Every step is on the path to v1.0. R15b keeps its place in the table and runs after R20 (PLAN-124). Step names are kept from earlier plans, so they are not in numeric order; the first column is. SP is the standard procedure of section 6. Estimates follow section 4.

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
| 6 | R5a | Producer contract and batch-production prompt v3.0 | Dispatch, review and merge one documentation PR | R5r | Unchanged | 1 to 2 | planning 2, operator 1 | Done: the pull request that added `prompts/producer-contract.md` |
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
| – | R15b | Critical-rule retirement PR, documentation only; it runs between R20 and R21, against the rules that R20 writes (PLAN-079, PLAN-124) | Dispatch, review and merge | R20 | Unchanged | 1 to 2 |  | Waiting |
| 19 | R16 | v7.7.3.2: multi-device bundle export and import, with the fixes of #273 to #279 and the 503 test (MEDIUM; PLAN-119), on .184, .173, .191 and .189 (PLAN-120) | SP | R14b; its bundle, produced after R14b merges, and one auditor session | 7.7.3.2 (`v7.7.3.2`) | 3 to 5 | planning 3, operator 2 | Done in PR #319 |
| 19a | R16b | Script-only fixes before R17 (LOW; PLAN-121): the manifest validators (#300), `scripts/history_backup.py` with a `--device` that matches nothing (#301), `scripts/change_sensor_number.py` (#270) and the script part of #271; no firmware, no flash, no version change | Dispatch, review and merge one pull request; no device moves | R16 | 7.7.3.2 | 1 to 2 | planning 1, operator 1 | Done in PR #321 |
| 20 | R17 | v7.7.3.3: closure of Phase 7's firmware (HIGH; PLAN-124 to PLAN-131) | SP, the two auditor sessions and the board run | R16b; the design page (approved 2026-12-22) | 7.7.3.3 (`v7.7.3.3`) | 3 to 5 |  | Done in PR #329 |
| 20a | R19 | Phase 7 closure review: closure analysis, reality check 1 with #266, KPI row, early-warning numbers (PLAN-124) | Take part in the review and decide its proposals | R17 | 7.7.3.3 | 1 to 2 |  | Waiting |
| 20b | R20 | Method PR (MEDIUM): the results of R19, #318, the rest of #326, the HowTo (PLAN-124) | Dispatch, review and merge | R19 | 7.7.3.3 | 2 to 3 |  | Waiting |
| 20c | R21 | Documentation audit: board guide (PLAN-025), #210, stale documents, `README.md` (PLAN-124) | Dispatch, review and merge | R15b | 7.7.3.3 | 2 to 3 |  | Waiting |
| 21 | R18 | Tag v1.0 | Tag and release | R21 | 7.7.3.3 (`v1.0`) | 1 to 2 |  | Waiting |

v1.0 is v7.7.3.3 (PLAN-015). ESPHome stays at 2026.4.1 through v1.0 (PLAN-016).

## 4. Estimates

Quality, functionality and security come before speed. No estimate justifies skipping a check, shortening a review or merging early (PLAN-018).

- The unit is one session: one sitting of the operator in which one pull request is dispatched, reviewed and merged, or one operator task is done.
- An estimate is a range. Its low end is the planned length of the step. Its high end adds 40 %, rounded up.
- Sessions to go to a milestone: add the estimates of the rows that are not done, up to the row of the milestone. R15b is counted (PLAN-124).
- "Actual (sessions)" records what a step took, as "planning N, operator M" (PLAN-045). Planning: from R12 on, the planning sessions of the step, the one that closed it included; its producer sessions (PLAN-057) and its auditor sessions are in its metric line (PLAN-061, PLAN-098). Up to R11: the producer sessions of the step's gate record, plus the session that closed the step. Operator: the sittings from dispatch to merge, read from the PR's timeline; the operator corrects it. The PR of the next step writes it, from a line that the planning session gives. The rows before R4 were filled from the records and the PR timelines on 2026-11-22: a sitting there is a run of activity on the PR without a gap of 3 hours.
- A forecast is computed, never typed in: the day of the last completed step, plus the sessions to go divided by the operator's pace in sessions a week. It is computed again when a step completes. This file stores no forecast date, because it would be stale after every step.

## 5. Steps: scope and done-when

One block for each step from R3c on. A prompt may narrow a scope. Only a decision row may widen it.

### R3c: plan into the repository (documentation, LOW)

- Scope: this file; `Docs/planner-start-here.md`; the archive moves of PLAN-025 with `Docs/archive/README.md`; the instruction files (PLAN-029); the fallback coding agent (PLAN-026); the review round and the stop rules (PLAN-027); the decision rows PLAN-022 to PLAN-030; the operator pages for R3c and R5.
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
  3. `Docs/planner-start-here.md`: the two planner rules of PLAN-034 and the start prompt for a planning session; process guide section 7.1 says which workflows can be started by hand.
  4. This file, the decision log and `CURRENT-STATE.md`.
- Done when: merged; Browser Tests is green on the pull request and on `main`; the lint fixtures pass in `C.UTF-8` and in `en_US.UTF-8`.
- State after: version unchanged. Before each dispatch, the planning session checks the runs of the workflows that the step starts (PLAN-034).

### R5r: review-runner PR (MEDIUM)

- Who: the planning session writes the prompt; one independent auditor checks it before dispatch; the coding agent executes it. All five reviews. The runner cannot review the pull request that installs it.
- Scope: the workflow `.github/workflows/external-review.yml` and its script, as PLAN-022 states them; and every place that states the review pipeline, as PLAN-023 lists them.
- Decided before R5r (PLAN-036, PLAN-037): one profile, `default`, as variables of the GitHub environment `external-review`, with a documented way to add one; the turn texts in `Docs/templates/external-review-template.md`; the script on the Python standard library only; the dry run on PR #239 with its agent prompt and review file, because the diff of PR #235 holds deleted login literals. R5r also carries the planning repository (PLAN-035) and routes the PR #239 review A finding on `esphome run` advice.
- Decided by the dry run of 2026-11-20 and the posting run of 2026-11-21 (runs 44828100924 and 44861784463): Agent Platform accepts the federated identity directly, with no service account; the condition on `refs/heads/main` and `workflow_dispatch` accepts a run started from the Actions tab; the Python calls to the model work. Before the operator relies on credits from more than one Google subscription, Google's terms are checked.
- Done when: merged; a dry run on PR #239 posts nothing and writes a three-turn review to the run summary; one posting run posts one comment; the next code step uses the runner for review B.
- State after: version unchanged. PLAN-023 is in force: reviews A and C, then review B by the runner (section 7).

### R5a: producer contract and batch-production prompt v3.0 (documentation)

- Who: a prompt-producing session writes two files; the coding agent commits them in one documentation PR.
- Scope: `prompts/producer-contract.md`, at most 150 lines, binding rules only, each tagged with the lint rule, the gate or the judgment that enforces it; and `prompts/handoff/phase7-batch-production-prompt-v3.md`, a minimal change of v2.0 that must be shorter than v2.0 (PLAN-012). The contract covers: the live-extract table, symbol anchors, `<MEASURED>` placeholders, self-containedness, compile before dispatch for prescriptive prompts, the tier table with the prompt style of each tier, the pre-dispatch gate, the section skeleton of the HowTo agent-prompt template, the setup block and the review file, and the handoff template.
- R5a also decides: the form of the review file with its common part and the parts A, B and C; how a prompt hands over a long insertion; whether the Gemini inline reviewer gets a `.gemini/styleguide.md` (PLAN-029); and it takes the tracking rules of `Docs/archive/planning-2026-05/phase7-github-tracking-supplement.md` into the contract (PLAN-025).
- Decided in R5a (PLAN-038 to PLAN-041): the contract also holds the planner rules from review findings and from the audit of R5r; a long text reaches the agent as a supplied file; the review file has a common part, the checks of the step and the parts A, B and C; the Gemini inline reviewer gets `.gemini/styleguide.md`; the tracking supplement moves to the archive; an internal sub-agent audit comes before each external audit; the bundle goes to the planning repository; Gemini 4 Neon is the second auditor of a HIGH prompt. R5a is LOW: an internal sub-agent audit and no external auditor; reviews A and B on its PR.
- Done when: both files are on `main` and lint passes on them.

### R5a.1: producer-contract fixes (documentation, LOW)

- Why: reviews A and B of PR #241 found seven defects in the fixed texts of R5a. The operator routed them to issue #242 and put this step before R5b (PLAN-042).
- Scope: the findings of issue #242 and of its comment 7060767358 in `prompts/producer-contract.md`, batch prompt v3.0 and the start prompt of `Docs/planner-start-here.md`; compile before dispatch for every prompt that carries code, in contract rules 3.4 and 9.7, process guide §2.1 and §3.1, the audit template, the blocks R5b, R9 and R13 and section 6 of this file; the reading of the escaped-defects metric in the consolidated-audit template and in §8 of the record of R5a; the routing of the Gemini style-guide sync in a row of `CURRENT-STATE.md` and in §9 of the record of R5a.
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
- From R9 to v1.0 the method does not change (PLAN-012, PLAN-017); the exceptions are R8r (PLAN-056), the routine PR of PLAN-072, with the rows PLAN-073 to PLAN-077 that it carries, R10's PR, with the rows PLAN-078 to PLAN-082 that it carries and that R15 writes into the texts, R15's PR, with the rows PLAN-083 to PLAN-086, R13's PR, with PLAN-098, PLAN-101, PLAN-102 and PLAN-106 and the texts of PLAN-093, and the order after R17: R17's PR with rule 3.4 of the contract (PLAN-125), R19, R20, R15b and R21 (PLAN-124).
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

### R15b: critical-rule retirement (documentation, after R20)

- Map each of the 67 Critical Rules in `prompts/prompt-index-and-workflow.md` to a lint rule, the producer contract, `AGENTS.md`, or history. A retired rule is marked, never renumbered, because prompts cite rule numbers.
- Done when: fewer than 67 rules are active and lint still passes on every prompt. It counts towards v1.0; only a new row takes it off the path (PLAN-124).

### R16b: script-only fixes before R17 (LOW)

- Scope (PLAN-121; operator, 2026-12-18): one pull request with no firmware change, no flash and no version change. It takes #300 (the manifest validators accept a ThermoPro sensor listed after a ping or system device, a second ping device, two ids with one export prefix, unvalidated texts and a satellite id of 32 characters), #301 (`compare` and `import` of `scripts/history_backup.py` end PASS when `--device` matches no series), #270 (`scripts/change_sensor_number.py` cannot run; its repair comes after #300's rule) and the script part of #271 (the `esphome run` hints of `scripts/provision.sh` and `scripts/render_sensor_config.py`, and the stale comment of `scripts/bump-version.sh`). The choices that #300 and #301 leave to the operator are made when the step's prompt is produced.
- Decisions (operator, 2026-12-21; PLAN-122): every BLE sensor first, as a rule of the manifest (A3); a second ping device refused, and more than one probe a feature after v1.0 (A5, section 9); `compare` fails on a before file without a point, and an import whose every series is skipped keeps exit 0 (A4). State after R16b: done in PR #321; #271 stays open for its dashboard part and NF-4's log line, and #318 for the method pull request, R20 (PLAN-124).
- Done when: the pull request is merged, #300, #301 and #270 are closed, and the script part of #271 is done.

### R17: v7.7.3.3, Phase 7 closure (HIGH)

- First the operator runs `esphome version` on the build host before the dispatch, and §2 of the step stops when it is not the producer's pin; the producer compiled the code of v7.7.3.3 before the dispatch, and the operator has no compile gate (PLAN-125). Do not start this step on the day before a break.
- The PR holds the closure set (process guide §4.3): the removal of the old engine's code (its keys went in R11, PLAN-067) and the full regression suite; the stress test on each board of the run, at the script's own watermark gate (10,000 B) on .184, .173 and .189 and at 8,192 B on .191, read after one request through its proxy, because .191 read 9,876 B before any upload (PLAN-128, which amends PLAN-100); the full-length WROOM history export of the BUG-082 acceptance line is a recorded coverage gap, because no WROOM board stays in the plan (PLAN-053); the issue sweep (PLAN-130). The KPI row, the early-warning numbers and reality check 1 with #266 moved to R19, and the merge of the board guide to R21 (PLAN-124).
- Also from R12 (PLAN-092; operator, 2026-12-14): the keys that nothing erases (the `d3_`, `m3_` and `ds_` keys of a device that left a board's manifest, and `seg_` keys without `hist_meta`) are counted by the census and kept (PLAN-100 amends this clause, which said "classified with the rings and erased with them"); the comparison of each device's series with the backups that R11's `dev <IP> before` saved, after each ring's retirement or check, over the stored range, evicted windows counted as expected gaps, and `first_floor` on .173 against R14's import (#258, PLAN-100). Replaced by PLAN-127 and PLAN-128 (2026-12-22): no ring is retired or checked by the firmware; the census counts, and the baselines are the design page's. The same two rows replace what the lines of R11, R12 and R14b above say of R17: no retirement erases a ring, no compare follows a ring's erase, and .191's ring stays after R17, unread.
- Decided (PLAN-100; operator, 2026-12-15; the design of v7.7.3.3, PLAN-063): each action runs on an authenticated request, through the one admission, in a task that the handler creates after its answer and that holds the v3 lock. A read-only census counts every key by family and owner, the owner proven by the meta's `device_id`, its FNV hash, magic and version, and `/api/storage-stats` shows it; before the upload every board has `m3_mig` done and no `hist_meta` (on .191 the state `none` with no `hist_meta`, PLAN-113). A device's v2 ring is erased, slots first and its meta last, only on request, and only when the ring is usable, every slot reads and every ring point is in v3 at the same epoch with the same value (within 0.005, PLAN-115), after that device's export taken on v7.7.3.2 was imported; a ring that fails stays with its meta, and the ring reader stays while any ring stays. Left-overs (keys of a device outside the manifest, `seg_` without `hist_meta`, keys without their meta, unknown keys) are kept and reported, and erased only by a later decision per board. The reader and the boot restore take the persisted range, never a range from the clock; #259's clock rule goes after v1.0, with its own milestone. A ring retirement is tested on a board with live v2 keys (.173 or .191). Amended by the design's version 3 (PLAN-126, PLAN-127; `prompts/phase7/v7.7.3.3-design.md`): import only on v7.7.3.2, no ring erase and no ring reader in v7.7.3.3; the ring keys stay, unread, until a delete of their device.
- Also from the audit of 2026-12-18 (PLAN-121): R17's firmware items from that audit are #302 (the history routes send no terminating chunk after a failed chunk send) and #303 (the import session number does not restart at 1 after a boot); in R17 they come after the removal of the old engine and the census. The three items of #258's comment 7863095663 (the comparison of a ring with v3 compares the two-decimal texts or carries a float margin, a host test has the case of a ring that does not match, and the design says what the operator does with a ring that stays) fell with the ring comparison (PLAN-127). Every per-device compare of its check file needs at least one point (#301). Until #302 is flashed, an export taken before a destructive step is taken twice and the two files are compared. The issue sweep decided (PLAN-129, PLAN-130): #304 is documentation only; #311, #320, #322, #324, #325, item 1 of #316 and #271 are in R17, unless the cut list took #322 or the dashboard group out; #312 and #313 go to Phase 8.
- Done when: tag `v7.7.3.3` exists, #222 is closed, and the open issues of milestone "Phase 7" are exactly the list that R17's pull request names (PLAN-130). The milestone closes at R18.

### R19: Phase 7 closure review

- Planning sessions, no pull request (PLAN-124): the closure analysis of process guide §4.3 with the phase's lessons, reality check 1 (PLAN-062) with #266, the KPI row and the early-warning numbers, the open part of #269 and #228, and a proposal for section 9.
- Done when: the operator has decided each proposal, and the results stand in R20's bundle.

### R20: method pull request (documentation, MEDIUM)

- The process guide, the contract and the HowTo take the results of R19, #318 and what is left of #326 (PLAN-124). It carries the phase results and the reality-check row onto `main`.
- Done when: #318 and #326 are closed, and a bundle built by the new texts passes lint.

### R21: documentation audit and `README.md` (LOW)

- Every live document is kept, corrected or archived: the stale list of `CURRENT-STATE.md`, #210, the merge of `Docs/board-selection-guide-expansion.md` (PLAN-025), and `README.md` for v1.0 with its version line, its quick start and the test counts from `npx playwright test --list`; also the header of `Docs/architecture-overview.md`.
- Done when: #210 is closed, and `README.md` presents no future capability as present (section 12).

### R18: tag v1.0

- The operator tags `v1.0` on firmware 7.7.3.3 and publishes the release.
- In the same week milestone "Phase 7" closes (PLAN-130). R21 rewrote `README.md` before the tag (PLAN-124).

## 6. Standard procedure for a code step (SP)

Eight moves. The binding text is in `Docs/development-process-guide.md` §2; this is the short form.

1. Pre-dispatch gate (process guide §2.1 item 6). On the day of dispatch the planning session runs the §2 block of the prompt against `origin/main`, runs lint on the prompt file, checks that no fill-in is left, and compiles the code that the prompt carries and that ends in a compiled artifact (contract rule 3.4). Device values come only from the operator's latest fleet output. The operator posts the record as the first operator comment of the PR.
2. Dispatch. The operator pulls the planning repository on the build host and pastes the dispatch paragraph; the agent checks the setup file by its SHA-256 and follows it, and the setup file gives it the agent prompt, word for word (process guide §2.2, PLAN-043). A step prompt closes its issue with `Fixes #N`: #214 for v7.7.1.2, #215 for v7.7.1.3, #216 for v7.7.1.4, #250 for v7.7.1.5, #217 for v7.7.2.1, #218 for v7.7.2.2, #219 and #224 for v7.7.2.3, #220 for v7.7.3.1, #221 for v7.7.3.2, #222 for v7.7.3.3.
3. Checkpoint failures. When the agent posts `⛔ CHECKPOINT FAILED`, it has stopped. If the prompt is wrong, the planning session corrects it; if the code is wrong, the agent investigates and reports. Nobody tells the agent to make the check pass.
4. Reviews (process guide §2.4). The agent marks the PR ready and starts the inline round itself (PLAN-027). Then the external reviews run: reviews A and C side by side, then review B, always last: Gemini 4 Neon in Google Antigravity's `agy` CLI on the planner LXC, through the transport script, with part B of the review file, or the runner (PLAN-023, PLAN-046, PLAN-047, PLAN-076, PLAN-081). After its assessment of review B the agent posts the one Codex request through its check file and records that review (PLAN-078). The agent waits for the inline round with the check block `inline` and ends each round with the check block `body` (PLAN-043). Section 7 shows the scheme.
5. Evidence check before the merge: the agent runs the check block `body <PR#> final` as the last step of its last round and posts its last line, `body final PASS at <commit>`; the operator confirms that the commit is the head, and runs it again only if a commit came after (PLAN-046). The PR body holds the gate outputs, the per-item verification and the device evidence. The branch holds the session log, the consolidated audit, `CURRENT-STATE.md`, the changelog entry, and this file with the step's row marked.
6. Merge and tag, by the operator.
7. Post-merge check: the operator updates the checkout on the build host to `main`, and the boards that the step flashed report the new version; the planning session checks `main` and `VERSION` at its next restart check (PLAN-043).
8. Metrics and step closure. The agent fills the process-metrics block of the consolidated audit, with the metric line of the gate record (process guide §6.2). The planning session reads the merged PR and the audit, and corrects the next prompt at its gate.

## 7. One code step with reviews A, B and C

```mermaid
sequenceDiagram
    autonumber
    participant P as Planning session
    participant Y as Operator
    participant A as Coding agent
    participant R as Reviewers
    P->>Y: Prompt, gate record, review file (common part, A, B, C)
    Y->>A: Dispatch paragraph: the setup file and its SHA-256
    A->>A: Branch, edits, checks, device tests
    A->>R: PR ready, then it posts /gemini review
    R-->>A: Inline reviews: Copilot, Gemini
    A->>Y: Assessment and fixes posted
    Y->>R: Start reviews A and C
    R-->>A: Reviews A and C, one comment each
    A->>Y: Second assessment and fixes
    Y->>R: Review B: agy on the planner LXC through the transport script, or the runner from main
    R-->>A: Review B, one comment: agy, one line and three passes, the file fetched, checked and posted by the operator. The runner: three turns
    A->>R: Assessment of review B, then the one Codex request, through the check file
    R-->>A: Codex review of the head
    A->>Y: Last fixes, then the consolidated audit
    Y->>P: Merged and tagged, then the report back
    P->>P: Step closure: correct the next prompt
```

This scheme holds from the merge of the review-runner PR, R5r (PLAN-022, PLAN-023). Review B runs in Gemini 4 Neon in Google Antigravity (its `agy` CLI on the planner LXC, effort High; PLAN-076; through the transport script, with the staged GitHub data; PLAN-081, PLAN-086), in the runner or, on a step without review C, in Muse, each with part B of the review file; the step's review file names the default and the fallback, and the consolidated audit names any change (PLAN-046, PLAN-047). Review A of a MEDIUM or HIGH step runs as Claude Opus 5.5 in a Claude Code session of its own on a second Claude account, outside the build host and apart from planning and from the coding agent, from the line of the block `reviewa`, and waits when that account's allocation is spent; a LOW step keeps the `agy` CLI, as Claude Opus 5.5 at effort Medium, and runs in Claude Code on the second Claude account when the allocation for Claude models in `agy` does not suffice; the Round Summary names the venue that ran (PLAN-093, PLAN-102). Review C is required on MEDIUM and HIGH firmware steps and optional elsewhere (PLAN-036).

Two files have similar names. The review file of a step holds the instructions for the reviewers; the planning session writes it before dispatch. The consolidated audit is the record of all reviews: each finding, whether it was warranted, and what was done; the coding agent writes it in the PR and completes it after the last review round (HowTo §6.2).

## 8. Security track

- Today (SEC-003, SEC-004, SEC-ADR-001 amendments 2026-11 and 2026-12): the boards are reachable on the LAN only. Agents and scripts take the management login from `$ESP_USER` and `$ESP_PASS`; the firmware reads it, and each board's API key and OTA password, from the git-ignored `firmware/secrets.yaml`. The old values stay in git history and in historical records; R9 removed them from `Docs/board-measurement-protocol-v7.6.10.md`, which no longer polls the retired .170, and from `prompts/handoff/methodology-audit-findings-for-planning.md`. R18a makes them useless on the boards that it flashes, .173, .189 and .191 (PLAN-054).
- R18a, v7.7.1.5, right after R8. One LOW pull request moves the native API key and the OTA password to per-board `!secret` entries: the render template, the C3 YAML and both bootstrap YAMLs, whose fallback-AP passwords move too; the live test scripts take the login from `$ESP_USER` and `$ESP_PASS`. The operator creates the new values in `firmware/secrets.yaml`; the agent flashes .173, .189 and .191 in one sitting and puts the status codes into the PR (PLAN-054). The management login changes in the same sitting on these three boards, because the aggregator sends its own login to every satellite. .170 is excluded (PLAN-050), and .191 stops polling it. SEC-004 records the result, and RV-08 and RV-09 of SEC-ADR-001 are resolved for these boards.
- D-1, per-board management logins: a design step inside the 8.0 research session, built in 8.1 if a design is chosen.
- D-2, a login for the ESPHome page and its OTA form: a design step inside U1.
- The re-publish gate. No Internet route is created before all four hold, and a decision row records them:
  1. R18a is merged, the old password gets 401 on every project board on the LAN, and the retired .170 has left the LAN (PLAN-069).
  2. A Cloudflare Access application with an Allow policy covers the hostname before the route exists.
  3. Only the aggregator is published. Satellites stay on the LAN.
  4. SEC-002 is decided again for readers on the Internet: Access is the only gate for history, or a firmware step puts a login on history.
- Outbound connections of Phases 8 and 9 (Telegram, ntfy, Azure) are not routes. Their tokens follow SEC-003: `firmware/secrets.yaml` or the settings NVS namespace, never a tracked file.

## 9. After v1.0

Each phase opens with one research and prompt-production session, then runs its steps with SP. Version numbers after v1.0 are proposals; a prompt confirms each one. Before the first row below starts, one session plans this section again from the results of R19 (PLAN-124); the issues are in milestone "v1.1" (PLAN-130).

| Work | Estimate (sessions) | Needs | Version |
|---|---|---|---|
| U1: ESPHome upgrade spike on .173 and .192, with D-2 and a partition-over-OTA rehearsal, and the dashboard's match of live states by the web server's entity id, whose format ESPHome 2026.4.1's source says changes in 2026.8.0 (#314 and #315, PLAN-121, PLAN-130); go or no-go | 3 to 5 | v1.0 | – |
| U2, only on go: fleet upgrade (HIGH) | 4 to 6 | U1 ends in go | v7.7.4.1 |
| v1.1: the PLAN-004 partition layouts as their own HIGH step; over OTA if U1's rehearsal passed and U2 shipped, otherwise USB reflash with history re-import; .173 first. The former v7.7.5.x optimisation sprint (PLAN-010, PLAN-011) belongs to v1.1, with #205. The size for the 4 MB C6 is decided anew first: PLAN-004's 480 KB is less than today's 512 KB (PLAN-130) | 5 to 7 | U2, or U1 on no-go | v7.7.4.2 / v1.1 |
| Clock rule: no point enters v3 before the board's clock is synced, and future windows are cleaned (#259, with #293 (PLAN-118) and the open-window part of #299 (PLAN-121); milestone "v1.1", PLAN-130) | no estimate yet | v1.0 | – |
| v1.1 also: the two shared-state races #291 and #292, one ownership design for `SensorEntity` and `HistoryBuffer` (#296), with PLAN-011's RAM-window work and no later than 9.2 (PLAN-118); with them #299, the import and the points still in RAM, its part on the open window with #259's clock rule (PLAN-121) | 5 to 7 | v1.1 | a prompt names it |
| The live values (#280, #281), before Phase 8.0, because Phase 8's rule schema defines "no data" from live values (PLAN-118); with them #309 (the dashboard's staleness marker), #310 (the exporters' 0.0 for a value they cannot collect) and the audit's comment on #280 (PLAN-121) | 2 to 3 | v1.0 | a prompt names it |
| One MEDIUM aggregator correctness step on .191 with .173 as the satellite under test (#295: #282 to #290, #289 the ping parts, #290 the departure from Rule 40 of PLAN-116), merged before Phase 8's research step fixes the rule schema (PLAN-118); with it #305 to #308 and the audit's comments on #282, #286, #287, #288 and #290 (PLAN-121) | 4 to 6 | v1.0 | a prompt names it |
| Multi-probe ping: more than one `icmp_ping` device on a board, each probed; until then the manifest validator refuses a second one (#300 A5, PLAN-122) | – | v1.0 | – |
| Phase 8 batch 1: 8.0 research (TLS client path on the S3, Telegram, rule schema, settings NVS namespace) with D-1; prompts 8.1 and 8.2; go or no-go on the TLS path | 2 to 3 | v1.1 | – |
| 8.1 settings NVS schema and UI | 4 to 6 | 8.0 | v8.1.0.1 |
| 8.2 Telegram channel | 3 to 5 | 8.1 | v8.1.0.2 |
| 8.3 ntfy.sh channel | 3 to 5 | 8.2 | v8.1.1.1 |
| 8.5 extra conditions (8.4 email only on request) | 2 to 3 | 8.3 | v8.1.3.1 |
| Phase 8 closure; Phase 9 batch 1 (9.0 research, a dated Azure price snapshot, prompts 9.1 and 9.2; PLAN-013) | 2 to 3 | 8.5 | – |
| 9.1 cloud settings | 3 to 5 | 9.0 | v9.0.0.1 |
| 9.2 hourly upload, beside the tier-2 skeleton | 5 to 7 | 9.1 | v9.0.0.2 |
| Calibration window: at least two weeks of billed usage, beside 9.3 and 9.4 | – | 9.2 | – |
| 9.3 store-and-forward | 4 to 6 | 9.2 | v9.0.1.1 |
| 9.4 MQTT bridge (optional) | 5 to 7 | 9.3 | v9.0.2.1 |
| 9.5 dashboard cloud status; cost model calibrated on the measured weeks | 5 to 7 | 9.4 and the calibration window | v9.0.3.1 |
| Tier-2 reference document and Phase 9 closure; tag | 5 to 7 | 9.5 | v1.2 |
| Zigbee spike and the single-chip against two-chip gate | 5 to 7 | Phase 9 closure | – |

Phase E comes after Phase 9, and its step E-b waits for the Zigbee spike (PLAN-014). #293 (samples before the clock syncs) goes with #259's clock rule; #294 (the "Current Time" text sensor) goes with the next step that edits the generator's 15-minute lambda (PLAN-118).

## 10. Open findings

Only findings that a ladder step owns, and that no issue and no row of `CURRENT-STATE.md` tracks.

| Finding | Owner |
|---|---|
| .180 may also run a partition table without a history partition, as .173 and .184 did (read its `/api/storage-stats`) | .180: before U1 |

## 11. Risks

Ordered by expected effect on the schedule.

| # | Risk | How you will know | Mitigation |
|---|---|---|---|
| 1 | The operator has fewer sessions a week than planned | Two planned sessions in a row slip | No date is promised; the critical path never has two firmware steps in parallel; R15b leaves the path only by a new row (PLAN-124) |
| 2 | The v7.7.2.2 migration loses retained history | A device's export after the migration differs from its export before the upload; a boot loop | Backups in R7 and R11; the export of each device before the upload, and the import as the rollback, exercised on .173; rehearsal on .173 and .184 with real data; two auditors and a compile gate (PLAN-067) |
| 3 | Review rounds grow on the HIGH steps (R8, R11, R17) | A PR reaches review round 3 | The producer's compile before dispatch and the check of the build host's ESPHome version (PLAN-125); intent style on MEDIUM steps; checkpoints that stop and do not fix, apart from one repair of the agent's own edit (PLAN-045) |
| 4 | The v7.7.1.4 restore crashes on boot | A board boot-loops after the OTA update | .173 first; USB cable ready; the v7.7.1.3 build kept for recovery; history re-import from the R7 backups |
| 5 | The C6 with 4 MB flash exceeds its OTA slot | A `.bin` above about 1,690 KB at any step from v7.7.1.3 | `.bin` size recorded at every step; a size checkpoint in every prompt from Batch 2 on |
| 6 | ESPHome drifts: the container is updated, or an upgrade is tried inside a phase | A version other than 2026.4.1 at the producer's compile, before a dispatch or in a step's §2 (PLAN-125) | PLAN-016; the upgrade spike only after v1.0 on test boards |
| 7 | The adoption of the method grows into a methodology project | A change before v1.0 outside the lists of PLAN-017, PLAN-021, PLAN-022 and PLAN-124; batch prompt v3.0 longer than v2.0 | PLAN-012; anything else waits until after v1.0 |
| 8 | The TLS client path of Phase 8 does not exist in this build | The 8.0 spike cannot post to Telegram from the S3 within 40 KB peak heap | 8.0 is a research step with a go or no-go; the fallback is the aggregator posting to the tier-2 ingest |
| 9 | Tier-2 grows into a product | A `tier2/` PR adds a component that the reference document does not list | A not-in-scope list from the first tier-2 PR; a hard stop at the Phase 9 closure |
| 10 | Planning produces documents and no merged steps | A session between two steps writes a methodology document (R19 is the one allowed case, PLAN-124); R5 or R5r grows beyond its list | PLAN-012; R5b has a session budget and a stop at two audit sessions for each producer session |
| 11 | A board without PSRAM runs out of heap: the WROOM .170 did in R8; the C3 .189 has no PSRAM either | `min_free_heap` below 1,024 B at a reading of a step | The floor stops the step (PLAN-046); from v7.7.2.2 the v3 store has no cap of slots without PSRAM, and R11 merges only when .184's minimum free heap is at least 1,024 B right after its migration and 24 hours later (PLAN-067); memory changes measured later (BLE connection slots, the socket cap of #224, the RAM window of PLAN-011). In R8 .170 fell to 880 B at 101,194 s: it went back to v7.7.1.3 and is retired (PLAN-050); a board that lacks the resources for the plan retires on its last working firmware (PLAN-051) |

## 12. What still holds of the feature roadmap

`Docs/archive/planning-2026-05/feature-roadmap.md` is history. Its phase order, its cloud target and the place of Phase E are superseded by PLAN-013 to PLAN-015. These parts still hold:

- The five principles: solve real problems; preserve stability; keep deployment simple; avoid over-engineering on a constrained target; adopt only what improves things step by step.
- Phase 10, dashboard UI (low to medium priority): responsive sizing and a multi-language interface. Translation sets cost flash on 4 MB boards. Plan: `Docs/phase-10-dashboard-ui-plan.md`.
- Phase 11, analytics (low priority): statistics in the browser first; no inference on the ESP32; cloud analytics only after Phase 9.
- Deferred: a heat-index value in the browser (low effort, in a dashboard phase); dashboard panes for a second sensor type (when one exists); an encrypted secrets partition (not a priority for a home deployment); Cloudflare Access as a deployment guide only, not a firmware feature (see the re-publish gate in section 8).
- `README.md` never presents a future capability as shipped.
- Phase names: a number for a feature phase, a letter for an infrastructure or refactoring phase.
