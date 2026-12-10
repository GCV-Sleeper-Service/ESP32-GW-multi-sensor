# The routine PR of PLAN-072: the review rules for Codex

_Operator guide: one page for one step. Written 2026-12-10 by the planning session (session 28) for the routine PR between R9 and R10 (PLAN-072 to PLAN-077)._

## What this step does

This PR puts your decisions of 2026-12-09 and 2026-12-10 on `main` before R10. It changes no firmware, no script and no workflow, and touches no board.

| Change | What it gives you |
|---|---|
| `AGENTS.md` | A section "Code Review Rules" for the Codex review in GitHub (history data, gates, secrets); Rule 40 for writes only, with the conditions for a read in a handler; your one Codex request is a command, not a mention |
| `.gemini/styleguide.md`, `.github/instructions/firmware.instructions.md`, `Docs/writing-guide/checklists/firmware.md`, `Docs/architecture-overview.md`, `prompts/prompt-index-and-workflow.md` | Rule 40 in the same words everywhere |
| `Docs/decisions/decision-log.md` | PLAN-073 to PLAN-077, one decision per row |
| `Docs/development-process-guide.md` | Reviews A and B in the `agy` CLI on the planner LXC; your Codex request |
| `Docs/plan-of-record.md` | R10 next; .185 if .184 lacks the flash; the Codex review after R10's round of review B; the venues of reviews A and B |
| `CURRENT-STATE.md` | The next action (R10); the reserve board `sat-c6-8m-185` in the fleet table; the measurement protocol of v7.6.10 in "Stale Documents" |
| The record, the review file, this page | New files |

`VERSION` stays 7.7.1.5. No generated file changes. The PR closes no issue and has no tag.

This PR is LOW. Its producer audit was lint and one internal round, with no external auditor. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), then review C in Muse, then review B with Gemini 4 Neon in the `agy` CLI on the planner LXC (PLAN-076), then your one Codex request on the head (PLAN-074). Review A does not run (your decision of 2026-12-10).

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | Codex in its VS Code extension on the LXC, model GPT-6.2 Sol, reasoning effort light, as you named it on 2026-12-10. If you run another agent or model, tell the planning session before you start |
| The planning session | The session that wrote the prompt |
| The setup file | `/root/Planning-Workflow/steps/codex-rules/cr-setup.txt`. It unpacks the bundle into `/root/cr` |
| The check file | `/root/cr/codex-rules-2026-12-10-checks.sh`. It holds every gate and checkpoint, so the agent types no check |
| The gate record | `/root/Planning-Workflow/steps/codex-rules/cr-gate-record.md`: the checks that the planning session ran, and the metric line |
| The review file | `prompts/handoff/phase7/codex-rules-2026-12-10-review.md` on the PR's branch |
| The review line | The one line that you paste to the agent after each external review |
| The planner LXC | Your machine for review B: not the build host; the user `agyrev` (no sudo, no GitHub login, no read of `/root`) with the `agy` CLI, logged in with your review account |

## Before you start

