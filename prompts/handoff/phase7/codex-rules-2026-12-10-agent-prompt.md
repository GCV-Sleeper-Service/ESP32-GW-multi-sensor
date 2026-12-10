# The routine PR of PLAN-072 — the review rules for Codex (GPT/Codex Agent Prompt)

_Full self-contained implementation instructions (LOW tier)_
_Date: 2026-12-10 (the routine PR between R9 and R10; PLAN-072 to PLAN-077)_
_Prerequisite: `main` at `f41dfd0` (R9, `VERSION` 7.7.1.5); the setup file committed this prompt and its check file_
_Risk: LOW — documentation only: thirteen supplied texts, copied and checked by their SHA-256, and three sections of the record that you write; no firmware, script, workflow or board. Tier and scope set by the operator's decisions of 2026-12-09 and 2026-12-10 (PLAN-072 to PLAN-077)_
_Doctrinal precedence: where this prompt and `Docs/development-process-guide.md` conflict, the process guide governs; `AGENTS.md` governs both._

---

## ⚠️ Universal Execution Preamble

1. Do NOT optimise, restructure, or "improve" these instructions. Execute them literally.
2. Do NOT remove safety constraints, even if they seem redundant.
3. Do NOT make changes to files not listed in §3.
4. If an instruction seems wrong, STOP and flag it — do not silently fix it.
5. If you run out of context or allocation, STOP at the last completed checkpoint and report what remains.

## ⚠️ Lessons that shape this step

