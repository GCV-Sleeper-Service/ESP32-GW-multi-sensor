# R12: v7.7.2.3, the per-device delete and the socket cap

_**This page is the record of a finished step. Nobody acts on a board by it:** `AGENTS.md`, "Device Testing", counts now._

_Operator guide: one page for one step. Written 2026-12-14 by the planning session for R12._

## What this step does

Today a board can only erase all of its history at once (`POST /api/delete-data`), and that delete can answer "scheduled" and then not run. This step adds a delete of one device, makes every delete answer only what will really happen, and stops a board without PSRAM from opening more connections than it survives.

```
 browser / curl                       board (v7.7.2.3)
 ─────────────                        ────────────────
 DELETE /api/v2/history/<id> ──login──► admission (v3 lock, no wait)
                                          │ refused: 404 / 409
                                          │ admitted: reserve
           ◄────────── 202 ──────────────┤
                                          ▼ then create the task (Rule 40)
                                       task: erase the device's windows and ring,
                                       then its two metas; clear its RAM
 GET /api/storage-stats ─────────────► persist_v3.delete: done / failed
```

| Change | What it gives you |
|---|---|
| `DELETE /api/v2/history/<device_id>` | Erases one device's stored history: its v3 blocks, its old ring and their two index keys, and its points in RAM. Nothing of another device: it first reads which device each index key names, and erases nothing when one names another device or cannot be read (the result reads `refused`). Behind your login |
| One admission for every delete | A delete is refused (409) while the migration has not finished, while another delete waits or runs (while it runs, the answer reads `History store busy`, because its task holds the store), or for a few seconds while the hourly save holds the store; an unknown device gets 404. When it says 202, the delete is reserved and its task is created right after the answer; in the rare case that the board cannot create it, `persist_v3.delete` shows `failed` and nothing is erased. The board never starts a migration while a delete waits |
| The whole delete | Still `POST /api/delete-data`. It now answers 202. If the partition cannot start again after the erase, the board also forgets the old points in RAM |
| `/api/storage-stats` | A new part `persist_v3.delete`: the state of the last delete, the device, the keys erased. With your login, `/api/storage-stats?keys=<device>` counts that device's stored keys by kind (read only), so the delete test compares them before and after |
| History reads during a delete | Both history routes answer 409 `Delete in progress` (retry after 30 s) while a delete waits or runs, so a backup never takes half a delete for the whole history |
| The 202 answer | The HTTP server's component now knows `202 Accepted` (Patch 5); without it, a 202 left the board as 500 |
| The stress script | `scripts/stress-test-httpd-stack.sh` gives curl your login on its input, no longer on its command line, where the process list showed it |
| The socket cap | `.189` and `.184` (no PSRAM) keep at most 4 connections open; a fifth closes the least recently used one. `.173` and `.191` (PSRAM) keep 7 |
| The live stream at the cap | On every board an open live stream counts as used every 250 ms, so a new connection closes an idle one and not the stream (Patch 4: one queued refresh at most, and only for a connection that is still that stream). Without it, the live values froze for about 30 s each time |
| The settings panel | Shows the v3 store and each device's stored dates, with a Delete button, in place of "0 / 1080" segments and "45 days" |
| `.191` | Stays on v7.7.2.1 (#260). Only read, for `proxy` |

The step is MEDIUM: the prompt gives the names and the tests, and the agent writes the code. The planning session wrote the same code once itself, compiled it for the four boards and ran the host test with broken variants before dispatch. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), reviews A and C, then review B, then one Codex review, which the agent asks for through its check file (PLAN-078). Review A runs in Claude Code on your second Claude account (PLAN-093), review B in the `agy` CLI on the planner LXC, review C in Muse. The step closes issues #219 and #224; you tag `v7.7.2.3` and `v1.0-rc1`.

