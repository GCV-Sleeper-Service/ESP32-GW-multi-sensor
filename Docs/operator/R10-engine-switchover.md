# R10: v7.7.2.1, engine switchover

_**This page is the record of a finished step. Nobody acts on a board by it:** `AGENTS.md`, "Device Testing", counts now._

_Operator guide: one page for one step. Written 2026-12-11 by the planning session for R10, at its pre-dispatch gate (PLAN-082)._

## What this step does

Until now, after a restart, the boards filled their short-term memory (RAM) from the old store of history, and `/api/v2/history`, which the charts of wan_ping read, served only RAM, the last 24 hours. This step makes the new per-device store the source of RAM, keeps the old one as a fallback, and lets `/api/v2/history` serve the whole history. The charts of office, first_floor and outside read `/history/...`, which does not change. Both stores keep writing, as today. R11 moves everything into one new format later.

| Change | What it gives you |
|---|---|
| The boot restore | Each device's RAM comes from its own ring. For office, first_floor and outside the board first compares the ring with the old store, point by point, and reports it |
| `/api/v2/history/<device>/<metric>` | The whole history: the old store, then the ring, then RAM, with no point twice. `?hours=24` gives the last 24 hours only |
| `/api/storage-stats` | For each device: its ring size and where its RAM came from. It never formats the history partition any more |
| The aggregator .191 | It asks .189 for 24 hours of history, which fits its 32 KB buffer, as today |
| The generator and `.184` | `.184` is built without the Home Assistant API, so that it fits its flash |
| `AGENTS.md`, `CURRENT-STATE.md`, plan of record, changelog, session log, record | The documents of the step. `AGENTS.md` gains one line for the two test boards |
| The decision log and the plan of record | Your decisions of 2026-12-11 as the rows PLAN-078 to PLAN-082, and R15 split: R15 comes right after this step, R15b stays beside Batch 4 |

The step is MEDIUM. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), reviews A and C, then review B, then one Codex review that you ask for (PLAN-074). Review A (Claude Opus 5.5, effort Medium) and review B (Gemini 4 Neon, effort High) run in the `agy` CLI on the planner LXC (PLAN-076); review C runs in Muse. Every review runs outside the build host. The step closes issue #217 and fixes seven items of issue #248.

Your decisions (2026-12-09):
- The ring fills RAM; the old store is the fallback; the export `/history/<id>/<type>` and the CSV import stay as they are until R14.
- #248: this step fixes B1 in part (a repeated time is compared at its first occurrence; the pairing of repeated times moves to R11), and B8, B10, B12, B13, B14, B15. A1, the rest of B1, B2 to B7, B9, B11 and C1 move to R11, whose migration checks each device by its export. **At dispatch you confirm again that A1 (HIGH) and the rest of B1 wait for R11** (PLAN-058): A1 needs a board that goes back to v7.7.1.3, and none does. Keep B1 open on #248 until R11.
- `.184` is the first test board, then `.173`, then `.191`, then `.189`. `.191` goes before `.189`: on v7.7.1.5 its proxy could not hold `.189`'s whole history, so its satellite charts would show an error between the two uploads.
- The aggregator asks for 24 hours.

Your decisions (2026-12-10 and 2026-12-11):
- A1 and the rest of B1 wait for R11: no board goes back to v7.7.1.3, and a rollback for a critical bug goes to v7.7.1.5 or later (confirmed 2026-12-10).
- If the C6 build for `.184` is above 90 % of its flash slot, `.184` retires and this step stops; `.185` takes its place after the planning session has amended the step (PLAN-077).
- You ask Codex for one review after the agent's assessment of review B. From R11 on the agent posts that request through its check file (PLAN-078).
- A script on the build host carries reviews A and B to and from `agy` (PLAN-081). `agy` starts without `--mode`.
- R15, the evaluation of `AGENTS.md`, comes right after this step (PLAN-079).

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | The coding agent on the LXC: Codex in its VS Code extension, model GPT-6.2 Sol, reasoning effort high, Fast mode off (your word of 2026-12-11). The gate record names it too |
| The planning session | The session that wrote and checks the prompt |
| The setup file | `/root/Planning-Workflow/steps/R10/r10-setup.txt`: the file that starts the agent |
| The dispatch paragraph | The text that the planning session gives you in chat: the path of the setup file and its SHA-256 |
| The gate record | `/root/Planning-Workflow/steps/R10/r10-gate-record.md`: your first comment on the PR |
| The secrets file | `/root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml`, git-ignored |
| `<TTY>` | The serial port of `.184` on the build host, for example `/dev/ttyACM0` |
| The planner LXC | The machine that runs `agy` for reviews A and B, as the user `agyrev`: no sudo, no GitHub login, no secret of the project. It holds `agy`'s sign-in to your review account |
| `<planner-LXC>` | The address of the planner LXC. It stays out of this repository |
| The transport script | `/root/Planning-Workflow/steps/R10/tools/review-transport.sh`: it sets the clone `~/review-b` on the planner LXC, writes the review's line and the PR's diff into it, and fetches and checks a review's answer |

