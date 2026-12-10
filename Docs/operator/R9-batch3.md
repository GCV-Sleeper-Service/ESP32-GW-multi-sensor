# R9: Batch 3, the documentation PR

_Operator guide: one page for one step. Written 2026-12-09 by the planning session for R9 (PLAN-066 to PLAN-072)._

## What this step does

R9 brings Batch 3's planning to `main`: the assumption audit with the design of v7.7.2.2 that you approved, R10's prompt and check file, and your decisions of 2026-12-09. It changes no firmware, no script and no workflow, and touches no board.

| Change | What it gives you |
|---|---|
| `prompts/handoff/phase7/phase7-batch3-assumption-audit.md` | The live values of R10, where each item of issue #248 goes, the platform facts, and the design of v7.7.2.2 (option D) as section 7 |
| `prompts/phase7/v7.7.2.1-agent-prompt-gpt-codex.md`, `prompts/phase7/v7.7.2.1-checks.sh` | R10's prompt and check file, so that R10's setup file finds them on `main` |
| `Docs/decisions/decision-log.md` | PLAN-067 to PLAN-072, one decision per row |
| `Docs/plan-of-record.md` | R9 done; R8r's count `planning 2, operator 1`; the blocks of R10, R11 and R17; the routine PR of PLAN-072; condition 1 of the re-publish gate; risks 2 and 11 |
| `Docs/planner-start-here.md` | The row "Runner models" of the restart check is skipped until September 2027 |
| `Docs/board-measurement-protocol-v7.6.10.md` | The old login leaves its four commands and its YAML; they take `"$ESP_USER:$ESP_PASS"` and the `!secret` names; the commands for the retired .170 go |
| `prompts/handoff/methodology-audit-findings-for-planning.md` | The old login leaves its one command |
| `prompts/phase7/consolidated-audit-template-phase7.md` | The boards of today in place of the WROOM .170 |
| `secrets/secrets-example.yaml` | The placeholder of the management password names its characters in words; the names of .184 |
| `CURRENT-STATE.md` | The next action (the routine PR, then R10); six rows of "Unimplemented Recommendations" (five updated, one new); two rows of "Stale Documents" |
| The record, the review file, this page | New files |

`VERSION` stays 7.7.1.5. No generated file changes. The PR closes no issue and has no tag.

R9 is LOW. Its producer audit was lint and one internal round, with no external auditor. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), then review C in Muse, then review B with Gemini 4 Neon in the `agy` CLI on your notebook: the trial of PLAN-070. Review A does not run (your decision of 2026-12-09).

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | Codex in its VS Code extension on the LXC, model GPT-6.2 Sol, reasoning effort light, as you named it on 2026-12-09. If you run another agent or model, tell the planning session before you start |
| The planning session | The session that wrote the prompt |
| The setup file | `/root/Planning-Workflow/steps/R9/r9-setup.txt`. It unpacks the bundle into `/root/r9` |
| The check file | `/root/r9/batch3-2026-12-09-checks.sh`. It holds every gate and checkpoint, so the agent types no check |
| The gate record | `/root/Planning-Workflow/steps/R9/r9-gate-record.md`: the checks that the planning session ran, and the metric line |
| The review file | `prompts/handoff/phase7/batch3-2026-12-09-review.md` on the PR's branch |
| The review line | The one line that you paste to the agent after each external review |
| The notebook | Your machine for review B: not the build host, with your Google review account and the `agy` CLI |

## Before you start

