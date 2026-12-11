# R15: `AGENTS.md` evaluated, and the rule texts of R10's rows

_Operator guide: one page for one step. Written 2026-12-11 by the planning session (session 30) for R15, the documentation PR right after R10 (PLAN-079, PLAN-083 to PLAN-086)._

## What this step does

This PR writes your decisions of 2026-12-11 into the texts, before R11's bundle is produced. It changes no firmware, no script and no workflow, and touches no board.

| Change | What it gives you |
|---|---|
| `AGENTS.md` | 180 lines, down from 199. Stale facts are gone, the two source trees moved to `Docs/architecture-overview.md`, and the rules on the PR title and body are five short items. No rule is dropped. The Codex request is the agent's, through its check file (PLAN-078) |
| `.gemini/styleguide.md` | Its copy of "Critical Rules", in the same words |
| `Docs/architecture-overview.md` | A section "Source Structure" with the two trees |
| `Docs/decisions/decision-log.md` | PLAN-083 to PLAN-086: R15 itself, review A's backup venue, Claude's automatic review off, the staged GitHub data |
| `Docs/development-process-guide.md`, `prompts/producer-contract.md`, the audit template, the consolidated-audit template | The Codex request by the agent (PLAN-078); the Gemini audit of a HIGH bundle at effort Extra under a second user (PLAN-080); the transport of reviews A and B (PLAN-081); review A's backup venue (PLAN-084); Claude's automatic review off (PLAN-085); the staged GitHub data (PLAN-086) |
| `Docs/plan-of-record.md` | R10's count in row 14 (planning 3, operator 2); R15 done; R11 next |
| `CURRENT-STATE.md` | The next action (R11) |
| The record, the review file, this page | New files |

`VERSION` stays 7.7.2.1. No generated file changes. The PR closes no issue and has no tag.

This PR is LOW. Its producer audit was lint and one internal round, with no external auditor. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), then review C in Muse, then review B with Gemini 4 Neon in the `agy` CLI on the planner LXC (PLAN-076), then one Codex review of the head. Review A does not run (your decision of 2026-12-11).

Two things are new on this PR. Both are trials before R11 (PLAN-083):

- The agent posts the Codex request. It runs the block `codexask` of its check file, once, after its assessment of review B. You post nothing for Codex.
- Review B gets one more file, `review-github.md`: the PR's text, its discussion and the check runs. The transport script puts it into the clone, so review B needs no web read.

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | Codex in its VS Code extension on the LXC, model GPT-6.2 Sol, reasoning effort light, as you named it on 2026-12-11 ("as R9"). If you run another agent or model, tell the planning session before you start |
| The planning session | The session that wrote the prompt |
| The setup file | `/root/Planning-Workflow/steps/R15/r15-setup.txt`. It unpacks the bundle into `/root/r15` |
| The check file | `/root/r15/agents-rules-2026-12-11-checks.sh`. It holds every gate and checkpoint, so the agent types no check |
| The gate record | `/root/Planning-Workflow/steps/R15/r15-gate-record.md`: the checks that the planning session ran, and the metric line |
| The review file | `prompts/handoff/phase7/agents-rules-2026-12-11-review.md` on the PR's branch |
| The review line | The one line that you paste to the agent after each external review |
| The planner LXC | The machine that runs `agy` for review B, as the user `agyrev`: no sudo, no GitHub login, no secret of the project |
| `<planner-LXC>` | The address of the planner LXC. It stays out of this repository |
| The transport script | `/root/Planning-Workflow/steps/R15/tools/review-transport.sh`: it runs the block `reviewb`, sets the clone `~/review-b` on the planner LXC, writes three files into it, and fetches and checks the answer |

## Before you start

