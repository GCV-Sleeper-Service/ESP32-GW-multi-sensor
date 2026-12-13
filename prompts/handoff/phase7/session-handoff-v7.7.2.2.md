# Session handoff - v7.7.2.2 (R11)

_Written 2026-12-12 by the planning session for R11, from the template of HowTo v2.3.1 `templates/session-handoff.template.md`. It states the design and the decisions of the step, not its results: the results are in the session log and the record of v7.7.2.2. Amend it inside any later PR that changes these assumptions._

## State snapshot this step was written against

| Item | Value | Source |
| --- | --- | --- |
| Version on main | 7.7.2.1 | `VERSION` |
| Commit on main (SHA) | `f471381` at production; the pre-dispatch gate records it again on the day of dispatch | `git rev-parse --short origin/main` |
| Last verified | 2026-12-11: .184, .173, .189 and .191 on v7.7.2.1; this step flashes .184, .173 and .189, and .191 stays on v7.7.2.1 (PLAN-089) | `CURRENT-STATE.md`, line 3 and "Board Fleet" |
| Deployment targets (name → address → deployed version) | `sat-c6-4m-184` → 192.168.120.184 → v7.7.2.1; `sat-s3-4m-173` → 192.168.120.173 → v7.7.2.1; `agg-s3-16m-1` → 192.168.120.191 → v7.7.2.1; `esp32-c3-multi` → 192.168.120.189 → v7.7.2.1. Before the dispatch the operator imports .189's history into .184 and .173. Not a target: `sat-esp32-4m-170` (v7.7.1.3, retired, PLAN-050); `sat-c5-8m-180` (v7.6.10.1) | `CURRENT-STATE.md`, "Board Fleet"; the operator's `fleet` output on the day of dispatch |
| Measurements this step depends on | The planning session's compile gate of 2026-12-12 at `main` `f471381`, with this step's narrowed code, ESPHome 2026.4.1 and placeholder secrets: C3 image 1,458,032 B (82.4 % of 1,769,472 B), RAM 60,884 B; C6 of .184 without the native API 1,557,968 B (88.0 %; the stop of PLAN-047 is at 90 %); S3 of .173 1,329,408 B (75.1 %); aggregator 956,240 B (30.4 % of 3,145,728 B; built, not uploaded). The operator's `/api/storage-stats` of .189 of 2026-12-09: the old engine holds 1,080 of 1,080 segments, and 11,780 of 16,128 entries are used. The same code on ESP-IDF 5.5.4's own NVS, built for a host, on a store of that size: the migration wrote 70,697 times and erased 358 sectors, the rings stayed, and the used entries fell from 11,780 to 9,138; with the rings of a board with PSRAM (.173-like, 1,228 free entries before), 184,855 writes and 829 sector erases, from 14,900 used to 12,258; 2,600 hours in service after it kept office 56 to 70 days and `wan_ping` 12 to 25, with every hourly cycle ok. No duration, heap or stack value is measured before the step: a host has no flash timing | the gate record of R11; `prompts/handoff/phase7/phase7-batch3-assumption-audit.md` §0 |

## What this step does