- [ ] R8r is merged (PR #252), and `main` is at `7d3ee4b`.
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

Expected: no file is listed. Then `7d3ee4b` twice: if `main` has moved, do not start; tell the planning session. Then `port 3737 is free`, `no test process is running`, `gh is logged in` and `secrets file readable`. The check file reads `firmware/secrets.yaml` only to look for its values in the PR text; it prints no value.
If the output differs, do not start the agent. Paste the output into the planning session.

- [ ] CI on `main`: ESP32 Gateway CI run 1162 ran on `a17ea31` on 2026-12-08 and counts until 2026-12-15 (PLAN-034); R8r, after it, changed documentation only. After that day, start it from the Actions tab on `main` first. Browser Tests does not run on this PR.
- [ ] On the notebook: `agy` is installed and logged in with your review account (one interactive `agy` start does the login). Run `agy models` once and note the name of Gemini 4 Neon that it lists.
- [ ] Note your plan usage now (Codex usage page): the record's metric line asks for it.

## Steps

1. Open a new agent session. Paste the dispatch paragraph of the gate record.
2. When the draft PR exists, post the gate record as your first comment. A bot may post before you; that is fine.

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R9/r9-gate-record.md
```

3. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over: about 10 minutes for the inline reviewers, or when every check on the PR is green. The CI job of this PR takes its full path, with the ESPHome compile, because `secrets/secrets-example.yaml` is not documentation by PLAN-028.
4. Review C, after the agent's assessment of the inline round: in Muse, in a new session on a machine that is not the build host, paste the line below with the PR number in place of `<PR#>`. It returns one Markdown file and posts nothing. Save it on the build host as `/root/r9/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`. Then paste the review line to the agent.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/docs/r9-batch3/prompts/handoff/phase7/batch3-2026-12-09-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/r9/batch3-2026-12-09-checks.sh screen /root/r9/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r9/review-C-<PR#>.md
```

5. Review B, after the agent's assessment of review C, with Gemini 4 Neon in the `agy` CLI on the notebook (the trial of PLAN-070):
   1. On the build host, run the first block below. It checks the review file and the prompt at the head, screens the PR, and prints the one line for review B, also in `/root/r9/reviewb-<PR#>/message.txt`. If it prints `refused`, run no review B: paste the line into the planning session. Note the commit that the line names.
   2. On the notebook, as a user that holds no GitHub login that can write, make a fresh clone of the public repository at that commit, and read your usage: the second block, with the PR number and the commit in place of `<PR#>` and `<commit>`. The clone holds only the public repository: never the planning repository, the fleet file, a secrets file or a login. If `agy usage` is unknown, update `agy` (it needs version 1.5.22 or later) or read `/usage` in the session.
   3. Start `agy` in the clone in its default mode, with Gemini 4 Neon at effort high: the third block, with the name that `agy models` listed in place of `<Neon>`. The default mode asks before a command, a write or a read outside the clone; the `auto` mode does not, so check that the session shows the default mode before you go on (PLAN-047 (4)).
   4. Paste the one line into the session. When it asks to read a URL, allow `github.com` and nothing else. Allow one write: its answer, one Markdown file in the clone (if it asks for a name, `review-b.md`). Refuse every command and every other write or read. Post nothing on the PR until step 7.
   5. When it has written its file, type `/context` and note its rows, then leave the session and read your usage again (the fourth block).
   6. Copy its file to the build host as `/root/r9/reviewb-<PR#>/answer.md` and run the fifth block. It writes `comment.md`.
   7. Post `comment.md` with the sixth block. Then write one comment of your own to `/root/r9/agy-trial-<PR#>.md` with the readings of the trial: `agy usage` before and after, the rows of `/context`, the model and the effort as the CLI names them, and how long it took. Screen it and post it with the last two blocks. Then paste the review line to the agent.

```bash
bash /root/r9/batch3-2026-12-09-checks.sh reviewb <PR#>
```

```bash
git clone https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor r9-review-b && cd r9-review-b && git fetch origin pull/<PR#>/head && git checkout --detach <commit> && agy usage
```

```bash
agy --mode=default --model "<Neon>" --effort high
```

```bash
agy usage
```

```bash
bash /root/r9/batch3-2026-12-09-checks.sh reviewb <PR#> answer
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r9/reviewb-<PR#>/comment.md
```

```bash
bash /root/r9/batch3-2026-12-09-checks.sh screen /root/r9/agy-trial-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r9/agy-trial-<PR#>.md
```

If `agy` cannot run, use Google Antigravity with Gemini 4 Neon, effort High, with the same line, as in R8r, and say so in your comment.

6. After the round of review B, the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge.
7. Note your plan usage again, and run the block of "After the merge".

Steps 2, 4, 5 and the last block need the build host, the notebook, the PR or your logins; the planning session checked the `gh` commands against the GitHub CLI manual and the check file, and the `agy` commands against Google's Antigravity CLI pages (headless, modes, models, effort, usage, context, permissions, settings; read 2026-12-09).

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
    H --> I["You: review B in agy on the notebook, the trial readings, then the review line"]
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
- [ ] GitHub shows 16 files: 8 changed and 8 new.
- [ ] The checks `preflight-and-compile`, `prompt-lint` and `pr-body-check` are green. Browser Tests does not run on this PR.
- [ ] The PR body shows `CHECKPOINT A PASS: decision log +6 rows (PLAN-067 to PLAN-072), no row lost; no literal login in the protocol and the findings file, 3 curl logins take "$ESP_USER:$ESP_PASS", none polls .170; R10's check file parses`.
- [ ] The gate record, your first comment, shows the shipped-package check: `PACKAGE CHECK PASS`.
- [ ] Your comment with the readings of the `agy` trial is on the PR, and section 6 of the record links it in place of `pending`.
- [ ] No review and no comment holds a login.

## After the merge

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

That is all you run. Tell the planning session that R9 is merged, with the time, your plan usage of the sitting, any stop on an allowance, and whether you keep the `agy` CLI for reviews (a later decision row). Next is the routine PR of PLAN-072, then R10.

## If something goes wrong

| What you see | What you do |
|---|---|
| The setup file's hash or a file check line says `FAILED` | Do not go on. Pull the planning repository again and tell the planning session. |
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. Do not tell the agent to make the check pass. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| A reviewer does not post within 30 minutes | The block `inline` names it, and the agent's assessment too. The step goes on. |
| A review finds a defect in R10's prompt or check file | The agent reports it; it does not fix it. The planning session takes it into R10's pre-dispatch gate. |
| `agy` asks to run a command or to write a file | Refuse. Review B only reads. |
| The agent asks for a login | Do not type it into the agent. This step needs no board login. |
