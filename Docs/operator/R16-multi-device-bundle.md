# R16: v7.7.3.2, the multi-device bundle

_**This page is the record of a finished step. Nobody acts on a board by it:** `AGENTS.md`, "Device Testing", counts now._

_Operator guide: one page for one step. Written 2026-12-18 by the planning session, in R16's first producer session (PLAN-114 to PLAN-121)._

## What this step does

Today you can back up a board with `scripts/history_backup.py export` and put it back with `import`, but the import stops at the first problem and does not tell you what it wrote in total. This step makes a whole-board restore from one file safe to run and easy to read. It also fixes seven bugs found after v7.7.3.1, and puts v7.7.3.2 on all four boards of the plan.

```mermaid
flowchart LR
  I[Four images built and checked] --> A[".184: upload, tests, first hourly save"]
  A --> B[".173: upload, tests, delete and restore of two devices, first hourly save"]
  B --> G1{{"Wait: saved of .184 and .173"}}
  G1 --> C[".191: upload, tests, first hourly save"]
  C --> L1["You: two minutes on .191's dashboard"]
  L1 --> G2{{"Wait: saved of .191 and your line for .191"}}
  G2 --> D[".189: upload, tests, first hourly save"]
  D --> P[".191's proxy of .189; you: two minutes on .189's live view"]
  P --> R1[Reviews A and C] --> R2[Review B] --> R3[The one Codex review] --> M[You merge and tag v7.7.3.2]
```

| Change | What it gives you |
|---|---|
| `scripts/history_backup.py import` | One run puts back every device and metric of one file, one session at a time. A begin that the board refuses with 409 `History store busy` is sent again after 30 s, at most 3 times; one refused with 409 `Import in progress` (another import still open) again every 10 s, at most 7 times. Before its last line it prints the totals of every session. Points the board would not write (`invalid`, `span`, `full`) give a WARNING, and the run still says PASS; a full history partition (`room`) stops the run. A rerun of the same file resumes: points already on the board are kept, not written twice |
| `check` and `import` | They warn of points more than 900 s ahead of this computer's clock before they send anything. They send no value with a `+` sign |
| The import on the board | A point more than 900 s ahead of the board's own clock is counted `invalid` and not written (PLAN-114). Before, such a point was written up to a day ahead |
| The dashboard's Import | Retries and stops as the script does and shows the totals. Before the import it tells you how many points it dropped and why, and how many lie more than 900 s ahead of your browser's clock. It refuses a file above 32 MB unread: use the script for those. While it runs, every Delete button is off |
| The dashboard's Delete | A delete that worked but whose history could not be reloaded now says so, instead of `Delete failed` |
| The button "Backup (all devices)" | Writes one file of every device and metric in the script's long format, `device,metric,epoch,value`, the same bytes as `scripts/history_backup.py export`. The old "Export All" stays; it rounds to one decimal, so it is not a backup |
| Patch 7 (#276) | A browser tab that stops reading the live view can no longer make the board write freed memory: the board now shuts such a stream down safely. The board logs `Stuck EventSource connection after <n> failed sends; shutting it down on the httpd task` when it does |
| The other fixes | The live view's time is a whole number again (#273); a BLE reading out of range is never stored (#277); one ping timeout no longer turns `wan_ping` into 0 % until a reboot (#278); a header of an error answer no longer points at freed memory (#279) |
| Host tests | New files under `tests/host/`: small C++ programs that test the firmware's code on the build host, under AddressSanitizer. They stay as regression tests |

The step is MEDIUM: the prompt gives the names and the tests, and the agent writes the code. Patch 7 and its patcher are supplied finished, as in R14: the step tests them, and the agent copies them (PLAN-106). The planning session wrote the same code once itself, compiled it for the four boards and ran every test with broken variants before dispatch. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), reviews A and C, then review B, then one Codex review, which the agent asks for through its check file (PLAN-078). The step closes #221, #273, #274, #275, #276, #277, #278, #279 and #298; you tag `v7.7.3.2`.

If the planning session's budget of two sessions runs out with a serious open problem in the button "Backup (all devices)", the button leaves the step before you get it, and an issue takes it; everything else on this page stays (PLAN-119).

