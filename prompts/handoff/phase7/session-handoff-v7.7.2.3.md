# Session handoff - v7.7.2.3 (R12)

_Written 2026-12-14 by the planning session for R12, from the template of HowTo v2.3.1 `templates/session-handoff.template.md`. It states the design and the decisions of the step, not its results: the results are in the session log and the record of v7.7.2.3. Amend it inside any later PR that changes these assumptions._

## State snapshot this step was written against

| Item | Value | Source |
| --- | --- | --- |
| Version on main | 7.7.2.2 | `VERSION` |
| Commit on main (SHA) | `cdaac28` at production; the pre-dispatch gate records it again on the day of dispatch | `git rev-parse --short origin/main` |
| Last verified | 2026-12-13: .184, .173 and .189 on v7.7.2.2, each migration `done`; .191 on v7.7.2.1 | `CURRENT-STATE.md`, line 3 and "Board Fleet" |
| Deployment targets (name → address → deployed version) | `sat-c6-4m-184` → 192.168.120.184 → v7.7.2.2; `sat-s3-4m-173` → 192.168.120.173 → v7.7.2.2; `esp32-c3-multi` → 192.168.120.189 → v7.7.2.2. Read only: `agg-s3-16m-1` → 192.168.120.191 → v7.7.2.1 (#260). Not a target: `sat-esp32-4m-170` (v7.7.1.3, retired, PLAN-050); `sat-c5-8m-180` (v7.6.10.1) | `CURRENT-STATE.md`, "Board Fleet"; the operator's `fleet` output on the day of dispatch |
| Measurements this step depends on | The planning session's compile gate of 2026-12-14 at `main` `cdaac28` with this step's reference code, ESPHome 2026.4.1 and placeholder secrets: C3 image 1,461,936 B (82.6 % of 1,769,472 B), RAM 60,908 B; C6 of .184 without the native API 1,561,904 B (88.3 %; the stop of PLAN-047 is at 90 %); S3 of .173 1,333,040 B (75.3 %); aggregator 959,712 B (30.5 % of 3,145,728 B; built, not uploaded). The same images without this step: C3 1,458,016 B, C6 1,557,952 B, S3 1,329,392 B, aggregator 956,224 B. BUG-084: a board without PSRAM crashed under 8 concurrent connections; 4 held (`CURRENT-STATE.md`, "Open Issues"). No heap or stack value is measured before the step | the gate record of R12 |

## What this step does

- `DELETE /api/v2/history/<device_id>`, behind the login: it erases one persistent device's stored history, its v3 windows (`d3_<hash>_<3 hex>`), its v3 meta (`m3_<hash>`), its v2 ring segments (`ds_<hash>_<3 hex>`) and the ring's meta (`dm_<hash>`), by their exact names, and no other key; then its RAM rows and its status. Windows and segments go first, the ring's meta next, the v3 meta last: a cut leaves the metas, and the operator repeats the delete. Each pass reads the namespace once with an iterator, collects at most 32 keys, releases the iterator, then erases them and commits.
- One admission for both deletes (`POST /api/delete-data` and the new route), in the handler, under the v3 lock taken without waiting: a device's delete only when the migration is `none` or `done`, the whole delete unless a task of the migration waits or runs; never before the boot's start of the migration has read the store; never while another delete is reserved. Admitted: the delete is reserved, the handler answers 202, and only then creates the task (Rule 40, `AGENTS.md`); a task that cannot be created ends the reservation, and `persist_v3.delete` shows `failed` (PLAN-096). While a delete is reserved, neither the boot nor the hourly retry starts a migration (#219, item 1).
- An erase of the partition clears every device's RAM rows, v2 status and v3 status also when the restart of the partition then fails (#219, item 2).
- `/api/storage-stats` gains `persist_v3.delete`: the state of the last delete, its device, the keys erased and the keys that failed, and its end.
- The HTTP server of a build without PSRAM (.189, .184) keeps at most 4 sockets open; a build with PSRAM (.173, .191) keeps ESP-IDF's 7. With ESPHome's LRU purge a new connection over the cap closes the least recently used one (#224; BUG-084). On every build an open event stream counts as used every 250 ms (Patch 4), so the purge closes an idle socket and not the dashboard's stream.
- The settings panel shows the v3 store, the migration's state and each device's stored range, last result and windows erased for room, with a Delete button (PLAN-087).
- Uploads in the order .184, .173, .189; .191 stays on v7.7.2.1 (#260). The delete's device test erases `first_floor` on .173 (the operator, 2026-12-14).

## What this step does NOT do

- No erase by the clock, and no erase of a key that no device of the manifest owns: the orphaned `d3_`, `m3_` and `ds_` keys of a device that left a board's manifest and `seg_` keys without `hist_meta` stay until R17 (the operator, 2026-12-14; #258).
- No retirement of the rings: R17. A device's ring goes only with that device's delete.
- No comparison of a device's series with R11's backups after its ring's erase: R17 (#258; the operator, 2026-12-14).
- No change of a blob, a key name, the v3 writer, the migration or the reader.
- No import: R14. `first_floor` on .173 records new points from the delete on; R14 has two copies of its old points: the operator's export `/root/backup-r12/history-173-<YYYY-MM-DD>.csv` of the day of dispatch (the CSV of `history_backup.py`, which the import reads), and the block's copy `delete-173-<date>-before/` in the agent's save folder (lines `<epoch>,<value>` per series), taken just before the delete, which also holds the points after the export. R14's import merges both and must add the old points without overwriting the new ones.
- No socket counters (#205) and no change of `CONFIG_LWIP_MAX_SOCKETS`.

## Risk tier and why

MEDIUM (PLAN-017, plan of record row 16): a new erase of stored history, but only on request, of one named device, by exact key names; no migration and no format change. The prompt gives the interfaces and the tests (H5, the browser test); the agent writes the code. The planning session compiled its reference for the four builds and ran H5 with 34 mutants before dispatch.

## Critical rules that apply

| # | Rule | Why here |
| --- | --- | --- |
| 40 | No NVS write, erase, initialization or commit on the HTTP task (PLAN-075) | Both deletes answer and leave the erase to a task of 8,192 B that waits for the answer |
| 61 | `maybe_yield_nvs_scan_()` in every NVS scan loop | The delete's passes |
| `AGENTS.md`, "Auth Pattern" | Management routes behind the login; `authFetch()` in the dashboard | The new route and its button |
| 2, 4, 58, 63, 64 | The version bump by the script; preflight; the assembled header comes from the fragments; the session log; counts from the prompt | As in every firmware step |
| PLAN-047, PLAN-051 | An image above 95 % of its OTA slot stops; the C6 image of .184 also above 90 % | The C6 image is the closest to its limit |
| PLAN-050 | .170 is retired | Never flashed, tested or polled |

## Risks and mitigations

| Risk | Trigger | Mitigation |
| --- | --- | --- |
| The delete erases another device's key | A match by prefix, or two ids with one 8-hex hash (`dev_19jrgwc` and `dev_1hjp6b8` share `4899497e`; R12 external round, K1) | Exact names of the device's hash; before any erase the owner that the v3 meta and the ring's meta name must be the device, or the delete erases nothing (`refused`); a family without its meta stays for R17; H5 holds lookalike keys and both collisions; mutants that widen the match or skip the owner check fail |
| A delete answered 202 is skipped | A migration starts between the answer and the task | One reservation under the v3 lock before the answer; the migration's start does nothing while it holds; H5 runs each order |
| A cut in the middle of a delete | Power | The metas go last; the operator repeats the delete; H5 cuts at every erase |
| At the cap, the LRU purge closes the dashboard's event stream, and the browser waits its retry of 30 s | ESP-IDF counts a socket as used only when a request on it ends; the stream gets none after its GET; .191 opens a new connection for each poll (round 1, F3) | Patch 4: every 250 ms an open stream counts as used again (`httpd_queue_work()`, `httpd_sess_update_lru_counter()`), one work item queued at most, and only for a socket that `httpd_sess_get_ctx()` still gives to that stream (H3); the block `stream` on .184 and .189; the operator's look at .189's live view (5.4). A burst of requests that ends on every other socket within 250 ms of a refresh, followed by a new connection, can still close the stream, which then reconnects after 30 s; the block `stream` does not test a burst |
| A board without PSRAM still falls under load | More than the cap | `stress <IP>` at `--concurrent=8` on .184 and .189: no restart, the script's watermark gate |
| The RAM rows are cleared while the main loop adds a point | The delete's task and the loop share the row buffer without a lock (R12 external round, H4) | The RAM part of a delete runs on the main loop, through ESPHome's scheduler, where the averaging and the persist cycle run; the task waits for it at most 30 s, else the result is `failed` |
| A backup reads half a delete | A history read that overlaps a delete (H7) | Both history routes answer 409 `Delete in progress` while a delete is reserved or runs; the reader ends without its last chunk when a delete began during the read |
| A 202 leaves the board as 500 | The component's status switch had no `case 202` (H1) | Patch 5; the block `delete` checks the status line |

## Context that carries forward to the next step

- R13 (Batch 4) is next: the assumption audit, the design page of v7.7.3.3 and R14's bundle (v7.7.3.1, MEDIUM). R13's PR writes R12's count of sessions into the plan of record (PLAN-045), and writes the venue of review A (PLAN-093) into the texts that state it. R13 also corrects the R11 line "Design" of the plan of record: the migration converts the old keys and the v2 rings, and erases only the old keys (PLAN-089; R12 internal round 2, F14).
- R14's round trip on the C3 (export one device, delete it, import it, compare) uses this step's delete. `first_floor` on .173 records again from this step's delete; R14 imports its backup and must add the old points without overwriting the new ones.
- R14: a device's delete reads the whole namespace once for every 32 keys (`DEV3_DELETE_BATCH`), so its time grows with the device's keys times the namespace's size; on .191's partition of 4 MB that can be minutes under the v3 lock. Before R14 deletes on .191, a larger batch or a delete by computed key names (R12 internal round 1, F8).
- R17 retires the rings and erases the keys that nothing erases, each key classified before the first erase, and compares each device's series with R11's backups after the rings' erase (#258).
- The socket cap is a compile-time choice by `CONFIG_SPIRAM` in `firmware/local_components/web_server_idf/web_server_idf.cpp` (Patch 3), next to Patch 4 at `AsyncEventSource::loop()`; `scripts/patch-esphome-httpd-stack.sh` writes both again after an upgrade of ESPHome and checks it with `--check`.
- A delete's result shows in `/api/storage-stats` until the next delete or boot; it is RAM only. `/api/storage-stats?keys=<id>` (with the login) counts a device's keys by family; R14's round trip and R17 can use it.
- Patch 4 queues one work item at most; a work item lost after `httpd_queue_work()` accepted it stops the refresh until the next boot, and the purge then works as without Patch 4. R14 decides whether a recovery is worth it (R12 internal round 3, Q4).
- Patch 5 (`case 202`) lives in the same component; `scripts/patch-esphome-httpd-stack.sh` writes it again and checks it.

## Open questions for the operator (answer before dispatch)

None. The operator approved the design on 2026-12-14 with the planning session's recommendations (PLAN-092), decided review A's venue on 2026-12-13 (PLAN-093), answered the seven questions of the external round on 2026-12-14 (PLAN-095), and names the coding agent at dispatch: R11's.
