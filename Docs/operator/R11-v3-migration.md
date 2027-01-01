# R11: v7.7.2.2, the v3 store and the one-time migration

_**This page is the record of a finished step. Nobody acts on a board by it:** `AGENTS.md`, "Device Testing", counts now._

_Operator guide: one page for one step. Written 2026-12-12 by the planning session for R11._

## What this step does

Today each board keeps its history twice: in the old store (one segment an hour for office, first_floor and outside together) and in one ring for each device. This step moves the old store into one new store, v3: one small block for each device and each 6 hours, found by its time. After the upload a board first reads its whole old store once and writes nothing: if a point would not fit, it stops there, before it changes anything. Then it converts the old store by itself, in the background, and erases the old blocks batch by batch, each only after its points are safely in v3. The rings stay as they are; the board no longer writes them, and the history routes keep showing their points. Then only v3 is written.

| Change | What it gives you |
|---|---|
| The v3 store | One store for every device. It keeps what fits: when the partition runs short of room, a device erases its own oldest block, never because of the clock. On `.184` and `.189` that is about 70 days of office and 25 of `wan_ping`; on `.173`, whose rings take much room, about 56 and 12 (v7.7.2.1 keeps 45 days of office) |
| The migration | It runs once on each board after the upload. It survives a power cut. If a point would not fit in v3, it stops before it writes or erases anything; the board tries again every hour. While it runs, the hourly writer writes nothing and keeps its points in RAM |
| `/history/...` and `/api/v2/history/...` | Both read v3. The CSV lines do not change, so the charts and `scripts/history_backup.py export` work as before |
| While the migration runs | Both history routes answer 503, and a delete answers 409. The charts show an error meanwhile. How long a migration takes on a board is not measured yet: the planning session expects minutes; the agent's block waits 20 minutes |
| The CSV import | It answers 409 until R14. The way back still works for office, first_floor and outside: v7.7.2.1 imports an export of v7.7.2.2 ("What the way back loses" says what it does not bring back) |
| `/api/storage-stats` | A new part, `persist_v3`, with the state of the migration and each device's windows |
| The dashboard | Not changed. The settings panel will show "0 / 1080" segments and "45 days": these old numbers go to R12 |
| The documents | `AGENTS.md` and its copy in `.gemini/styleguide.md` (Rule 40 now covers the export route), the decision log with five new rows, `CURRENT-STATE.md`, the plan of record, the changelog, the session log, the record |
| `.191` | Stays on v7.7.2.1 (your decision D4): `wan_ping` has no CSV way back before R14 (#260). It is only read, for `proxy` |

The step is HIGH: the prompt carries the finished code, which the planning session compiled for the four builds and tested before dispatch. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), reviews A and C, then review B, then one Codex review, which the agent asks for through its check file (PLAN-078). Review A (Claude Opus 5.5, effort Medium) and review B (Gemini 4 Neon, effort High) run in the `agy` CLI on the planner LXC, from files that a script stages there (PLAN-076, PLAN-081, PLAN-086); review C runs in Muse. Every review runs outside the build host. The step closes issues #218 and #254.