## Before you start

All of this is on the build host, at least 2 hours before the dispatch, so that `.184` has saved its first hours. No step prints a secret.

1. Pull the planning repository, and check the login loader of the agent's shells. It must be R18a's version, not an older one (R18a lesson 1):

```bash
git -C /root/Planning-Workflow pull --ff-only
```

```bash
sha256sum /root/esp-login.sh
```

Expected: `2509f55ac69bc9a900d6cc9bfc9864c18aa244c6f321a429b30c16794758055c  /root/esp-login.sh`. If it differs, install R18a's version with `install -m 644 /root/Planning-Workflow/steps/R18a/esp-login.sh /root/esp-login.sh` and check again.

2. Add the API key and the OTA password of `.184` to the secrets file. The tool makes random values and prints only their names; it never replaces a name that is there:

```bash
python3 -I /root/Planning-Workflow/steps/R10/tools/new-secrets-184.py /root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml
```

It prints `added api_encryption_key_sat_c6_4m_184`, `added ota_password_sat_c6_4m_184` and `secrets file: 2 names added, mode 600`. Copy the new file to your password manager, as after R18a.

3. Flash `.184` with v7.7.1.5 over USB. It runs v7.6.10.1 today, with old secrets. Erase it first: it is a test board, and its old history is not needed. These lines need the build host, the board and its port; the planning session ran the compile line on 2026-12-09:

```bash
cd /root/config/ESP32-GW-multi-sensor && git status --short && git checkout main && git pull --ff-only
cp config/gateway-sat-c6-4m-184.json.bak config/gateway.json && python3 scripts/render_sensor_config.py --write && esphome compile firmware/esp32-c6-supermini-4m-gw.yaml
esptool --chip esp32c6 --port <TTY> --before usb-reset erase-flash
esptool --chip esp32c6 --port <TTY> --before usb-reset write-flash 0x0 firmware/.esphome/build/sat-c6-4m-184/.pioenvs/sat-c6-4m-184/firmware.factory.bin
esphome clean firmware/esp32-c6-supermini-4m-gw.yaml && bash scripts/provision.sh satellite && git status --short
```

The first line must list no file; the last line too. This build still has the Home Assistant API and is at 92 % of the flash slot: that is fine over USB. The agent's build of v7.7.2.1 for `.184` leaves the API out.

4. Two hours later, check that `.184` answers with the login and has saved history:

```bash
curl -s -u "$ESP_USER:$ESP_PASS" http://192.168.120.184/api/status/full | python3 -m json.tool | grep '"version"'
curl -s -u "$ESP_USER:$ESP_PASS" http://192.168.120.184/api/storage-stats | python3 -m json.tool | grep -E '"id"|"valid_segments"'
```

Expected: `"version": "v7.7.1.5"`, and at least one device with `"valid_segments"` 1 or more under `persist_v2`. These lines need the board.

5. The CI runs on `main` must be at most 7 days old on the day of dispatch (PLAN-034). ESP32 Gateway CI run 1162 and Browser Tests run 595 ran on `a17ea31` on 2026-12-08 and count until 2026-12-15; the PRs after them changed documentation only. After that day, start both from the Actions tab on `main` first.

6. The link from the build host to the planner LXC, once (PLAN-081). The build host gets a key of its own for this, with a passphrase; the planner LXC gets only its public half. Put the address of the planner LXC in place of `<planner-LXC>`:

```bash
test -f /root/.ssh/id_review_ed25519 || ssh-keygen -t ed25519 -f /root/.ssh/id_review_ed25519
```

