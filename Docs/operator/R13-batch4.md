# R13: Batch 4, the assumption audit, the design of v7.7.3.3 and R14's bundle

_Operator guide: one page for one step. Written 2026-12-15 by the planning session for R13, the documentation PR of Batch 4 (PLAN-066, PLAN-098 to PLAN-106)._

## What this step does

This PR writes your decisions of 2026-12-15 and 2026-12-16 into the texts and brings R14's bundle to `main`. It changes no firmware, no script and no workflow, and touches no board.

| Change | What it gives you |
|---|---|
| `prompts/handoff/phase7/phase7-batch4-assumption-audit.md` | The assumption audit of Batch 4: R14's live values, what R14 must verify, where each open item goes, and the design of v7.7.3.3 that you approved (PLAN-100) |
| R14's prompt, check file, session handoff and operator page | R14's setup file finds them on `main` (PLAN-099, PLAN-103, PLAN-105) |
| `Docs/decisions/decision-log.md` | PLAN-098 to PLAN-106: your decisions before R13, R14's split and design, the design of v7.7.3.3, R12's lessons, review A's venues, R14's file format, R14's import against the span limit and the room, R14 after GPT Astra's audit (2026-12-16), and a MEDIUM step's finished code of a vendor override (2026-12-16) |
| `prompts/producer-contract.md`, the audit template (v2.2), `Docs/planner-start-here.md` | R12's lessons (PLAN-101), and rule 5.2's clause that a MEDIUM step may supply the finished code of a vendor override (PLAN-106). The contract has 94 lines |
| `Docs/development-process-guide.md`, the contract, the plan's section 7, the consolidated-audit template | Review A: Claude Code on the second Claude account for MEDIUM and HIGH, which waits when that allocation is spent; the `agy` CLI for LOW, with Claude Code on the second Claude account as its backup (PLAN-093, PLAN-102) |
| `AGENTS.md`, `.gemini/styleguide.md` | One sentence of Rule 40: the import follows Rule 40 from v7.7.3.1 |
| `Docs/plan-of-record.md` | R12's count in row 16; R13 done, its count cell empty for R14's PR to write (PLAN-045); R14b as row 18a; R14 next |
| `CURRENT-STATE.md` | The next action (R14); the open issues #258 to #265; the routed recommendations |
| The record, the review file, this page | New files |

`VERSION` stays 7.7.2.3. No generated file changes. The PR closes no issue and has no tag.

This PR is LOW. Its producer audit is lint and one internal round, with no external auditor. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), then reviews A and C side by side, then review B, then one Codex review of the head. Review A runs with Claude Opus 5.5 in the `agy` CLI on the planner LXC; if the allocation for Claude models in `agy` does not suffice, it runs in a Claude Code session of its own on your second Claude account (PLAN-102). Review C runs in Muse, review B with Gemini 4 Neon in the `agy` CLI.

One thing is new on this PR:

- Review A of a LOW step in `agy`, with the second Claude account as its backup (PLAN-102). You run the transport script for review A as for review B.

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | Codex in its VS Code extension on the LXC, model GPT-6.2 Sol, reasoning effort Medium (PLAN-098). If you run another agent or model, tell the planning session before you start |
| The planning session | The session that wrote the prompt |
| The setup file | `/root/Planning-Workflow/steps/R13/r13-setup.txt`. It unpacks the bundle into `/root/r13` |
| The check file | `/root/r13/batch4-2026-12-15-checks.sh`. It holds every gate and checkpoint, so the agent types no check |
| The gate record | `/root/Planning-Workflow/steps/R13/r13-gate-record.md`: the checks that the planning session ran, and the metric line |
| The review file | `prompts/handoff/phase7/batch4-2026-12-15-review.md` on the PR's branch |
| The review line | The one line that you paste to the agent after each external review |
| The planner LXC | The machine that runs `agy` for reviews A and B, as the user `agyrev`: no sudo, no GitHub login, no secret of the project |
| `<planner-LXC>` | The address of the planner LXC. It stays out of this repository |
| The transport script | `/root/Planning-Workflow/steps/R13/tools/review-transport.sh`: it runs the block `reviewa` or `reviewb`, sets the clone `~/review-b` on the planner LXC, writes three files into it, and fetches and checks the answer |