Your decisions (2026-12-11 and 2026-12-12; the PR writes them into the decision log):
- `/history/<id>/<type>` serves v3. Where the old store and v3 hold the same time, the old store's point wins; the reader still serves a ring point where v3 has none. The import answers 409 until R14.
- A point that v3 cannot hold stops the migration; nothing is dropped. The hourly writer never changes a stored point. A point is never judged by its age.
- The hourly cycle feeds the main loop's watchdog before each device and each window of a device.
- Nothing is erased before its points are in v3: an old block that the old store's index no longer counts (left by a power cut, or dropped by the old store's boot, BUG-048) is converted and then erased.
- After the external audit (2026-12-12): a history partition whose start fails is no longer erased, and history stays off until you decide (`POST /api/delete-data` erases it on purpose); the rollback on `.173` starts the board once on v7.7.2.2 before its export, so that the points written after the migration come from v3.
- After the re-audit (2026-12-12), R11 narrowed (PLAN-089): the old store only; the rings stay (#258); a first pass reads the whole old store before anything is written; the hourly writer writes nothing while the migration waits or runs; nothing is erased or overwritten because of the clock (choice B; #259); the backup that `dev <IP> before` takes is the one copy for the way back; `.191` stays on v7.7.2.1 (#260); no external audit of the narrowed bundle (PLAN-091).
- The order of the boards: `.184`, `.173`, then `.189`. `.189` does not wait for `.184`'s 24-hour reading; that reading comes before the merge.
- The settings panel's old numbers go to R12. R11 used a fourth and a fifth producer session. Issue #248 stays open: its ring items moved to #258.
- The agent: Codex in its VS Code extension, GPT-6.2 Sol, reasoning effort Medium (a trial).

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | The coding agent on the build host: Codex in its VS Code extension, model GPT-6.2 Sol, reasoning effort Medium. The gate record names it too |
| The planning session | The session that wrote and checks the prompt |
| The setup file | `/root/Planning-Workflow/steps/R11/r11-setup.txt`: the file that starts the agent |
| The dispatch paragraph | The text that the planning session gives you in chat: the path of the setup file and its SHA-256 |
| The gate record | `/root/Planning-Workflow/steps/R11/r11-gate-record.md`: your first comment on the PR |
| The check file | `/root/v7722/v7.7.2.2-checks.sh`, which the setup file unpacks |
| The planner LXC | The machine that runs `agy` for reviews A and B, as the user `agyrev` |
| `<planner-LXC>` | The address of the planner LXC. It stays out of this repository |
| The transport script | `/root/Planning-Workflow/steps/R11/tools/review-transport.sh`: it sets the clone `~/review-b` on the planner LXC, writes the review's line, the PR's diff and the staged GitHub data into it, and fetches and checks a review's answer |
| `<backup folder>` | A folder of your choice on the build host for the backups of this step, for example `/root/backup-r11` |

## Before you start

All of this is on the build host. No step prints a secret. The lines that read or change a board need the boards and your login; the planning session could not run them and checked them against `AGENTS.md`, "Device Testing", and `python3 scripts/history_backup.py --help`.

1. Pull the planning repository, and check the setup file against the dispatch paragraph:

```bash
git -C /root/Planning-Workflow pull --ff-only
```

```bash
sha256sum /root/Planning-Workflow/steps/R11/r11-setup.txt
```

2. Back up the history of every board, and copy `<backup folder>` off the build host afterwards. The first three lines save the CSV export of `.189`, `.173` and `.184`; the last two save wan_ping of `.191`, which has no CSV export. Put your folder in place of `<backup folder>`:

```bash
cd /root/config/ESP32-GW-multi-sensor && mkdir -p <backup folder>
python3 scripts/history_backup.py export --host http://192.168.120.189 --output <backup folder>/history-189.csv
python3 scripts/history_backup.py export --host http://192.168.120.173 --output <backup folder>/history-173.csv
python3 scripts/history_backup.py export --host http://192.168.120.184 --output <backup folder>/history-184.csv
curl -s -o <backup folder>/wan_ping-ping_ms-191.csv http://192.168.120.191/api/v2/history/wan_ping/ping_ms
curl -s -o <backup folder>/wan_ping-success_pct-191.csv http://192.168.120.191/api/v2/history/wan_ping/success_pct
```

3. Give the two test boards real data, at least 25 hours before the dispatch: import `.189`'s export into `.173` and `.184`, which run v7.7.2.1. The import erases the history of the board first, its rings too; both are test boards. In 25 hours `.184` fills its four rings of 24 hours again and wraps them, and both boards save gaps and points of their own, so that the test boards migrate what `.189` holds: old segments from an import and full rings. What they still do not rehearse: `.173`'s longer rings are not full after a day, and `.189`'s own 45 days of clock history (a repeated time, a time out of order) exist only on `.189`; the agent's block `dev 192.168.120.189 before` checks `.189`'s own data before its upload. You did this on 2026-12-12. Each block below runs the import inside one Python process, which reads the login from `$ESP_USER` and `$ESP_PASS`, so that no command line holds it. Run it in `/root/config/ESP32-GW-multi-sensor`; the first block for `.173`, the second for `.184`:

```bash
python3 - http://192.168.120.173 <backup folder>/history-189.csv <<'EOF'
import os, runpy, sys
sys.argv = ["scripts/history_backup.py", "import", "--host", sys.argv[1], "--input", sys.argv[2], "--username", os.environ["ESP_USER"], "--password", os.environ["ESP_PASS"], "--yes"]
runpy.run_path("scripts/history_backup.py", run_name="__main__")
EOF
```

```bash
python3 - http://192.168.120.184 <backup folder>/history-189.csv <<'EOF'
import os, runpy, sys
sys.argv = ["scripts/history_backup.py", "import", "--host", sys.argv[1], "--input", sys.argv[2], "--username", os.environ["ESP_USER"], "--password", os.environ["ESP_PASS"], "--yes"]
runpy.run_path("scripts/history_backup.py", run_name="__main__")
EOF
```

   Expected from each: `Import complete: <n> segments, <n> accepted, <n> rejected`.

   Then wait until the next hour's minute 15, so that each board has saved once, and check both. Expected: `"version": "v7.7.2.1"` and a `"valid_segments"` above 1000 in the part `history`:

```bash
curl -s -u "$ESP_USER:$ESP_PASS" http://192.168.120.173/api/status/full | python3 -m json.tool | grep '"version"'
curl -s http://192.168.120.173/api/storage-stats | python3 -m json.tool | grep -m 1 '"valid_segments"'
curl -s -u "$ESP_USER:$ESP_PASS" http://192.168.120.184/api/status/full | python3 -m json.tool | grep '"version"'
curl -s http://192.168.120.184/api/storage-stats | python3 -m json.tool | grep -m 1 '"valid_segments"'
```

4. The compile gate on the build host (plan of record, R11; about 20 minutes). The first line unpacks the bundle exactly as step 0 of the setup file does; every line of its output must end in `OK`. The second line builds the prompt's code for the four boards in a copy of `main`. It changes nothing in the checkout and pushes nothing. The planning session ran both lines on a staged copy of the build host, with placeholder secrets:

```bash
sed -n '/^0) /,/^1) /p' /root/Planning-Workflow/steps/R11/r11-setup.txt | sed '1d;$d' > /root/r11-step0.sh && ( cd /root && bash -e /root/r11-step0.sh )
```

```bash
( cd /root/config/ESP32-GW-multi-sensor && git status --short && bash /root/v7722/v7.7.2.2-checks.sh gate )
```

   Expected: a last line that begins `gate PASS:`, with the four image sizes. The C6 image must stay under 90 % of its slot; the planning session measured 88.0 %. If it prints `⛔ CHECKPOINT FAILED`, do not dispatch: paste its output into the planning session.

5. The CI runs on `main` must be at most 7 days old on the day of dispatch (PLAN-034). ESP32 Gateway CI run 1198 and Browser Tests run 607 ran on `c7fc568` on 2026-12-11 and count until 2026-12-18. After that day, start both from the Actions tab on `main` first.

6. The link to the planner LXC and `agy`'s settings are those of R10 (`Docs/operator/R10-engine-switchover.md`, "Before you start", items 6 and 7). In each new shell in which you run the transport script (your own shell, not one of the agent's):

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