Your decisions (2026-12-17 and 2026-12-18; this step's PR writes them into the decision log, PLAN-114 to PLAN-121):
- One PR, MEDIUM, two producer sessions, with the cut line above (PLAN-119).
- The bundle works on the client side, on v7.7.3.1's import sessions; no new firmware route (PLAN-119).
- The board refuses imported points more than 900 s ahead of its clock; the script and the dashboard warn first (PLAN-114).
- All four boards, in this order: .184, .173, .191, .189 (PLAN-120).
- On every board: export, import that same file, export again, compare, with "the same value" read as within 0.005 (PLAN-115, PLAN-120). On .173 only: two devices deleted and put back from one file. No delete on .191 or .189.
- The stuck-stream test on .184 and .173 only, and no night with a sleeping browser (PLAN-120).
- `full` points give a WARNING, like `invalid` and `span` (PLAN-119).
- The upload to .191 waits for the first hourly save of .184 and .173; the upload to .189 waits for that of .191 and for your two minutes on .191's dashboard (PLAN-120). This makes one sitting of about 3.5 to 4 hours.
- The agent: Codex in its VS Code extension, GPT-6.2 Sol, reasoning effort Medium; GPT-6.3 Astra is the stand-by (PLAN-119).
- The audit of 2026-12-18 changes nothing of this step's code. Its findings have their issues and go to later steps: #300 and #301 to a script-only step before R17 (R16b), #302 and #303 to R17 (PLAN-121).

**No real browser was left open on a board before .189.** The stuck-stream test is a script that stops reading. The first real browser tab that sleeps on a board with v7.7.3.2 will be on production. Watch .191 and .189 for a day after the merge, as "After the merge" says.

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | The coding agent on the build host: Codex in its VS Code extension, model GPT-6.2 Sol, reasoning effort Medium. The gate record names it too. If you run another agent or model, tell the planning session before you start |
| The planning session | The session that wrote and checks the prompt |
| The setup file | `/root/Planning-Workflow/steps/R16/r16-setup.txt`: the file that starts the agent. It unpacks the bundle into `/root/v7732`, a new folder |
| The dispatch paragraph | The text that the planning session gives you in chat: the path of the setup file and its SHA-256 |
| The gate record | `/root/Planning-Workflow/steps/R16/r16-gate-record.md`: your first comment on the PR |
| The check file | `/root/v7732/v7.7.3.2-checks.sh`. It holds every gate and checkpoint, so the agent types no check |
| The review file | `prompts/phase7/v7.7.3.2-review.md` on the PR's branch, `feature/v7.7.3.2-multi-device-bundle` |
| The transport script | `/root/Planning-Workflow/steps/R16/tools/review-transport.sh`: it stages reviews A and B, checks a review's answer and posts it after your `y` (PLAN-110) |
| `<planner-LXC>` | The address of the planner LXC. It stays out of this repository |
| #315 | The issue that the planning session filed before dispatch for the one risk of Patch 7 that stays: a send can reach a socket between the system's close and the stream's end (upstream fixed it in ESPHome 2026.12.0) |
| A kept line | The PASS line of a block, saved in `/root/v7732/ev-<name>.txt`. The agent copies the 39 kept lines into the session log's section `## Kept evidence lines`, unchanged |
| A marker | A file that a board block writes before it sends a delete or an import; the block adds the answer after it. A marker without its answer stops the block, and the request is never sent again |

**How to read the commands.** A command marked **You:** needs something that the planning session does not have: the build host and its checkout, a board on your LAN, your login (`ESP_USER` and `ESP_PASS` in that shell), the link to the planner LXC, your `gh` login, or a board's USB cable. The mark says which. The planning session checked those lines against `AGENTS.md` ("Device Testing"), R14's and R14b's pages, on which they ran, and the check file. Every command without the mark, the planning session ran itself, exactly as written. No command prints a secret. The only form of a login in a command is `curl -u "$ESP_USER:$ESP_PASS"`.

To see the time in UTC at any moment (the blocks work in UTC minutes):

```bash
date -u +%H:%M:%S
```

## Before you start

1. **Take .170 out of your `fleet` function first** (PLAN-050: .170 is retired and is never polled). Then run `fleet` today and paste its output into the planning session.
   **You:** build host, board, login. Expected: `.184`, `.173`, `.191` and `.189` on v7.7.3.1; no line for .170. `.189` shows `min_free_heap` near 8,088 B. If a board already shows v7.7.3.2, do not dispatch: tell the planning session.
2. **You:** build host. Copy `/root/v7731` (R14) and `/root/r14b` (R14b) off the build host, if you have not yet. This step writes only into `/root/v7732`.
3. **You:** build host. The checkout is on `main` at R14b's merge, `8826d63`. Update it and check it; the second command changes nothing:

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

```bash
cd /root/config/ESP32-GW-multi-sensor && git status --short && git rev-parse --abbrev-ref HEAD && git rev-parse --short HEAD && git rev-parse --short origin/main && test -r firmware/secrets.yaml && echo "secrets file readable" || echo "secrets file MISSING"
```

   Expected: no file listed; then `main`, `8826d63` twice, `secrets file readable`. If `main` has moved past `8826d63`, do not start: the planning session renders the package again.

   Then these three lines, which need nothing (the planning session ran them):

```bash
(exec 3<>/dev/tcp/127.0.0.1/3737) 2>/dev/null && echo "port 3737 is IN USE" || echo "port 3737 is free"
```

```bash
pgrep -af 'playwright|mock-server' || echo "no test process is running"
```

```bash
test -e /root/v7732 && echo "/root/v7732 EXISTS" || echo "/root/v7732 is new"
```

   Expected: `port 3737 is free`, `no test process is running`, `/root/v7732 is new`. If not, stop what holds the port, or tell the planning session.

4. **You:** GitHub login. CI on `main` (PLAN-034): the ESP32 Gateway CI run and the Browser Tests run on `main` must be at most 7 days old on the day of dispatch. If the last one is older, start both from the Actions tab on `main` first.
5. **You:** build host. The compile gate (about 20 minutes). The first line unpacks the bundle exactly as step 0 of the setup file does; every line of its output must end in `OK`. The second builds the four images of the planning session's reference; it changes nothing in the checkout and pushes nothing:

```bash
sed -n '/^0) /,/^1) /p' /root/Planning-Workflow/steps/R16/r16-setup.txt | sed '1d;$d' > /root/r16-step0.sh && ( cd /root && bash -e /root/r16-step0.sh )
```

```bash
( cd /root/config/ESP32-GW-multi-sensor && git status --short && bash /root/v7732/v7.7.3.2-checks.sh gate )
```

   Expected: a last line that begins `gate PASS:`, with the four image sizes. The planning session measured its reference's C6 image at 1,568,528 B (88.6 %; the stop is 1,592,524 B, 90 %). If it prints `⛔ CHECKPOINT FAILED`, do not dispatch: paste its output into the planning session.
6. Keep .184's USB cable at hand during the step: .184 is the first board with Patch 7, and no night test ran.
7. **You:** build host and planner LXC. For review B, in each new shell in which you run the transport script (your own shell, not the agent's), as for R14:

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

```bash
export REVIEW_SSH=agyrev@<planner-LXC>
```

   `agyrev`'s settings in `agy` stay as you set and tested them for R14 (R14's page, "agy's settings for reviews"; PLAN-109).
8. Note your plan usage now (the Codex usage page, `agy usage`): the record's metric line asks for it.
9. Before you dispatch, the planning session gives you the model of review C and review B's fallback, and asks you for the estimates of three new rows of the plan's section 9 (PLAN-118). The issue of Patch 7's risk that stays is filed already: #315.

## Dispatch

1. **You:** build host. Pull the planning repository, and check the setup file against the dispatch paragraph:

```bash
git -C /root/Planning-Workflow pull --ff-only
```

```bash
sha256sum /root/Planning-Workflow/steps/R16/r16-setup.txt
```

   Expected: the SHA-256 that the dispatch paragraph names. If it differs, do not dispatch: tell the planning session.
2. Open a new agent session in the checkout `/root/config/ESP32-GW-multi-sensor` and paste the dispatch paragraph. The agent checks the hash itself before it runs a line of the setup file.
3. **You:** GitHub login. When the agent has opened the draft PR, post the gate record as your first comment:

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R16/r16-gate-record.md
```

## Steps: what the agent does on the boards, and when you act

Stay near the build host for one sitting of about 3.5 to 4 hours: most of it is waiting for hourly saves. The board saves its points at minute 10 of each hour (UTC). An upload starts only between minute 12 and minute 50, and within 30 minutes of the board's block `dev <IP> before`: the block `window` checks both, and the upload line is fixed, `bash /root/v7732/v7.7.3.2-checks.sh window <IP> && timeout 300 esphome upload <yaml> --device=<IP>`.

1. **The images.** The agent builds the four images and checks each with the block `image`: at most 95 % of its OTA slot, the C6 also at most 1,592,524 B (90 %), and each holds the texts `Import queue full` and `shutting it down on the httpd task` (proof that the HTTP override with Patch 7 was built in).
2. **.184** (C6, test board): `dev before` (two exports, one with the old script and one with the new; the old one is your recovery copy), the upload, `dev after`, `live`, `count`, `stall`, `stream`, `stress`, `bundle`, then `saved` after the first hourly save.
3. **.173** (S3, test board): `dev before`, the upload, `dev after`, `live`, `count`, `stall`, `bundle`, `trip173` (it exports .173 twice and compares the two files, then deletes `first_floor`, then `wan_ping`, and puts both back from the first file), then `saved` after the first hourly save. When `trip173` ends after .173's first hourly save, `saved` waits for the next one: about an hour more.
4. **The first wait.** `dev 192.168.120.191 before` does not pass until every kept line of .184 and .173, both `saved` lines included, names the head's firmware. `saved` may print `saved WAIT: …` and the agent ends its turn with `Waiting: … Resume with: <line>`: paste that line at the time it names.
5. **.191** (the production aggregator): `dev before` (its migration state must read `none`), `bash scripts/provision.sh aggregator`, the upload, `bash scripts/provision.sh satellite`, `dev after`, `live`, `count`, `stress` (a reading only), `bundle`, then `saved`. **The dashboard of .191 is down** from the start of its upload until it answers again (a few minutes); .189 keeps recording.
6. **Your look at .191.** When the agent asks: open `http://192.168.120.191/dashboard`, wait until it has loaded, and watch it for 2 minutes. The live values must keep changing, and the page must never show `reconnecting...`. Then paste one line to the agent, exactly in this form: `live view .191: ok, <YYYY-MM-DD HH:MM> UTC`, or `live view .191: not ok, <YYYY-MM-DD HH:MM> UTC` with what you saw on the next line. The agent puts it into the session log's section `## The operator's lines`. `not ok` stops the step.
7. **The second wait.** `dev 192.168.120.189 before` does not pass until every kept line of .191, `saved-192.168.120.191` included, names the head's firmware, and your line `live view .191: ok, …` is in the session log.
8. **.189** (the production satellite): `dev before`, the upload, `dev after`, `live`, `count`, `stream`, `stress`, `bundle`, then `saved`; then `proxy` (.191 serves .189's history).
9. **Your look at .189.** As in item 6, with `http://192.168.120.189/dashboard` and the line `live view .189: ok, <YYYY-MM-DD HH:MM> UTC` (or `not ok`).
10. When the agent ends its turn with `Waiting: … Resume with: <line>`, paste that line when the wait is over.

No upload starts after minute 50 or before minute 12 (UTC): an upload of at most five minutes then leaves the board up before minute 59, so that it takes its own point at :00 before its first hourly save, and no upload crosses the save at minute 10. The key count runs only in minutes 12 to 55, the import of `bundle` only in minutes 12 to 40, so that both end before the hourly save. No block sends a delete to .191 or .189.

## What to expect

The lines that end a block (`<IP>` is the board, `<id>` its firmware; a kept line adds `, firmware <id>`):

| Block | PASS | Other lines |
|---|---|---|
| `host` | `host PASS: run-host-tests PASS (12 runs: 6 tests, plain and ASan); the base's web_server_idf.cpp fails t16_event_stream` | |
| `format` | `format PASS: the store format, the layout functions and the v3 compile-time tests equal v7.7.3.1` | |
| `image` | `image <which> PASS: <size> B (<share> %)` | |
| `dev` | `dev PASS: <IP> before`, `dev PASS: <IP> after` | `dev WAIT: run this block again` |
| `window` | `window PASS: <IP>: minute <MM> UTC, the block dev before <n> min ago; the upload starts now` | `window WAIT: <reason>` (no upload ran) |
| `live` | `live PASS: <IP>: timestamp <t>, within 30 s of the host's clock, +<d> s after 5 s` | |
| `count` | `count PASS: <IP>: <dev> d3 <n> ds <n> dm <n> m3 <n>[; <dev> …]` | `count WAIT: <IP>: minute <MM> UTC is outside minute 12 to minute 55; run again at <HH:MM:SS> UTC` |
| `stall` | `stall PASS: <IP>: closed by the board after <t> s without reading (<b> B drained), a new stream answered 200, uptime <u0> -> <u1> s, free_heap <h0> -> <h1> B, min_free_heap <m1> B` | |
| `stream` | `stream PASS: <IP>` | |
| `stress` | `stress PASS: <IP> min watermark <n> B`; on .191 `stress PASS: 192.168.120.191 reading <n> B (R17's gate: 10,000 B)` | |
| `bundle` | `bundle PASS: <IP>: <s> sessions done, written <w>, kept <k>, invalid <i>, span <p>, full <f>; compare PASS <n> points` | `bundle WAIT: <IP>: minute <MM> UTC is outside minute 12 to minute 40; run again at <HH:MM:SS> UTC`; or `bundle WAIT: <IP>: the export ended at minute <MM> UTC, outside minute 12 to minute 40, and no import was sent; run again at <HH:MM:SS> UTC` |
| `trip173` | `trip PASS: first_floor and wan_ping on 192.168.120.173` | `trip WAIT: 192.168.120.173: <reason>; run again at <HH:MM:SS> UTC` |
| `saved` | `saved PASS: <IP>: <k> hourly cycles since the boot, each device ok` | `saved WAIT: <IP>: <reason>; run again at <HH:MM:SS> UTC` |
| `proxy` | `proxy PASS` | |
| `prepr` | `PRE-PR PASS at <commit>` | |

In `stall PASS`, `<t>` is when the agent's script saw the board close the stream: at least 120 s, because the script reads nothing for 120 s first. It is not the moment at which the board closed it. In `bundle PASS`, `full <f>` is recorded, not a stop.

Any block that fails prints one line that begins `⛔ CHECKPOINT FAILED - <block>: ` and stops. The agent then posts it and does nothing more; see "If a board block waits or stops".

## Reviews A and C, side by side

After the inline round and the agent's assessment.

**Review A**, with Claude Opus 5.5, in a Claude Code session of its own on your second Claude account, outside the build host (PLAN-102):
1. **You:** build host, GitHub login. Run the first block below. It runs the block `reviewa <PR#>`, which checks the review file and the prompt at the head and screens the PR, and writes the line of review A into `/root/v7732/reviewa-<PR#>/message.txt`. If it prints `refused`, run no review A: paste the line into the planning session.
2. Give the new session the first line of `/root/v7732/reviewa-<PR#>/message.txt` and nothing else. It reads the PR on github.com at that commit and returns `review-a.md`.
3. **You:** build host, GitHub login. Save the answer on the build host as `/root/v7732/review-A-<PR#>.md` and run the second block. When its checks pass, it shows the answer's first 15 lines and asks `post to PR #<PR#>? [y/N]`: `y` posts it as your account and prints `posted: <URL>`; any other answer posts nothing (PLAN-110). It checks first that `gh` is logged in as the PR's author (else `TRANSPORT STOP`, nothing posted), and it posts no second copy. Its last line is `transport PASS`. If you answered N, post it later with the third block.

```bash
bash /root/Planning-Workflow/steps/R16/tools/review-transport.sh send A <PR#>
```

```bash
bash /root/Planning-Workflow/steps/R16/tools/review-transport.sh check A <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7732/review-A-<PR#>.md
```

   If the second account's allocation is spent, review A waits until it is back (PLAN-102): no other venue. Tell the agent in one line that review A waits.

**Review C**, in Meta Muse (the model that you named at dispatch), in a new session on a machine that is not the build host: paste the line below with the PR number in place of `<PR#>`. Save its file on the build host as `/root/v7732/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/feature/v7.7.3.2-multi-device-bundle/prompts/phase7/v7.7.3.2-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

**You:** build host.

```bash
bash /root/v7732/v7.7.3.2-checks.sh screen /root/v7732/review-C-<PR#>.md
```

**You:** GitHub login.

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7732/review-C-<PR#>.md
```

When both are posted, paste the review line (below) to the agent.

## Review B

After the agent's assessment of reviews A and C, with Gemini 4 Neon, effort High, in the `agy` CLI on the planner LXC, as for R14, with `R16` in place of `R14` and `/root/v7732` in place of `/root/v7731`. A command that `agy` asks for: answer N. Nobody posts on the PR between the first and the last block.

1. **You:** build host, planner LXC. Run the first block. It runs the block `reviewb <PR#>`, sets the clone `~/review-b` on the planner LXC to the head and writes the line of review B and the staged GitHub data into it.
2. **You:** planner LXC, as `agyrev`, inside `tmux` (`tmux attach -t review`, or `tmux new -s review`): run the second block. Type `/model` and check that the session shows Gemini 4 Neon at effort High.
3. Type the one line of the third block. Allow one write: its answer, `review-b.md`, in the clone.
4. **You:** build host, planner LXC, GitHub login. Run the fourth block. It fetches the answer as `/root/v7732/reviewb-<PR#>/answer.md`, checks it with the block `reviewb <PR#> answer`, writes `/root/v7732/reviewb-<PR#>/comment.md`, shows the first 15 lines and asks `post to PR #<PR#>? [y/N]`. The fifth block is for an answer N only.

```bash
bash /root/Planning-Workflow/steps/R16/tools/review-transport.sh send B <PR#>
```

```bash
cd ~/review-b && agy usage && agy --model gemini-4-neon-high
```

```text
Read the file review-line.txt in this folder and do what it says.
```

```bash
bash /root/Planning-Workflow/steps/R16/tools/review-transport.sh fetch B <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7732/reviewb-<PR#>/comment.md
```

If `agy` or the link cannot run, use the fallback that you named at dispatch, and say so in a comment.

## The Codex request

You post nothing (PLAN-078). With the line that you paste after review B, give the agent the id of the lesson of #298 item 4: `LESSON-OPS-<n>`, the next number that `Docs/lessons/index.md` on `main` does not hold. The agent writes it into `Docs/lessons/operations.md` and `Docs/lessons/index.md` in place of `<LESSON-ID>`. A change of these two files after the Codex review would have no Codex review, so the block `codexask` stops while `<LESSON-ID>` stands in either file. After its assessment of review B the agent runs the block `codexask`, which posts the request once, then the block `codex`. If the agent ends its turn with `Waiting: the Codex review. …`, paste its resume line after Codex has posted. Never post the request by hand.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR. That block also checked the PR's title, `v7.7.3.2: multi-device bundle export and import (Phase 7)` (a later round may only add ` — round-<N>: <note>`), the first line under `## Pre-Implementation Verification`, and the kept lines of the session log.
- Every check on the PR is green.
- The Codex request is on the PR once, and the Round Summary has the rows `Inline`, `Review A`, `Review C`, `Review B` and `Codex`, each with the commit that it reviewed.
- No review and no comment holds a login.
- The PR body shows for each of the four boards a line that begins `dev PASS:` with `after`, `live PASS:`, `count PASS:`, `bundle PASS:` and `saved PASS:`; `stall PASS:` for .184 and .173; `stream PASS:` and `stress PASS:` for .184 and .189, and .191's stress reading; `trip PASS: first_floor and wan_ping on 192.168.120.173`; `proxy PASS`; and your two lines `live view .191: ok, …` and `live view .189: ok, …`.
- The lesson of #298 item 4 is in `Docs/lessons/operations.md`, and its row in `Docs/lessons/index.md`, under the id that you gave before the Codex round. The block `body <PR#> final` stops while `<LESSON-ID>` stands in either file.
- `fleet` shows the four boards on v7.7.3.2.

Then merge. Note your plan usage again.

## After the merge

1. **You:** build host, GitHub login. Update the checkout, tag `v7.7.3.2` on the merge commit and push the tag:

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

```bash
git -C /root/config/ESP32-GW-multi-sensor tag v7.7.3.2 && git -C /root/config/ESP32-GW-multi-sensor push origin v7.7.3.2
```

2. GitHub. Check that #221, #273, #274, #275, #276, #277, #278, #279 and #298 closed: the PR's last nine lines close them at the merge. #259, #290 and #315 stay open.
3. **Watch .191 and .189 for a day** (no real-browser soak ran before .189). Leave a browser tab open on each dashboard as you normally would. A few times during the day, read each board's version, uptime and lowest free heap. **You:** board, login:

```bash
curl -s -u "$ESP_USER:$ESP_PASS" http://192.168.120.189/api/status/full | python3 -c 'import json,sys; d=json.load(sys.stdin); print(d["version"], "uptime", d["uptime_seconds"], "s, min_free_heap", d["min_free_heap"], "B")'
```

```bash
curl -s -u "$ESP_USER:$ESP_PASS" http://192.168.120.191/api/status/full | python3 -c 'import json,sys; d=json.load(sys.stdin); print(d["version"], "uptime", d["uptime_seconds"], "s, min_free_heap", d["min_free_heap"], "B")'
```

   Expected: `v7.7.3.2`; the uptime keeps growing (a smaller uptime means the board restarted); `min_free_heap` of .189 stays well above 1,024 B (it read 8,088 B before the step). The live view keeps changing and never shows `reconnecting...` for long. If .189 or .191 restarts, or `min_free_heap` of .189 keeps falling during the day or comes near 1,024 B, paste the lines into the planning session. The board's log line `Stuck EventSource connection after <n> failed sends; shutting it down on the httpd task` (on .173 and .189, which have the native API log) means Patch 7 did its work: not a fault.
4. **You:** build host. Copy `/root/v7732` off the build host: it holds the exports of all four boards from before their upload, the bundle runs and .173's trip.
5. Tell the planning session that the PR is merged, with the time, your plan usage of each sitting and any stop on an allowance. Next is R16b, a script-only step with no firmware and no flash (PLAN-121); then R17 (v7.7.3.3, Phase 7 closure), its compile gate first.

## What the script and the dashboard tell you

The script's lines (`scripts/history_backup.py`):
- `check: WARNING <n> point(s) lie more than 900 s ahead of this host's clock (first: epoch <e>): the board counts them invalid and does not write them` — printed before anything is sent; never a cause of FAIL.
- `import: <label>: begin answered 409 Import in progress; sending it again in 10 s (<i> of 7)` — another import is still open on the board (for example a session that a run left after a failed data request: the board ends it after 60 s without data).
- `import: FAIL <label>: the board still had another import open after 7 retries (409 Import in progress); no later session was sent` — run the import again a minute later.
- `import: TOTAL <k> session(s): sent=<a> written=<b> kept=<c> invalid=<d> span=<e> full=<f> room=<g>` — the sums of every session that ended with a state, right before the last line.
- `import: WARNING <x> point(s) were not written: invalid=<d> span=<e> full=<f>` — the run still ends PASS when every session is `done`, its counters add up to the points sent and at least one point of the run was written or kept; otherwise it ends FAIL (since v7.7.3.3, #325).
- `import: FAIL <label>: room=<g>: the board's history partition is full; no later session was sent` — the board has no room left; nothing was erased. When room is short, the newest points of the file are the ones left out.

The dashboard's lines:
- In the export area: `Backup: reading <device>/<metric> (<i>/<s>)...`, then `Backup ready: <n> points of <m> series in <file> ✔`, or `Backup failed: <device>/<metric>: <message>; run it again`, or `Backup failed: no manifest; reload the page`.
- `Import error: the file is larger than 32 MB (<n> bytes); import it with scripts/history_backup.py`.
- In the import's confirmation, before `Continue?`: `Dropped <a> point(s) with a malformed epoch, <b> with a malformed value, <c> with a repeated epoch.` and `<n> point(s) lie more than 900 s ahead of this browser's clock (first: epoch <e>): the board counts them invalid and does not write them.`
- While it imports: `Importing <series>: begin answered 409 History store busy; sending it again in 30 s (<i> of 3)...` and `Importing <series>: begin answered 409 Import in progress; sending it again in 10 s (<i> of 7)...`. A fourth `History store busy` fails that series (`<series> failed: History store busy`), and the import goes on.
- At the end, one of four heads, then each series and the totals: `Import complete: ` (every series `done`, nothing refused, with ` ✔` at the end), `Import complete with warnings: ` (every series `done`, some points `invalid`, `span` or `full`), `Import finished with errors: ` (a series not `done`), `Import stopped: ` (the partition is full; the line ends ` <series>: the board's history partition is full (room <R>); no later session was sent.`). The totals read `Total: written <W>, kept <K>, invalid <I>, span <S>, full <F>, room <R>.`
- `Import failed: <series>: the board still had another import open after 7 retries (409 Import in progress); no later session was sent`.
- `Deleted the history of <id> (<n> keys). History not reloaded: <message>; reload the page.` — the delete worked; reload the page to see it. `Delete failed: <message>` now means only that the delete request itself failed.
- While an import runs, every Delete button is off, and a click sends nothing.

Good to know:
- A device's range holds at most 4,096 windows; the board and `check` refuse from 4,097 on.
- `devices[].span` in `/api/storage-stats` counts refusal events at the span limit since boot, not points: each hourly cycle counts every RAM point of a refused window again.
- The script sends no delete. Do not delete a device from the dashboard or another client while an import runs.
- A rerun of the same file is the way to resume an import that stopped: points already on the board are kept.
- The old "Export All" rounds each value to one decimal (`toFixed(1)`): it is not a backup. Use "Backup (all devices)" or `scripts/history_backup.py export`. When the request for one device fails, the merged "Export All" file leaves that device's columns blank and the page still says "Merged export ready" (#311). Do not import a one-decimal export of the dashboard (a sensor's export button or "Export All") into a board that still holds a v2 ring, and until R17 every board of the plan may hold one: R17 retires a ring only when its values match v3's, and the rounded values would not match (#258).

## If a board block waits or stops

A WAIT line is not a failure: the block sent nothing that changes the board, and the agent runs it again at the time it names, or ends its turn with a resume line for you.
- `dev WAIT: run this block again` — the board is still starting after its upload; the block tries again for up to 20 minutes.
- `window WAIT: <reason>` — the minute is outside 12 to 50, or `dev before` is older than 30 minutes. No upload ran. The agent runs `dev <IP> before` again, then the upload line.
- `count WAIT: …`, `bundle WAIT: …`, `trip WAIT: …`, `saved WAIT: …` — the block waits for the minute that it names.
- `saved WAIT: 192.168.120.173: the first hourly save after the delete of <dev>, at <HH:MM:SS> UTC, has not been counted yet; run again at <HH:MM:SS> UTC` — `trip173` ended after .173's first hourly save. A delete starts a device's counters on the board again, so the block counts the saves of the two deleted devices from their deletes and waits for the next save.
- `count: <IP> answers 409 History store busy to /api/storage-stats?keys=<device>; asking again in 10 s` — the hourly save holds the store's lock; the key count only reads, and asks again for at most 2 minutes. Nothing to do.

The block `stall` (only .184 and .173) stops with one of these after `⛔ CHECKPOINT FAILED - stall: `:
- `only 192.168.120.184 and 192.168.120.173 take a stalled client (no production board)`
- `<IP> runs <v>, not v7.7.3.2: a stalled client on a board without Patch 7 writes freed memory (#276). STOP`
- `the board left the stalled stream open and silent (30 s after 120 s without reading): Patch 7 did not close it. STOP and post this line`
- `not provoked: events still flowed after 120 s without reading. STOP and post this line`
- `a new /events stream did not answer 200 with an event within 15 s`
- `the board restarted (uptime <u0> -> <u1> s). STOP and post this line`
- `free_heap <h1> B is more than 4096 B below <h0> B after the stalled client closed`
- `cannot read /api/status/full of <IP>: <reason>`
- `cannot open /events on <IP>: <reason>`
- `the first /events stream answered '<status line>', not HTTP/1.1 200 OK`

The times of `stall` (120 s, 30 s, 60 s, 15 s) and its heap margin (4,096 B) are first measured on .184. If it misses one by a little there, the agent may run `stall` once more (it sends no delete), and the planning session reads both lines.

Other stops that you may see:
- `⛔ CHECKPOINT FAILED - <block>: <IP> min_free_heap <m> B is below the floor of 1,024 B (PLAN-046): the step stops. STOP and post this line` — on .184 or .189. Paste it into the planning session.
- `⛔ CHECKPOINT FAILED - saved: <IP>: persist_v3.devices[<dev>] has writes_ok <ok> and writes_failed <bad> after <k> hourly cycles since the boot at <YYYY-MM-DD HH:MM:SS> UTC, result <r>: not every cycle wrote its window. STOP and post this line` — an hourly save did not write. Paste it into the planning session. On .173, for `first_floor` and `wan_ping`, the line reads `since its delete at <YYYY-MM-DD HH:MM:SS> UTC` in place of `since the boot at <YYYY-MM-DD HH:MM:SS> UTC`.
- `⛔ CHECKPOINT FAILED - saved: <IP> started at minute <MM> UTC, inside minute 09 to minute 10: the first cycle cannot be counted. STOP and post this line; the operator decides` — the board restarted at a bad moment; you decide with the planning session.
- `⛔ CHECKPOINT FAILED - saved: <IP> started at minute <MM> UTC, inside minute 59 to minute 08: no quarter-hour point is sure to lie between the start and the first save, so the first cycle may write nothing and cannot be counted. STOP and post this line; the operator decides` — the board started too late in the hour to take its own point at :00 (an upload that ran past minute 58, or a restart); you decide with the planning session.
- `⛔ CHECKPOINT FAILED - body: the PR title is '<t>', not 'v7.7.3.2: multi-device bundle export and import (Phase 7)' with only ' — round-<N>: <note>' added` — someone changed the title; put it back.
- `⛔ CHECKPOINT FAILED - body: the first line under ## Pre-Implementation Verification is '<l>', not 'Coding agent: <harness>, <model>, context window <…>, reasoning effort <…>'` — the agent fixes the body's first line.
- `⛔ CHECKPOINT FAILED - D: the section ## Kept evidence lines of <log> holds <n> lines, and the blocks kept <m>; line <i> differs: copy the kept lines unchanged, once each, in the order of section 7` (or `body` in place of `D`) — the agent copies the kept lines again.
- `dev 192.168.120.191 before` or `dev 192.168.120.189 before` stops because a kept line of an earlier board is missing or names another firmware, or your line `live view .191: ok, …` is not in the session log — do not upload; paste the line into the planning session.
- An import or a compare of `bundle` or `trip173` fails — paste the line into the planning session. The export of `dev before` and the block's folder in `/root/v7732` hold the points.

If `trip173` stops after a delete and before `trip PASS`, a device of .173 may be erased in whole or in part, and its export is in the newest folder `/root/v7732/trip-192.168.120.173-<YYYY-MM-DD>[-<n>]`. Paste the line into the planning session; only on its word, put the device back with the import of that folder's `export.csv`, with the step's branch checked out (the command that the planning session then gives you).

The rerun rule (PLAN-120): a block may start a fresh dated attempt only when its folder holds no marker. A firmware correction during the step reruns every block of every board flashed so far, in order; after .189's upload, all four boards in order. This is allowed because no delete goes to .191 or .189.

## If a board does not start

Flash its last working firmware, v7.7.3.1, over USB from tag `v7.7.3.1`, as `Docs/operator/R8-restore-budget.md`, "If a board does not start", says, with the tag `v7.7.3.1`; for .191, as `Docs/operator/R14b-agg191-v3.md`, "The way back for .191", says, with the tag `v7.7.3.1` in place of `v7.7.2.1`. Never run `esptool erase-flash`: it erases the history partition. The history stays on its partition through a normal flash, and v7.7.3.1 reads every key that v7.7.3.2 writes (the block `format` proves the store's format unchanged). On .191 the factory image rewrites `nvs`, so .191 falls back to its built-in satellite list (.189 only): add any other satellite again on its dashboard. Paste the boot log into the planning session, and do not merge.

## If something goes wrong

| What you see | What you do |
|---|---|
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. |
| `reviewa` or `reviewb` prints `refused` | Run no review on this data. Paste the line into the planning session; it names the place, never the value. |
| The transport script prints `TRANSPORT STOP` | Do what its line says; nothing was posted. |
| `agy` asks to run a command or to write a second file | Answer N. A review only reads, and writes its one answer. |
| `codexask` stops with `<LESSON-ID> still stands in …` | Nothing is posted. Give the agent the lesson's id ("The Codex request"); it writes the id into both files, commits, pushes and runs the block again. |
| `codexask` stops before it posts, with another line | Its line names the reason, and nothing is posted. Paste the line into the planning session. |
| Codex does not review within 30 minutes of the request | Paste the agent's last `codex WAIT` line into the planning session. Nobody posts the request again. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| The agent asks for a login | Do not type it into the agent. The check file reads the login from the environment. |
| A bot pushes a commit to the branch | Tell the agent to stop. Paste the commit into the planning session. |
| Anything else | Stop the agent, keep `/root/v7732`, and paste the last block line into the planning session. |