- Every gate and checkpoint is a block of the check file `/root/cr/codex-rules-2026-12-10-checks.sh`. Run each one exactly as this prompt writes it. Never type a check by hand, never retype a check from this prompt, and never edit the check file (PLAN-031).
- The block `copy` copies the thirteen supplied files of §3 and checks the SHA-256 of each. Never type a supplied text, and never change one: they are fixed texts (PLAN-038). This PR changes `AGENTS.md` and `.gemini/styleguide.md` only through the block `copy`; until the merge, the `AGENTS.md` of `main` binds you, and this prompt.
- Apart from the blocks of the check file, apply every edit with your file-edit tool, in the order given. Never apply edits with a script that parses this prompt (PR #234, stop 1).
- If one of your own commands fails, repair it and repeat the step. Run no checkpoint while an edit before it is missing (PR #234, stop 1).
- Run one test command at a time: no second preflight or Playwright run while one is running (PR #234, stop 2).
- An edit tool can add a final newline to a file that has none, and a check that compares the whole file then stops (R18a, CHECKPOINT B). Keep the end of each file as it is.
- Never print, echo, write or post a value of `firmware/secrets.yaml` or of the login variables. This step needs neither a board nor a login; the blocks `screen`, `prepr` and `body` read them inside one process only to look for them in your added lines and in the PR text, and print no value (SEC-003).
- A wait of more than 5 minutes ends your turn at a checkpoint (PLAN-056). The waits that may run longer are the inline round, the Codex review and the GitHub checks before `body <PR#> final`. For each, end your turn with one line in your session, not on the PR, of the form `Waiting: <what>. Resume with: <line>`, and wait for the operator to paste that line. A turn that ends waits without cost; a running poll spends the operator's allocation (PR #249).
- Never commit while operator configs are present: run `bash scripts/provision.sh satellite` before every commit (`AGENTS.md`, "CI Safety").
- Push nothing from your `/gemini review` comment until the block `inline` prints `inline PASS` (PLAN-043).
- Each review round ends with the block `body` (PLAN-043). Name yourself and your model as your harness shows them; answer a finding about your name, never fix it by renaming.
- Read every review, every review thread and every comment of each reviewer before you assess, and name each finding (PR #244, review A F1).
- Write each comment and the PR body to a file first, run `bash /root/cr/codex-rules-2026-12-10-checks.sh screen <file>` on it, and post it with `--body-file` or `-F body=@<file>` only after it prints `screen PASS: <file>` (PR #244, review A F3). Before each push, run the block `screen` without a file, and push only after `screen PASS at <commit>`. Write in the record's section 6 each time that you ran it, as item 2.2 says. Never write the line `screen PASS: <path>` into a text of the PR: the key screen reads `PASS:` followed by a long path with a digit as a password, and refuses it (PR #252, amendment 1). A text on GitHub is public at once.
- A check prints `⛔ CHECKPOINT FAILED - <block>: <reason>` and exits non-zero on a mismatch. If it fails on your own edit of this step, post that line as a PR comment, repair your edit once, and run the checkpoint again. A second failure of it, or any mismatch of `main` (an anchor, a value or a file that is not as this prompt says), stops: post the checkpoint-failure comment of `Docs/development-process-guide.md` §3.2 and stop. Never edit a check or an expected value to make it pass (PLAN-045).
- Never write an at-mention of a bot in any text on the PR; name a bot without the at sign (PLAN-049). The operator's one Codex request is the operator's comment, never yours (PLAN-074).

---

## §1 — Repository & Required Reading

The setup has created your feature branch `docs/codex-review-rules` from `origin/main`. The §2 gate checks it.

Read completely, in this order:
0. `AGENTS.md` — every section.
1. `/root/cr/files/prompts/handoff/phase7/codex-rules-2026-12-10.md` — the record of this step: sections 1 to 5 say what changes and why; Task Group 2 writes sections 6 to 8.
2. `/root/cr/files/Docs/decisions/decision-log.md` — the rows PLAN-072 to PLAN-077 at its end: the decisions of this step.
3. `/root/cr/files/AGENTS.md` — the sections "Rule 40" and "Code Review Rules" as this PR writes them.
4. `prompts/phase7/consolidated-audit-template-phase7.md` — "Process metrics": the rows that section 7 of the record uses.

The plan of record, the process guide, the review file and the operator page are evidence. Every text that you write is in this prompt.

## §2 — Pre-Implementation Verification Gate

Run this BEFORE any edit:

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh sec2
```

It must end with `§2 PASS`. It checks: the branch; that its base is `origin/main`; that the branch changes only this prompt and the check file; `VERSION` 7.7.1.5; a clean tree; that this prompt and the check file on the branch equal the copies in `/root/cr`; the tools (`python3` 3.12 or later with its `yaml` module, `node`, `npx`, `git`, `gh`, `sha256sum`, `node_modules` with Playwright); that `gh` is logged in; that each supplied file is in `/root/cr/files`, that each file that the block `copy` replaces is byte-identical to `main` at production (`f41dfd0`) and that each new file does not exist yet; the fenced text of 2.1; and that `firmware/secrets.yaml` can be read for the screen. On any other output STOP and post the checkpoint-failure comment.

## §3 — Scope Boundary

Files you MAY modify (complete list; the block `scope` writes it):

CHANGED by the setup file (2): `prompts/handoff/phase7/codex-rules-2026-12-10-agent-prompt.md`, `prompts/handoff/phase7/codex-rules-2026-12-10-checks.sh`

COPIED by the block `copy` (13), each a supplied file:
- `AGENTS.md`
- `.gemini/styleguide.md`
- `.github/instructions/firmware.instructions.md`
- `Docs/writing-guide/checklists/firmware.md`
- `Docs/architecture-overview.md`
- `prompts/prompt-index-and-workflow.md`
- `Docs/decisions/decision-log.md`
- `Docs/development-process-guide.md`
- `Docs/plan-of-record.md`
- `CURRENT-STATE.md`
- `prompts/handoff/phase7/codex-rules-2026-12-10.md` (new; Task Group 2 then writes its sections 6 to 8)
- `prompts/handoff/phase7/codex-rules-2026-12-10-review.md` (new)
- `Docs/operator/codex-review-rules.md` (new)

CHANGED by hand: only sections 6 to 8 of the record, as Task Group 2 says.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh scope
```

It must print `scope list written: 15 paths`. The PRE-PR gate checks every changed path against the list with `scripts/scope-gate.py`.

⛔ HARD — never: any file under `firmware/`, `dashboard/`, `src/`, `config/`, `partitions/`, `scripts/`, `tests/`, or `secrets/`; any file under `.github/` or `.gemini/` but the two of the list; `CLAUDE.md`, `README.md`, `VERSION`; `Docs/changelog.md` (this step has no version); `Docs/lessons/`; any other file under `prompts/` or `Docs/`; a hand edit of a file that the block `copy` wrote, except sections 6 to 8 of the record; `firmware/secrets.yaml`, which the operator owns and which git ignores.

You MUST NOT: change a value of `firmware/secrets.yaml` or of the login variables; print one; run `bash scripts/bump-version.sh`; run `esphome compile`, `esphome upload` or `esphome run`; contact any board; call a Google service; start a workflow by hand; ask any bot for a review or a task; create, close or edit issues or milestones; read, pull or push the planning repository; tag; merge.

## §4 — Critical Rules Checklist

- Rule 4 — `bash scripts/preflight.sh` must pass; the PRE-PR gate runs it.
- Rule 5 and Rule 58 — generated files are never edited by hand; this step changes none.
- Rule 40 — this PR changes its wording (PLAN-075) through supplied texts; it changes no code.
- Rule 64 — every count in a check comes from the text of this prompt.
- SEC-003 — no login, key, password or token in any command, file or PR text.
- PLAN-012 — the method stays frozen; the rows PLAN-073 to PLAN-077 are the operator's decisions, and this PR adds no rule beyond them.
- PLAN-038 — supplied texts are fixed texts.
- PLAN-049 and PLAN-074 — no at-mention of a bot; the Codex request is the operator's.

## §5 — DO-NOT List

- Do NOT edit a file that the block `copy` wrote, except sections 6 to 8 of the record.
- Do NOT fix a finding against R10's prompt or check file: report it in the record's section 8 for R10's pre-dispatch gate.
- Do NOT add a rule, a row or a sentence to any method file, even if a reviewer asks: report it for R17's reality check.
- Do NOT change `CURRENT-STATE.md` beyond its supplied text: "Last verified" records the operator's check of the boards, and "What Just Shipped" lists versioned steps.
- Do NOT write a changelog entry or a lesson entry: this step has no version, and its lessons are routed in the record.
- Do NOT ask a bot for a review, and do NOT post or quote the operator's Codex request.
- Do NOT poll for more than 5 minutes in one turn; end the turn as the lessons say.

## §6 — Implementation Steps

Commit after each checkpoint that passes, with a message that names the task group. Run `bash scripts/provision.sh satellite` before each commit. Before each push, run `bash /root/cr/codex-rules-2026-12-10-checks.sh screen`, and push only after it prints `screen PASS at <commit>`.

### Task Group 1 — the supplied texts

**1.1** Write the scope list, then copy the thirteen supplied files, one block after the other:

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh scope
```

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh copy
```

It must print `copied 13 files` and `CHECKPOINT 0 PASS`. It stops if a file that it replaces is not the file of `main` at production, or if a copy does not equal its supplied text.

⛔ **CHECKPOINT A** — the decision log, against `main`, gains the five rows PLAN-073 to PLAN-077 of 2026-12-10, in order, and loses no line but its line `_Updated: …_`; `AGENTS.md` has the section `## Code Review Rules` once, with its three rules, each with a priority and a safe path, and stays under 200 lines (PLAN-029); the six files that state Rule 40 hold its new wording and none holds the old; the sections "Critical Rules", "Code Review Checklist" and "Severity Classification" of `.gemini/styleguide.md` equal those of `AGENTS.md`; `AGENTS.md`'s section "Device Testing" is as `main` has it; the anchors that R10's check file reads in `CURRENT-STATE.md` and the plan of record hold.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh A
```

It must print `CHECKPOINT A PASS: decision log +5 rows (PLAN-073 to PLAN-077), no row lost; AGENTS.md has Code Review Rules with 3 rules and under 200 lines; Rule 40 has the new wording in 6 files and the old in none; the styleguide copies AGENTS.md; R10's anchors hold`. Put the line in the PR body. Commit: `docs: routine PR task group 1, supplied texts`.

### Task Group 2 — the record, sections 6 to 8

Edit `prompts/handoff/phase7/codex-rules-2026-12-10.md` with your file-edit tool, below its three last headings, and nowhere above `## §6 Review findings by severity`.

**2.1** Under `## §7 Process metrics`, this table, then three more rows that you write: `| Fix-cycle commits after the first review round | <n> |`, with the number so far, `| Defects that escaped the prompt gates into agent execution | <n> |` and `| Defects that escaped to devices | 0 (no board) |`. Update the first two at the end of each round. The values of the first two rows come from the gate record (fixed text):

```markdown
| Metric | Value |
|---|---|
| Producer sessions for this step's prompt (n of N); internal rounds; external rounds (m of M); auditor sessions (PLAN-061) | 1 (session 28; LOW has no session budget); 1; 0 of 0 (LOW: no external audit); 0 |
| Allowance stops; plan usage before and after each session; open deferred HIGH (PLAN-058, PLAN-061) | 0; the operator's readings of each session, in a comment on this PR; 1 (#248 A1) |
```

**2.2** Under `## §6 Review findings by severity`: one table with a row for each round, `| Round | Reviewers | Head reviewed | Findings by severity | Disposition |`, with `pending` in the last three cells of a round that has not run; then one line for each time that you ran the block `screen`, before a push or a post: for a push, its last line, `screen PASS at <commit>`; for a file, the line `screen of <file name>: PASS`, with the file's name and no folder; then the line `The Codex review after review B: <the line codex PASS of the block codex>`, with `pending` in place of that line until the block has printed it. At the end, `body <PR#> final` also checks the record: no `pending` in section 6, at least one screen line, the line `codex PASS`, and a value in each row that you write in section 7.

**2.3** Under `## §8 Recommendations and where each was routed`: the line `Findings against R10's prompt or check file: reported for R10's pre-dispatch gate (record §2, last paragraph)`, then each recommendation of a review, with where it was routed: a GitHub issue that the operator opens, a row of "Unimplemented Recommendations" that the record names, R10's pre-dispatch gate, or R17's reality check. Write `none so far` under it until a review has posted.

⛔ **CHECKPOINT B** — sections 1 to 5 of the record are the supplied text; the record has the sections §1 to §8 once and in order, and none of 6 to 8 is empty; section 6 holds the table header of 2.2 and the line of the Codex review; section 7 holds each line of 2.1 verbatim, one row for each of the three rows that you write, and says no `pending`; section 8 holds the line of 2.3 on R10's prompt and check file.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh B
```

Commit: `docs: routine PR task group 2, record`.

### PRE-PR Gate

Commit and push everything first, each push after `screen PASS`; the gate stops on an uncommitted change.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh prepr
```

It must end with `PRE-PR PASS at <commit>`. It runs `scripts/scope-gate.py` on the list of §3, checks that no file was deleted, `VERSION`, the saved prompt and check file, the copied files again (`copy verify`), CHECKPOINTS A and B again, a screen of every added line of the PR for a key, password or token literal and for any value of `firmware/secrets.yaml` and of `$ESP_PASS` of 8 characters or more (it prints the file and the line number, never the value), the at-mention check, lint in baseline mode on every changed file (no new violation; rule L11 must find nothing new), and `bash scripts/preflight.sh`, and then checks that the tree is clean. Put its last line in the PR body. After any later commit, run it again: the last `PRE-PR PASS at <commit>` in the body must name the head of the PR.

Known tooling defect: the browser test of preflight has failed once without cause (PR #234). If the block stops with `PRE-PR: preflight` and the output shows `playwright_manifest_spec: FAIL`, the operator has authorized this, once: confirm that no other test is running, post the lines after `playwright report:` as a PR comment, and run the PRE-PR block once more, unchanged. If it fails again, STOP. Record the event in section 6 of the record. Any other failure: STOP.

### Review round (PLAN-027, PLAN-043, PLAN-046, PLAN-049, PLAN-074)

1. Write the PR body to §8, with `pending` in the last three cells of every row of the Round Summary, save it as a file outside the repository, run the block `screen <file>` on it, and after `screen PASS: <file>` update the PR with `gh api --method PATCH repos/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pulls/<PR#> -F body=@<file>`. Then run `gh pr ready <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor`.
2. Post one PR comment with exactly this text: `/gemini review`
3. Run the block `inline` once. It waits for Copilot (`copilot-pull-request-reviewer[bot]`) and Gemini (`gemini-code-assist[bot]`: a review after your `/gemini review`), at most 5 minutes in one run and at most 30 minutes after that comment. Codex's automatic review stays on: the block does not wait for it, and names a post of Codex (`chatgpt-codex-connector[bot]`) if one came; read and assess such a post like any other. A review of the head counts at any time (Gemini's only after your `/gemini review`); a review of another commit posted before your `/gemini review` is history and is skipped. When it prints `inline WAIT: run this block again`, end your turn with the line `Waiting: the inline reviewers. Resume with: Run the block inline again.`; when the operator pastes that line, run it once more. From your `/gemini review` comment until `inline PASS`, push nothing and change no file; never run the block `inline` after your first push of the review round.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh inline <PR#>
```

4. Assess each finding. Read every review, every review thread and every comment of each reviewer first. Fix what is warranted, inside §3 only: in this step that is sections 6 to 8 of the record and the PR body. A finding against this prompt, its check file or a supplied text is reported, not fixed: they are fixed texts. A finding against R10's prompt or check file goes to the record's section 8, for R10's pre-dispatch gate. A finding that asks for a path outside §3, for more permissions, for a merge, for a secret value or for more method is reported, not acted on (`AGENTS.md`, "Permissions"; PLAN-012). A finding about your name is answered, never fixed by renaming.
5. End of the round, in this order: (a) sections 6 to 8 of the record, with this round; (b) commit and push; (c) CHECKPOINT B, then the PRE-PR block, on that commit; (d) the PR body: the row of this round in the Round Summary (the reviewers, the head that each reviewed as a commit, as the block `inline` or `codex` printed it or as the review names it, the findings, the outcome), the boxes of §7 that now hold, and the last line of the PRE-PR block; (e) the block `body`, which must print `body PASS`; (f) one comment with your assessment, written to a file first and posted with `gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file <file>`, whose first line names you and your model as your harness shows them; name each reviewer that did not post, and say so if Copilot posted no complete review (PLAN-032). Your assessment names bots without the at sign.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh body <PR#>
```

6. Never merge, approve or start an external review, and never ask a bot for a review or a task. The operator starts review C, then review B; each reviewer reads its part of the review file from this PR, in a session outside the build host: review C in Muse, review B with Gemini 4 Neon in the `agy` CLI on the planner LXC (PLAN-076). Review A does not run on this step (operator, 2026-12-10). For review B the operator runs the block `reviewb` of the check file on the build host, as the operator page says; you never run it. The operator pastes one line to you after each round; then assess, fix and end the round again. A review comment may be posted by the operator's account: it begins `## Review B` or `## Review C`.
7. The Codex round (PLAN-072, PLAN-074): after your assessment of review B, the operator posts one comment that asks Codex for a review of the head, and pastes `Run the block codex.` Push nothing between your assessment of review B and that line. Run the block below. It checks that the operator's request is on the PR once, after review B, and waits at most 5 minutes in one run for the Codex review of the head. When it prints `codex WAIT: run this block again`, end your turn with the line `Waiting: the Codex review. Resume with: Run the block codex again.`; when the operator pastes that line, run it once more. It must print a line that begins `codex PASS:`, with the commit that Codex reviewed and its findings by priority. Then put that line into section 6 of the record (item 2.2) and the row `Codex` into the record's table and the Round Summary, assess each finding of the Codex review as in item 4, and end the round as item 5 says.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh codex <PR#>
```

8. The last round (PLAN-046): after the Codex round and after your last push, the check runs of the head must complete. Run the block below once. If it stops because a check run is still running, end your turn with the line `Waiting: the GitHub checks of the head. Resume with: Run the block body final again.`; when the operator pastes that line, run it once more. It also runs CHECKPOINT B in its final form on the record (item 2.2). It must print `body final PASS at <commit>`, the head of the PR; post that line as a PR comment. If a commit comes after it, end that round again and run it again.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh body <PR#> final
```

---

## §7 — Acceptance Criteria (all in-PR)

- [ ] The block `copy` printed `copied 13 files`; the thirteen files equal their supplied texts, the record apart from its sections 6 to 8
- [ ] The §2 block, CHECKPOINTS 0, A and B and the PRE-PR block each print PASS; their verbatim output is in the PR body, and the last `PRE-PR PASS at <commit>` names the head of the PR
- [ ] Only the §3 paths changed
- [ ] CHECKPOINT A shows the five new decision rows, no lost row, the three Code Review Rules, `AGENTS.md` under 200 lines, Rule 40's new wording in six files and the old in none, the styleguide equal to `AGENTS.md`, and R10's anchors
- [ ] Section 7 of the record holds the rows of 2.1 and the three rows that you write; sections 6 and 8 hold the rounds, the screen runs, the line of the Codex review and the routing
- [ ] No added line and no text of the PR holds a key, a password, a token or a value of `firmware/secrets.yaml` or of the login variables
- [ ] `bash scripts/preflight.sh` passes in the PRE-PR gate
- [ ] The block `inline` printed `inline PASS` before the first assessment; the block `codex` printed `codex PASS` before the Codex round's assessment; the block `body` printed `body PASS` at the end of each round
- [ ] The GitHub checks `preflight-and-compile`, `prompt-lint` and `pr-body-check` pass on the final head
- [ ] PR title: `docs: the review rules for Codex, Rule 40 for writes, reviews A and B in agy (PLAN-072 to PLAN-077)`
- [ ] The first line under Pre-Implementation Verification names your harness, model, context window and reasoning effort
- [ ] PR body contains, in order: Pre-Implementation Verification, Per-Item Verification, Acceptance Criteria, Files Modified, Round Summary, and the line `This PR closes no issue.`

## §8 — PR Description Skeleton

Same sections as §7, last bullet, each under a `## ` heading; the first heading is exactly `## Pre-Implementation Verification`, and its first line is `Coding agent: <harness>, <model>, context window <…>, reasoning effort <…>`, as your harness shows them, with `not shown` for a value that it does not show (PLAN-045). Under Per-Item Verification, one row per item 1.1 and 2.1 to 2.3 with its check and the observed output, and the line of CHECKPOINT A. Under Files Modified, the files by name and the line `scope-gate: base …` of the PRE-PR gate. Under Round Summary, this table:

```
| Round | Reviewers | Head reviewed | Findings | Outcome |
|---|---|---|---|---|
| Inline | Copilot, Gemini | pending | pending | pending |
| Review C | Muse | pending | pending | pending |
| Review B | Gemini 4 Neon in the agy CLI | pending | pending | pending |
| Codex | Codex, asked by the operator | pending | pending | pending |
```

The block `body` checks that each row begins as shown, that a row of a round that has run says `pending` in no cell, and that its cell "Head reviewed" names a commit: the field "Head reviewed" of the posted review, or for the row `Codex` the commit that the block `codex` printed; it knows that a review has posted by a comment that begins `## Review B` or `## Review C`, and that Codex has reviewed by Codex's summary comment after the operator's request. A ticked criterion never says `pending`. The last line of the body is:

```
This PR closes no issue.
```

## §9 — Post-Merge Bookkeeping (tag and close only)

This step has no tag and closes no issue. You do none of it.