- Adds the v3 store: one blob for each persistent device and each 6-hour window (412 B, 15 NVS entries, 2 rows of 24 points). The key of a window comes from its time, `d3_<hash>_<window mod 4096>`; each device has a meta `m3_<hash>`, whose `newest_window` is the newest window written. There is no ring, no cursor and no mark of the last persisted epoch (PLAN-067).
- No retention by the clock (PLAN-089 (c), choice B): v3 keeps what fits. After the migration is `done`, a device whose write finds fewer free entries than the page tails, the guard of 252 and the room of two windows and a meta erases its own oldest windows first, at most 2 a cycle and 64 lookups, never `newest_window` nor the lowest window of its RAM points, the erase before the meta's new `oldest_window`. On the host run (2,600 hours in service, 512 KiB) that kept office 70 days and `wan_ping` 25 with the rings of a board without PSRAM (.184, .189), and office 56 days and `wan_ping` 12 with the PSRAM rings of .173 (34 pages): each device erases its own oldest windows, so `wan_ping`, which the migration does not fill, stays shorter. A key that holds another window is never overwritten.
- The hourly persist writes v3 only: it puts every valid point of RAM into its window, writes the windows that changed, reads each back, and never changes a point that v3 holds; a window whose key holds another window is passed and counted in `rejected`. It feeds the main loop's watchdog before each device and each window. While a task of the migration waits or runs it writes nothing (`busy`): the points stay in RAM for 24 hours. Both old writers stop; their code stays until R17, and nothing calls it.
- Migrates the old engine once, in a FreeRTOS task of its own (Rule 40) that the boot starts when `hist_meta` exists or a run did not end. A first pass reads `hist_meta`, every old segment and the v3 windows they map to, and writes nothing; it refuses the run when a batch would refuse a point (not valid, a 25th epoch of a row, a key that holds another window, windows of a device that span 4,096 or more, more than 16 windows of a device out of time order). Then the batches: oldest first, up to 6 segments, fewer when the room is short (`no_room` counts a run that could not take one); each writes its v3 windows, reads them back and compares, saves `hist_meta`, and only then erases its segments. The end of the old engine's part converts every `seg_` key that `hist_meta` no longer counts (an orphan of a power cut, or a segment that the old engine's boot restore dropped from its meta, BUG-048), newest first, with fill, before it erases it, and then `hist_meta`. The state is `m3_mig`, shown as `persist_v3.migration` in `/api/storage-stats`: `none`, `waiting`, `running`, `done` or `failed`.
- The v2 rings (`dm_`, `ds_`) stay as they are (PLAN-089): no code of this step reads them for the migration or erases them, but for `POST /api/delete-data`, which erases the whole partition. The reader and the boot restore read them as v7.7.2.1 did. R12 erases a device's ring with its delete, and R17 retires the rings (#258).
- Precedence, for one device, metric and time (PLAN-087; issue #254): the old engine's point wins over v3; the reader serves a ring point where v3 has none, and v3 wins over a ring point.
- A run that stopped shows `failed`, and the next hourly tick starts another run under the v3 lock: one attempt an hour. An NVS error, a failed write or a failed compare stops a batch with nothing of it erased. One probe reads the state: an NVS error shows `failed`, never `none`.
- Both history routes, `/api/v2/history/<id>/<metric>` and `/history/<id>/<type>`, read through one reader: the v3 windows, what the migration has not converted yet, the rings, then RAM; rising times, each once. The CSV lines do not change. `handle_history_()` no longer opens through `open_history_nvs_()` (the row "R10 internal audit round 2, F11" of `CURRENT-STATE.md`).
- While the migration runs, both history routes answer 503 with `Retry-After: 30`, and `POST /api/delete-data` answers 409 while a task of the migration waits or runs. A read that meets an NVS error, or a store that changed under it, ends the connection without the last chunk, so that a client never takes a shorter history for a whole one. The change counter moves at both ends of every batch, every lock of the end of phase 1, the erase of `hist_meta`, each erase for room and the delete.
- `POST /api/import/begin` answers 409 until R14 (after the login check).
- The old restore's open no longer erases the partition when its initialisation fails (PLAN-087, k): history persistence stays off until the operator acts.
- The boot restore also fills RAM from the 5 newest v3 windows of each device.
- `/api/storage-stats` gains `persist_v3` (per device `evicted`; the migration's `no_room` and `occupied`); the objects `history` and `persist_v2` stay.
- Closes, of issue #248, the v3 side: B6, B11 and the v3 parts of B7 and B9; the rest moves to #258. Closes both items of issue #254.
- Uploads in the order .184, .173, .189; .191 stays on v7.7.2.1 until R14 (#260). The way back, export on v7.7.2.2, v7.7.2.1, import, is exercised once on .173 before .189 is flashed.

## What this step does NOT do

- No removal of the old engine's code or of the rings' code: the plan of record gives the old engine's code to R17.
- No import on v7.7.2.2: R14. No per-device delete: R12.
- No change of the dashboard. The settings panel keeps reading the old engine's numbers and shows "0 / 1080" segments and "45 days" after the migration: R12 (PLAN-087).
- No CSV export of `wan_ping` (R14): its check reads `/api/v2/history`, and a rollback loses its history.
- No change of a partition table.

## Risk tier and why

HIGH (PLAN-017, plan of record row 15): the step converts stored history on the production boards and erases the old keys, and its code runs at boot and every hour. The prompt carries the finished code; the planning session compiled it for the four builds and tested it on a host before dispatch (the host test H4, with a power cut at every write and erase of a run), and R11 may use a fourth producer session, and a fifth if needed (PLAN-088).

## Critical rules that apply

| # | Rule | Why here |
| --- | --- | --- |
| 40 | No NVS write, erase, initialization or commit on the HTTP task; a read-only, streamed read may run in a handler (PLAN-075) | The migration is a task of its own; the delete stays in its task; the reader opens its own read-only handle, streams in chunks and yields |
| 61 | `maybe_yield_nvs_scan_()` in every NVS scan loop | The migration and the reader |
| BUG-082 (`AGENTS.md`, "Streamed Responses") | Chunked answers, never a whole history in RAM | Both history routes |
| 2, 4, 58, 63, 64 | The version bump by the script; preflight; the assembled header comes from the fragments; the session log; counts from the prompt | As in every firmware step |
| PLAN-047, PLAN-051 | An image above 95 % of its OTA slot stops; the C6 image of .184 also above 90 % | The C6 image is the closest to its limit |
| PLAN-050 | .170 is retired | Never flashed, tested or polled |
| PLAN-052, PLAN-067 | .184's `min_free_heap` at least 1,024 B right after its migration and 24 hours later | The floor of a board without PSRAM; the merge waits for the second reading |

## Risks and mitigations

| Risk | Trigger | Mitigation |
| --- | --- | --- |
| The migration loses or changes a point | A defect of the conversion, or a cut between a write and an erase | Nothing is erased before its points are in v3, read back and compared; H4 cuts a run at every write and erase; `dev <IP> after` compares each series with the export taken right before the upload; the test boards migrate .189's real history first |
| A board holds a point that v3 cannot take | A time before 2024 or more than a day ahead; more than 24 times in one window | `dev <IP> before` checks the exports before the upload and stops; on the board the run stops with nothing erased, and the export stays complete |
| A migration stays `failed` | A point that v3 does not take, a key that holds another window, no room, an NVS error | The way out (operator page, "The way out of `failed`"): on v7.7.2.1, one import of the backup that `dev <IP> before` took right before the upload and checked against the board's series; no merge (PLAN-089 (e)); the failed state's export alone can miss points, because until the migration ends the reader can leave out a ring point in a gap of the old engine, show the first of two old values of one time, and miss a segment that `hist_meta` no longer counts. Meanwhile the writer keeps persisting as long as the room allows |
| The partition has no room during the migration | A full store, as on a board with PSRAM rings | `dev <IP> before` asks for 1,200 free entries; a batch is admitted by what it needs and shrinks to the room; the hourly writer writes nothing while a run is open |
| The hourly cycle or the boot trips the watchdog | A long flash operation on the main loop | The cycle feeds the watchdog before each device and records `last_ms`; the block `cycle` checks that the board did not start again |
| A board without PSRAM runs out of heap | The v3 engine's buffers | .184 first; its `min_free_heap` right after the migration gates .189; `c3heap` on .189; `c6day` before the merge |
| A client takes a short history for a whole one | A read during a batch, or an NVS error | 503 while the migration runs; a failed read ends the connection without the last chunk |
| The rollback does not work | The export or the import after the migration | Exercised once on .173, after one reboot on v7.7.2.2, with points written after the migration in each series, before .189 is flashed (PLAN-087, l) |
| .184's image passes 90 % of its slot | Code growth | The block `image c6` stops; the operator decides (PLAN-051) |
| A board does not start after its upload | Any | .184 and .173 first; the operator stands by with a USB cable and the backups |

## Context that carries forward to the next step

- R12 (v7.7.2.3, MEDIUM) is next: the per-device delete and the socket cap. Its PR writes R11's count of sessions into the plan of record (PLAN-045).
- For R12: keys that nothing erases, the `d3_`, `m3_` and `ds_` keys of a device that left a board's manifest, and `seg_` keys without `hist_meta`; and the settings panel's old numbers (PLAN-087).
- The import answers 409 until R14. Until then the way back from v7.7.2.2 is: export, upload v7.7.2.1, import by the multi-sensor route. On v7.7.2.1 the import erases the partition first, v3 keys included. It loses by design (PLAN-087): `wan_ping`'s history; the hours beyond the newest 1,080 that hold points; the points without a value; a fifth point of an hour and series; values outside the import's range. A file of one sensor takes the single-sensor route, which does not erase first and is not the way back. Points written between the upload and a failure are not in the backup: the failed state's export is kept beside it and never merged (PLAN-089 (e)). .191 has no CSV way back and stays on v7.7.2.1 (#260). Going forward again, v7.7.2.2 migrates again at boot.
- R14 changes the import handlers, which still open through `open_history_nvs_()` (`AGENTS.md`, Rule 40).
- R17 removes the old engine's code (plan of record, R17). The code of the per-device rings stays with it until then: after this step the boot still runs both old restores, the reader still reads the rings, and the migration reads the old engine's keys.
- The counters `old_segments` and `points` of the migration can undercount after a power cut inside a batch: a batch that runs again counts once; `old_segments` can also count a segment twice after a cut between the meta's write and the erase.
- ESP-IDF itself may erase a damaged blob of several pages inside a read, also through a read-only handle: Rule 40 binds the application's calls, not IDF's own repair.
- A clock that ran ahead and was taken as valid leaves points in future windows: the reader hides them while the clock is right, the erase for room takes them last, and they can keep real points of the same epochs out later (#259, R17).
- A delete whose erase succeeded and whose start of the partition then failed leaves each device's RAM status until the next boot; history is off then (operator page, "If the history partition does not start").
- On a 4 MiB partition one device can come to hold more than 1,024 days, and its windows would then share keys (#260, R14); the 512 KiB boards of this step hold about 70 days of office (.184, .189) and 56 (.173).
- `dev <IP> before` stops a board with fewer than 1,200 free entries: in the host model a full old store needs 1,133 to 1,175 for its migration to reach `done`, by where its newest segment ends in a window (internal round of session 35, F2); .173 had 1,228 (review 1). The checks use `dropped`, `invalid`, `occupied`, `no_room` and `old_unreadable`, the comparison of the exports, and the backup against the series saved on their own.
- While a migration waits or runs the writer writes nothing; after a run that stopped it writes only while at least 1,272 entries are free (the migration's room), and erases nothing for room. The points stay in RAM for 24 hours and the next cycles write them. On .173 (1,228 free before the upload) a `failed` run therefore stops every write: the operator page asks for a decision within 24 hours (internal round of session 35, F3).
- The reader serves a ring's points where v3 lacks a time (#254, item 2), and the rings are kept: inside a ring's span (the last 24 hours before the upload on .184 and .189, about 5 days on .173) a point that the migration failed to write would still be served, so `dev <IP> after` cannot see its loss there. The host test and the NVS runs cover that span; R12, which deletes a device's ring, compares its series with the backup of `dev <IP> before` after the delete (#258; internal round of session 35, F6).
- After the way back to v7.7.2.1, the board shows the rings' points (up to the upload of v7.7.2.2) until the import erases the partition: v7.7.2.1 fills its RAM from them at its start. `rollback import` accepts them and stops on a point of the time of v7.7.2.2 (internal round of session 35, F1).
- `dev <IP> before` mirrors the first pass's refusals of a point (valid, 25 epochs a row and window) but not its limit of 16 windows of a device out of time order, nor the segments that `hist_meta` no longer counts: such a board passes `dev <IP> before` and its run ends `failed` with `dropped` before any write or erase (PLAN-089 (a)); the way out of the operator page applies (internal round of session 35, F10).
- A start of the board while a migration is open runs the old engine's restore, which can make segments that `hist_meta` no longer counts (BUG-048 in `restore_from_nvs()`); the end of phase 1 converts them after the counted ones, so at a repeated epoch the older value can stay. No point is lost, and `dev <IP> after` stops on the differing value (internal round of session 35, F11).
- Once the partition is full an hourly cycle erases windows as well as writing them: the host run gives the flash work in the gate record.
- The reader takes no lock: a slow client never holds the writer or the migration. The count of the store's changes ends a read that overlapped one.
- The handlers' new answers (409, 503, the closed connection) have no host test; the device checks read the 409 and the 503.
- .184 runs without the native API (v7.7.2.1): Home Assistant cannot reach it. Its image is the closest to its limit; every later step measures it.

## Open questions for the operator (answer before dispatch)

None. The operator decided on 2026-12-09 the design, option D (PLAN-067); on 2026-12-11 the source of `/history`, the precedence, the import's 409 and that .189 does not wait for .184's 24-hour reading; on 2026-12-12 the seven design points, the two answers on the reference code after the internal audit, the three answers after the external audit, the settings panel (R12), the closing lines, the order of the boards and a fourth and a fifth producer session (PLAN-087, PLAN-088); after the re-audit, the narrowing with choice B, .191 on v7.7.2.1, the planning session's work on the issues and no external audit of the narrowed bundle (PLAN-089 to PLAN-091). The gate record names the coding agent.