```bash
export REVIEW_SSH=agyrev@<planner-LXC>
ssh -i /root/.ssh/id_review_ed25519 -o IdentitiesOnly=yes -o BatchMode=yes "$REVIEW_SSH" 'id -un && git -C review-b rev-parse --short HEAD'
```

   Expected from the last line: `agyrev`, then a commit. These lines need your two hosts.

7. Note your plan usage now (the Codex usage page): the record's metric line asks for it.

## Steps

1. Paste the dispatch paragraph into a new agent session.
2. When the draft PR exists, post the gate record as your first comment:

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R11/r11-gate-record.md
```

3. Stay near the build host while the agent works on the boards (Task Group 5). It takes several hours, because the agent waits for the boards' hourly cycle twice:
   - `.184`: `dev before`, upload, `dev after` (it waits for the migration, at most 20 minutes).
   - `.173`: the same.
   - After the next hour's minute 12: `cycle` on both.
   - `.173` again, the way back: `rollback export` (it starts `.173` once with `POST /api/reboot` first: a planned restart), v7.7.2.1 from its tag, `rollback import`, `rollback check`, v7.7.2.2 again, `rollback after`.
   - Only then `.189`; after the next hour's minute 12: `cycle` on it, then `proxy` (`.191`, on v7.7.2.1, serves `.189`'s history).
   - 24 hours after `.184`'s migration: `c6day`.
4. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over. For `Waiting: the 24-hour reading of .184.` that is 24 hours after the line `dev 192.168.120.184 after`.
5. After the inline round and the agent's assessment: reviews A and C, side by side.

   Review A, with Claude Opus 5.5, effort Medium, in the `agy` CLI on the planner LXC:
   1. On the build host, run the first block below. It runs the block `reviewa <PR#>`, which checks the review file and the prompt at the head and screens the PR; then it sets the clone `~/review-b` on the planner LXC to the head and writes three files into it: the line of review A (`review-line.txt`), the PR's diff against `main` (`review-diff.patch`) and the staged GitHub data (`review-github.md`). If it prints `refused`, run no review A: paste the line into the planning session.
   2. On the planner LXC, as `agyrev`, inside `tmux` (`tmux attach -t review`, or `tmux new -s review`): run the second block. Type `/model` and choose Claude Opus 5.5 at effort Medium; go on only when the session shows it.
   3. Type the one line of the third block into the session. The session needs no web read: everything is in the clone. If it asks for one, you may allow GitHub's hosts for public data (`github.com`, `api.github.com`, `raw.githubusercontent.com`, `patch-diff.githubusercontent.com`) and nothing else. Allow one write: its answer, `review-a.md`, in the clone. Refuse every other write and every read outside the clone; commands are denied by the settings.
   4. When it has written its file, type `/context` and note its rows, then `/exit`, then run `agy usage` again.
   5. On the build host, run the fourth block. It fetches the answer as `/root/v7722/review-A-<PR#>.md` and checks it. If it stops on an at sign or a slash, correct that in the file on the build host and run the fifth block.
   6. Post the file with the sixth block.