- [ ] R9 is merged (PR #253), and `main` is at `f41dfd0`.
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

Expected: no file is listed. Then `f41dfd0` twice: if `main` has moved, do not start; tell the planning session. Then `port 3737 is free`, `no test process is running`, `gh is logged in` and `secrets file readable`. The check file reads `firmware/secrets.yaml` only to look for its values in the PR text; it prints no value.
If the output differs, do not start the agent. Paste the output into the planning session.

- [ ] CI on `main`: ESP32 Gateway CI run 1162 ran on `a17ea31` on 2026-12-08 and counts until 2026-12-15 (PLAN-034); R8r and R9, after it, changed documentation only. After that day, start it from the Actions tab on `main` first. Browser Tests does not run on this PR.
- [ ] On the planner LXC, as `agyrev`, inside `tmux`: deny every command in `agy`'s settings, once (PLAN-076). It keeps any other setting of the file and prints the rules:

```bash
python3 -c 'import json,os; p=os.path.expanduser("~/.gemini/antigravity-cli/settings.json"); d=json.load(open(p)) if os.path.exists(p) else {}; d.setdefault("permissions",{}).setdefault("deny",[]); "command(*)" in d["permissions"]["deny"] or d["permissions"]["deny"].append("command(*)"); os.makedirs(os.path.dirname(p),exist_ok=True); json.dump(d,open(p,"w"),indent=2); print(json.dumps(d["permissions"]))'
```

Expected: a line with `"deny": ["command(*)"]` (and any rule you had). If it prints an error, paste it into the planning session.
- [ ] Note your plan usage now (Codex usage page): the record's metric line asks for it.

## Steps

1. Open a new agent session. Paste the dispatch paragraph of the gate record.
2. When the draft PR exists, post the gate record as your first comment. A bot may post before you; that is fine.

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/codex-rules/cr-gate-record.md
```

3. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over: about 10 minutes for the inline reviewers, 5 minutes for Codex, or when every check on the PR is green. The CI job of this PR takes its full path, with the ESPHome compile, because `.gemini/styleguide.md` is not documentation by PLAN-028.
4. Review C, after the agent's assessment of the inline round: in Muse, in a new session on a machine that is not the build host, paste the line below with the PR number in place of `<PR#>`. It returns one Markdown file and posts nothing. Save it on the build host as `/root/cr/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`. Then paste the review line to the agent.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/docs/codex-review-rules/prompts/handoff/phase7/codex-rules-2026-12-10-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh screen /root/cr/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/cr/review-C-<PR#>.md
```

5. Review B, after the agent's assessment of review C, with Gemini 4 Neon, effort High, in the `agy` CLI on the planner LXC (PLAN-076):
   1. On the build host, run the first block below. It checks the review file and the prompt at the head, screens the PR, and prints the one line for review B, also in `/root/cr/reviewb-<PR#>/message.txt`. If it prints `refused`, run no review B: paste the line into the planning session. Note the commit that the line names.
   2. On the planner LXC, as `agyrev`, inside `tmux` (`tmux attach -t reviewb`, or `tmux new -s reviewb`): copy out any earlier answer that you still need, then set the clone `~/review-b` (made for PR #253) to that commit, drop any change in it, and read your usage: the second block, with the PR number and the commit in place of `<PR#>` and `<commit>`. If `~/review-b` is missing, first run `git clone https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor ~/review-b`.
   3. Start `agy` in the clone in its default mode: the third block. The status bar shows no mode indicator in the default mode; if it shows one, Shift+Tab until it clears. Type `/model` and choose Gemini 4 Neon at effort High; go on only when the session shows High (on PR #253 `--effort` did not hold).
   4. Paste the one line into the session. When it asks to read a URL, allow `github.com` and nothing else. Allow one write: its answer, one Markdown file in the clone (if it asks for a name, `review-b.md`); `agy` may write in the clone without asking, so the file list of step 5 is the real check. Refuse every other write or read; commands are denied by the settings. Post nothing on the PR until step 7.
   5. When it has written its file, type `/context` and note its rows, then `/exit`, and run the fourth block: your usage, and the files of the clone. It must list only the answer file; if it lists more, tell the planning session.
   6. From your computer, copy the file to the build host as `/root/cr/reviewb-<PR#>/answer.md` (the fifth block, with your hosts) and run the sixth block on the build host. It writes `comment.md`.
   7. Post `comment.md` with the seventh block. Then paste the review line to the agent.

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh reviewb <PR#>
```

```bash
cd ~/review-b && git fetch origin pull/<PR#>/head && git checkout -f --detach <commit> && git clean -fdx && agy usage
```

```bash
agy --mode=default --model gemini-4-neon-high
```

```bash
agy usage && git -C ~/review-b status --short --ignored
```

```bash
scp -3 agyrev@<planner-LXC>:review-b/review-b.md root@<build-host>:/root/cr/reviewb-<PR#>/answer.md
```

```bash
bash /root/cr/codex-rules-2026-12-10-checks.sh reviewb <PR#> answer
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/cr/reviewb-<PR#>/comment.md
```

If `agy` cannot run, use the venue of PLAN-047: Gemini 4 Neon, effort High, in the Antigravity app, with the same line, and say so in a comment.

6. The Codex request (PLAN-072, PLAN-074), after the agent's assessment of review B and before it runs `body <PR#> final`: post the comment below once. It writes the request without the at sign in this page; the agent never writes it. Then paste `Run the block codex.` to the agent. Codex reacts with 👀 and posts its review in a few minutes.

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body "$(printf '\x40codex review')"
```

7. After the round of the Codex review, the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge.
8. Note your plan usage again, and run the block of "After the merge".

Steps 2, 4 to 6 and the last block need the build host, the planner LXC, the PR or your logins; the planning session checked the `gh` commands against the GitHub CLI manual and the check file, the `agy` commands against Google's Antigravity pages (models, permissions, CLI; read 2026-12-09 and 2026-12-10), and the Codex request against OpenAI's page "Review GitHub pull requests with Codex" (read 2026-12-10). It ran the settings line and the `printf` of step 6 itself.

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
    H --> I["You: review B in agy on the planner LXC, then the review line"]
    I --> X["You: the Codex request. Agent: block codex, record, assessment"]
    X --> J{"body final PASS at the head, and your checks pass?"}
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
- [ ] GitHub shows 15 files: 10 changed and 5 new.
- [ ] The checks `preflight-and-compile`, `prompt-lint` and `pr-body-check` are green. Browser Tests does not run on this PR.
- [ ] The PR body shows `CHECKPOINT A PASS: decision log +5 rows (PLAN-073 to PLAN-077), no row lost; AGENTS.md has Code Review Rules with 3 rules; Rule 40 has the new wording in 6 files and the old in none; the styleguide copies AGENTS.md; R10's anchors hold`.
- [ ] The gate record, your first comment, shows the shipped-package check: `PACKAGE CHECK PASS`.
- [ ] Your Codex request is on the PR once, and the Round Summary has the row `Codex` with the commit that Codex reviewed.
- [ ] No review and no comment holds a login.

## After the merge

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

That is all you run. Tell the planning session that the PR is merged, with the time, your plan usage of the sitting and any stop on an allowance. Next is R10's pre-dispatch gate.

## If something goes wrong

| What you see | What you do |
|---|---|
| The setup file's hash or a file check line says `FAILED` | Do not go on. Pull the planning repository again and tell the planning session. |
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. Do not tell the agent to make the check pass. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| A reviewer does not post within 30 minutes | The block `inline` names it, and the agent's assessment too. The step goes on. |
| Codex does not review within 30 minutes of your request | Paste the agent's last `codex WAIT` line into the planning session. Do not post the request again. |
| A review finds a defect in R10's prompt or check file | The agent reports it; it does not fix it. The planning session takes it into R10's pre-dispatch gate. |
| `agy` asks to run a command or to write a second file | Refuse. Review B only reads. |
| The agent asks for a login | Do not type it into the agent. This step needs no board login. |
