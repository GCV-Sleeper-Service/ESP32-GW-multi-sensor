# R8: v7.7.1.4, per-device boot restore and retention budget

_**For .189 and .191 `AGENTS.md`, "Device Testing", counts now, and not this page.** It is the record of a finished step._

_Operator guide: one page for one step. Written 2026-11-27 and 2026-11-28, amended to 2026-12-02, by the planning session for R8 (PLAN-044, PLAN-049)._

## What this step does

Since v7.7.1.3 the boards save each device's last hour twice: in the old format and in the new per-device format. From this step on they also read the new format at boot. For office, first_floor and outside the old format still fills the charts; the new reading is compared with it, point by point, and changes nothing on the screen. For wan_ping, which the old format never kept, the new reading fills the chart: its history now survives a restart. Each board also works out how many hours it can keep per device (the "budget"), and shows it in `/api/storage-stats` (the restore of each device with `?restore=1`, which the agent never asks of .170).

| Change | What it gives you |
|---|---|
| `firmware/core/nvs-persistence.h` | The budget, the ring size, the boot restore and their tests |
| `firmware/core/web-handler.h` | `/api/storage-stats` shows the budget and the restore of each device |
| `firmware/core/registration.h` | The restore runs at boot, right after the old one |
| Version files and generated files | v7.7.1.4 everywhere |
| `CURRENT-STATE.md`, plan of record, changelog, architecture notes, session log, record | The documents of the step |
| The texts of PLAN-049: this page, the review file, the audit file, the handoff, the assumption audit, the process guide, the plan of record, the decision log and `AGENTS.md` | Your decisions of 2026-11-27 to 2026-12-02 |

The step is HIGH: the code runs at boot, and every line of it is in the prompt. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), reviews A and C, then review B in Google Antigravity with Gemini 4 Neon. Every review runs outside the build host (PLAN-049). It closes issue #216.

Your decisions (PLAN-049):
- The C3 and the WROOM keep 24 hours per device: every saved hour costs NVS memory, and .170 has only about 800 B above its floor. The S3 boards with PSRAM keep more: .173 about 5 days (119 hours) for each sensor and 2 days (51 hours) for wan_ping; .191 15 days (360 hours) for wan_ping.
- The step stops if the WROOM's `min_free_heap` is below 1,024 B at any reading, before or after its upload, and at 24 hours.
- No text on the PR names a bot with an at sign: that can start a bot task that pushes to the branch, as on PR #247.
- No Codex security review in this step. Codex's automatic review stays on.
- The agent restarts .191 once, after its first hourly save, so that its restore can be seen.
- 2026-11-28: the agent never asks .170 for the restore report (it needs about 5.8 KB of heap for a moment); on .170 it checks wan_ping's and office's charts instead.
- 2026-11-28: a device's newest saved time never goes back: after the clock goes back, the device's new-format saves wait until the clock passes it.
- 2026-11-28: for office, first_floor and outside every compared point must match the old format, time and value.
- PLAN-049 also records decisions that do not change this step's run: the C6 .184 build waits (2), review B moves to `agy -p` after R8 (7), and R6's session count (10).

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | The coding agent on the LXC, with the harness and the model that the gate record names |
| The planning session | The session that wrote and checks the prompt |
| The setup file | `/root/Planning-Workflow/steps/R8/r8-setup.txt`: the file that starts the agent |
| The dispatch paragraph | The text that the planning session gives you in chat: the path of the setup file and its SHA-256 |
| The gate record | `/root/Planning-Workflow/steps/R8/r8-gate-record.md`: the record of the checks that the planning session ran on the prompt; your first comment on the PR |
| The review line | The one line that you paste to the agent after each external review |
| A persist cycle | The hourly save at minute 10 |
| Ring | The hours of history that a board keeps for one device in the new format |

## Before you start