```bash
ssh-copy-id -i /root/.ssh/id_review_ed25519.pub agyrev@<planner-LXC>
```

   Then, in each new shell in which you run the transport script (your own shell, not one of the agent's):

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

```bash
export REVIEW_SSH=agyrev@<planner-LXC>
ssh -i /root/.ssh/id_review_ed25519 -o IdentitiesOnly=yes -o BatchMode=yes "$REVIEW_SSH" 'id -un && git -C review-b rev-parse --short HEAD'
```

Expected from the last line: `agyrev`, then a commit. If `~/review-b` is missing on the planner LXC, run there, as `agyrev`: `git clone https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor ~/review-b`. The first line asks you for a passphrase: give one. With it, a process that only reads the key file cannot reach `agyrev`; the agent's shells run as root too, and the reviews must stay apart from the coding agent. The second line asks once for agyrev's password; if agyrev has none, add the line of `/root/.ssh/id_review_ed25519.pub` to `/home/agyrev/.ssh/authorized_keys` on the planner LXC by hand. The planning session ran the first and the third line as written, in a container without a terminal, where `ssh-keygen` asks for no passphrase, and checked the options of the fourth against OpenSSH 9.6 (`ssh -G`); the second and the fourth need your two hosts.

7. On the planner LXC, as `agyrev`: check `agy`'s settings (PLAN-076, PLAN-081). The line prints the mode and the rules:

```bash
python3 -c 'import json,os; d=json.load(open(os.path.expanduser("~/.gemini/antigravity-cli/settings.json"))); print(json.dumps({"agentMode": d.get("agentMode"), "toolPermission": d.get("toolPermission"), "deny": d.get("permissions", {}).get("deny")}))'
```

Expected: `{"agentMode": "", "toolPermission": null, "deny": ["command(*)"]}`, or `"request-review"` in place of `null`: with either, `agy` asks before a write, a command or a web request (Google's CLI reference, read 2026-12-11). If it differs, paste it into the planning session. The planning session ran this line on a file with your settings of 2026-12-11.

8. Note your plan usage now (the Codex usage page): the record's metric line asks for it.

## Steps

1. Paste the dispatch paragraph into a new agent session.
2. When the draft PR exists, post the gate record as your first comment:

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R10/r10-gate-record.md
```

3. Stay at the build host while the agent flashes `.184`, `.173`, `.191`, then `.189` (Task Group 5, about an hour). If the agent stops at `image c6` above 90 %, send its line to the planning session (PLAN-051).
4. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over.
5. After the inline round and the agent's assessment: reviews A and C, side by side.

   Review A, with Claude Opus 5.5, effort Medium, in the `agy` CLI on the planner LXC (PLAN-076):
   1. On the build host, run the first block below. It sets the clone `~/review-b` on the planner LXC to the head of the PR and writes two files into it: the line of review A, `review-line.txt`, and the PR's diff against `main`, `review-diff.patch`. The line is also on the build host, in `/root/v7721/review-A-<PR#>-line.txt`.
   2. On the planner LXC, as `agyrev`, inside `tmux` (`tmux attach -t review`, or `tmux new -s review`): run the second block. It reads your usage and starts `agy` in the clone, without `--mode`: agyrev's settings hold the default mode. The status bar shows no mode indicator; if it shows one, press Shift+Tab until it clears. Type `/model` and choose Claude Opus 5.5 at effort Medium; go on only when the session shows it.
   3. Type the one line of the third block into the session. When it asks to read a URL, allow GitHub's hosts for public data (`github.com`, `api.github.com`, `raw.githubusercontent.com`, `patch-diff.githubusercontent.com`) and nothing else. Allow one write: its answer, `review-a.md`, in the clone. Refuse every other write, and every read outside the clone and those hosts; commands are denied by the settings. This is the first review in the default mode with commands denied: if the session cannot read the PR, stop it and tell the planning session, or use the other venue below.
   4. When it has written its file, type `/context` and note its rows, then `/exit`, then run `agy usage` again.
   5. On the build host, run the fourth block. It checks that the clone holds only the line file, the diff and the answer, fetches the answer as `/root/v7721/review-A-<PR#>.md`, and checks it: its heading, the PR and the commit of its header, no line that starts with a slash, no at sign, the length of one comment, and the block `screen`. If it stops on an at sign or a slash, correct that in the file on the build host and run the fifth block, which checks the file again without fetching it.
   6. Post the file with the sixth block.

```bash
bash /root/Planning-Workflow/steps/R10/tools/review-transport.sh send A <PR#>
```

```bash
cd ~/review-b && agy usage && agy
```

```text
Read the file review-line.txt in this folder and do what it says.
```

```bash
bash /root/Planning-Workflow/steps/R10/tools/review-transport.sh fetch A <PR#>
```

```bash
bash /root/Planning-Workflow/steps/R10/tools/review-transport.sh check A <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7721/review-A-<PR#>.md
```

   Review C, in Muse, in a new session on a machine that is not the build host: paste the line below with the PR number in place of `<PR#>`. It returns one Markdown file and posts nothing. Save it on the build host as `/root/v7721/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/feature/v7.7.2.1-engine-switchover/prompts/phase7/v7.7.2.1-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/v7721/v7.7.2.1-checks.sh screen /root/v7721/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7721/review-C-<PR#>.md
```

   When both are posted, paste the review line (below) to the agent.

6. Review B, after the agent's assessment of reviews A and C, with Gemini 4 Neon, effort High, in the `agy` CLI on the planner LXC (PLAN-076). Nobody posts on the PR between its first and its last block.
   1. On the build host, run the first block below. It runs the block `reviewb <PR#>`, which checks the review file and the prompt at the head and screens the PR; then it sets the clone `~/review-b` to that head and writes the line of review B and the PR's diff into it. If it prints `refused`, run no review B: paste the line into the planning session.
   2. On the planner LXC, as `agyrev`, inside `tmux`: run the second block. Type `/model` and check that the session shows Gemini 4 Neon at effort High; choose it there if it does not (on PR #253 `--effort` did not hold). The status bar shows no mode indicator.
   3. Type the one line of the third block. Allow GitHub's hosts for public data, as for review A, and one write, `review-b.md`, in the clone; refuse every other write, and every read outside the clone and those hosts.
   4. When it has written its file, type `/context` and note its rows, then `/exit`, then run `agy usage` again.
   5. On the build host, run the fourth block. It fetches the answer as `/root/v7721/reviewb-<PR#>/answer.md` and runs the block `reviewb <PR#> answer`, which writes `/root/v7721/reviewb-<PR#>/comment.md`.
   6. Post `comment.md` with the fifth block. Then paste the review line to the agent.

```bash
bash /root/Planning-Workflow/steps/R10/tools/review-transport.sh send B <PR#>
```

```bash
cd ~/review-b && agy usage && agy --model gemini-4-neon-high
```

```text
Read the file review-line.txt in this folder and do what it says.
```

```bash
bash /root/Planning-Workflow/steps/R10/tools/review-transport.sh fetch B <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7721/reviewb-<PR#>/comment.md
```

   If `agy` or the link cannot run, the venues of PLAN-047 apply, and you say so in a comment: review A in Claude and review B with Gemini 4 Neon, effort High, in the Antigravity app, each in a new session outside the build host. The line of review B is the first line of `/root/v7721/reviewb-<PR#>/message.txt` after `bash /root/v7721/v7.7.2.1-checks.sh reviewb <PR#>`; the line of review A is the first line of `/root/v7721/review-A-<PR#>-line.txt`, which `send A` writes before it reaches the planner LXC. Save the answer by hand as `/root/v7721/reviewb-<PR#>/answer.md` or `/root/v7721/review-A-<PR#>.md`, and run `bash /root/v7721/v7.7.2.1-checks.sh reviewb <PR#> answer` or `bash /root/v7721/v7.7.2.1-checks.sh screen /root/v7721/review-A-<PR#>.md` before you post.

7. The Codex request (PLAN-072, PLAN-074), after the agent's assessment of review B, which holds the line `## Assessment of Review B`, and before the agent runs `body <PR#> final`: post the comment below once. The line writes the request without the at sign on this page; the agent never writes it. Then paste `Run the block codex.` to the agent. Codex reacts with 👀 and posts its review in a few minutes. Never add other words to that comment: other text after the mention can ask Codex to change the PR.

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body "$(printf '\x40codex review')"
```

8. After the Codex round, the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge. Note your plan usage again.

Steps 2 and 5 to 7 need the build host, the planner LXC, the PR or your logins. The planning session checked the `gh` lines against the GitHub CLI manual and the check file, the `agy` lines against Google's Antigravity pages (models and CLI reference, read 2026-12-11: `--mode` takes `accept-edits`, `auto` or `plan`; `"agentMode": ""` is the default mode; Gemini 4 Neon has Low, Medium, High and Extra), and the Codex request against OpenAI's page "Review GitHub pull requests with Codex" (read 2026-12-10). It ran the transport script against stand-ins for `ssh` and `gh`, and the `printf` of step 7 itself; it could not run `agy`.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR.
- Every check on the PR is green.
- Your Codex request is on the PR once, and the Round Summary has the row `Codex` with the commit that Codex reviewed.
- No review and no comment holds a login.
- The PR body shows, for each of the four boards: `dev <IP> after` with `exports unchanged` (on `.191`: `no exports (N/A: the old engine keeps no device here)`), `restore PASS` and `hist PASS`; and `proxy PASS` for `.191`.

## After the merge

1. Update the checkout, tag `v7.7.2.1` on the merge commit, and check that #217 closed:

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

2. Tell the planning session that the PR is merged, with the time, your plan usage of each sitting and any stop on an allowance. Next is R15 (PLAN-079).
3. Optional: open the dashboard of `.191`. The chart of wan_ping now reaches back as far as its ring. The agent's block `hist` already checked this before the merge.

## If a board does not start

If a board does not answer 300 s after its upload, or starts again and again, the agent stops. Flash v7.7.1.5 over USB as `Docs/operator/R8-restore-budget.md`, "If a board does not start", shows, in a worktree `/root/recovery` of the tag `v7.7.1.5` (never in the agent's checkout), with `v7.7.1.5` in place of `v7.7.1.3` (also for `.191`); for `.184` use, in that worktree, the second and the fourth line of step 3 above, without `erase-flash`, so that its history stays. These lines need the build host, the board and its port. Both stores keep their history: v7.7.1.5 reads the rings and the old store as before. Paste the boot log or the agent's comment into the planning session; do not merge.

## If something goes wrong

| What you see | What you do |
|---|---|
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. |
| `host` stops | The code does not do what the prompt says. The agent repairs its edit once; then it stops. Paste its comment into the planning session. |
| `image c6` stops above 90 % | The step stops, and `.184` retires on the firmware it runs. Send the agent's line to the planning session: it gives `.185` a board profile and amends this step, with a re-audit (PLAN-051, PLAN-077). |
| `dev <IP> after` says an export changed | The old export must not change in this step. The agent stops. Paste its comment into the planning session; do not merge. |
| `restore` stops: `x of y compared points match` | The ring and the old store disagree for that device. The agent stops. Paste its comment into the planning session, and say whether the board's clock jumped in the last day. |
| `hist` stops | The history answer is wrong (a point twice, out of order, or too short). The agent stops. Paste its comment into the planning session. |
| `proxy` stops with 502 | `.191` could not hold `.189`'s answer. The agent stops. Paste its comment into the planning session. |
| `reviewb` prints `refused` | Run no review B on this data. Paste the line into the planning session; it names the place, never the value. |
| The transport script prints `TRANSPORT STOP` | Do what its line says; post nothing. If it names more files in `~/review-b`, tell the planning session. |
| `agy` asks to run a command or to write a second file | Refuse. A review only reads, and writes its one answer. |
| Codex does not review within 30 minutes of your request | Paste the agent's last `codex WAIT` line into the planning session. Do not post the request again. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| The agent asks for a login | Do not type it into the agent. The login reaches the agent through `BASH_ENV`, as in R18a. |

```mermaid
flowchart TD
    A["You: add .184's secrets; flash .184 with v7.7.1.5 over USB; wait 2 hours; check it"] --> B["You: pull; paste the dispatch paragraph"]
    B --> C["Agent: draft PR. You: post the gate record"]
    C --> D["Agent: code, host test, C3 compile; .184, .173, .191, .189: upload, dev after, restore, hist; then proxy"]
    D --> E{"Did the agent stop?"}
    E -- "yes" --> F["You: send its comment to the planning session"]
    F --> D
    E -- "no" --> G["Agent: inline round; it may end its turn to wait. You: paste its resume line"]
    G --> H["You: review A in agy on the planner LXC and review C in Muse; the review line"]
    H --> I["You: review B in agy on the planner LXC, through the transport script; post its checked answer; the review line"]
    I --> X["You: the Codex request. Agent: block codex, record, assessment"]
    X --> J["Agent: last round, body final"]
    J --> K["You: merge, tag, update the checkout"]
```