## Before you start

- [ ] R12 is merged (PR #262), and `main` is at `3f57bc8`.
- [ ] R14's four files in the bundle come from R14's own bundle: the gate record says so. If it says that they are placeholders, do not start. R14's prompt and check file name a stand-in commit for this PR's merge; R14's planning session renders them again with the merge commit at R14's pre-dispatch gate.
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

Expected: no file is listed. Then `3f57bc8` twice: if `main` has moved, do not start; tell the planning session. Then `port 3737 is free`, `no test process is running`, `gh is logged in` and `secrets file readable`. The check file reads `firmware/secrets.yaml` only to look for its values in the PR text; it prints no value.
If the output differs, do not start the agent. Paste the output into the planning session.

- [ ] CI on `main`: the gate record names the ESP32 Gateway CI run on `main` and the day until which it counts (PLAN-034). After that day, start it from the Actions tab on `main` first. Browser Tests does not run on this PR.
- [ ] The link from the build host to the planner LXC works, in the shell in which you will run the transport script (your own shell, not one of the agent's). You set it up for R10 (`Docs/operator/R10-engine-switchover.md`, "Before you start", step 6):

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

```bash
export REVIEW_SSH=agyrev@<planner-LXC>
ssh -i /root/.ssh/id_review_ed25519 -o IdentitiesOnly=yes -o BatchMode=yes "$REVIEW_SSH" 'id -un && git -C review-b rev-parse --short HEAD'
```

Expected from the last line: `agyrev`, then a commit. These lines need your two hosts; the planning session took them from R15's page, on which they ran.

- [ ] Claude's automatic code review is off for the repository (PLAN-085). If `claude[bot]` posts on the PR all the same, the agent assesses the post like any other, and you tell the planning session.
- [ ] Note your plan usage now (the Codex usage page, `agy usage`, the second Claude account): the record's metric line asks for it.

## Steps

1. Open a new agent session in the checkout `/root/config/ESP32-GW-multi-sensor` and paste the dispatch paragraph that the planning session gave you in chat. It names the setup file and its SHA-256.
2. When the draft PR exists, post the gate record as your first comment:

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R13/r13-gate-record.md
```

3. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over.
4. After the inline round and the agent's assessment: reviews A and C, side by side.

   Review A, with Claude Opus 5.5, effort Medium, in the `agy` CLI on the planner LXC:
   1. On the build host, run the first block below. It runs the block `reviewa <PR#>`, which checks the review file and the prompt at the head and screens the PR; then it sets the clone `~/review-b` on the planner LXC to the head and writes three files into it: the line of review A (`review-line.txt`), the PR's diff against `main` (`review-diff.patch`) and the staged GitHub data (`review-github.md`). If it prints `refused`, run no review A: paste the line into the planning session.
   2. On the planner LXC, as `agyrev`, inside `tmux` (`tmux attach -t review`, or `tmux new -s review`): run the second block. Type `/model` and choose Claude Opus 5.5 at effort Medium; go on only when the session shows it.
   3. Type the one line of the third block into the session. The session needs no web read: everything is in the clone. If it asks for one, you may allow GitHub's hosts for public data (`github.com`, `api.github.com`, `raw.githubusercontent.com`, `patch-diff.githubusercontent.com`) and nothing else. Allow one write: its answer, `review-a.md`, in the clone. Refuse every other write and every read outside the clone; commands are denied by the settings.
   4. When it has written its file, type `/context` and note its rows, then `/exit`, then run `agy usage` again.
   5. On the build host, run the fourth block. It fetches the answer as `/root/r13/review-A-<PR#>.md` and checks it. If it stops on an at sign or a slash, correct that in the file on the build host and run the fifth block.
   6. Post the file with the sixth block.

```bash
bash /root/Planning-Workflow/steps/R13/tools/review-transport.sh send A <PR#>
```

```bash
cd ~/review-b && agy usage && agy
```

```text
Read the file review-line.txt in this folder and do what it says.
```

```bash
bash /root/Planning-Workflow/steps/R13/tools/review-transport.sh fetch A <PR#>
```

```bash
bash /root/Planning-Workflow/steps/R13/tools/review-transport.sh check A <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r13/review-A-<PR#>.md
```

   Review A's backup venue (PLAN-102): if the allocation for Claude models in `agy` does not suffice, or `agy` cannot run review A, run it as Claude Opus 5.5 in a Claude Code session of its own on your second Claude account, outside the build host. Run the first block above first (if only the planner LXC is down, it stops after it has written the line; that is enough). Give the session the first line of `/root/r13/reviewa-<PR#>/message.txt` and nothing else; it reads the PR on github.com at that commit. Save its answer on the build host as `/root/r13/review-A-<PR#>.md`, run the fifth block above, and post with the sixth after `transport PASS`. Say in a PR comment which venue ran.

   Review C, in Muse, in a new session on a machine that is not the build host: paste the line below with the PR number in place of `<PR#>`. It returns one Markdown file and posts nothing. Save it on the build host as `/root/r13/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/docs/r13-batch4/prompts/handoff/phase7/batch4-2026-12-15-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/r13/batch4-2026-12-15-checks.sh screen /root/r13/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r13/review-C-<PR#>.md
```

   When both are posted, paste the review line (below) to the agent.

5. Review B, after the agent's assessment of reviews A and C, with Gemini 4 Neon, effort High, in the `agy` CLI on the planner LXC (PLAN-076). Nobody posts on the PR between its first and its last block.
   1. On the build host, run the first block below. It runs the block `reviewb <PR#>` and stages the three files, as for review A. If it prints `refused`, run no review B: paste the line into the planning session.
   2. On the planner LXC, as `agyrev`, inside `tmux`: run the second block. Type `/model` and check that the session shows Gemini 4 Neon at effort High; choose it there if it does not.
   3. Type the one line of the third block. Allow one write: its answer, `review-b.md`, in the clone. GitHub's hosts for public data only if it asks; note that it asked, for the planning session. Refuse every other write and every read outside the clone.
   4. When it has written its file, type `/context` and note its rows, then `/exit`, then run `agy usage` again.
   5. On the build host, run the fourth block. It fetches the answer as `/root/r13/reviewb-<PR#>/answer.md` and runs the block `reviewb <PR#> answer`, which writes `/root/r13/reviewb-<PR#>/comment.md`.
   6. Post `comment.md` with the fifth block. Then paste the review line to the agent.

```bash
bash /root/Planning-Workflow/steps/R13/tools/review-transport.sh send B <PR#>
```

```bash
cd ~/review-b && agy usage && agy --model gemini-4-neon-high
```

```text
Read the file review-line.txt in this folder and do what it says.
```

```bash
bash /root/Planning-Workflow/steps/R13/tools/review-transport.sh fetch B <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r13/reviewb-<PR#>/comment.md
```

   If `agy` or the link cannot run, the venues of PLAN-047 apply, and you say so in a comment: Gemini 4 Neon, effort High, in the Antigravity app, in a new session outside the build host. The line of review B is the first line of `/root/r13/reviewb-<PR#>/message.txt` after `bash /root/r13/batch4-2026-12-15-checks.sh reviewb <PR#>`. Save the answer by hand as `/root/r13/reviewb-<PR#>/answer.md`, and run `bash /root/r13/batch4-2026-12-15-checks.sh reviewb <PR#> answer` before you post.

6. The Codex round is the agent's (PLAN-078). After its assessment of review B, which holds the line `## Assessment of Review B`, the agent runs the block `codexask`, which posts the request once, and then the block `codex`. You post nothing. If the agent ends its turn with `Waiting: the Codex review. ...`, paste its resume line after Codex has posted.
7. Then the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge. Note your plan usage again.

Steps 2 and 4 to 6 need the build host, the planner LXC, the PR or your logins. The planning session checked the `gh` lines against the check file and R15's page, and the `agy` lines against R11's and R15's pages, on which reviews A and B ran. It ran the transport script and the blocks `reviewa`, `reviewb`, `codexask`, `codex` and `body` against stand-ins for `ssh` and `gh`; it could not run `agy`, and it could not post on GitHub.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR.
- Every check on the PR is green.
- The Codex request is on the PR once, and the Round Summary has the row `Codex` with the commit that Codex reviewed.
- Row 17 of the plan of record at the head ends `|  | Done: the pull request that adds PLAN-098 |`, its count cell empty.
- No review and no comment holds a login.
- Section 8 of the record names the venue of review A.

## After the merge

1. Update the checkout. This step has no tag and closes no issue:

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

2. Tell the planning session that the PR is merged, with the time, your plan usage of each sitting and any stop on an allowance. Next is R14: its pre-dispatch gate on the new `main`. R14's PR writes R13's count into row 17, and its agent asks you for it.

## If something goes wrong

| What you see | What you do |
|---|---|
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. |
| A finding against R14's prompt, check file, handoff or operator page | The agent reports it in section 8 of the record. Tell the planning session: R14's pre-dispatch gate takes it. |
| `codexask` stops before it posts | Its line names the reason, and nothing is posted. Paste the line into the planning session. Never post the request by hand unless the planning session says so. |
| `codexask` stops with `gh api could not post the request`, `GitHub did not return the posted request` or `an earlier run of this block tried to post` | The request may or may not be on the PR. Open the PR in the browser. If the request is there once, tell the agent: `The request is on the PR. Run the block codex.` If it is not there after two minutes, delete the mark that the line names, `/root/r13/codexask-<PR#>.attempt`, and tell the agent: `Run the block codexask again.` If it is there twice, tell the planning session at once. |
| The Codex request is on the PR twice, or with other words | Tell the planning session at once. Other text after the mention can ask a bot to change the PR. |
| Codex does not review within 30 minutes of the request | Paste the agent's last `codex WAIT` line into the planning session. Nobody posts the request again. |
| `reviewa` or `reviewb` prints `refused` | Run no review on this data. Paste the line into the planning session; it names the place, never the value. |
| The transport script prints `TRANSPORT STOP` | Do what its line says; post nothing. If it names more files in `~/review-b`, tell the planning session. |
| `agy` says that the allocation for Claude models is spent during review A | Run review A in its backup venue (step 4). Say in a PR comment which venue ran. |
| `agy` asks to run a command or to write a second file | Refuse. A review only reads, and writes its one answer. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| The agent asks for a login | Do not type it into the agent. This step needs no login. |

```mermaid
flowchart TD
    A["You: pull the planning repository; check the checkout and the link to the planner LXC"] --> B["You: paste the dispatch paragraph"]
    B --> C["Agent: draft PR. You: post the gate record"]
    C --> D["Agent: copies the 18 texts, writes the record, PRE-PR gate"]
    D --> E{"Did the agent stop?"}
    E -- "yes" --> F["You: send its comment to the planning session"]
    F --> D
    E -- "no" --> G["Agent: inline round; it may end its turn to wait. You: paste its resume line"]
    G --> H["You: review A in agy, or its backup venue, and review C in Muse; post both; the review line"]
    H --> I["You: review B in agy on the planner LXC, through the transport script; post its checked answer; the review line"]
    I --> X["Agent: assessment of review B, then the blocks codexask and codex"]
    X --> J["Agent: last round, body final"]
    J --> K["You: merge, update the checkout"]
```