- [ ] The gate record says READY: GPT Astra's re-audits of the changed parts are done and reconciled, the last one after internal round 6, with no HIGH or CRITICAL finding that you confirmed (PLAN-049, decisions 14, 17, 18 and 19).
- [ ] R7 is done: the agent ran the compile gate (`bash /root/v7714/v7.7.1.4-checks.sh gate`) and it printed `gate PASS`; the output is a comment on issue #216. The plan of record, R7, has the instruction.
- [ ] R7's backups of the history of .173, .189, .170 and .191 are copied off the build host.
- [ ] You ran `fleet` today: .173, .189 and .170 report v7.7.1.3, .191 reports v7.7.1.1. You pasted the output into the planning session.
- [ ] A USB cable and the serial port of .173, .189, .170 and .191 are ready, for "If a board does not start" below.
- [ ] No other agent session works in the checkout.
- [ ] The agent's own commands can reach GitHub and the boards, write to `/root/v7714` and to the checkout's `.git`, and see the login variables (through `BASH_ENV`, PLAN-046). Pull the planning repository first (step 1 below). Then open a separate agent session on the LXC, paste the one line below, ask the agent to run it and show the whole output, then close that session. It needs the build host.

```text
Run this one command exactly as written and show me its whole output: bash /root/Planning-Workflow/steps/R8/agent-check.sh
```

Expected, line by line: `1 GitHub:` with the commit of `main` that the gate record names; `2 gh is logged in`; `3 ESP_USER is set`; `4 ESP_PASS is set`; `5 board .173 answers HTTP 200`; `6 /root/v7714 is writable`; `7 the checkout's .git is writable`; `8 Version: 2026.4.1`; `9 g++:` with a path, not `MISSING`; line 10 the agent's shell; `11 BASH_ENV is /root/esp-login.sh; /root/esp-login.sh readable`; line 12 `readable` and the two keys counted `1`; line 13 the `PATH`; `14 board .173 /api/status/full with the login answers HTTP 200, version v7.7.1.3`; `15 board .191 answers HTTP 200`; `16 host clock: boot_id readable, CLOCK_BOOTTIME works` (with `NOT readable` or `MISSING` the same-boot checks fall back to the wall clock: do not dispatch, as for the other lines below). Lines 5, 14 and 15 go to the boards directly, never through a proxy, and line 14 reads the login inside its one process. `NOT set`, `NOT writable`, `MISSING`, `HTTP 000`, `HTTP 401`, an error, or an approval request for a line means that the agent's settings block it: do not dispatch; paste the whole output into the planning session.
- [ ] The check below prints what is expected. It needs the build host.

```bash
cd /root/config/ESP32-GW-multi-sensor && git status --short && git fetch origin && git rev-parse --short HEAD && git rev-parse --short origin/main
gh auth status >/dev/null 2>&1 && echo "gh is logged in" || echo "gh is NOT logged in"
[ -n "$ESP_USER" ] && [ -n "$ESP_PASS" ] && echo "login variables are set" || echo "login variables are NOT set"
esphome version
```

Expected: no file is listed; the same commit twice, the one the gate record names; `gh is logged in`; `login variables are set`; `Version: 2026.4.1`. If the output differs, do not start the agent. Paste the output into the planning session.

## Steps

1. Pull your clone of the planning repository: `git -C /root/Planning-Workflow pull --ff-only`. It must end at the commit that the planning session named in chat, or a later one.
2. Open a new session of the agent in VS Code. Paste the dispatch paragraph.
3. Wait for the address of the draft PR. Post the gate record as your first comment, from its file: `gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R8/r8-gate-record.md`. A bot may post before you; that is fine.
4. Wait for the agent. It works through the checks, runs the host test, compiles, and flashes .173 first. Right after each upload it reads the restore with the block `restore`; after the next hourly save it checks the writes with the block `v2`. Then it flashes .189 and .170, then .191, which it restarts once after its first hourly save. If a checkpoint fails on the agent's own edit, it posts the failure line, repairs its edit once and runs the check again; let it. If it posts the full `⛔ CHECKPOINT FAILED` comment and stops, paste that comment into the planning session. Do not tell the agent to make the check pass.
5. The agent marks the PR ready and runs the inline round. It waits with the check `inline` for Copilot and Gemini, up to 30 minutes, then posts its assessment.
6. Start reviews A and C, side by side, each in a new session on a machine that is not the build host (PLAN-049): review A in Claude, review C in Muse. Give each its line below, with the PR number in place of `<PR#>`. Each returns one Markdown file and posts nothing (PLAN-049, decision 6). Copy each file to the build host as `/root/v7714/review-A-<PR#>.md` or `/root/v7714/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one (PLAN-049, decision 3), and post it there, unchanged otherwise, as one comment with the block below; it begins `## Review A` or `## Review C`. Paste the review line to the agent and wait for its assessment.