```bash
bash /root/Planning-Workflow/steps/R11/tools/review-transport.sh send A <PR#>
```

```bash
cd ~/review-b && agy usage && agy
```

```text
Read the file review-line.txt in this folder and do what it says.
```

```bash
bash /root/Planning-Workflow/steps/R11/tools/review-transport.sh fetch A <PR#>
```

```bash
bash /root/Planning-Workflow/steps/R11/tools/review-transport.sh check A <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7722/review-A-<PR#>.md
```

   Review A's backup venue (PLAN-084): if `agy`'s allocation for Claude models is spent, or `agy` cannot run review A, run it in Claude Code under your separate subscription, in a new session outside the build host. Run the first block above first (if only the planner LXC is down, it stops after it has written the line; that is enough). Give the session the first line of `/root/v7722/reviewa-<PR#>/message.txt` and nothing else; it reads the PR on github.com at that commit. Save its answer on the build host as `/root/v7722/review-A-<PR#>.md`, run the fifth block above, and post with the sixth after `transport PASS`. Say in a PR comment which venue ran.

   Review C, in Muse, in a new session on a machine that is not the build host: paste the line below with the PR number in place of `<PR#>`. It returns one Markdown file and posts nothing. Save it on the build host as `/root/v7722/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/feature/v7.7.2.2-v3-migration/prompts/phase7/v7.7.2.2-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/v7722/v7.7.2.2-checks.sh screen /root/v7722/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7722/review-C-<PR#>.md
```

   When both are posted, paste the review line (below) to the agent.

6. Review B, after the agent's assessment of reviews A and C, with Gemini 4 Neon, effort High, in the `agy` CLI on the planner LXC. Nobody posts on the PR between its first and its last block.
   1. On the build host, run the first block below. It runs the block `reviewb <PR#>` and stages the three files, as for review A. If it prints `refused`, run no review B: paste the line into the planning session.
   2. On the planner LXC, as `agyrev`, inside `tmux`: run the second block. Type `/model` and check that the session shows Gemini 4 Neon at effort High; choose it there if it does not.
   3. Type the one line of the third block. Allow one write, `review-b.md`, in the clone; refuse every other write and every read outside the clone.
   4. When it has written its file, type `/context` and note its rows, then `/exit`, then run `agy usage` again.
   5. On the build host, run the fourth block. It fetches the answer as `/root/v7722/reviewb-<PR#>/answer.md` and runs the block `reviewb <PR#> answer`, which writes `/root/v7722/reviewb-<PR#>/comment.md`.
   6. Post `comment.md` with the fifth block. Then paste the review line to the agent.

```bash
bash /root/Planning-Workflow/steps/R11/tools/review-transport.sh send B <PR#>
```

```bash
cd ~/review-b && agy usage && agy --model gemini-4-neon-high
```

```text
Read the file review-line.txt in this folder and do what it says.
```

