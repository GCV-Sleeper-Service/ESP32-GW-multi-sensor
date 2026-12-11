# Record — R15: `AGENTS.md` evaluated, and the rule texts of R10's rows (2026-12-11)

_The record of R15, the documentation PR right after R10 (PLAN-079; row 14a of the ladder in `Docs/plan-of-record.md`). Sections 1 to 5 are a supplied text that the planning session wrote on 2026-12-11 (session 30); the coding agent writes sections 6 to 8._

## §1 Why

R10's PR carried five decision rows, PLAN-078 to PLAN-082, and left the rule texts as they were: PLAN-079 gives that work to R15, right after R10 and before R11's bundle is produced, together with the evaluation of `AGENTS.md` for obsolete content. On 2026-12-11, after R10 merged, the operator decided four more things, which this PR carries as the rows PLAN-083 to PLAN-086: what the evaluation removes (PLAN-083); a backup venue for review A, because `agy`'s allocation for Claude models ended before review A of PR #256 (PLAN-084); Claude's automatic code review of the repository is off (PLAN-085); and the transport of reviews A and B also stages the pull request's GitHub data, which review B of PR #256 could not read from `agy` (PLAN-086). The PR changes no firmware, no script and no workflow, and touches no board. `VERSION` stays 7.7.2.1.

The method stays frozen to v1.0 (PLAN-012). The rows PLAN-078 to PLAN-086 are the operator's decisions and name themselves as exceptions; this PR adds no rule beyond them.

## §2 What changes, item by item

| Item | What | Where | Row |
|---|---|---|---|
| (a) | The Codex request: from R11 on, and on this PR as a trial, the coding agent posts the one comment that asks Codex for a review of the head, once, after its assessment of review B, through the block `codexask` of its check file, which builds the fixed text; nobody writes it in any other way | `AGENTS.md` (the at-mention rule), `Docs/development-process-guide.md` §2.2 (item 11 and the paragraph under the block) and §2.4 (row 7 of the table and the at-mention sentence), `prompts/producer-contract.md` rule 7.13, `Docs/plan-of-record.md` §6 move 4 and §7, `prompts/phase7/consolidated-audit-template-phase7.md` | PLAN-078, PLAN-083 |
| (b) | The Gemini audit of a HIGH bundle: Gemini 4 Neon at effort Extra (`xhigh`) in the `agy` CLI on the planner LXC, under a second user of its own, with the sandbox on and no rule that denies commands, in a folder that holds only the two staged files; the operator tests the sandbox first | `prompts/producer-contract.md` rule 5.3, `Docs/templates/prompt-audit-template.md` (the line under the tier table; v2.1), `Docs/plan-of-record.md` (block of R11), `CURRENT-STATE.md` (next action) | PLAN-080 |
| (c) | The transport of reviews A and B: one script on the build host that reaches `agyrev` on the planner LXC over SSH, sets the clone, writes the line and the diff, and fetches and checks the answer; `agy` starts without `--mode` | `Docs/development-process-guide.md` §2.4 (row 6 of the table and two paragraphs), `prompts/producer-contract.md` rule 8.3, `Docs/plan-of-record.md` §6 move 4 and §7, the audit template and the consolidated-audit template (the venue of review B) | PLAN-081 |
| (d) | The evaluation of `AGENTS.md`: section 3 below | `AGENTS.md`, `.gemini/styleguide.md` (its copy of "Critical Rules", PLAN-039), `Docs/architecture-overview.md` (takes "Source Structure") | PLAN-079, PLAN-083 |
| (e) | Review A's backup venue: a new Claude session of the operator's subscription or of another Claude subscription, from the same line | `Docs/development-process-guide.md` §2.4 (row 4), `prompts/producer-contract.md` rule 8.5, `Docs/plan-of-record.md` §7 and block of R11, the consolidated-audit template | PLAN-084 |
| (f) | Claude's automatic code review (`claude[bot]`) is off and is no reviewer of the pipeline | `Docs/development-process-guide.md` §2.4 | PLAN-085 |
| (g) | The staged GitHub data: the file `review-github.md` in the clone, beside the line and the diff, written by the block `reviewb` from the data that it has just screened. This PR's review B is the trial | `Docs/development-process-guide.md` §2.4, `prompts/producer-contract.md` rule 8.3, `Docs/plan-of-record.md` §7 and block of R11, `CURRENT-STATE.md` (the row "PR #256 review B") | PLAN-086 |
| (h) | The decisions, one per row | `Docs/decisions/decision-log.md` | PLAN-083 to PLAN-086 |
| (i) | Section 2 (R15 merged, R11 next); row 14 gains R10's count, "planning 3, operator 2" (PLAN-045); row 14a is done; the sentence on the exceptions to PLAN-012; the blocks of R11 and R15; section 6 move 4; section 7 | `Docs/plan-of-record.md` | PLAN-079, PLAN-083 to PLAN-086 |
| (j) | The next action (R11) and "What's Next"; the row "PR #256 review B" is implemented; the row on the test counts names the change of `AGENTS.md`; one new row of "Unimplemented Recommendations" from the evaluation: the fragment list of `README.md`. "Last verified" stays: it records the operator's check of the boards | `CURRENT-STATE.md` | PLAN-079 |
| (k) | This record, the review file and the operator page of this PR | `prompts/handoff/phase7/agents-rules-2026-12-11.md`, `prompts/handoff/phase7/agents-rules-2026-12-11-review.md`, `Docs/operator/R15-agents-and-rule-texts.md` (new) | PLAN-079 |

