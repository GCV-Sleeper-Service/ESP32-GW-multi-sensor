# R8r: the return PR of the process review after R8

_Operator guide: one page for one step. Written 2026-12-08 by the planning session for R8r (PLAN-056 to PLAN-066)._

## What this step does

R8 took six producer sessions, and its audit loop had no exit. On 2026-12-08 you decided how the method changes. This step writes your decisions into the rules, once, before R9. It changes no firmware, no script and no workflow, and touches no board.

| Change | What it gives you |
|---|---|
| `prompts/producer-contract.md` | The budget per bundle and its end, with the test for a HIGH that may go to an issue; the first internal round's method; two staged files for a Gemini audit; the wait hand-back; the shipped-package check before hand-over; the metric line in the gate record |
| `Docs/templates/prompt-audit-template.md` | Version 2.0: no "confirm zero HIGH" loop, no third auditor |
| `Docs/development-process-guide.md` | The tier table points to the budget; the HIGH design page; the reality check at phase closure; the metric line |
| `Docs/planner-start-here.md` | Claude Code on your subscription on a machine that is not the build host is a normal venue; step 6 points to the contract |
| `prompts/phase7/consolidated-audit-template-phase7.md` | Two rows of "Process metrics" hold the metric line |
| `prompts/handoff/phase7-batch-production-prompt-v3.md` | Batches 3 and 4 rolling; the HIGH design page in the assumption audit |
| `Docs/plan-of-record.md` | Row 12a for this step; R7 `–`; R18a `planning 3, operator 1`; R9 to R17 rolling |
| `Docs/decisions/decision-log.md` | PLAN-056 to PLAN-066, one decision per row |
| `CURRENT-STATE.md` | The next action (R9); one row for four lessons of R18a |
| The record, the review file, this page | New files |

`VERSION` stays 7.7.1.5. No generated file changes. The PR closes no issue and has no tag.

R8r is LOW. Its producer audit was lint and one internal round, with no external auditor. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), then review C, then review B in Google Antigravity. Review A does not run (your decision of 2026-12-08).

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | Codex in its VS Code extension on the LXC, model GPT-6.2 Sol, reasoning effort light, as you named it on 2026-12-08. If you run another agent or model, tell the planning session before you start |
| The planning session | The session that wrote the prompt |
| The setup file | `/root/Planning-Workflow/steps/R8r/r8r-setup.txt`. It unpacks the bundle into `/root/r8r` |
| The check file | `/root/r8r/method-return-2026-12-08-checks.sh`. It holds every gate and checkpoint, so the agent types no check |
| The gate record | `/root/Planning-Workflow/steps/R8r/r8r-gate-record.md`: the checks that the planning session ran, and the metric line |
| The review file | `prompts/handoff/phase7/method-return-2026-12-08-review.md` on the PR's branch |
| The review line | The one line that you paste to the agent after each external review |

## Before you start

