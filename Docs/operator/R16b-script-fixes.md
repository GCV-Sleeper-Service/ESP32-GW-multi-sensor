# R16b: manifest validators and script fixes

_Operator guide: one page for one step. Written 2026-12-21 by planning session 47 for R16b (PLAN-121 to PLAN-123; #300, #301, #270, #271, #318)._

## What this step does

One pull request that changes scripts, tests and documents only: no firmware, no board, no version (`VERSION` stays 7.7.3.2). It fixes the manifest validators (#300), `scripts/history_backup.py` with a `--device` that matches nothing (#301), `scripts/change_sensor_number.py` (#270), and the `esphome run` hints and a stale comment (#271, its script part). It carries your decisions of 2026-12-21 as PLAN-122 and the decision row of #318 as PLAN-123.

```mermaid
flowchart TD
  S(["You: check the build host and GitHub, dispatch"]) --> G(["You: post the gate record"])
  G --> T1["Agent: start checks, scope list, supplied files, rows"]
  T1 --> T2["Agent: validators and script fixes"]
  T2 --> T3["Agent: tests, then every CI job locally"]
  T3 --> T4["Agent: first push, documents, record, PRE-PR"]
  T4 --> T5["Agent: PR body, ready, /gemini review"]
  T5 --> I{{"Copilot and Gemini: inline reviews"}}
  I --> X1["Agent: assessment and fixes"]
  X1 --> AC(["You: reviews A in agy and C in Muse Spark"])
  AC --> X2["Agent: assessment and fixes"]
  X2 --> RB(["You: review B in agy"])
  RB --> X3["Agent: assessment, then the one Codex request"]
  X3 --> CX{{"Codex: one review of the head"}}
  CX --> F["Agent: assessment, then body final"]
  F --> RT["Agent: retrospective comment"]
  RT --> M(["You: check and merge"])
  classDef you fill:#fde68a,stroke:#b45309,color:#000
  class S,G,AC,RB,M you
```

Rounded yellow boxes are your actions; square boxes are the agent's; six-sided boxes are a reviewer's on the PR.

| Change | What it gives you |
|---|---|
| `scripts/sensor_manifest_lib.py` | A manifest with a BLE sensor after a ping or system device, a second ping device, two ids with one export prefix, a quote, apostrophe, backslash or control character in a text, or a satellite field longer than the firmware's buffer is refused with a fixed message. Every checked-in manifest passes |
| `scripts/history_backup.py` | `compare` and `import` fail when `--device` matches no series; `compare` fails on a before file without a point |
| `scripts/change_sensor_number.py` | It runs again, lists ping and system devices, and adds a BLE sensor after the last BLE sensor |
| `scripts/provision.sh`, `scripts/render_sensor_config.py`, `scripts/bump-version.sh` | The hints say `esphome compile` and `timeout 300 esphome upload ... --device=<board IP>`; a stale comment goes |
| `tests/scripts/`, `scripts/preflight.sh` | The supplied tests; the check file runs them, and CI does through preflight's new check `script_tests` |
| `Docs/decisions/decision-log.md` | PLAN-122 (this step's design and your decisions), PLAN-123 (producer KPIs, the agent's retrospective) |
| `CURRENT-STATE.md`, `Docs/plan-of-record.md`, `Docs/planner-start-here.md` | R16b done, R17 next; R16's count `planning 3, operator 2`; .189's watched heap; multi-probe ping after v1.0; the diagram of section 7 renders again; the estimate and the retrospective in "How a step is produced" |

The step is LOW (PLAN-121): one internal round, no external audit. Reviews: the inline round, review A in `agy`, review C in Muse Spark, review B in `agy`, then one Codex review that the agent asks for through its check file (PLAN-078).

## Before you start

1. Build host. The checkout is on `main` at R16's merge, `c4c1502`. The check below changes nothing:

```bash
cd /root/config/ESP32-GW-multi-sensor && git status --short && git fetch origin && git rev-parse --abbrev-ref HEAD && git rev-parse --short HEAD && git rev-parse --short origin/main
pgrep -af 'playwright|mock-server|unittest' || echo "no test process is running"
gh auth status >/dev/null 2>&1 && echo "gh is logged in" || echo "gh is NOT logged in"
test -r firmware/secrets.yaml && echo "secrets file readable" || echo "secrets file MISSING"
test -e /root/r16b && echo "/root/r16b EXISTS" || echo "/root/r16b is new"
```

   Expected: no file is listed; then `main`, then `c4c1502` twice; then `no test process is running`, `gh is logged in`, `secrets file readable` and `/root/r16b is new`. Otherwise do not start: paste the output into the planning session.

2. GitHub. CI on `main` (PLAN-034, contract rule 9.6). This PR starts `browser-tests (3sensor)`, `browser-tests (1sensor)`, `browser-tests (2sensor)`, `browser-tests (4sensor)`, `browser-tests (mixed)`, `browser-tests (aggregator)`, `browser-tests (system)`, `preflight-and-compile`, `pr-body-check` and `prompt-lint`. ESP32 Gateway CI and Browser Tests need a green run on `main` at most 7 days old on the day of dispatch; if there is none, start each from the Actions tab on `main` first.
3. Build host. The link to the planner LXC for reviews A and B, in your own shell:

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

```bash
export REVIEW_SSH=agyrev@<planner-LXC>
```

4. Note your plan usage now: the record's metrics ask for it.

## Dispatch

1. Build host. Pull the planning repository, and check the setup file against the dispatch paragraph:

```bash
git -C /root/Planning-Workflow pull --ff-only
```

```bash
sha256sum /root/Planning-Workflow/steps/R16b/r16b-setup.txt
```

   Expected: the SHA-256 that the dispatch paragraph names. If it differs, do not dispatch: tell the planning session.

2. Open a new session of the coding agent (Codex in VS Code, GPT-6.2 Sol, reasoning effort Medium) in the checkout `/root/config/ESP32-GW-multi-sensor` and paste the dispatch paragraph. The agent checks the hash itself before it runs a line of the setup file.
3. GitHub. When the agent has opened the draft PR, post the gate record as your first comment:

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R16b/r16b-gate-record.md
```

## What to expect

- The block `tests` prints `tests PASS: Ran 97 tests, OK; the supplied test files equal their supplied texts; the generated files are main's`.
- The block `ci` runs for about 15 minutes, then prints `ci PASS: CI-PARITY PASS 8 of 8 at <commit>`. The agent pushes nothing before it.
- The agent ends its turn with a line `Waiting: <what>. Resume with: <line>` at each wait; paste the resume line when the wait is over.

## Reviews A and C

After the inline round and the agent's assessment, run reviews A and C side by side. Nobody posts on the PR between the first and the last block of a review.

Review A, in the `agy` CLI with Claude Opus 5.5, effort Medium (PLAN-076, PLAN-102):

1. Build host: `bash /root/Planning-Workflow/steps/R16b/tools/review-transport.sh send A <PR#>`. It runs the block `reviewa <PR#>`, sets the clone `~/review-b` on the planner LXC to the head and writes `review-line.txt`, `review-diff.patch` and `review-github.md` there.
2. Planner LXC, as `agyrev`, inside `tmux`: `cd ~/review-b && agy usage && agy`. Type `/model` and choose Claude Opus 5.5 at effort Medium. Type: `Read the file review-line.txt in this folder and do what it says.` Allow one write, its answer `review-a.md`; any command that `agy` asks for: answer N. Then `/context` (note its rows), `/exit`, `agy usage`.
3. Build host: `bash /root/Planning-Workflow/steps/R16b/tools/review-transport.sh fetch A <PR#>`. It checks the answer with the block `reviewa <PR#> answer`, shows its first 15 lines and asks `post to PR #<PR#>? [y/N]`: `y` posts it as your account (PLAN-110).

If the allocation for Claude models in `agy` does not suffice: run `bash /root/r16b/script-fixes-2026-12-21-checks.sh reviewa <PR#>` on the build host, give a Claude Code session of its own on the second Claude account the line of `/root/r16b/reviewa-<PR#>/message.txt` and nothing else, save its answer as `/root/r16b/reviewa-<PR#>/answer.md`, then run `bash /root/Planning-Workflow/steps/R16b/tools/review-transport.sh check A <PR#>`, which checks it and asks before it posts.

Review C, in a new Muse Spark session on a machine that is not the build host: give it the line of part C of the review file, with the PR number. Save its answer, run `bash /root/r16b/script-fixes-2026-12-21-checks.sh screen <file>` on it, and post it after `screen PASS` with `gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file <file>`.

Then paste the review line (below) to the agent.

## Review B

After the agent's assessment of reviews A and C: as review A, with `B` in place of `A` in steps 1 and 3, and in step 2 Gemini 4 Neon at effort High (`agy --model gemini-4-neon-high`). Then paste the review line to the agent. If `agy` cannot run, the venues of PLAN-047 apply: say so in a comment.

## The Codex request

You post nothing (PLAN-078). After its assessment of review B, the agent runs the block `codexask`, which posts the request once, and then the block `codex`. Never post the request by hand.

If the agent ends its turn with `Waiting: the operator reads the PR for the Codex request.`, the block may or may not have posted. Open the PR in the browser and count the comments of the PR's author that ask Codex for a review:
- one: paste `Run the block codexask again.` (the block finds it and passes);
- none: paste `Remove /root/r16b/codexask-<PR>.attempt, then run the block codexask again.` (without that file's removal the block stops again);
- more than one: paste nothing, and tell the planning session.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's comment `body final PASS at <commit>` names the head of the PR, and its retrospective comment (`## Retrospective of the coding agent`) follows it.
- Every check on the PR is green: `browser-tests (3sensor)`, `browser-tests (1sensor)`, `browser-tests (2sensor)`, `browser-tests (4sensor)`, `browser-tests (mixed)`, `browser-tests (aggregator)`, `browser-tests (system)`, `preflight-and-compile`, `pr-body-check` and `prompt-lint`.
- The Codex request is on the PR once, and the Round Summary has the rows `| Inline |`, `| Review A |`, `| Review C |`, `| Review B |` and `| Codex |`, each with the commit that it reviewed.
- The PR body shows `Ran 97 tests` and `CI-PARITY PASS 8 of 8`.
- No review and no comment holds a login.

Then merge. Note your plan usage again.

## After the merge

1. Build host. Update the checkout. This step has no tag (no version):

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

2. GitHub. Check that #300, #301 and #270 closed: the PR's last lines close them at the merge. #271 and #318 stay open.
3. Tell the planning session that the PR is merged, with the time, your plan usage of each sitting, any stop on an allowance and the agent's retrospective comment. Next is R17 (v7.7.3.3, Phase 7 closure).

## If something goes wrong

- A block prints `⛔ CHECKPOINT FAILED`: the agent posts the line and stops after a second failure. Paste the line into the planning session; never edit the check file or a supplied file.
- The block `ci` fails on a job: its log is in `/root/r16b/ci-<commit>/`. The agent repairs its own code; a failure outside the files of the step goes to the planning session.
- No board is touched in this step: there is no way back to run.