- [ ] R10 is merged (PR #256), and `main` is at `c7fc568`.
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

Expected: no file is listed. Then `c7fc568` twice: if `main` has moved, do not start; tell the planning session. Then `port 3737 is free`, `no test process is running`, `gh is logged in` and `secrets file readable`. The check file reads `firmware/secrets.yaml` only to look for its values in the PR text; it prints no value.
If the output differs, do not start the agent. Paste the output into the planning session.

- [ ] CI on `main`: ESP32 Gateway CI run 1198 ran on `c7fc568` on 2026-12-11 and counts until 2026-12-18 (PLAN-034). After that day, start it from the Actions tab on `main` first. Browser Tests does not run on this PR.
- [ ] The link from the build host to the planner LXC works, in the shell in which you will run the transport script (your own shell, not one of the agent's). You set it up for R10 (`Docs/operator/R10-engine-switchover.md`, "Before you start", step 6):

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

```bash
export REVIEW_SSH=agyrev@<planner-LXC>
ssh -i /root/.ssh/id_review_ed25519 -o IdentitiesOnly=yes -o BatchMode=yes "$REVIEW_SSH" 'id -un && git -C review-b rev-parse --short HEAD'
```

Expected from the last line: `agyrev`, then a commit. These lines need your two hosts; the planning session checked their options against OpenSSH 9.6 (`ssh -G`).

- [ ] Claude's automatic code review is off for the repository (PLAN-085, your decision of 2026-12-11). The planning session cannot see that setting. If `claude[bot]` posts on the PR all the same, the agent assesses the post like any other, and you tell the planning session.
- [ ] Note your plan usage now (the Codex usage page): the record's metric line asks for it.

## Steps

1. Open a new agent session in the checkout `/root/config/ESP32-GW-multi-sensor` and paste the dispatch paragraph that the planning session gave you in chat. It names the setup file and its SHA-256.
2. When the draft PR exists, post the gate record as your first comment. It also states the one exception for the agent: on this PR it posts the Codex request through the block `codexask` (PLAN-083).

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R15/r15-gate-record.md
```

3. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over.
4. After the inline round and the agent's assessment: review C, in Muse, in a new session on a machine that is not the build host. Paste the line below with the PR number in place of `<PR#>`. It returns one Markdown file and posts nothing. Save it on the build host as `/root/r15/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`. Then paste the review line to the agent.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/docs/r15-agents-and-rule-texts/prompts/handoff/phase7/agents-rules-2026-12-11-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/r15/agents-rules-2026-12-11-checks.sh screen /root/r15/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r15/review-C-<PR#>.md
```

5. Review B, after the agent's assessment of review C, with Gemini 4 Neon, effort High, in the `agy` CLI on the planner LXC (PLAN-076). Nobody posts on the PR between its first and its last block.
   1. On the build host, run the first block below. It runs the block `reviewb <PR#>`, which checks the review file and the prompt at the head, screens the PR and writes the staged GitHub data; then it sets the clone `~/review-b` to that head and writes three files into it: the line of review B (`review-line.txt`), the PR's diff against `main` (`review-diff.patch`) and the staged GitHub data (`review-github.md`). If it prints `refused`, run no review B: paste the line into the planning session.
   2. On the planner LXC, as `agyrev`, inside `tmux` (`tmux attach -t review`, or `tmux new -s review`): run the second block. It reads your usage and starts `agy` in the clone, without `--mode`. Type `/model` and check that the session shows Gemini 4 Neon at effort High; choose it there if it does not. The status bar shows no mode indicator; if it shows one, press Shift+Tab until it clears.
   3. Type the one line of the third block. Allow one write: its answer, `review-b.md`, in the clone. The session needs no web read: the clone holds everything. If it asks for one all the same, you may allow GitHub's hosts for public data (`github.com`, `api.github.com`, `raw.githubusercontent.com`, `patch-diff.githubusercontent.com`); note that it asked, for the planning session. Refuse every other write and every read outside the clone; commands are denied by the settings.
   4. When it has written its file, type `/context` and note its rows, then `/exit`, then run `agy usage` again.
   5. On the build host, run the fourth block. It checks that the clone holds only the three files and the answer, fetches the answer as `/root/r15/reviewb-<PR#>/answer.md` and runs the block `reviewb <PR#> answer`, which writes `/root/r15/reviewb-<PR#>/comment.md`.
   6. Post `comment.md` with the fifth block. Then paste the review line to the agent.

```bash
bash /root/Planning-Workflow/steps/R15/tools/review-transport.sh send B <PR#>
```

```bash
cd ~/review-b && agy usage && agy --model gemini-4-neon-high
```

```text
Read the file review-line.txt in this folder and do what it says.
```

```bash
bash /root/Planning-Workflow/steps/R15/tools/review-transport.sh fetch B <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/r15/reviewb-<PR#>/comment.md
```

   If `agy` or the link cannot run, the venues of PLAN-047 apply, and you say so in a comment: Gemini 4 Neon, effort High, in the Antigravity app, in a new session outside the build host. The line of review B is the first line of `/root/r15/reviewb-<PR#>/message.txt` after `bash /root/r15/agents-rules-2026-12-11-checks.sh reviewb <PR#>`. Save the answer by hand as `/root/r15/reviewb-<PR#>/answer.md`, and run `bash /root/r15/agents-rules-2026-12-11-checks.sh reviewb <PR#> answer` before you post.

6. The Codex round is the agent's (PLAN-078). After its assessment of review B, which holds the line `## Assessment of Review B`, the agent runs the block `codexask`, which posts the request once, and then the block `codex`. You post nothing. On PR #256 Codex answered about two minutes after the request. If the agent ends its turn with `Waiting: the Codex review. ...`, paste its resume line after Codex has posted.
7. After the Codex round, the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge. Note your plan usage again.

Steps 2 and 4 to 6 need the build host, the planner LXC, the PR or your logins. The planning session checked the `gh` lines against the GitHub CLI manual and the check file, and the `agy` lines against R10's operator page, on which review B ran on 2026-12-11 (`agy --model gemini-4-neon-high` is a real identifier, `agy models`, your output of 2026-12-11). It ran the transport script and the blocks `reviewb`, `codexask` and `codex` against stand-ins for `ssh` and `gh`; it could not run `agy`, and it could not post on GitHub.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR.
- Every check on the PR is green.
- The Codex request is on the PR once, and the Round Summary has the row `Codex` with the commit that Codex reviewed.
- No review and no comment holds a login.
- Section 8 of the record says how the two trials went.

## After the merge

1. Update the checkout. This step has no tag and closes no issue:

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

2. Tell the planning session that the PR is merged, with the time, your plan usage of each sitting and any stop on an allowance. Next is R11: its compile gate and its bundle.
3. Before R11's audit: test the sandbox of `agy` in the LXC under the second user (PLAN-080).

## If something goes wrong

| What you see | What you do |
|---|---|
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. |
| The agent stops before `codexask` and says that `AGENTS.md` forbids the request | It read `AGENTS.md` of `main`, which gave the request to you (PLAN-074). Tell it: `The gate record, my first comment, states the exception of PLAN-083. Run the block codexask once.` If it still stops, tell the planning session. |
| `codexask` stops before it posts | Its line names the reason, and nothing is posted. Paste the line into the planning session. Never post the request by hand unless the planning session says so. |
| `codexask` stops with `gh api could not post the request`, `GitHub did not return the posted request` or `an earlier run of this block tried to post` | The request may or may not be on the PR. Open the PR in the browser. If the request is there once, tell the agent: `The request is on the PR. Run the block codex.` If it is not there after two minutes, delete the mark that the line names, `/root/r15/codexask-<PR#>.attempt`, and tell the agent: `Run the block codexask again.` If it is there twice, tell the planning session at once. |
| The Codex request is on the PR twice, or with other words | Tell the planning session at once. Other text after the mention can ask a bot to change the PR. |
| Codex does not review within 30 minutes of the request | Paste the agent's last `codex WAIT` line into the planning session. Nobody posts the request again. |
| `reviewb` prints `refused` | Run no review B on this data. Paste the line into the planning session; it names the place, never the value. |
| The transport script prints `TRANSPORT STOP` | Do what its line says; post nothing. If it names more files in `~/review-b`, tell the planning session. |
| `agy` asks to run a command or to write a second file | Refuse. A review only reads, and writes its one answer. |
| Review B says that it could not read `review-github.md`, or that the file lacks something | Post its answer as usual. The agent reports it in section 8 of the record, for R11's planning. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| The agent asks for a login | Do not type it into the agent. This step needs no login. |

```mermaid
flowchart TD
    A["You: pull the planning repository; check the checkout and the link to the planner LXC"] --> B["You: paste the dispatch paragraph"]
    B --> C["Agent: draft PR. You: post the gate record"]
    C --> D["Agent: copies the 13 texts, writes the record, PRE-PR gate"]
    D --> E{"Did the agent stop?"}
    E -- "yes" --> F["You: send its comment to the planning session"]
    F --> D
    E -- "no" --> G["Agent: inline round; it may end its turn to wait. You: paste its resume line"]
    G --> H["You: review C in Muse; post it; the review line"]
    H --> I["You: review B in agy on the planner LXC, through the transport script; post its checked answer; the review line"]
    I --> X["Agent: assessment of review B, then the blocks codexask and codex"]
    X --> J["Agent: last round, body final"]
    J --> K["You: merge, update the checkout"]
```
