# Record — the routine PR of PLAN-072: the review rules for Codex (2026-12-10)

_The record of the routine documentation PR between R9 and R10 (PLAN-072; no row of the ladder in `Docs/plan-of-record.md`). Sections 1 to 5 are a supplied text that the planning session wrote on 2026-12-10 (session 28); the coding agent writes sections 6 to 8._

## §1 Why

PLAN-072 allows one routine documentation PR between R9 and R10. It adds a section "Code Review Rules" to `AGENTS.md`, which the Codex review in GitHub reads (PLAN-073), and tests one Codex review of the final head of this PR and of R10's: the operator asks for it on the head after the agent's assessment of review B (PLAN-074). The operator's decisions of 2026-12-10 add three rows to it, so that they are on `main` before R10's dispatch: Rule 40 allows a read-only, streamed read in an HTTP handler (PLAN-075), which R10's reader needs and which Codex flagged on PR #253 as Rule 40 stood; reviews A and B run in the `agy` CLI on the planner LXC after the trial of PR #253 (PLAN-076); and .185 takes .184's place if .184 lacks the flash (PLAN-077). It changes no firmware, no script and no workflow, and touches no board. `VERSION` stays 7.7.1.5.

The method stays frozen to v1.0 (PLAN-012). The rows PLAN-073 to PLAN-077 are the operator's decisions and name themselves as exceptions within this PR; this PR adds no rule beyond them.

## §2 What changes, item by item

