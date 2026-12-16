# R14: v7.7.3.1, per-device export and import

_Operator guide: one page for one step. Written 2026-12-15 by the planning session for R14._

## What this step does

Today a board cannot take its history back: the old import erased the whole store first, and it has answered 409 since v7.7.2.2. This step gives you a backup file of every device that you can read, and an import that puts one device's points back into the store without erasing anything.

```
 your file (device,metric,epoch,value)
        │ scripts/history_backup.py import   (or the dashboard's Import)
        ▼
 POST /api/import/begin/<device>/<metric> ──login──► one admission (also for deletes and the migration)
           ◄────────── 202, session <n> ───────────┤ refused: 404 / 409
 POST /api/import/d/<n>/<points> ──────────────────► RAM queue (256 points); full: 409, send again
 POST /api/import/finish/<n> ──────────────────────► import task (created after the 202):
                                                       writes batch by batch under the store's lock,
                                                       keeps every point the board already holds,
                                                       erases nothing
 GET /api/import/status ───────────────────────────► done: written / kept / invalid / span / full / room; session <n>
```

Each session has a number: the begin answers it, and the data and the finish carry it. The script and the panel send data and finish with the session number that the begin answered; a late request of an earlier session is refused (409 `No import`) and changes nothing (PLAN-105).