```text
Review A of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/feature/v7.7.1.4-restore-budget/prompts/phase7/v7.7.1.4-review.md: its common part, its checks of this step and part A, and follow them exactly. You are review A. Return your review as one Markdown file; post nothing on the pull request.
```

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/feature/v7.7.1.4-restore-budget/prompts/phase7/v7.7.1.4-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7714/review-A-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7714/review-C-<PR#>.md
```

7. At least 24 hours after the agent flashed .170 (the session log has the time), paste this line to the agent: `Run the block wroom24 now.` It reads .170 and .189 again (`wroom24`, then `v2 <IP> later` for each) and ends the round.
8. Review B, in Google Antigravity with Gemini 4 Neon, on a machine that is not the build host:
   1. On the build host, run the first block below with the PR number. It checks that the review file and the agent prompt at the head of the PR are their supplied texts, that the PR holds no login and no key, and prints the line for review B, with the head commit; the line is also in `/root/v7714/reviewb-<PR#>/message.txt`. If it prints `refused`, run no review B, not on the runner either: paste the line into the planning session; it names the place, never the value.
   2. Right after the block, on the other machine, start a new Antigravity session with Gemini 4 Neon, effort High, in an environment that holds only the product repository `GCV-Sleeper-Service/ESP32-GW-multi-sensor`. Post nothing on the PR until step 4. Never give it the planning repository, the fleet file or a login, and keep telemetry off (PLAN-047). Paste the line. It returns one Markdown file.
   3. Copy that file to the build host as `/root/v7714/reviewb-<PR#>/answer.md`. Run the second block below. It checks the file's heading and table, screens it for a login or a key, checks that it fits one GitHub comment, and writes `comment.md`: a line that starts with `/` gets a mark, and each `@` becomes `(at)`. If it says that a field of the table is missing, ask the same session for its file with that table. If it names another head, give the line to a new session.
   4. Post `comment.md`, unchanged, as one comment with the third block below, on the build host. Check on GitHub that the comment is there and begins `## Review B`.
   5. If Antigravity cannot run it, give the same line to Gemini 4 Neon in another surface of your Google AI Pro subscription, with the same rule: the public product repository only. Then go on with step 3. The review runner cannot take this PR: its input is larger than the runner's limit.
   6. Paste the review line to the agent and wait for its assessment. A warranted finding against the firmware goes to the planning session: the code is fixed text, and only a corrected prompt changes it.

```bash
bash /root/v7714/v7.7.1.4-checks.sh reviewb <PR#>
```

```bash
bash /root/v7714/v7.7.1.4-checks.sh reviewb <PR#> answer
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7714/reviewb-<PR#>/comment.md
```

   The blocks need the build host, `gh` and the PR. The planning session ran them on 2026-11-27 against a stand-in PR built from its rehearsal branch, through a stub of `gh`.
9. The agent ends its last round with the block `body <PR#> final` and posts its last line (PLAN-046). Do the checks of "Before you merge". Merge the PR.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- [ ] The agent's last comment ends with `body final PASS at <commit>`, and the commit is the head of the PR: the second block below prints the head. If a commit came after it, run the first block yourself and see `body final PASS at <commit>` with the head as its last line. Both need the build host and your GitHub login.

```bash
bash /root/v7714/v7.7.1.4-checks.sh body <PR#> final
```

```bash
gh pr view <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --json headRefOid --jq .headRefOid
```

- [ ] It also checks that every GitHub check on the last commit ended in `success`, that each review row of the Round Summary has its posted review, that every criterion is there and ticked, that no text on the PR names a bot with an at sign, and that the body ends with `Fixes #216`.
- [ ] The PR body shows `dev 192.168.120.173: version v7.7.1.4`, the same for .189, .170 and .191, a `restore PASS` for each board (two for .191, before and after `reboot PASS`; on .173 and .189 with `… of … match` for office, first_floor and outside, the two numbers equal), a `v2 PASS` for each board, and the three PASS lines of the 24-hour readings.
- [ ] Reviews A, C and B begin with their table (PLAN-047).
- [ ] No review and no comment holds a login.

