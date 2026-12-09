# Record — R8r: the return PR of the process review after R8 (2026-12-08)

_The record of step R8r (row 12a of `Docs/plan-of-record.md`; PLAN-056). Sections 1 to 5 are a supplied text that the planning session wrote on 2026-12-08 (session 24); the coding agent writes sections 6 to 8._

## §1 Why

R8 (v7.7.1.4, HIGH) took six producer sessions and four external audit rounds, and its audit loop had no exit: each GPT Astra round found new HIGH findings, and dispatch needed none open (PLAN-037; `prompts/phase7/v7.7.1.4-audit.md`). Four reviews of the process compared the causes. The operator decided the changes on 2026-12-08. The reasoning is in the master plan of that review, in the private planning repository: `process-review/after-R8-final-reconciliation-and-plan.md` at commit `ce6ef49`, sections 4, 7 (step 3), 11 and 13.

The method stays frozen from R9 to v1.0 (PLAN-012, PLAN-017). This PR is the one exception (PLAN-056). It holds items (a) to (j) below and nothing more. It only removes text or turns text into checks.

## §2 What changes, item by item

| Item | What | Where | Row |
|---|---|---|---|
| (a) | The budget per bundle, and the end of the budget with the containment test; the further internal round of PLAN-043, PLAN-044 and PLAN-048 (1) stays, within the budget | `prompts/producer-contract.md` rules 5.4 and 5.5; process guide §3.1, tier table; audit template v2.0 | PLAN-057, PLAN-058 |
| (b) | The shipped-package check is the last command before hand-over | contract rule 9.8; planner page, step 7 | PLAN-060 |
| (c) | The first internal round's method: expected results derived without the bundle's code, on blind-staged inputs | contract rule 5.4 | PLAN-059 |
| (d) | The metric line: producer sessions, internal rounds, external rounds, auditor sessions, allowance stops, plan usage, open deferred HIGH | process guide §6.2 and §2.1 item 6; contract rule 9.8; `prompts/phase7/consolidated-audit-template-phase7.md`, "Process metrics" | PLAN-061 |
| (e) | A wait of more than 5 minutes ends the agent's turn; the stop rule reads "out of context or allocation" | contract rule 7.12; process guide §2.2, block A items 11 and 14 | PLAN-056 |
| (f) | Phase closure, items 3, 4, 7 and 8: no new rules by default; the reality check and its cadence | process guide §4.3; plan of record, the block of R17 | PLAN-062 |
| (g) | A planning venue: Claude Code on the operator's subscription on a credential-free machine that is not the build host; step 6 of the planner page points to the contract | `Docs/planner-start-here.md` | PLAN-064 |
| (h) | Audit template v2.0: no zero-HIGH loop and no escalation to a third auditor; the action list and the dispatch under contract rule 5.5 and the shipped-package check (§7 steps 6, 9 and 10) | `Docs/templates/prompt-audit-template.md` | PLAN-058, PLAN-060 |
| (i) | A Gemini audit gets two staged files, the tar and the setup file, checked with `sha256sum -c` first | contract rule 5.3; audit template, tier note | PLAN-065 |
| (j) | Batches 3 and 4 are produced rolling | plan of record: §2, the ladder (R9, R11, R12, R13, R16, R17), the block of R9 and R13; `prompts/handoff/phase7-batch-production-prompt-v3.md`, the trigger table and "Deliverables"; contract rule 2.2 | PLAN-066 |

The HIGH design page (PLAN-063) is a row of the master plan's §11 "With the return PR". Its text sits in process guide §4.1 (item 7 of the assumption audit) and in the block of R9 and R13, as §13 of the master plan places it.