| Change | What it gives you |
|---|---|
| `scripts/history_backup.py export --host <ip> --out <file>` | One file with every stored device and metric of a board, `wan_ping` included, one point per line: `device,metric,epoch,value`. It checks the file before it says PASS |
| `scripts/history_backup.py check <file>` | Says whether the board could take the file back: at most 24 points of a metric in one 6-hour window, at most 4,096 windows from a device's first to its last, nothing before 2024. It also prints a `WARNING` line, not a refusal, with the number of points older than the import's horizon (below), by this computer's clock, and for each device a line `check: range <device>: …` with its range after the import and the windows left before the span limit; under 1,460 windows (365 days) a `check: WARNING <device>: …` line follows (PLAN-104). `import` prints the same lines with the board's range taken from `/api/storage-stats`. A warning refuses nothing |
| `scripts/history_backup.py import --host <ip> --file <file> [--device <id>]` | Puts the points back, one device and metric at a time. It reads your login only from `ESP_USER` and `ESP_PASS`; no option takes a login. It prints what the board wrote and what it kept |
| `scripts/history_backup.py compare <before> <after>` | Says whether every point of the first file is in the second with the same value |
| The import on the board | Merges: a point whose time the board already holds keeps the board's value (`kept`). It never erases and never makes room, and it stops while the store still has room for every device's next window above the room that the hourly save keeps for itself (PLAN-104): the import alone does not make the next window's save erase windows. Later growth erases the oldest windows, as on any full store. Each point is counted once: `written`, `kept`, `invalid` (before 2024 or too far ahead), `span` (beyond the limit below), `full` (24 points in its window), `room` (the store is full: that point and every later one; the session still ends `done`) |
| One admission | While an import is open, a delete answers 409 `Import in progress` and the migration does not start; while a delete waits or runs, an import answers 409 `Delete in progress` and a second delete 409 `Delete already in progress`. Until the board has its time after a start, an import answers 409 `Clock not set`: wait a minute and run it again. An import that gets no data for 60 seconds ends `expired` and frees the board |
| The span limit | No device's stored range grows past 4,096 windows of 6 hours (about 1,024 days). A window beyond is not written and is counted (`span`); nothing is erased for it |
| The import's horizon | The board shows no point older than about 1,023 days, so it does not import one older than 16 days less than that (about 1,007 days): such a point counts `span` and is not written. An import that reaches that horizon leaves the device a range of 4,028 windows; about 17 days later the hourly save meets the span limit, and that device stops recording new points (its `span` grows), as a device with 1,024 days of its own history does. The way out is the device's delete, then an import of a newer file. `check` and `import` warn when a device would keep fewer than 365 days before the span limit (PLAN-104): read the `check: WARNING <device>` line before you import, and leave the oldest points out of the file if the device needs more |
| The key count | `/api/storage-stats?keys=<device>` answers at once (202) and counts in the background; the result appears in `/api/storage-stats` as `persist_v3.keys`. While the migration waits or runs, it answers 409 `History store busy`: ask again later. No migration starts while a count runs |
| The delete | Unchanged for you, plus: a RAM clear that timed out is finished before the next save; the delete, the import and the key count show how much stack their task left (`stack_free`) |
| The dashboard | After a device's delete, only that device's chart is cleared and loaded again; the Delete buttons stay disabled until the result; Import reads the new file, the dashboard's own export and R12's backups. An answer to a begin or a finish that it cannot read ends the import, as the script does, and it sends no later session |
| The aggregator's proxy | Answers 502 (it answered 500) when its fetch from the satellite fails or the answer is too large. R14b sees it on .191. Nothing to do for you |
| `.191` | Stays on v7.7.2.1 (#260). R14b flashes it after this step |

The step is MEDIUM: the prompt gives the names and the tests, and the agent writes the code. The HTTP override's file and its patcher are supplied finished, as in R12: the step tests them, and the agent copies them (PLAN-106). The planning session wrote the same code once itself, compiled it for the four boards and ran the host test with 90 broken variants before dispatch. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), reviews A and C, then review B, then one Codex review, which the agent asks for through its check file (PLAN-078). Review A runs in Claude Code on your second Claude account, with no backup: if that account's allocation is spent, review A waits (PLAN-102). Review B runs in the `agy` CLI on the planner LXC, review C in Muse. The step closes issues #220, #263, #264 and #265; you tag `v7.7.3.1`.

Your decisions (2026-12-15 and 2026-12-16; R13's PR wrote them into the decision log, PLAN-098 to PLAN-106):
- R14 is split: R14 runs on .184, .173 and .189; R14b, after it, flashes .191 and changes no code (PLAN-099).
- The import merges and never erases; the old erasing import goes (PLAN-099).
- The file format is the long one, `device,metric,epoch,value`; the dashboard's export does not change (PLAN-103).
- The round trips: `first_floor` on `.173` with R12's backups, then `wan_ping` on `.189` (PLAN-099, PLAN-103).
- "Warn, keep 1 year": `check` and `import` print each device's range after the import and warn when fewer than 365 days would remain before the span limit; nothing that the rules accept is refused. "Stop at writer reserve": the import stops while the store still has room for every device's next window above the point where the hourly save starts to evict, so the import alone does not make the next window's save erase windows; later growth erases the oldest windows, as on any full store (PLAN-104).
- After GPT Astra's audit (2026-12-16, PLAN-105): a round trip runs inside one quarter hour; each import session has a number; the rerun rule (below); the override's recipe keeps its status table and stack setting; a series of at most 8 points that is gone whole after the upload is a note, not a stop; the dashboard ends an import on an answer that it cannot read, as the script does.
- A MEDIUM step may supply the finished code of a vendor override, which it tests and the agent copies (PLAN-106).
- The agent: Codex in its VS Code extension, GPT-6.2 Sol, reasoning effort Medium (PLAN-098).

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | The coding agent on the build host: Codex in its VS Code extension, model GPT-6.2 Sol, reasoning effort Medium. The gate record names it too |
| The planning session | The session that wrote and checks the prompt |
| The setup file | `/root/Planning-Workflow/steps/R14/r14-setup.txt`: the file that starts the agent |
| The dispatch paragraph | The text that the planning session gives you in chat: the path of the setup file and its SHA-256 |
| The gate record | `/root/Planning-Workflow/steps/R14/r14-gate-record.md`: your first comment on the PR |
| The check file | `/root/v7731/v7.7.3.1-checks.sh`, which the setup file unpacks |
| The transport script | `/root/Planning-Workflow/steps/R14/tools/review-transport.sh`: it stages review B on the planner LXC and checks a review's answer |
| `<planner-LXC>` | The address of the planner LXC. It stays out of this repository |
| A round trip | Export a device, delete it, import it back, export again, compare |
| A marker | A file that a board block writes before it sends a delete, an import's begin or its finish; the block adds the answer after it. A marker without its answer stops the block, and the request is never sent again |

Each command below says where it runs. "Build host" needs the build host and its checkout; "login" needs `ESP_USER` and `ESP_PASS` set in that shell; "board" talks to a board on your LAN; "planner LXC" needs the link to the planner LXC; "GitHub" needs your `gh` login. The planning session could not run these: it checked the board lines against `AGENTS.md`, "Device Testing", the `gh` lines against the GitHub CLI manual and the check file, and the rest against R12's page, which you ran. No step prints a secret.

## Before you start

1. Build host. Dispatch only a package that the planning session rendered again after R13's merge: the first lines of the agent prompt name `main` at R13's merge commit. Pull the planning repository, and check the setup file against the dispatch paragraph:

```bash
git -C /root/Planning-Workflow pull --ff-only
```

```bash
sha256sum /root/Planning-Workflow/steps/R14/r14-setup.txt
```

2. Build host. The compile gate (about 20 minutes). The first line unpacks the bundle exactly as step 0 of the setup file does; every line of its output must end in `OK`. The second builds, for the four boards, a copy of `main` with the supplied Patch 4 and the version 7.7.3.1; the agent writes the rest of the code. It changes nothing in the checkout and pushes nothing:

```bash
sed -n '/^0) /,/^1) /p' /root/Planning-Workflow/steps/R14/r14-setup.txt | sed '1d;$d' > /root/r14-step0.sh && ( cd /root && bash -e /root/r14-step0.sh )
```

```bash
( cd /root/config/ESP32-GW-multi-sensor && git status --short && bash /root/v7731/v7.7.3.1-checks.sh gate )
```

   Expected: a last line that begins `gate PASS:`, with the four image sizes. With R14's reference code the planning session measured the C6 at 88.5 % of its slot (the stop is 90 %). If it prints `⛔ CHECKPOINT FAILED`, do not dispatch: paste its output into the planning session.

3. GitHub. The CI runs on `main` must be at most 7 days old on the day of dispatch (PLAN-034). If the last Browser Tests or ESP32 Gateway CI run on `main` is older, start both from the Actions tab on `main` first.

4. Build host and planner LXC. For review B, the link to the planner LXC as for R12. In each new shell in which you run the transport script:

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

```bash
export REVIEW_SSH=agyrev@<planner-LXC>
```

5. Check that R12's backups of `.173` are still on the build host: the agent's round trip imports them. Build host:

```bash
ls -d /root/v7723/delete-173-* /root/v7723/dev-192.168.120.173-* /root/backup-r12/history-173-*.csv
```

   Expected: at least one folder `delete-173-<date>-before`. If there is none, do not dispatch: tell the planning session.

6. Note your plan usage now (the Codex usage page): the record's metric line asks for it.

You need no backup of your own this time: before each upload, the agent's block `dev <IP> before` exports every device of the board to `/root/v7731/<IP>-<date>-before.csv` and stops if that file fails its check.

## Steps

1. Paste the dispatch paragraph into a new agent session.
2. GitHub. When the agent has opened the draft PR, post the gate record as its first comment:

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R14/r14-gate-record.md
```

3. Stay near the build host while the agent works on the boards (Task Group 7, about two hours):
   - `.184`: `dev before` (the export), upload, `dev after`, then `busy` (an import that sends nothing must refuse a delete and end `expired` after about a minute; then data and a finish of that expired session must get 409 `No import`), `count`, `stress` (8 connections at once, five times).
   - `.173`: `dev before`, upload, `dev after`, then `trip173`: it exports `.173`, deletes `first_floor`, imports it back from that export and from R12's backups, exports again and compares, then imports the same file again, which must write nothing new, and exports and compares once more.
   - Only then `.189`: `dev before`, upload, `dev after`, `count`, `trip189` (the same with `wan_ping`, without R12's backups), `stress`, then `proxy` (`.191` serves `.189`'s history).
   - `dev after` may print lines that begin `note: `: a series of at most 8 points that only the board's RAM held, gone with the restart. That is not a stop. A round trip may wait: see "If a board block waits or stops".
4. Your look at the live view, when the agent asks for it after `.189`: open `http://192.168.120.189/dashboard` in a browser, wait until the page has loaded, and watch the live values for 2 minutes. They must keep changing, and the page must never show `reconnecting...`. Then paste one line to the agent: `live view .189: ok, <date and time>`, or `not ok` with what you saw.
5. The sessions for the ladder, when the agent asks for them (item 8.2): paste one line, `actual R13: planning <n>, operator <m>; R14: planning <n>, operator <m>`, with your count of the planning sessions and of your own sittings for each step so far. Add ` (<k> producer sessions)` after a planning count if you want it in the cell.
6. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over.
7. After the inline round and the agent's assessment: reviews A and C, side by side.

   Review A, with Claude Opus 5.5, in a Claude Code session of its own on your second Claude account, outside the build host:
   1. Build host. Run the first block below. It runs the block `reviewa <PR#>`, which checks the review file and the prompt at the head and screens the PR, and writes the line of review A into `/root/v7731/reviewa-<PR#>/message.txt`. It needs no SSH. If it prints `refused`, run no review A: paste the line into the planning session.
   2. Give the new session the first line of that file and nothing else. It reads the PR on github.com at that commit and returns `review-a.md`.
   3. Save the answer on the build host as `/root/v7731/review-A-<PR#>.md`, run the second block, and post with the third after `transport PASS`.

```bash
bash /root/Planning-Workflow/steps/R14/tools/review-transport.sh send A <PR#>
```

```bash
bash /root/Planning-Workflow/steps/R14/tools/review-transport.sh check A <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7731/review-A-<PR#>.md
```

   If the second account's allocation is spent, review A waits until it is back (PLAN-102): no other venue. Tell the agent in one line that review A waits.

   Review C, in Muse, in a new session on a machine that is not the build host: paste the line below with the PR number in place of `<PR#>`. Save its file on the build host as `/root/v7731/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it (build host), and post it after `screen PASS` (GitHub).

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/feature/v7.7.3.1-export-import/prompts/phase7/v7.7.3.1-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/v7731/v7.7.3.1-checks.sh screen /root/v7731/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7731/review-C-<PR#>.md
```

   When both are posted, paste the review line (below) to the agent.

8. Review B, after the agent's assessment of reviews A and C, with Gemini 4 Neon, effort High, in the `agy` CLI on the planner LXC, exactly as for R12, with `R14` in place of `R12` and `/root/v7731` in place of `/root/v7723` in its paths. Build host and planner LXC, then GitHub:

```bash
bash /root/Planning-Workflow/steps/R14/tools/review-transport.sh send B <PR#>
```

```bash
bash /root/Planning-Workflow/steps/R14/tools/review-transport.sh fetch B <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7731/reviewb-<PR#>/comment.md
```

9. The Codex request (PLAN-078): you post nothing. After its assessment of review B the agent runs the block `codexask`, which posts the one request, then the block `codex`. Never post the request by hand.
10. After the Codex round the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge. Note your plan usage again.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR.
- Every check on the PR is green.
- The Codex request is on the PR once, and the Round Summary has the row `Codex` with the commit that Codex reviewed.
- No review and no comment holds a login.
- The PR body shows a line that begins `dev PASS:` with `after` for each of the three boards, a line that begins `busy PASS: 192.168.120.184`, a line that begins `count PASS:` for `.184` and for `.189`, a line that begins `trip PASS: first_floor on 192.168.120.173` and one that begins `trip PASS: wan_ping on 192.168.120.189`, a line that begins `stress PASS:` for `.184` and for `.189`, a line that begins `proxy PASS`, and your line `live view .189: ok`.
- `fleet` shows `.191` on v7.7.2.1 and the three others on v7.7.3.1.

## After the merge

1. Build host. Update the checkout, tag `v7.7.3.1` on the merge commit, and check on GitHub that #220, #263, #264 and #265 closed:

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

2. Copy `/root/v7731` off the build host: it holds the exports of the three boards from before their upload and the files of both round trips.
3. Tell the planning session that the PR is merged, with the time, your plan usage of each sitting and any stop on an allowance. Next is R14b: `.191`.

## If a board block waits or stops

A round trip keeps its export and the delete in one quarter hour, because every series gets a point in RAM at :00, :15, :30 and :45, and the delete clears that RAM. Outside that time it prints `trip WAIT: <IP>: <reason>; run again at <HH:MM:SS> UTC` and ends with no delete or import sent and no folder created (the key count and the reads before it only read). It waits in the first 60 s of a quarter hour, and in its last 420 s (the export's 120 s and the delete's 300 s). It also waits through the quarter hour from :00, because the hourly save at minute 10 holds the store's lock and answers 409 `History store busy`: this keeps the delete and the key count after it off minute 10. A begin of a later import of a long round trip can still meet the save; the script then sends it again after 30 s, 3 times at most, and if the round trip stops all the same, the recovery below is the same import. It also waits while the board's clock and the build host's differ by more than 30 s. The agent runs it again at that time, at most 23 minutes later. If the agent ends its turn there, paste its resume line after that time.

Other lines of the board blocks, and what they mean:
- `... (K1): no delete was sent; run the block again`: too little of the quarter hour was left before the delete. No delete or import was sent. The agent runs the block again.
- `... failed or its check refused it (exit <n>): no delete was sent; run the block again. STOP and post this line if it fails again`: the export failed. No delete or import was sent.
- `trip WAIT: <IP>: the board's clock reads <HH:MM:SS> UTC and the host's <HH:MM:SS> UTC, more than 30 s apart (the board takes its quarter-hour points by its own clock); run again at <HH:MM:SS> UTC`: the board's clock and the build host's differ. No delete or import was sent. If it waits for this reason a second time, the agent stops and posts the line: paste it into the planning session.
- `count: <IP> answers 409 History store busy to /api/storage-stats?keys=<device>; asking again in 10 s`: the hourly save or another task holds the store's lock. The key count only reads; the block asks again for at most 2 minutes. Nothing to do.
- `... a quarter-hour point may be lost (K1); the operator decides`: the delete ended too close to the next quarter hour. Paste the line into the planning session.
- `trip: <folder> holds no marker of a delete, nothing was sent from it: moved aside to <folder>-aborted-<UTC>`: a run before this one stopped before its delete. This run goes on in a fresh folder.
- `proxy: sparse series, the operator decides`: `.191` serves `.189`'s rows as `.189` does, but fewer than 80 rows, or rows that do not reach back 23 to 25 hours. Paste the lines into the planning session.

If a round trip stops after its delete and before `trip PASS` (its folder holds `delete-marker.txt`; many stop lines name no folder), the device's history may be erased on the board, in whole or in part, and its export is in that folder: the newest folder `/root/v7731/trip-<IP>-<YYYY-MM-DD>[-<n>]`, which `ls -dt /root/v7731/trip-<IP>-* | head -n 1` names. Paste the line into the planning session. Only on the planning session's word, put the device back with the import of that export, with the step's branch checked out in `/root/config/ESP32-GW-multi-sensor` (`main`'s script uses import routes that v7.7.3.1 no longer has). A board command: build host, login, board (`<device>` is `first_floor` on .173 and `wan_ping` on .189; the `env -u` list keeps the login away from a proxy, as the check file does):

```bash
D="$(ls -dt /root/v7731/trip-<IP>-* | head -n 1)"; echo "$D"; ls "$D"
env -u http_proxy -u HTTP_PROXY -u https_proxy -u HTTPS_PROXY -u all_proxy -u ALL_PROXY python3 /root/config/ESP32-GW-multi-sensor/scripts/history_backup.py import --host <IP> --device <device> --file "$D/export.csv"
```

The import erases nothing and writes no point that the board already holds. Paste its last lines into the planning session.

The rerun rule (PLAN-105): a block may start a fresh dated attempt only when its folder holds no marker of the block, that is, when nothing was sent from it. A firmware correction before the upload to .189 reruns every block of the test boards (.184 and .173), the round trip of .173 included, in a new dated folder, and keeps every unresolved marker of the earlier attempt. A correction after the upload to .189 stops the step: the operator re-plans; no second delete on .189 without a new decision. Then the block prints a line with `the operator re-plans`: paste it into the planning session.

## If an import does not end `done`

`GET /api/import/status` shows the state and the counts. A begin that answers 409 `Clock not set`: the board has no time yet; nothing was sent, run the import again a minute later. A line `import: <device>/<metric>: begin answered 409 History store busy; sending it again in 30 s (<k> of 3)`: the store's lock was held, for example by the hourly save at minute 10, and nothing was admitted; the script sends the same begin again, 3 times at most; after a fourth such answer that session does not end `done`: run the import again a minute later. `span` above 0: those points are older than the import's horizon or beyond the span limit, and were not written. `expired`: the board got no data for a minute; nothing is lost, run the same import again (the points that it wrote are `kept` the second time). `failed`: the board could not write or check a window; the points already written stay. `room` above 0, with the state `done`: the store is full down to the room that the hourly save keeps; nothing was erased, and the rest of that session was not written, so `import: PASS` alone does not say that every point was written: read the counts. A last line `import: FAIL <device>/<metric>: the outcome of the begin is unknown` (or `of the finish`): that request got no answer, or one that was not a proper answer, and the script sent it and every later session no second time; read `GET /api/import/status`, and wait until its state is not `open` or `finishing` (an open session without data ends `expired` after a minute) before you run the import again. A session that the script or the dashboard ended on its own side (a data request refused, or the queue still full after 300 retries; no finish sent) stays open on the board until it expires, a minute without data, so the begins of the next sessions of that run answer 409 `Import in progress`: run the import again after a minute. The dashboard's import says the same in its status line. In each case stop and paste the status line and the script's last lines into the planning session. The agent never runs an import twice whose result it did not read; you decide.

## If a board does not start

Flash its last working firmware over USB (v7.7.2.3 from its tag). Its history is still on the partition, which the upload does not touch, and v7.7.2.3 reads it as before (the store's format did not change). Paste the serial log into the planning session.

## If something goes wrong

Stop the agent, keep `/root/v7731`, and paste the last block line into the planning session.