Your decisions (2026-12-14; the PR writes them into the decision log, PLAN-092 to PLAN-097):
- R12 erases only on request: a named device. The keys that nothing erases go to R17 with the rings (#258).
- The cap is 4 on boards without PSRAM; boards with PSRAM keep 7.
- The delete's test on a board: `.173`, the device `first_floor`, after a backup. From then on `first_floor` on `.173` records new points; R14's import of its backup must add the old points without overwriting the new ones.
- The comparison of a device's series with R11's backups after its ring is erased goes to R17.
- The stress test passes with the script's own gate (10,000 B) at 8 connections on `.184` and `.189`.
- Review A of a MEDIUM or HIGH step runs in Claude Code on a second Claude account (2026-12-13).
- The agent is R11's: Codex in its VS Code extension, GPT-6.2 Sol, reasoning effort Medium.
- After the stop of PR #262 (PLAN-096): Rule 40's order is kept (answer, then task; no 503); the amended prompt goes onto PR #262's branch.
- After the external round (PLAN-095): the owner check before a delete; Patch 5 (202); 409 for history reads during a delete; the stress script's login on curl's input; the key count; review A waits when the second account's allocation is spent; this bundle came from a second producer session, and a HIGH in its blind round would have stopped it for your decision.

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | The coding agent on the build host: Codex in its VS Code extension, model GPT-6.2 Sol, reasoning effort Medium. The gate record names it too |
| The planning session | The session that wrote and checks the prompt |
| The setup file | `/root/Planning-Workflow/steps/R12/r12-setup.txt`: the file that starts the agent |
| The dispatch paragraph | The text that the planning session gives you in chat: the path of the setup file and its SHA-256 |
| The gate record | `/root/Planning-Workflow/steps/R12/r12-gate-record.md`: on PR #262, the comment after the first dispatch's record, which it supersedes |
| The check file | `/root/v7723/v7.7.2.3-checks.sh`, which the setup file unpacks |
| The transport script | `/root/Planning-Workflow/steps/R12/tools/review-transport.sh`: it stages review B on the planner LXC and checks a review's answer |
| `<planner-LXC>` | The address of the planner LXC. It stays out of this repository |

## Before you start

All of this is on the build host. No step prints a secret.

1. Pull the planning repository, and check the setup file against the dispatch paragraph:

```bash
git -C /root/Planning-Workflow pull --ff-only
```

```bash
sha256sum /root/Planning-Workflow/steps/R12/r12-setup.txt
```

2. The compile gate on the build host (about 20 minutes). The first line unpacks the bundle exactly as step 0 of the setup file does; every line of its output must end in `OK`. The second builds, for the four boards, a copy of `main` with Patches 3, 4 and 5 that the prompt carries and the version 7.7.2.3; the agent writes the rest of the code. It changes nothing in the checkout and pushes nothing:

```bash
sed -n '/^0) /,/^1) /p' /root/Planning-Workflow/steps/R12/r12-setup.txt | sed '1d;$d' > /root/r12-step0.sh && ( cd /root && bash -e /root/r12-step0.sh )
```

```bash
( cd /root/config/ESP32-GW-multi-sensor && git status --short && bash /root/v7723/v7.7.2.3-checks.sh gate )
```

   Expected: a last line that begins `gate PASS:`, with the four image sizes. On `main` with Patches 3 to 5 the planning session and internal round 3 measured the C6 at 88.1 % of its slot; with R12's reference code it was 88.4 %. If it prints `⛔ CHECKPOINT FAILED`, do not dispatch: paste its output into the planning session.

3. The CI runs on `main` must be at most 7 days old on the day of dispatch (PLAN-034). Browser Tests run 49270103530 and ESP32 Gateway CI run 49270103560 ran on `cdaac28` and count until 2026-12-21. After that day, start both from the Actions tab on `main` first.

4. For review B, the link to the planner LXC as for R11 (`Docs/operator/R11-v3-migration.md`, "Before you start", item 6). In each new shell in which you run the transport script:

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

```bash
export REVIEW_SSH=agyrev@<planner-LXC>
```

5. Note your plan usage now (the Codex usage page): the record's metric line asks for it.

6. A backup of the three satellites in the format that the import reads, with the date in each name (PLAN-094), on the day of dispatch. R11's backups (`/root/backup-r11/history-<n>.csv`) have no date: keep them as they are.

```bash
mkdir -p /root/backup-r12 && cd /root/config/ESP32-GW-multi-sensor && for ip in 184 173 189; do python3 scripts/history_backup.py export --host http://192.168.120.$ip --output /root/backup-r12/history-$ip-$(date -u +%Y-%m-%d).csv; done
```

   Expected: three lines that begin `Exported`. `history-173-<date>.csv` holds `first_floor`'s points from before the delete: R14 imports them back.

## Steps

1. Paste the dispatch paragraph into a new agent session.
2. PR #262 already holds the gate record of the first dispatch as its first comment. Post the amended gate record as a new comment; it begins with a line that says it supersedes the first one (PLAN-096):

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R12/r12-gate-record.md
```

3. Stay near the build host while the agent works on the boards (Task Group 5, about one hour):
   - `.184`: `dev before` (it saves the board's history in `/root/v7723/dev-192.168.120.184-<date>-before/`), upload, `dev after`, then `stream` (the live stream stays open while new connections close idle ones, about 1 minute), then `stress` (8 connections at once, five times).
   - `.173`: `dev before`, upload, `dev after`, then `delete`: it erases `first_floor` on `.173` and checks that nothing else changed.
   - Only then `.189`: `dev before`, upload, `dev after`, `stream`, `stress`, then `proxy` (`.191` serves `.189`'s history).
4. Your look at the live view, when the agent asks for it after `.189`: open `http://192.168.120.189/dashboard` in a browser, wait until the page has loaded, and watch the live values for 2 minutes. They must keep changing, and the page must never show `reconnecting...`. Then paste one line to the agent: `live view .189: ok, <date and time>`, or `not ok` with what you saw.
5. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over.
6. After the inline round and the agent's assessment: reviews A and C, side by side.

   Review A, with Claude Opus 5.5, in a new Claude Code session on your second Claude account, outside the build host:
   1. On the build host, run the first block below. It runs the block `reviewa <PR#>`, which checks the review file and the prompt at the head and screens the PR, and writes the line of review A into `/root/v7723/reviewa-<PR#>/message.txt`. It needs no SSH: nothing of review A goes to the planner LXC. If it prints `refused`, run no review A: paste the line into the planning session.
   2. Give the new session the first line of that file and nothing else. It reads the PR on github.com at that commit and returns `review-a.md`.
   3. Save the answer on the build host as `/root/v7723/review-A-<PR#>.md`, run the second block, and post with the third after `transport PASS`.

```bash
bash /root/Planning-Workflow/steps/R12/tools/review-transport.sh send A <PR#>
```

```bash
bash /root/Planning-Workflow/steps/R12/tools/review-transport.sh check A <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7723/review-A-<PR#>.md
```

   If the second account's allocation is spent, review A waits until it is back (PLAN-095): no other venue. Tell the agent in one line that review A waits.

   Review C, in Muse, in a new session on a machine that is not the build host: paste the line below with the PR number in place of `<PR#>`. Save its file on the build host as `/root/v7723/review-C-<PR#>.md`, write a bot's name without an at sign if the file has one, run the block `screen` on it, and post it after `screen PASS`.

```text
Review C of pull request #<PR#> of GCV-Sleeper-Service/ESP32-GW-multi-sensor. Read https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/blob/feature/v7.7.2.3-per-device-delete/prompts/phase7/v7.7.2.3-review.md: its common part, its checks of this step and part C, and follow them exactly. You are review C. Return your review as one Markdown file; post nothing on the pull request.
```

```bash
bash /root/v7723/v7.7.2.3-checks.sh screen /root/v7723/review-C-<PR#>.md
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7723/review-C-<PR#>.md
```

   When both are posted, paste the review line (below) to the agent.

7. Review B, after the agent's assessment of reviews A and C, with Gemini 4 Neon, effort High, in the `agy` CLI on the planner LXC, exactly as on R11's page, step 6, with `R12` in place of `R11` and `/root/v7723` in place of `/root/v7722` in its paths:

```bash
bash /root/Planning-Workflow/steps/R12/tools/review-transport.sh send B <PR#>
```

```bash
bash /root/Planning-Workflow/steps/R12/tools/review-transport.sh fetch B <PR#>
```

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7723/reviewb-<PR#>/comment.md
```

8. The Codex request (PLAN-078): you post nothing. After its assessment of review B the agent runs the block `codexask`, which posts the one request, then the block `codex`. Never post the request by hand.
9. After the Codex round the agent runs `body <PR#> final` and posts its last line. Do the checks of "Before you merge", then merge. Note your plan usage again.

Steps 2 to 9 need the build host, the boards, the planner LXC, the PR or your logins: the planning session could not run them. It checked the `gh` lines against the GitHub CLI manual and the check file, the board lines against `AGENTS.md`, "Device Testing", and ran the transport script against stand-ins for `ssh` and `gh` in R11.

## Amendment 1 (2026-12-15, PLAN-097)

Reviews A and C of PR #262 found that the key count (`/api/storage-stats?keys=<device>`) read the store without its lock, so a whole delete at the same moment could crash the board. The fix is one handler; its image is new, so the agent tests the three satellites again.

1. On the build host: pull the planning repository, check the SHA-256 of `/root/Planning-Workflow/steps/R12/r12-amend1-setup.txt` against the amendment's record, and give the agent the amendment's paragraph from that record.
2. The agent copies the amended prompt, check file and five supplied files onto PR #262, fixes the handler, builds the four images, and runs Task Group 5 again: `.184`, then `.173` with a second delete of `first_floor` (it holds only the points recorded since the first delete; the agent's block backs them up first), then `.189`. Stay near the build host for about an hour, as in step 3.
3. Look at `.189`'s live view again for 2 minutes and give the agent your line `live view .189: ok`, as in step 4.
4. The first round's backups and lines stay in `/root/v7723`; nothing of them is deleted.
5. Then review B, as in step 7.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR.
- Every check on the PR is green.
- The Codex request is on the PR once, and the Round Summary has the row `Codex` with the commit that Codex reviewed.
- No review and no comment holds a login.
- The PR body shows a line that begins `dev PASS:` with `after` for each of the three boards, a line that begins `delete PASS: first_floor on 192.168.120.173`, a line that begins `stream PASS:` and a line that begins `stress PASS:` for `.184` and for `.189`, `proxy PASS`, and your line `live view .189: ok`.
- `fleet` shows `.191` on v7.7.2.1 and the three others on v7.7.2.3.

## After the merge

1. Update the checkout, tag `v7.7.2.3` and `v1.0-rc1` on the merge commit, and check that #219 and #224 closed:

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

2. Copy `/root/v7723` off the build host: it holds the backups of the three boards from before their upload.
3. Tell the planning session that the PR is merged, with the time, your plan usage of each sitting and any stop on an allowance. Next is R13.

## If a delete fails

`/api/storage-stats` shows `persist_v3.delete` with `"state": "failed"` and the number of keys erased and failed. The device's index keys go last, so the device still shows; run the same delete again yourself, with the Delete button of the device in the settings panel (you, not the agent: the agent never sends a delete, and its block never sends one twice), and post the panel's result line as a PR comment. If the board restarted during a delete (a power cut, a crash), the state reads `none` after the start while the device still shows its dates in the settings panel: run the same delete again; it erases what is left. If it fails again, stop and paste the part `persist_v3` into the planning session.

## If a board does not start

Flash its last working firmware over USB (v7.7.2.2 from its tag) and import nothing: its history is still on the partition, which the upload does not touch. Paste the serial log into the planning session.

## If something goes wrong

Stop the agent, keep `/root/v7723`, and paste the last block line into the planning session.