Also in this PR: the ladder row 12a of this step; R7's "Actual (sessions)" `–` and R18a's `planning 3, operator 1` (the operator's decisions of 2026-12-08: from R18a on, the count of plan of record §4 as R6 used it, producer sessions plus the closing session); `CURRENT-STATE.md`, its next action, "What's Next" item 1 and one row of "Unimplemented Recommendations" (§5).

Wording: the master plan's draft rows say "reviewer sessions" for the sessions of the external auditors. The rows and the rules here say "auditor sessions", so that they are not confused with reviews A, B and C of a PR.

Amendment 2 (2026-12-09, after reviews C and B of PR #252) carries the same items into places that the first texts missed or got wrong: contract rule 5.4 (the first internal round comes before the first external round; review C F1), 5.5 (wording; Copilot) and 7.13 (the waits handed back; F3); process guide §3.1 (MEDIUM's further round stays optional, PLAN-044; review B NF-1), §6.2 and §2.5 item 4(c) (the metric line; NF-3); plan of record §4 (the count; NF-2) and §6 item 8 (the metric line; F2); audit template §6 item 6, §7 step 4 and its changelog (NF-7, NF-8); PLAN-062's amend target (NF-5); and two rows of `CURRENT-STATE.md` that route what stays open.

## §3 The measure of "only removes text"

The five method files are `prompts/producer-contract.md`, `Docs/development-process-guide.md`, `Docs/templates/prompt-audit-template.md`, `Docs/planner-start-here.md` and `prompts/phase7/consolidated-audit-template-phase7.md`. Against `main`, they must lose more lines than they gain, and more words, because each rule here is one physical line. The check file's PRE-PR block measures both with `git diff --numstat` and `git diff --word-diff=porcelain` and prints them. The decision log, the plan of record and `CURRENT-STATE.md` are records, not rules, and are not counted. The batch prompt, a reference text under the contract, changes words in two rows and one line for item (j) and is not counted either; the gate record gives its own counts.

Not changed, on purpose (master plan §7): the reviewer table of process guide §2.4 (review A in Antigravity waits for the pilot); orchestration; branch-first steps; new test frameworks; a shared check script in this repository; the HowTo, whose candidates are decided at R17.

## §4 In the planning repository

- The shipped-package check, `tools/check-package.sh`, with its three-case self-test, `tools/check-package-selftest.sh`. It unpacks the delivered tar into a clean folder through the setup file, then runs `copy`, lint and scope, and stops on the first failed stage with a non-zero exit, also through a pipe. Self-test: the intact package passes; a changed listed file, with the tar's hash updated to match, stops at the per-file hash check of step 0; a forced lint failure after the hashes pass stops the run before scope. Both tools remove only folders that hold their own marker, so on the build host they stop before they change anything. The gate record of R8r holds its output.
- Retired by name, never to be reused: `steps/R8/setup-stage.sh` (it runs without `set -e` and exits 0 whatever fails when piped into `tee`) and `steps/R8/rehearse.sh` (it rebuilt the check file, so a stale hash survived until round 9).

## §5 Lessons of R18a, and where each goes

None widens this PR.

| # | Lesson of R18a (PR #251) | Goes to |
|---|---|---|
| 1 | The operator page and the agent check test only that the login loader is readable; R4's loader was still installed. They should test it by its SHA-256 | R9, R10's bundle |
| 2 | The operator page lost R8's one-line requests for reviews A and C | R9, R10's bundle |
| 3 | An edit tool can add a final newline, and a whole-file checkpoint then stops (CHECKPOINT B, repaired once); its message should name the difference | R9, R10's bundle |
| 4 | Nothing records that the agent ran `screen` before each push and post; PRE-PR's screen passed | R9, R10's bundle |
| 5 | The review costs: review A in Antigravity with Claude Opus, 75 % of a 5-hour allocation and 38 % of the weekly Claude allocation; review B 10 % and 10 minutes; the coding agent 25 % end to end | Item (d), as the first usage readings; review A's venue waits for the pilot |

Lessons 1 to 4 are one row of "Unimplemented Recommendations" in `CURRENT-STATE.md`.

## §6 Review findings by severity

| Round | Reviewers | Head reviewed | Findings by severity | Disposition |
|---|---|---|---|---|
| Inline | Copilot (incomplete), Gemini, Codex | `434e8e8` (all three) | 1 HIGH, 1 MEDIUM, 1 LOW | Three findings on fixed texts recorded in §8. Codex completed with no findings. |
| Review C | Muse Spark | `5a39795adcd4e01e337d48d850f91d7ad1c3d6c9` | 3 MEDIUM, 4 questions | Three documentation findings upheld and referred to the operator for a planning decision. Questions answered and routed below. |
| Review B | Gemini 4 Neon in Google Antigravity | `89b42d08383e460b05db313d7dcf07e084a65bf6` | 4 MEDIUM, 3 LOW, 1 cosmetic | Corrected NF-4. Routed fixed-text findings below, with qualifications for NF-7. |
| Amendment 2 | the planning session | `ab410260edaf2be43f62c99cff23ad3e1f1a247f` | review C F1 to F3, review B NF-1 to NF-3, NF-5, NF-7, NF-8, Copilot's LOW | fixed in the supplied texts |
| Review B follow-up | Gemini 4 Neon in Google Antigravity | `fc2ffb40e7372b439aeba1a695fec183b48cd7df` | 0 new findings | Confirmed the Amendment 2 fixes and the existing follow-up routes. |

- Before pushing task group 1: `screen PASS at 4d086762dde1ccd91a8d933e1edd67d362be8eb7`
- Before pushing task group 2: `screen PASS at 434e8e8e646d50e86cf8302d41f0569f72cb855e`
- screen of pr252-body.md: PASS
- screen of pr252-inline-request.md: PASS
- Before the inline disposition push, the screen flagged the required audit-log paths at local commit `da5a99f`.
- screen of pr252-screen-failure.md: PASS
- The screen failed again at local commit `1642ee1` after removal of the Markdown quoting. Amendment 1 changed the required audit-log format.
- screen of pr252-checkpoint-stop.md: PASS
- screen PASS at 5a39795adcd4e01e337d48d850f91d7ad1c3d6c9
- screen of pr252-body.md: PASS
- screen of pr252-inline-assessment.md: PASS
- screen PASS at 89b42d08383e460b05db313d7dcf07e084a65bf6
- screen of pr252-body.md: PASS
- screen of pr252-review-c-assessment.md: PASS
- screen PASS at a0b0e3a71ef0ec2005324638e9b1a1428e9bab41
- screen of pr252-body.md: PASS
- screen of pr252-review-b-assessment.md: PASS
- screen of pr252-body.md: PASS
- screen of pr252-final.md: PASS
- screen PASS at ab410260edaf2be43f62c99cff23ad3e1f1a247f
- screen PASS at fc2ffb40e7372b439aeba1a695fec183b48cd7df
- screen of pr252-body.md: PASS
- screen of pr252-amend2-assessment.md: PASS
- screen of pr252-amend2-final.md: PASS

## §7 Process metrics

| Metric | Value |
|---|---|
| Producer sessions for this step's prompt (n of N); internal rounds; external rounds (m of M); auditor sessions (PLAN-061) | 1 (session 24; LOW has no session budget); 1; 0 of 0 (LOW: no external audit); 0 |
| Allowance stops; plan usage before and after each session; open deferred HIGH (PLAN-058, PLAN-061) | 0; the operator's readings of each session, in a comment on this PR; 1 (#248 A1) |
| Fix-cycle commits after the first review round | 2 (Review B NF-4 and the Amendment 2 supplied-text fixes; excludes record-only disposition commits and Amendment 1) |
| Defects that escaped the prompt gates into agent execution | 14 |
| Defects that escaped to devices | 0 (no board) |

## §8 Recommendations and where each was routed

Lessons 1 to 4 of R18a (section 5): CURRENT-STATE.md, row "R18a lessons (R8r record, §5)"

- Copilot HIGH, YAML secret-value screen coverage. The fixed extractor selects only names containing `password` or `key`. Route the coverage gap to the operator for an issue in check-file production.
- Gemini MEDIUM, Review B runner freshness. The fixed block reads the local `origin/main` ref and can use a stale runner if that ref has not been refreshed. Route to the operator for an issue in check-file production.
- Copilot LOW, deferred-HIGH wording. The supplied contract leaves the counted noun implicit and uses awkward phrasing for consecutive step closes. Route to R17's reality check.
- Review C F1, MEDIUM. Contract 5.4 leaves the order of a follow-up round triggered by an external audit unclear. Refer to the operator for a planning decision on an amendment that makes the ordering per session.
- Review C F2, MEDIUM. Plan of record §6 item 8 retains the older shorthand for the metric line. The current template gives the complete fields. Refer to the operator for a planning decision on an amendment pointing to process guide §6.2.
- Review C F3, MEDIUM. Contract 7.13 omits the operator hand-back for both waits. Rule 7.12 supplies that requirement for the full contract. Refer to the operator for a planning decision on an amendment cross-referencing it in 7.13.
- Review C Q1. PLAN-057 sets session ceilings for MEDIUM and HIGH. LOW has one internal round and no external round under rule 5.4. Rule 5.5 gives no LOW-specific trigger for applying the end-of-budget test. Route to R17's reality check.
- Review C Q2. The audit template distinguishes reconciliation from a new auditor verdict but does not say how to count a separate reconciliation session. Route to R17's reality check.
- Review C Q3. PLAN-062 and PLAN-063 state new decisions, and the record points to the corresponding guide sections. Route the question about explicit amend targets to R17's reality check.
- Review C Q4. Rule 5.5 requires narrowing or splitting when containment fails. It does not grant automatic budget resets or authorize repeated narrowing without operator decisions. Route that policy question to R17's reality check.
- Review B NF-1 through NF-3. The guide loses MEDIUM optionality, the planning-session tally still includes auditors, and the guide's old four-metric requirement conflicts with the expanded list. Refer all three to the operator for a planning decision.
- Review B NF-4. Corrected the fix-cycle count from two to one. The metrics correction itself is the first review-driven fix.
- Review B NF-5. PLAN-062 replaces the guide's earlier method check, so the omitted amend target is a traceability gap. Route to R17's reality check.
- Review B NF-6. File-mode screening lacks the added-line literal and bot-mention checks. Refer to the operator for the check-file production issue.
- Review B NF-7. The audit-template order repeats Review C F1 and follows the same planning route. Lane coverage still applies before reconciliation is complete; the verdict wording warrants clarification at R17, with no separate dispatch defect recorded.
- Review B NF-8. Route the stale check output to future check-file production and the missing PLAN-060 changelog reference to R17's reality check.

The escaped-defect count counts the shared ordering defect once, counts the two distinct cosmetic omissions in NF-8 separately, and excludes the agent's NF-4 counting error.

After Amendment 2, the open items follow these two rows of `CURRENT-STATE.md`.

- **PR #252 reviews (check file)** — R9, in R10's check file. This covers the secret-key name filter, the runner's local ref freshness, file-mode screening and the stale R18a message.
- **PR #252 review C, questions 1 to 4** — R17's reality check (PLAN-062).
