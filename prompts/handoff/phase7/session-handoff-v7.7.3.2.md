# Session handoff - v7.7.3.2 (R16)

_Written 2026-12-18 by the planning session, in R16's first producer session, from the template of HowTo v2.3.1 `templates/session-handoff.template.md`, in the form of `prompts/handoff/phase7/session-handoff-v7.7.3.1.md`. It states the design and the decisions of the step, not its results: the results are in the session log and the record of v7.7.3.2. Amend it inside any later PR that changes these assumptions._

## State snapshot this step was written against

| Item | Value | Source |
| --- | --- | --- |
| Version on main | 7.7.3.1 | `VERSION` |
| Commit on main (SHA) | `8826d63` (R14b, PR #297, 2026-12-18). If `main` moves before the day of dispatch, the planning session renders the package again with the new commit (the prompt's prerequisite and the setup file) | `git rev-parse --short origin/main` |
| Last verified | 2026-12-17: .191 on v7.7.3.1 (firmware `0c90e546acbb`), migration `none`, stress reading 9,880 B; .184, .173 and .189 on v7.7.3.1 since 2026-12-16 | `CURRENT-STATE.md`, lines 3 and 4 |
| Deployment targets (name → address → deployed version), in this order | `sat-c6-4m-184` → 192.168.120.184 → v7.7.3.1; `sat-s3-4m-173` → 192.168.120.173 → v7.7.3.1; `agg-s3-16m-1` → 192.168.120.191 → v7.7.3.1; `esp32-c3-multi` → 192.168.120.189 → v7.7.3.1. Not a target: `sat-esp32-4m-170` (v7.7.1.3, retired, PLAN-050; out of the build host's `fleet` list before the step); .180, .181, .192, .194 (unreachable or not on project firmware) and the reserve .185 | `CURRENT-STATE.md`, "Board Fleet"; the operator's `fleet` output of 2026-12-18 and of the day of dispatch |
| Measurements this step depends on | The C6 image of .184 at v7.7.3.1: 1,566,448 B, 88.5 % of 1,769,472 B (the stop of PLAN-077, restated in PLAN-120, is 1,592,524 B, 90 %). The planning session's compile gate of this step's reference (ESPHome 2026.4.1, placeholder secrets, 2026-12-18): C3 1,468,496 B (83.0 %), C6 1,568,528 B (88.6 %, 23,996 B under the 90 % stop), S3 1,338,352 B (75.6 %), aggregator 953,568 B (30.3 % of 3,145,728 B). `min_free_heap` of .189: 8,088 B, the lowest of the four (`fleet`, 2026-12-18); .191's stress reading: 9,880 B on v7.7.3.1. The agent measures its own images | the gate record of R16; `Docs/changelog.md` v7.7.3.1; `CURRENT-STATE.md:3` |
| Backups this step reads | None: before each upload the block `dev <IP> before` exports every device of the board to `/root/v7732/<IP>-<YYYY-MM-DD>-before.csv` with tag `v7.7.3.1`'s script (the recovery copy) and to `-before-branch.csv` with the branch's. R14's `/root/v7731` and R14b's `/root/r14b` are copied off the build host before dispatch | R16's check file, the block `dev` |

## What this step does

- **The bundle of #221 (PLAN-119).** Client-side, on v7.7.3.1's import sessions, one per device and metric, with no new firmware route. `scripts/history_backup.py import` restores every series of one long-format file in one run. A begin answered 409 `History store busy` is sent again after its `Retry-After`, at most 3 times; a begin answered 409 `Import in progress` again every 10 s, at most 7 times, then the run stops (`import: FAIL <label>: the board still had another import open after 7 retries (409 Import in progress); no later session was sent`). After a refused or unanswered data request no finish is sent; the board keeps that session open until it expires (60 s without data), and the next begin waits it out. Every run whose session loop started prints `import: TOTAL <k> session(s): sent=… written=… kept=… invalid=… span=… full=… room=…` right before its one last line; points refused as `invalid`, `span` or `full` give `import: WARNING <x> point(s) were not written: …` and the run still ends PASS when every session is `done`; the first session with `room` above 0 stops the run with FAIL. A rerun is the way to resume; there is no state file. `check` and `import` warn of points more than 900 s ahead of the host's clock before any POST, and send no value with a `+`.
- **The dashboard (PLAN-119, #274).** The import panel retries, stops and totals as the script does (the heads `Import complete: `, `Import complete with warnings: `, `Import finished with errors: `, `Import stopped: `), names the points it dropped by cause and the points ahead of the browser's clock in its confirmation, refuses a file above 32 MB before it reads it, and disables every Delete button while it runs. A done delete whose history reload fails reads `Deleted the history of <id> (<n> keys). History not reloaded: <message>; reload the page.` The new button "Backup (all devices)" writes `gateway-backup-<slug>-<YYYY-MM-DD>.csv` in the script's long format, byte for byte; the old "Export All" stays, and it is lossy (one decimal), not a backup. Under the cut line (PLAN-119) the button leaves the step and goes to an issue; #221 still closes.
- **The clock guard (PLAN-114).** The firmware's import writes a point only when the board's clock is valid and the point is at most 900 s ahead of it; a refused point counts `invalid`. `DEV3_FUTURE_SECONDS` (86,400 s), `dev3_epoch_valid_()`, the import horizon, the hourly writer, the reader and the migration keep the one-day bound.
- **Patch 7 (#276, PLAN-106).** Supplied finished vendor code in the shape of Patch 4: a stuck event stream keeps its descriptor, sends nothing more and is shut down by Patch 4's work item on the HTTP task; only `destroy()` clears the descriptor; the main loop deletes the object only with no item pending, and only the main loop touches `sessions_` (new streams go through a list under a mutex). No new HTTP status, no header change. Its warning `Stuck EventSource connection after <n> failed sends; shutting it down on the httpd task` marks each image. The patcher applies and checks Patch 7, and `--check` tests every status line of Patch 6 (#275 item 4).
- **The fixes.** #273: `/api/v2/live` prints an integer `timestamp` (the compile-time guard waits for the ESPHome upgrade). #275: the `+` sign, the regression tests, the recovery after a data failure, the Patch 6 check, one grammar table for the firmware's parser, the mock and the script's fake board, the range of 4,096 windows stated, `devices[].span` documented as refusal events. #277: the BLE sample reaches `add_sample()` only inside the range test, in the generator and the C3 YAML. #278: a ping session starts with no stale token, only the active session's callbacks count, and a late callback or token of an older session never ends or changes a later cycle; a timed-out cycle records nothing (PLAN-117). #279: `send_json_error_()`'s `Retry-After` value lives until the response is sent.
- **The 503 test (PLAN-113, PLAN-101).** `t16_http` drives the real `init_response_()` of the committed override and the real handlers of both history routes: 503 `Migration in progress` with one `Retry-After: 30` while the migration runs, 409 `Delete in progress` while a delete is reserved, 200 in every other view.
- **The host tests (PLAN-119).** A new kind of file: `tests/host/`, one runner, `bash tests/host/run-host-tests.sh`, six tests each built plain and with AddressSanitizer, UBSan and LeakSanitizer, against code that each test's cut script takes from the tree by quoted whole lines. They stay on `main` as regression tests; no CI job runs them yet.
- **The check file's gaps of #298.** `saved` needs `writes_ok` equal to the hourly cycles since the boot (since its delete, for a device that `trip173` deleted) and `writes_failed` 0; `body <PR#> final` tests the live PR title and the first line under `## Pre-Implementation Verification`; `D` compares the session log's `## Kept evidence lines` with the 39 kept lines, one for one.
- **Boards (PLAN-120).** Builds first, each with the block `image` (95 %; the C6 also 90 %; `Import queue full` and Patch 7's warning in each image). Then .184, .173, .191, .189, in this order. Each upload starts in minutes 12 to 50 (UTC) and within 30 minutes of the board's `dev before`. On every board: `dev after`, `live`, `count` (a read-only key count of every persistent device), `bundle` (export, import of that file, export, compare within 0.005, PLAN-115; minutes 12 to 40), `saved` (the first hourly saves after the upload). `stall` and `stream`, `stress` on .184; `stall` and `trip173` (two exports compared both ways and counted against a read of each series; two devices deleted one after the other and imported back from the first export) on .173; `stress` as a reading on .191; `stream` and `stress` on .189, then `proxy`. The upload to .191 waits for `saved` of .184 and .173; the upload to .189 for `saved` of .191 and the operator's line `live view .191: ok, …`; the operator also looks at .189's live view. About 3.5 to 4 hours in one sitting. `min_free_heap` below 1,024 B at a reading of .184 or .189 stops the step (PLAN-046).

## What this step does NOT do

- No new firmware route, no new key, no change of a blob, a magic, `DEV3_VERSION` or the store's format: v7.7.3.1 reads every key that v7.7.3.2 writes (the block `format`), so the way back is v7.7.3.1's image.
- No delete on .191 or .189; no stalled client on .191 or .189; no night with a sleeping browser on any board (PLAN-120).
- No firmware retry of an hourly save that meets a running import (a row of `CURRENT-STATE.md`); no change of `handle_add_satellite_()` (#290, PLAN-116); nothing of #271.
- No census, no ring retirement: R17 (PLAN-100). No clock rule for the reader and the boot restore: R17 takes the persisted range, the clock rule waits until after v1.0 (#259).
- R-1 of Patch 7 (a send between IDF's close and `destroy()`) stays, tracked in #315; R-3 (`shutdown()` may wait up to 20 s when the heap cannot give the FIN segment) stays as the LRU purge's `close()` does today.

## Risk tier and why

MEDIUM (process guide §3.1; plan of record row 19; PLAN-119): one PR, two producer sessions, a written cut line. The firmware changes are small and tested on the host (the import's guard in the batch, two handler functions, the ping adapter, the BLE lambda); Patch 7 is vendor code supplied finished and tested (PLAN-106); the clients change most. The prompt gives the interfaces and the tests; the agent writes the code. The planning session wrote a reference, compiled it for the four builds and ran every test with its broken variants before dispatch.

## Critical rules that apply

| # | Rule | Why here |
| --- | --- | --- |
| 40 | No NVS write, erase, initialization or commit on the HTTP task (PLAN-075) | The import's handlers keep queueing in RAM; Patch 7 makes no NVS call; `handle_add_satellite_()`'s departure is recorded, not copied (PLAN-116) |
| `AGENTS.md`, "POST Content-Type" | `application/x-www-form-urlencoded`, `body: 'a=1'`; curl `-d 'a=1'` | The import's POSTs from the panel and the script |
| `AGENTS.md`, "Auth Pattern" | Management routes behind the login; `authFetch()` | The import routes, the delete, the key count, the backup's history reads |
| `AGENTS.md`, "Streamed Responses" | History is streamed in chunks | The backup reads `/api/v2/history/<device>/<metric>` one series at a time; a cut answer gives no file |
| `AGENTS.md`, "external_components Block" | The 16 KB httpd stack override must be compiled | Each image holds Patch 7's warning text, which proves the override was compiled |
| SEC-003 | No secret in a command argument | The script and the blocks read the login from `$ESP_USER` and `$ESP_PASS` only |
| 2, 4, 58, 63, 64 | The version bump by the script; preflight; generated files from their sources; the session log; counts from the prompt | As in every firmware step |
| PLAN-046, PLAN-047, PLAN-077 | The heap floor of 1,024 B; an image above 95 % of its OTA slot stops; the C6 image of .184 also above 90 % | .189's `min_free_heap` is the lowest of the fleet; the C6 image is the closest to its limit |
| PLAN-050 | .170 is retired | Never flashed, tested or polled; out of the build host's `fleet` list |

## Risks and mitigations

| Risk | Trigger | Mitigation |
| --- | --- | --- |
| Patch 7 closes a stuck stream too early or never | A browser tab that sleeps on a board | `t16_event_stream` under AddressSanitizer on the supplied file (and its failure on `main`'s); the block `stall` on .184 and .173; the operator watches .191 and .189 for a day after the merge, because the first real sleeping browser is production (PLAN-120) |
| The import refuses good points | A board clock behind the host's | The guard needs a point more than 900 s ahead of the board's own clock; `check` and the panel name such points before they send; refused points count `invalid` and the run ends PASS with the WARNING |
| An import on a production board breaks a board or its history | The non-destructive import on .191 and .189 | Export first (two scripts); the import keeps every stored point (`replace=false`) and erases nothing; the compare within 0.005 after it; no delete on .191 or .189; the heap floor on .189 |
| `full` points in a same-file import | Points that do not fit their window | Recorded with the WARNING, not a stop: that a same-file import gives `full = 0` is not proven (PLAN-119) |
| A production board flashed before the test boards proved the firmware | An upload to .191 or .189 too early | `dev 192.168.120.191 before` and `dev 192.168.120.189 before` stop unless every kept line of the boards before, `saved` included, names the head's firmware; `.189` also needs `live view .191: ok` |
| An hourly save skipped | An import or an upload across minute 10 | The windows: uploads in minutes 12 to 50, `count` 12 to 55, `bundle` 12 to 40; `saved` counts every cycle since the boot, and for a device that `trip173` deleted every cycle since its delete |
| The C6 image passes 90 % | Patch 7 and the clients' code | `image c6` stops; .184 then stays on v7.7.3.1 and .185 takes its place after a profile and a re-audit (PLAN-120) |
| A gate passes on a run that did not happen | Kept lines written by hand | `D` and `body <PR#> final` compare the session log's section with the kept files one for one (#298) |
| A firmware correction after a board was flashed | A finding of a review | Every block of every board flashed so far runs again, in order; after .189's upload all four, because R16 sent no delete to a production board (PLAN-120) |

## Context that carries forward to the next step

- The next step is R16b (LOW; PLAN-121): one script-only pull request with no firmware, no flash and no version change, for the manifest validators (#300), `scripts/history_backup.py` with a `--device` that matches nothing (#301), #270 and the script part of #271. R17 follows it.
- From the audit of `main` `8826d63` of 2026-12-18 (PLAN-121): this step fixes none of its findings. R17's first firmware items are #302 and #303; its bundle takes the items of #258's comment 7863095663, each of its per-device compares needs at least one point, and until #302 is flashed an export before a destructive step is taken twice and compared (R16's `trip173` does so already, both ways, with a count of each series); its issue sweep decides #304, #311, #312 and #313.
- R17 (v7.7.3.3, HIGH, Phase 7 closure): its compile gate first; the census; each device's ring is retired only after that device's export taken on v7.7.3.2 was imported and every ring point is in v3 at the same epoch with the same value, within 0.005 (PLAN-100, PLAN-115); on .191 the migration state `none` with no `hist_meta` counts as done (PLAN-113); the stress gate of 10,000 B on .189 and .191, with a reading of .191 before its upload.
- The import of v7.7.3.2 is how a ring's points reach v3 before R17 erases the ring; the script restores a whole board in one run and resumes by a rerun.
- The host tests under `tests/host/` stay as regression tests; a later step gives them a CI job.
- After v1.0 (PLAN-118, PLAN-121): the live values (#280, #281, with #309 and #310) before Phase 8.0; the aggregator step (#295, with #290 and #289, and #305 to #308); the races #291 and #292 in v1.1 (#296, with #299); #314 in the ESPHome upgrade spike; #293 with #259's clock rule; #294 with the next edit of the generator's 15-minute lambda; R-1 with the ESPHome upgrade (#315).

## Open questions for the operator (answer before dispatch)

1. The model of review C in Muse, and review B's fallback surface if `agy` cannot run (named at dispatch).
2. The estimates of the three new rows of the plan's section 9 (the live values, the aggregator step, the races of v1.1), given at R16's gate (PLAN-118).
3. Row 18a's cell `planning 2, operator 2`: the gate record's fixed value; correct it there if it is wrong.
4. `<LESSON-ID>`, the id of the lesson of #298 item 4 (`LESSON-OPS-<n>`), before the Codex round: the block `codexask` stops without it (contract rule 8.6).
5. The day of the external audit with GPT Astra: a day without a dispatch.

Every other choice is decided: the operator's answers of 2026-12-17 and 2026-12-18 (PLAN-114 to PLAN-121).