```bash
bash /root/Planning-Workflow/steps/R11/tools/review-transport.sh fetch B <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7722/reviewb-<PR#>/comment.md
```

   If `agy` or the link cannot run for review B, the venue of PLAN-047 applies, and you say so in a comment: Gemini 4 Neon, effort High, in the Antigravity app, in a new session outside the build host, with the first line of `/root/v7722/reviewb-<PR#>/message.txt`. Save the answer by hand as `/root/v7722/reviewb-<PR#>/answer.md` and run `bash /root/v7722/v7.7.2.2-checks.sh reviewb <PR#> answer` before you post.

7. The Codex request (PLAN-078): you post nothing. After its assessment of review B the agent runs the block `codexask`, which posts the one request, then the block `codex`. Codex reacts with 👀 and posts its review in a few minutes. If the agent stops with a line of `codexask` that says the request "may be on the PR or not", open the PR in the browser, look for a comment of your account that holds only the request, and tell the planning session what you see. Never post the request by hand.
8. After the Codex round and after `c6day`, the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge. Note your plan usage again.

Steps 2 and 5 to 7 need the build host, the planner LXC, the PR or your logins. The planning session checked the `gh` lines against the GitHub CLI manual and the check file, and ran the transport script against stand-ins for `ssh` and `gh`; it could not run `agy`, whose lines are those of R10's and R15's pages.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR.
- Every check on the PR is green.
- The Codex request is on the PR once, and the Round Summary has the row `Codex` with the commit that Codex reviewed.
- No review and no comment holds a login.
- The PR body shows, for each of the three boards, a line that begins `dev <IP> after:` with `migration done`, and a line that begins `cycle <IP>:` followed by `cycle PASS`; for `.173` a line that begins `rollback PASS:`; `proxy PASS`; and the line of `c6day` for `.184`, taken 24 hours after its migration. The word `firmware` in these lines names the firmware inputs of the agent's checkout when the block ran; what a board runs cannot be read over HTTP. The order of the uploads shows in the lines' times, which the agent's block `D` checks: `.184`, `.173`, the rollback, `.189`.
- `fleet` shows `.191` on v7.7.2.1 and the three others on v7.7.2.2.
- Open the dashboard of `.189`: the charts show the history of before the upload.

## After the merge

1. Update the checkout, tag `v7.7.2.2` on the merge commit, and check that #218 and #254 closed. Issue #248 stays open: its ring items moved to #258 (R12 and R17):

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

2. Tell the planning session that the PR is merged, with the time, your plan usage of each sitting and any stop on an allowance. Next is R12.
3. Keep `<backup folder>` until R14 has shipped the export and the import on v3.

## If the migration does not finish

The agent stops when `dev <IP> after` shows the state `failed`, or when 20 minutes pass. In that state what is not converted yet is still in the old blocks, and the export `/history/...` serves again as soon as no run is active. The board tries again every hour by itself.

- After 20 minutes with the state still `running`, the board is only slow: it goes on by itself. When `/api/storage-stats` shows `done`, tell the agent to run the block again; if the block still refuses because its 20 minutes are over, remove the file that its line names (`/root/v7722/dev-<IP>/wait.txt`) and let the agent run it once more.
- The state `failed` with `invalid`, `dropped` or `occupied` above 0 means that the first pass refused the run before it wrote or erased anything: `invalid`, a point that the new store does not take (a time before 2024 or far ahead), which is not in an export taken in this state; `dropped`, a point without a place in the new store (a 25th time in a 6-hour block); `occupied`, a block of another time under the same key. With `no_room` above 0 the partition had no room for one old segment: nothing was written for it. While the migration is open, the board writes new points to v3 only while at least 1,272 entries are free, and erases nothing for room; RAM holds the last 24 hours. On `.173` (1,228 free before its upload) that means no write at all. Resolve it within 24 hours, and at once when a device of `persist_v3` shows the result `nvs_low`.
- The newest copy of a board's history of before its upload is on the build host, in `/root/v7722/dev-<IP>/`: `backup.csv`, which `scripts/history_backup.py import` takes, and one file for each series.

- Paste the agent's comment into the planning session, with the counters of its line (`invalid`, `dropped`, `occupied`, `no_room`).
- Do not flash another board.
- If the planning session asks for it, save the board's history again with the export line of "Before you start", item 2.

### The way out of `failed`, back to v7.7.2.1