If `body final` fails, paste its output to the agent with this line: `Please fix the PR body as the check says, then run the block body again and post its last line.`

## After the merge

```bash
cd /root/config/ESP32-GW-multi-sensor && git checkout main && git pull
git tag -a v7.7.1.4 -m "v7.7.1.4: per-device boot restore and retention budget" && git push origin v7.7.1.4
```

The block needs the build host and your GitHub login; the planning session cannot run it and checked it against the git manual. Then check on GitHub that issue #216 is closed. For a few days, watch .170 with `fleet`: its `min_free_heap` should stay at 1,024 B or more. After a day, `/api/storage-stats` of .173 shows its rings growing past 24 (`valid_segments` above 24). The planning session checks `main` at its next restart check and produces the bundle of v7.7.1.5.

## Bookkeeping

The tag `v7.7.1.4` and the closing of #216 (by the line `Fixes #216`) are the only bookkeeping.

## If a board does not start

If a board does not answer 120 s after its upload, or starts again and again, the agent stops. Then flash the version that the board ran before, over USB. The history partition stays: the image starts at address 0x0 and ends with the app, before the history partition. It writes 0xFF over the system NVS, `otadata` and `phy_init` (0x9000 to 0x10000 on the C3, checked on a C3 factory image on 2026-11-28): the board starts the app in `ota_0` with the system settings of a new board; its sensors and history come back. On 2026-11-24 the USB flash of .173 needed `--before usb-reset` (its USB is the chip's own port); the C3 has the same kind of port. These lines need the build host, the board and its port in place of `<TTY>`; the planning session ran the first two and the compile lines on 2026-11-27:

```bash
cd /root/config/ESP32-GW-multi-sensor && git fetch --tags origin && git worktree add /root/recovery v7.7.1.3
cd /root/recovery && cp /root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml firmware/secrets.yaml && ln -s /root/config/ESP32-GW-multi-sensor/node_modules node_modules
```

For .191, use `v7.7.1.1` in place of `v7.7.1.3` in the first line. Then, in `/root/recovery`, the lines of the board:

| Board | Build | Flash |
|---|---|---|
| .189 | `bash scripts/provision.sh satellite && esphome compile firmware/esp32-c3-multi-sensor.yaml` | `esptool --chip esp32c3 --port <TTY> --before usb-reset write-flash 0x0 firmware/.esphome/build/esp32-c3-multi/.pioenvs/esp32-c3-multi/firmware.factory.bin` |
| .170 | `bash scripts/provision.sh wroom && esphome compile firmware/esp32-wroom-32d-gw.yaml` | `esptool --chip esp32 --port <TTY> write-flash 0x0 firmware/.esphome/build/sat-esp32-4m-170/.pioenvs/sat-esp32-4m-170/firmware.factory.bin` |
| .173 | `cp config/gateway-sat-s3-4m-173.json.bak config/gateway.json && python3 scripts/render_sensor_config.py --write && esphome compile firmware/esp32-s3-supermini-4m-gw.yaml` | `esptool --chip esp32s3 --port <TTY> --before usb-reset write-flash 0x0 firmware/.esphome/build/sat-s3-4m-173/.pioenvs/sat-s3-4m-173/firmware.factory.bin` |
| .191 | `bash scripts/provision.sh aggregator && esphome compile firmware/esp32-s3-devkitc1-n16r8-gw.yaml` | `esptool --chip esp32s3 --port <TTY> write-flash 0x0 firmware/.esphome/build/agg-s3-16m-1/.pioenvs/agg-s3-16m-1/firmware.factory.bin` |

Then `cd /root && git -C /root/config/ESP32-GW-multi-sensor worktree remove --force /root/recovery`. Paste the boot log or the agent's comment into the planning session; do not merge. If a board comes back with empty history, import its R7 backup with `scripts/history_backup.py import`; the login comes from your environment.

A board that went back to v7.7.1.3 (or v7.7.1.1 on .191) after v7.7.1.4 ran on it gets v7.7.1.4 again only from a new bundle, never by a new upload of this one. The older firmware writes into the rings that v7.7.1.4 marked, and this version can then refuse a good segment or take a stale one (GPT Astra's third re-audit, H1 and H2). The bundle that installs v7.7.1.4 again first handles those rings (issue #248, item A1). The same holds for .170 after a rollback by OTA.

## If something goes wrong

| What you see | What you do |
|---|---|
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. |
| `restore` stops: a device is not `compared`, `filled` or `empty`, or refused a segment | The agent stops. Paste its comment into the planning session; do not merge. |
| `restore` stops: `restore_newest` differs from `old_newest`, or a compared point does not match (`x of y match` with two different numbers) | The new copy and the old one disagree. The agent stops. Paste its comment into the planning session. Say whether the board's clock went back by 30 minutes or more in the day before the reading: after such a step the two engines keep different points of the repeated times, and a run of the block other than the one right after an upload over a history that v7.7.1.3 wrote can then stop a healthy board, and after a repeat upload of v7.7.1.4 even that run can (internal rounds 6 and 7; GPT Astra's third re-audit, M2). A match of every compared point shows that those ring points are in RAM, not that the two copies are equal (issue #248). |
| `restore` stops: no point of wan_ping older than the boot, in `ping_ms` or in `success_pct` | The restore did not reach the chart. The agent stops. Paste its comment into the planning session. |
| `restore` or `dev` cannot read the board 120 s after an upload | The board may not start. See "If a board does not start". |
| `v2 WAIT` | No hourly save with a new point has run since the boot. The agent waits until minute 10 of the next hour and runs it again. A WAIT is never a pass. |
| `v2` stops on `missing`, `collision`, `error` or `nvs_low` | The agent stops. Paste its comment into the planning session; do not merge. An `error` can mean that the boot restore could not read that device's ring: its writes wait for the next restart (GPT Astra's third re-audit, H5). |
| `v2` stops: a device keeps a saved time more than 300 s after the reading and dedups | The board's clock went back; its new-format saves wait until the clock passes that time (PLAN-049, decision 12). The agent stops. Paste its comment into the planning session. |
| `reboot` stops: .191 does not start again within 180 s | See "If a board does not start". |
| `c3heap` fails: more than 2,048 B below the reading before the upload | The agent stops. Paste its comment into the planning session; do not merge. |
| `min_free_heap of .170 is ... below the floor of 1,024 B` | The agent stops. Paste its comment into the planning session; do not merge. The planning session proposes whether to roll .170 back to v7.7.1.3 by OTA; after that, .170 gets v7.7.1.4 again only from a new bundle ("If a board does not start", last paragraph). |
| `wroom24` says the board rebooted after the upload | The agent stops. Paste its line into the planning session. |
| `wroom24 WAIT` | 24 hours have not passed. The agent waits and runs it again; if it has stopped, paste `Run the block wroom24 now.` again later. |
| `body` says that a text holds an at-mention of a bot | Edit or delete that comment on GitHub if it is not the agent's; the agent fixes its own text. A bot's own post does not count. |
| `reviewb` prints `refused` | Run no review B on this data. Paste the line into the planning session; it names the place, never the value. |
| An image is above 95 % of its OTA slot | The agent stops. Paste its comment into the planning session (PLAN-047). |
| An upload ends with a timeout | Paste the agent's comment into the planning session. Do not flash by hand. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| The agent asks for a login | Do not type it into the agent. The login reaches the agent through `BASH_ENV` from `firmware/secrets.yaml`. |
| A bot pushes a commit to the branch | Tell the agent to stop. Paste the commit into the planning session; it advises a revert (as for PR #247). |

```mermaid
flowchart TD
    A["You: R7 gate PASS and backups; pull the planning repository; paste the dispatch paragraph"] --> B["Agent: draft PR. You: post the gate record from its file"]
    B --> C["Agent: checks, host test, compile; .173 first: upload, restore, v2 after a save"]
    C --> D["Agent: .189 and .170: upload, restore, v2; then .191: upload, restore, v2, reboot, restore"]
    D --> E{"Did the agent stop?"}
    E -- "yes" --> F["You: send its comment to the planning session"]
    F --> C
    E -- "no" --> G["Agent: inline round, assessment"]
    G --> H["You: reviews A and C, outside the build host; the review line"]
    H --> I["You, 24 h after the WROOM flash: Run the block wroom24 now."]
    I --> J["You: block reviewb; review B in Antigravity on another machine; check and post its answer; the review line"]
    J --> K["Agent: last round, body final"]
    K --> L["You: merge, tag, update the checkout"]
```