| Item | What | Where | Row |
|---|---|---|---|
| (a) | A section "Code Review Rules" with three rules, each with its safe path: history data (P1), gates (P1), secrets (P0). OpenAI's page "Review GitHub pull requests with Codex" (developers.openai.com/codex/integrations/github, read 2026-12-10) names the heading `## Code Review Rules` and says that Codex flags only P0 and P1 issues in GitHub (PR #253 also got a P2) | `AGENTS.md` | PLAN-072, PLAN-073 |
| (b) | The at-mention rule: the operator's one comment that asks Codex for a review of the head after the round of review B is a command, as `/gemini review` is; no agent writes it | `AGENTS.md`, `Docs/development-process-guide.md` §2.4 | PLAN-074 |
| (c) | Rule 40 in every place that states it (contract rule 4): writes, erases, initialization and commits stay off the httpd task; a read-only, streamed read with its own read-only handle, chunked output and yields may run in the handler. The text says that `handle_history_()` (R14; `CURRENT-STATE.md`, row "R10 internal audit round 2, F11") and `handle_storage_stats_()` (R10, #248 B10) do not meet this yet | `AGENTS.md` (the rule, checklist item 2, the severity Blocking), `.gemini/styleguide.md` (its copy, PLAN-039), `.github/instructions/firmware.instructions.md`, `Docs/writing-guide/checklists/firmware.md`, `Docs/architecture-overview.md`, `prompts/prompt-index-and-workflow.md` | PLAN-075 |
| (d) | The venues of reviews A and B: the `agy` CLI on the planner LXC (Claude Opus 5.5 at effort Medium for A, Gemini 4 Neon at effort High for B) | `Docs/development-process-guide.md` §2.4, `Docs/plan-of-record.md` §7 | PLAN-076 |
| (e) | The decisions, one per row | `Docs/decisions/decision-log.md` | PLAN-073 to PLAN-077 |
| (f) | Section 2 (R10 next); the sentence on the exceptions to PLAN-012; the block of R10 (.185 if .184 lacks the flash, and the Codex review after R10's round of review B); section 7 (the venues) | `Docs/plan-of-record.md` | PLAN-072 to PLAN-077 |
| (g) | The next action (R10 itself) and item 1 of "What's Next"; the fleet table gains the reserve board `sat-c6-8m-185`; "Stale Documents" gains the measurement protocol of v7.6.10 (the operator, 2026-12-10) | `CURRENT-STATE.md` | PLAN-077 |
| (h) | This record, the review file and the operator page of this PR | `prompts/handoff/phase7/codex-rules-2026-12-10.md`, `prompts/handoff/phase7/codex-rules-2026-12-10-review.md`, `Docs/operator/codex-review-rules.md` (new) | PLAN-072 |

R10's prompt and check file on `main` name `main` of R9 (`7d3ee4b`) and Rule 40 as `main` writes it today. After this PR merges, the planning session renders R10's bundle again at its pre-dispatch gate: `main` of this PR; R10's §4 line on Rule 40 with PLAN-075; the Codex round (PLAN-074): the block `codex`, the body check that accepts the operator's one request, its row in the Round Summary, and the request on R10's operator page; reviews A and B in the `agy` CLI (PLAN-076): R10's prompt item on the external reviews, the rows of A and B in its Round Summary, and parts A and B of its review file; and its supplied text for `AGENTS.md`, which must keep the file under 200 lines (PLAN-029).

## §3 The checks of this PR

- The block `copy` copies the thirteen supplied files and checks the SHA-256 of each; `copy verify` checks them again in the PRE-PR gate.
- CHECKPOINT A: the decision log, against `main`, gains the five rows PLAN-073 to PLAN-077 of 2026-12-10, in order, and loses no line but its line "_Updated: …_"; `AGENTS.md` has the section "Code Review Rules" once, with its three rules, and stays under 200 lines (PLAN-029); no line of the six files of item (c) keeps the old wording of Rule 40; the three parts of `.gemini/styleguide.md` that copy `AGENTS.md` (Critical Rules, the review checklist, the severities) equal it; `AGENTS.md`'s section "Device Testing" and the anchors of R10's check file in `CURRENT-STATE.md` and the plan of record are as `main` has them.
- The PRE-PR gate: the scope list, the screens of the added lines (a key, password or token literal, a value of `firmware/secrets.yaml` or of the login variables, an at-mention of a bot), lint in baseline mode on every changed file, and `bash scripts/preflight.sh`.
- The block `codex`: the operator's one Codex request, and the Codex review of the head that it names.

## §4 In the planning repository

The planning work behind this PR is in the private planning repository, `steps/codex-rules/`: the edits, the sources of the prompt and the check file, the rehearsal, the negative tests, the internal audit round and the gate record; and session 28's notes, with the facts read on OpenAI's and Google's pages.

## §5 The Codex test (PLAN-072, PLAN-074)

After the agent's assessment of review B, the operator posts one comment that asks Codex for a review of the head; the agent never writes it. The block `codex <PR#>` waits for that review, at most 5 minutes in one run, and prints the commit that Codex reviewed and its findings by priority. The agent writes them into section 6 and the Round Summary, assesses each finding as in any round, and then ends the round with `body <PR#> final`. The reviewed head is the final head of PLAN-072 but for the agent's record of the review and any fix that a finding asks for (PLAN-074). The test compares this review with the automatic review that Codex ran when the PR became ready: if the review after review B finds nothing that reviews B and C found, the cause is not timing. R10 repeats the test after its round of review B.

## §6 Review findings by severity

| Round | Reviewers | Head reviewed | Findings by severity | Disposition |
|---|---|---|---|---|
| Inline | Copilot, Gemini, automatic Codex | `33e385e97131973d10b49cd35f2986ec234d2fac` (all three) | Codex: 1 P1. Gemini: 1 medium. Copilot: 4 low observations, including 3 in its summary. | Five distinct bundle defects. Routed to the operator, R10's pre-dispatch gate and R17's reality check. Copilot's review was incomplete (PLAN-032). |
| Review C | Muse Spark | `69e8b1502efde83821f350bd5717fe498ef7f8b1` | 2 low findings and 3 questions | Expanded the Rule 40 and PLAN-026 routing, recorded the gate-record correction and reconciled screen evidence. |
| Review B | Gemini 4 Neon in the agy CLI | `cbd1c8ada416197a1540c006827f119145be5e39` | 1 medium, 1 low | Restored canonical acceptance criteria in the PR body. Routed the early body check and stale citations to R10's pre-dispatch gate. |
| Codex | Codex, asked by the operator | `45dc0374810eb53540eb11c2b5dd6ba7063aa0c1` | 1 P1, 0 P0, P2 or P3 | Recorded all four rounds and routed the final record gate gap to R10's pre-dispatch gate. |

screen PASS at 2dbd183b36f8b3427cd06828cb445ab18bed66e0
screen PASS at 33e385e97131973d10b49cd35f2986ec234d2fac
screen of pr-255-body.md: PASS
screen of pr-255-gemini.md: PASS
screen PASS at 69e8b1502efde83821f350bd5717fe498ef7f8b1
screen of pr-255-body.md: PASS
screen of pr-255-inline-assessment.md: PASS
screen PASS at cbd1c8ada416197a1540c006827f119145be5e39
screen of pr-255-body.md: PASS
screen of pr-255-review-c-assessment.md: PASS
screen PASS at 45dc0374810eb53540eb11c2b5dd6ba7063aa0c1
screen of pr-255-body.md: PASS
screen of pr-255-review-b-assessment.md: PASS

The Codex review after review B: codex PASS: Codex reviewed 45dc0374810eb53540eb11c2b5dd6ba7063aa0c1 after the operator's request; findings P0 0, P1 1, P2 0, P3 0

## §7 Process metrics

| Metric | Value |
|---|---|
| Producer sessions for this step's prompt (n of N); internal rounds; external rounds (m of M); auditor sessions (PLAN-061) | 1 (session 28; LOW has no session budget); 1; 0 of 0 (LOW: no external audit); 0 |
| Allowance stops; plan usage before and after each session; open deferred HIGH (PLAN-058, PLAN-061) | 0; the operator's readings of each session, in a comment on this PR; 1 (#248 A1) |
| Fix-cycle commits after the first review round | 0 |
| Defects that escaped the prompt gates into agent execution | 9 |
| Defects that escaped to devices | 0 (no board) |

## §8 Recommendations and where each was routed

Findings against R10's prompt or check file: reported for R10's pre-dispatch gate (record §2, last paragraph)

- Automatic Codex P1: the Codex gate checks that review B was posted before the request, but does not require the agent's assessment to precede it. The operator follows PLAN-074 on this PR. Route the gate check and a negative test to R10's pre-dispatch gate before reusing the logic.
- Gemini medium: the review B answer parser can raise an index error for a truncated expectation file. Route explicit validation and a negative test to R10's pre-dispatch gate before reusing the parser.
- Copilot low: the operator checklist omits the line-limit clause from the quoted checkpoint A output. For this PR, use the check's actual output, reproduced in the PR body. Route the checklist correction to the operator for the next bundle revision.
- Copilot low: the plan-of-record summary does not repeat the PLAN-026 exception for review A's model. The decision row retains the exception. Route the summary clarification to R17's reality check.
- Copilot low (two observations, counted once): the firmware checklist heading and the operator overview use shorthand for Rule 40 that omits erases, initialization and commits. The full rule covers all four operations. Route the wording clarification to R17's reality check.
- Review C low 1: the architecture overview abbreviates the read exception in two places. Include the read-only handle, chunked output and yields at both locations in R17's Rule 40 wording review. This is a separate omission from the inline findings about write-side terminology.
- Review C low 2: include record §2 item (d) alongside the plan-of-record summary in the existing R17 routing for the PLAN-026 exception. The operator's gate-record comment cites PLAN-073 for the Codex request. The correct decision is PLAN-074. Carry that citation into R10's gate record at its pre-dispatch gate. The comment is outside the dispatched bundle.
- Review C question 1: assess any history or credential false positives against the actual diff. Synthetic test data that does not affect persisted history and placeholders that are not credentials do not meet the rules' conditions. Route any observed false positive from R10's Codex test to R17.
- Review B medium: restored the twelve canonical §7 acceptance criteria in the PR body. The initial paraphrase was an agent error. The bundle's non-final body check missed the mismatch. Route canonical criterion validation for both checked and unchecked boxes, with a negative test, to R10's pre-dispatch gate.
- Review B low: the two review headers of the fixed check file cite stale decision numbers. At R10's pre-dispatch gate, use PLAN-074 for the Codex review round and PLAN-076 for the agy Review B block.
- Codex round P1: the final checkpoint checks the §6 table header and the Codex gate line, but does not require the rows for individual review rounds. This record contains all four rows. At R10's pre-dispatch gate, require each scheduled round exactly once with a reviewed commit, findings and disposition. Test an omitted row, a duplicate and an empty cell.