- [ ] R18a is merged (PR #251), and the tag `v7.7.1.5` is on GitHub.
- [ ] No other agent session works in the checkout.
- [ ] Pull the planning repository. It must end at the commit that the planning session named in chat, or a later one:

```bash
git -C /root/Planning-Workflow pull --ff-only && git -C /root/Planning-Workflow rev-parse --short HEAD
```

- [ ] The check below prints what is expected:

```bash
cd /root/config/ESP32-GW-multi-sensor && git status --short && git fetch origin && git rev-parse --short HEAD && git rev-parse --short origin/main
(exec 3<>/dev/tcp/127.0.0.1/3737) 2>/dev/null && echo "port 3737 is IN USE" || echo "port 3737 is free"
pgrep -af 'playwright|mock-server' || echo "no test process is running"
gh auth status >/dev/null 2>&1 && echo "gh is logged in" || echo "gh is NOT logged in"
test -r firmware/secrets.yaml && echo "secrets file readable" || echo "secrets file MISSING"
```

Expected: no file is listed. Then `a17ea31` twice: if `main` has moved, do not start; tell the planning session. Then `port 3737 is free`, `no test process is running`, `gh is logged in` and `secrets file readable`. The check file reads `firmware/secrets.yaml` only to look for its values in the PR text; it prints no value.
If the output differs, do not start the agent. Paste the output into the planning session.

- [ ] CI on `main`: ESP32 Gateway CI run 1162 and Browser Tests run 595 ran on `a17ea31` on 2026-12-08 and count until 2026-12-15 (PLAN-034). After that day, start both from the Actions tab on `main` first.
- [ ] Note your plan usage now (Codex usage page): the record's metric line asks for it.

## Steps

1. Open a new agent session. Paste the dispatch paragraph of the gate record.
2. When the draft PR exists, post the gate record as your first comment. A bot may post before you; that is fine.

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R8r/r8r-gate-record.md
```

3. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over: about 10 minutes for the inline reviewers, or when every check on the PR is green.
4. Review C, after the agent's assessment of the inline round: in Muse, in a new session on a machine that is not the build host, paste the line below with the PR number in place of `<PR#>`. It returns one Markdown file and posts nothing. Save it on the build host as `/root/r8r/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`. Then paste the review line to the agent.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/docs/r8r-method-return/prompts/handoff/phase7/method-return-2026-12-08-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/r8r/method-return-2026-12-08-checks.sh screen /root/r8r/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r8r/review-C-<PR#>.md
```

5. Review B, after the agent's assessment of review C, in Google Antigravity with Gemini 4 Neon, effort High, on a machine that is not the build host:
   1. On the build host, run the first block below. It checks the review file and the prompt at the head, screens the PR, and prints the one line for review B, also in `/root/r8r/reviewb-<PR#>/message.txt`. If it prints `refused`, run no review B: paste the line into the planning session.
   2. Right after it, start a new Antigravity session whose environment holds only the product repository. Never give it the planning repository, the fleet file or a login. Paste the line. Post nothing on the PR until step 4.
   3. Save its file on the build host as `/root/r8r/reviewb-<PR#>/answer.md` and run the second block. It writes `comment.md`.
   4. Post `comment.md` with the third block, and paste the review line to the agent.

```bash
bash /root/r8r/method-return-2026-12-08-checks.sh reviewb <PR#>
```

```bash
bash /root/r8r/method-return-2026-12-08-checks.sh reviewb <PR#> answer
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r8r/reviewb-<PR#>/comment.md
```

6. After the round of review B, the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge.
7. Note your plan usage again, and run the block of "After the merge".

Steps 2, 4, 5 and the last block need the build host, the PR and your login; the planning session checked them against the GitHub CLI manual and the check file.

```mermaid
flowchart TD
    A["You: pull the planning repository, run the checks"] --> B["You: paste the dispatch paragraph"]
    B --> C["Agent: draft PR. You: post the gate record"]
    C --> D["Agent: copy, checkpoints, record, PRE-PR"]
    D --> E{"Did a check fail?"}
    E -- "yes" --> F["Agent stops. You: send its comment to the planning session"]
    F --> D
    E -- "no" --> G["Agent: PR ready, inline round, assessment, body"]
    G --> H["You: review C in Muse, then the review line"]
    H --> I["You: review B in Antigravity, then the review line"]
    I --> J{"body final PASS at the head, and your checks pass?"}
    J -- "no" --> K["You: send the output to the planning session and wait"]
    K --> J
    J -- "yes" --> L["You: merge, update the checkout, tell the planning session"]
```

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- [ ] The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR.
- [ ] GitHub shows 14 files: 9 changed and 5 new.
- [ ] The checks `preflight-and-compile`, `prompt-lint` and `pr-body-check` are green. Browser Tests does not run on this PR.
- [ ] The PR body shows `CHECKPOINT A PASS: the five method files: lines +… -…, words +… -…`, with more lines and more words removed than added.
- [ ] The gate record, your first comment, shows the self-test of the shipped-package check: the intact package passes, and both broken cases stop.
- [ ] No review and no comment holds a login.

## After the merge

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

That is all you run. Tell the planning session that R8r is merged, with the time, your plan usage of the sitting, and any stop on an allowance. R9 starts under the new rules.

## If something goes wrong

| What you see | What you do |
|---|---|
| The setup file's hash or a file check line says `FAILED` | Do not go on. Pull the planning repository again and tell the planning session. |
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. Do not tell the agent to make the check pass. |
| `CHECKPOINT A` says the files must lose more lines and words | The supplied texts are wrong for this `main`. Paste the line into the planning session. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| A reviewer does not post within 30 minutes | The block `inline` names it, and the agent's assessment too. The step goes on. |
| A review asks for more method than the record lists | The agent reports it and does not act on it. It is a candidate for R17's reality check. |
| The agent asks for a login | Do not type it into the agent. This step needs no board login. |