Texts that state these rules and do not change: the prompts, check files, review files, records and operator pages of earlier steps. They are the records of those steps and say what held then.

## §3 The evaluation of `AGENTS.md` (PLAN-083)

The file had 199 lines on `main` at `c7fc568`. The operator chose the widest of three options on 2026-12-11: stale facts go, what another file can hold moves there, and the preservation rules are shortened to their rules. Every rule stays; so do the section names that `.github/copilot-instructions.md` and `.gemini/styleguide.md` use, and the section "Device Testing", against which the planning session checks board commands.

| Part of `AGENTS.md` | Verdict | Evidence |
|---|---|---|
| "Project Overview": "a Playwright test suite with ~370 tests" | The count goes | Three files disagree on it (`CURRENT-STATE.md`, row "Restart check 2026-11"); no agent needs a count |
| "Firmware Fragment Structure" and "Dashboard Module Structure" (two trees, 22 lines) | Moved to `Docs/architecture-overview.md`, "Source Structure"; one paragraph, "Source Structure", points there | A prompt names every file that its step changes; the table of generated files still names the sources. The architecture overview did not hold the trees before this PR, so this PR adds them there, with the counts of `main`: 9 fragments, 11 JavaScript modules and `base.css` in `dashboard/core/` (the old line counted 12 files), 9 components; its line "10 core JS modules" becomes 11 |
| Rule 40, last sentence: "`handle_history_()` (R14) and `handle_storage_stats_()` (R10, #248 B10) do not meet this yet" | Corrected: `handle_storage_stats_()` meets it; `handle_history_()` does not yet | On `main`, `handle_storage_stats_()` opens `nvs_open_from_partition()` with `NVS_READONLY`, calls `maybe_yield_nvs_scan_()` and sends its answer in chunks through `flush_chunk_buffer_()` (`firmware/core/web-handler.h`, v7.7.2.1, #248 B10; the record of PR #256, its first autonomous decision): it meets the three conditions. `handle_history_()` still opens through `open_history_nvs_()` (R14) |
| "csv.reserve() Bug (BUG-082) — RESOLVED in v7.7.1.1" | The rule stays under the heading "Streamed Responses (BUG-082)"; the sentence on `std::string::reserve()` and the PR number go | The bug is resolved since v7.7.1.1; the rule for new endpoints is what an agent needs |
| The at-mention rule | Rewritten for PLAN-078 | Item (a) of section 2 |
| "PR Title and Body — Preservation Rules": six items and a closing paragraph (12 lines) | Five items and a closing paragraph (10 lines): item 6 joins item 2; each item keeps its rule and loses its repetition; the two sentences on who may authorize a rewrite become one, "unless the operator's problem statement explicitly authorizes a rewrite for this PR", and item 5 points to it | The closing paragraph named a workflow `pr-body-preservation.yml`, "when present"; `.github/workflows/` holds no such file. The check that exists is `pr-body-check.yml` (process guide §2.5) |
| Everything else: the table of generated files, the other Critical Rules, "Device Testing", "Permissions, Deployment Targets and Instructions", the review checklist, the severities, "Code Review Rules", "PR Description Standards" | Unchanged | Each is a rule in force or a value that a step uses |

After this PR the file has 180 lines, 19 fewer, and about 200 words fewer. `.gemini/styleguide.md` copies "Critical Rules" word for word and takes the two changes of that section.

## §4 The checks of this PR

- The block `copy` copies the thirteen supplied files and checks the SHA-256 of each; `copy verify` checks them again in the PRE-PR gate.
- CHECKPOINT A: the decision log, against `main`, gains the four rows PLAN-083 to PLAN-086 of 2026-12-11, in order, and loses no line; `AGENTS.md` has 180 lines, keeps every `## ` heading of `main` in order and its section "Device Testing" as `main` has it, and names neither the workflow that does not exist nor a test count; the four parts of `.gemini/styleguide.md` that copy `AGENTS.md` equal it; no changed file writes the Codex request as text; the plan of record has R10's count in row 14 and row 14a done, and its section 2 is one paragraph; lines 3 and 4 of `CURRENT-STATE.md` are as this PR's text says, line 3 as `main` has it.
- The PRE-PR gate: the scope list, the screens of the added lines (a key, password or token literal, a value of `firmware/secrets.yaml` or of the login variables, an at-mention of a bot), lint in baseline mode on every changed file, and `bash scripts/preflight.sh`.
- The block `codexask`: it posts the one Codex request, only after the assessment of review B and only once. The block `codex`: that request, and the Codex review of the head that it names.

## §5 The two trials before R11 (PLAN-083)

R11 is HIGH. Two of its rules are new, so this LOW step uses them first.

1. The Codex request by the agent (PLAN-078). After its assessment of review B the agent runs `codexask <PR#>`. The block stops when the PR is a draft, when no review B is posted, when no comment with the line `## Assessment of Review B` follows the last review B, when the checkout is not at the head of the PR, when a request or an at-mention of a bot is on the PR in a way that the prompt's item 7 names, or when an earlier run of the block tried to post and saw no answer; when one request is there already, after the assessment, it posts nothing and passes; otherwise it posts the fixed text once and prints `codexask PASS`. Then the block `codex <PR#>` waits for the review, at most 5 minutes in one run, and prints the commit that Codex reviewed and its findings by priority. The agent records the result in section 6 and reports in section 8 whether the two blocks worked as written.
2. The staged GitHub data (PLAN-086). The block `reviewb <PR#>` writes `review-github.md` from the data that it has just screened; the transport script puts it into the clone. The agent does not run review B. It reports in section 8 what review B's "What I did not read" says about that file, for R11's planning.

## §6 Review findings by severity

| Round | Reviewers | Head reviewed | Findings by severity | Disposition |
|---|---|---|---|---|
| Inline | Copilot (incomplete), Gemini, automatic Codex | 5d1391560352b80e2678d8eff69d8cdff33c6f39 | Copilot: 1 high; Gemini: 2 medium; automatic Codex: 0 | Actual screen output verified; gate evidence gap routed to R17; both Python diagnostics reach a shell failure |
| Review C | Muse Spark | 510dda75833dbbaf9df6a206dabc4aaabadfafd9 | 1 low, 5 questions | PLAN-026 omission confirmed and routed to R17; five questions answered |
| Review B | Gemini 4 Neon in the agy CLI | 5c21dc5f36f75ad0fe9803b2d1fcecc8e333918b | 1 low; 2 snapshot evidence gaps | Inventory drift routed to R17; commit list and check-run timing routed to R11 planning |
| Codex | Codex, asked by the block codexask | 6f1532bfa89fc560fff52c73de98a8d2bb69a6bb | P0 0, P1 0, P2 0, P3 0 | No findings to address |

screen PASS at 3ddf973028029427206414df24e9290b23d12963

screen PASS at 5d1391560352b80e2678d8eff69d8cdff33c6f39

screen of r15-pr-body.md: PASS

screen of r15-gemini-review.md: PASS

screen PASS at 510dda75833dbbaf9df6a206dabc4aaabadfafd9

screen of r15-pr-body.md: PASS

screen of r15-inline-assessment.md: PASS

screen PASS at 5c21dc5f36f75ad0fe9803b2d1fcecc8e333918b

screen of r15-pr-body.md: PASS

screen of r15-review-c-assessment.md: PASS

screen PASS at 6f1532bfa89fc560fff52c73de98a8d2bb69a6bb

screen of r15-pr-body.md: PASS

screen of r15-review-b-assessment.md: PASS

The Codex review after review B: codex PASS: Codex reviewed 6f1532bfa89fc560fff52c73de98a8d2bb69a6bb after the request; findings P0 0, P1 0, P2 0, P3 0

## §7 Process metrics

| Metric | Value |
|---|---|
| Producer sessions for this step's prompt (n of N); internal rounds; external rounds (m of M); auditor sessions (PLAN-061) | 1 (session 30; LOW has no session budget); 1; 0 of 0 (LOW: no external audit); 0 |
| Allowance stops; plan usage before and after each session; open deferred HIGH (PLAN-058, PLAN-061) | 0; the operator's readings of each session, in a comment on this PR; 1 (#248 A1) |
| Fix-cycle commits after the first review round | 0 |
| Defects that escaped the prompt gates into agent execution | 3 |
| Defects that escaped to devices | 0 (no board) |

## §8 Recommendations and where each was routed

Trial 1, the Codex request through the block codexask (PLAN-078): Both blocks worked as written. `codexask PASS` confirmed one request (comment 7632295148) after the Review B assessment on head `6f1532bfa89fc560fff52c73de98a8d2bb69a6bb`. `codex PASS` confirmed the review of that head after the request, with zero findings at each priority.

Trial 2, the staged GitHub data of review B (PLAN-086): Gemini read all 444 lines and all seven parts of `review-github.md` with zero web reads. The snapshot showed preflight-and-compile in progress and contained no commit list. GitHub later showed that check passed on the reviewed head.

- Copilot, high (4891827598): the line records the actual Task Group 1 screen run. CHECKPOINT B final accepts a matching line without independently verifying its provenance. Route stronger screen evidence validation to R17's reality check.
- Gemini, medium (4891798405 and 4891798444): the Python diagnostics use the default exit status. The callers detect the missing `OK` or the explicit `ERROR` and fail the block. Route explicit nonzero Python exits with corresponding shell error handling to R17's reality check.
- Review C, low (7631021282): the review A summary in the plan of record §7 omits the PLAN-026 GPT fallback for steps coded by Claude Code. The process guide §2.4 retains the exception. Route the omission in the supplied plan to R17's reality check, alongside PR #255's Review C finding.
- Review B, low (7632215830): the supplied `CURRENT-STATE.md` still counts 12 core modules. The directory holds 11 JavaScript modules and `base.css`, as the architecture overview states. Route the inventory correction to R17's reality check.
- Review B, snapshot evidence (7632215830): route the proposed compact commit list and the timing of the check-run snapshot to R11 planning. The snapshot accurately reflected CI at capture time.