Only if you and the planning session decide to take the board back. It works for `.184`, `.173` and `.189`. The one copy for the way back is `/root/v7722/dev-<IP>/backup.csv`, which `dev <IP> before` took right before the upload and checked against the board's own series (PLAN-089 (e)). Nothing is merged into it.

1. While the board still runs v7.7.2.2, save its export in the failed state beside it, in `/root/config/ESP32-GW-multi-sensor`, for the planning session to read; it is never imported:

```bash
python3 scripts/history_backup.py export --host http://<IP> --output <backup folder>/failed-<IP>.csv
```

2. Upload v7.7.2.1 from a worktree of its tag, as item 5.4 of the prompt does for `.173`, with the board's own preparation: for `.184`, `cp config/gateway-sat-c6-4m-184.json.bak config/gateway.json` and `python3 scripts/render_sensor_config.py --write`, YAML `firmware/esp32-c6-supermini-4m-gw.yaml`; for `.173`, the same with `gateway-sat-s3-4m-173.json.bak`, YAML `firmware/esp32-s3-supermini-4m-gw.yaml`; for `.189`, `bash scripts/provision.sh satellite` only, YAML `firmware/esp32-c3-multi-sensor.yaml`. Wait 120 seconds. Afterwards: `git worktree remove --force <the worktree>`.
3. Import the backup, in one process with the login from the environment, which reads the board's version right before and sends nothing unless it is v7.7.2.1:

```bash
python3 - <IP> /root/v7722/dev-<IP>/backup.csv <<'EOF'
import base64, json, os, runpy, sys, urllib.request
ip, path = sys.argv[1], sys.argv[2]
req = urllib.request.Request("http://%s/api/status/full" % ip)
req.add_header("Authorization", "Basic " + base64.b64encode(("%s:%s" % (os.environ["ESP_USER"], os.environ["ESP_PASS"])).encode()).decode())
v = json.load(urllib.request.urlopen(req, timeout=15)).get("version")
if v != "v7.7.2.1":
    sys.exit("STOP: %s reports %s, not v7.7.2.1: no import was sent" % (ip, v))
sys.argv = ["scripts/history_backup.py", "import", "--host", "http://" + ip, "--input", path, "--username=" + os.environ["ESP_USER"], "--password=" + os.environ["ESP_PASS"], "--yes"]
runpy.run_path("scripts/history_backup.py", run_name="__main__")
EOF
```

   Expected: `Import complete: ...`. The losses of the next section apply, and two more: the points that the board wrote between its upload and the failure are not in the backup (they are in `failed-<IP>.csv`, which the planning session can read); and the points of office, first_floor and outside that only a ring held, where the old store has a gap (#254, item 2), older than the day that v7.7.2.1 keeps in RAM: `backup.csv` comes from `/history` of v7.7.2.1, which serves the old store and RAM only.

### If the history partition does not start

v7.7.2.2 no longer erases a history partition whose start fails (it answers no history, and `persist_v3` shows nothing). This is not a failed migration: the export does not work then, so the way out above does not either. Do not go back to v7.7.2.1 first: v7.7.2.1 erases the history at boot on the same fault. Keep the copies off the build host, paste the board's `/api/storage-stats` into the planning session, and decide with it. Erasing on purpose, `POST /api/delete-data` with the login, loses the board's history; the backup of `dev <IP> before` then brings back what the way back brings back.

## What the way back loses

The way back is v7.7.2.1 and `scripts/history_backup.py import` of an export of v7.7.2.2, by its multi-sensor route (one file of every sensor, which erases the board's history first). It brings back the six series of office, first_floor and outside. By design it loses:

- `wan_ping`: it has no CSV export before R14 (`.191` stays on v7.7.2.1 for this reason; #260). On v7.7.2.1 a board keeps the v3 keys of v7.7.2.2, which take room, until `POST /api/delete-data` erases its history.
- Every hour beyond the newest 1,080 that hold points (45 days of hours with points; v3 may hold more).
- The points without a value (gaps), a fifth point of an hour and series, a temperature of -50 or below or of 80 or above, a humidity outside 0 to 100.
- A file of one sensor goes by the single-sensor route (`/api/import/begin/single/...`), which does not erase first and is not the way back: always import the file of every sensor.

## If a board does not start

If a board does not answer 300 s after its upload, or starts again and again, the agent stops. Flash v7.7.2.1 over USB as `Docs/operator/R8-restore-budget.md`, "If a board does not start", shows, in a worktree `/root/recovery` of the tag `v7.7.2.1` (never in the agent's checkout), with `v7.7.2.1` in place of `v7.7.1.3`. These lines need the build host, the board and its port. What v7.7.2.1 then shows depends on how far the migration came: the blocks that were not converted are still there and v7.7.2.1 reads them; the converted part is in v3, which v7.7.2.1 does not read. So do not import anything yet: paste the boot log or the agent's comment into the planning session first. The agent's block `dev <IP> before` saved the board's history right before the upload, in `/root/v7722/dev-<IP>/backup.csv`; your backup of "Before you start", item 2, is the older copy.

## If something goes wrong

| What you see | What you do |
|---|---|
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. |
| `insert`, `A` or `B` stops | A code piece is not in its file as the prompt gives it. The agent repairs its own edit once; then it stops. Paste its comment into the planning session. |
| `host` stops | The code does not pass its test. The agent stops. Paste its comment into the planning session. |
| `image c6` stops above 90 % | The step stops for `.184`. Send the agent's line to the planning session (PLAN-051). |
| `dev <IP> before` stops | The board holds a point that the migration would not take, it has fewer than 1,200 free entries, its export cannot be read, or its backup is not a copy of its series (`bkchk`). Nothing was uploaded. Paste the line into the planning session; you decide together. |
| `dev <IP> after` stops | See "If the migration does not finish", or the line names a point that differs. An older point that is new can be a point of a ring that v7.7.2.1 did not show after its clock went back. Do not flash another board. Paste the line into the planning session. |
| `dev <IP> before` of `.189` says that a line of a test board is missing | The agent tried the production board too early. Nothing was uploaded. Tell it to finish items 5.1 to 5.4 first. |
| `cycle <IP>` stops | A device has not written yet (`pending`, `busy`, `unchanged`, `empty`): the agent runs it again after the next hour's minute 12. Otherwise the first hourly cycle did not run cleanly, took 4.5 s or more, changed a point that the migration had moved, or the board started again: paste the line into the planning session. |
| `rollback` stops | The planned restart did not come back, no point newer than the migration and older than the restart showed after it, the export is not a copy of the board's series, v7.7.2.1 showed a point of the time of v7.7.2.2 before the import (it shows the rings' older points until the import erases them: that is expected), or the way back did not give the same history on `.173`. `.189` is not flashed. Paste the line into the planning session. |
| `c6day` stops below 1,024 B | `.184`'s free memory fell. Do not merge. You decide with the planning session (PLAN-067). |
| `reviewa` or `reviewb` prints `refused` | Run no review on this data. Paste the line into the planning session; it names the place, never the value. |
| The transport script prints `TRANSPORT STOP` | Do what its line says; post nothing. If it names more files in `~/review-b`, tell the planning session. |
| `agy` asks to run a command or to write a second file | Refuse. A review only reads, and writes its one answer. |
| Codex does not review within 30 minutes of the request | Paste the agent's last `codex WAIT` line into the planning session. Do not post a request. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| The agent asks for a login | Do not type it into the agent. The login reaches the agent through `BASH_ENV`, as in R18a. |

```mermaid
flowchart TD
    A["You: backups; .189's history into .173 and .184; the compile gate"] --> B["You: paste the dispatch paragraph"]
    B --> C["Agent: draft PR. You: post the gate record"]
    C --> D["Agent: the code pieces, host test, C3 compile"]
    D --> E["Agent: .184 and .173: dev before, upload, dev after; next hour: cycle"]
    E --> F["Agent: the way back on .173: rollback export, v7.7.2.1, import, check, v7.7.2.2, rollback after"]
    F --> G{"Did the agent stop?"}
    G -- "yes" --> H["You: send its comment to the planning session; no further board"]
    G -- "no" --> I["Agent: .189; next hour: cycle, proxy (.191 stays on v7.7.2.1)"]
    I --> J["Agent: documents, inline round. You: paste its resume lines"]
    J --> K["You: review A in agy and review C in Muse; the review line"]
    K --> L["You: review B in agy; post its checked answer; the review line"]
    L --> M["Agent: codexask, codex; 24 hours after .184's migration: c6day; body final"]
    M --> N["You: the checks before the merge; merge, tag, update the checkout"]
```
