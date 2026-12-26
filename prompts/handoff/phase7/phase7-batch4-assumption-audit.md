# Phase 7 Batch 4: assumption audit

_Written by the planning session 38 (2026-12-15) for R13, the documentation PR of Batch 4 (process guide §4.1; PLAN-063, PLAN-066). Read from `main` `3f57bc8`; every line number is that of `3f57bc8`. Paths under `steps/R13/` are working notes in the private planning repository (PLAN-035), not sources. Rolling: it covers the batch (R14, v7.7.3.1, MEDIUM; R14b, .191's first v3 firmware, no code and no version; R16, v7.7.3.2, MEDIUM; R17, v7.7.3.3, HIGH), R14's live values (§0) and the design of v7.7.3.3 that the operator approved (§7); the bundles of R16 and R17 add their live values when they are written. The code wins where this text differs._

## 0. Live-extract table for v7.7.3.1 (R14)

Read on 2026-12-15 from `main` at `3f57bc8` (`git rev-parse HEAD` in a clone at that commit). File and line cites are `git grep -n` on `HEAD`. Values that need the build host or a board are filled by R14's pre-dispatch gate; those of .191 by R14b.

| Value | Live value | Source |
|---|---|---|
| Commit and tags | `3f57bc81ff19…`; tags `v7.7.2.3` and `v1.0-rc1` | `git rev-parse HEAD`; `git tag --points-at HEAD` |
| `VERSION` | 7.7.2.3 | `git show HEAD:VERSION` |
| Fragments | 9 (8,592 lines) | `ls firmware/core/*.h`; `wc -l` |
| ESPHome | 2026.4.1 (PLAN-016) | `.github/workflows/ci.yml:88` |
| Playwright specs | 13 | `git ls-tree -r HEAD --name-only tests \| grep -c '\.spec\.js$'` |
| Persistent devices (satellite provision) | 4: `office`, `first_floor`, `outside`, `wan_ping` | `firmware/core/data-model.h:385`, `:387` |
| Import routes | `POST /api/import/begin`, `/begin/single/<id>`, `/d/<data>`, `/w/<data>`, `/finish`; `GET /api/import/status` | `web-handler.h:29-33`, `:57`, `:232`; `config.h:40-44` |
| Import handlers | `handle_import_begin_()` :1046, `handle_import_data_()` :1114, `handle_import_finish_()` :1329 | `firmware/core/web-handler.h` |
| Import gate | `HISTORY_IMPORT_AVAILABLE = false`, checked only in begin | `data-model.h:513`; `web-handler.h:1050` |
| What the import writes today | begin: `clear_persisted_history_()` on the httpd task (:1069); data: `nvs_set_blob` of `seg_` (:1245, :1263, :1295); finish: `save_history_meta_()` (:1380), `restore_from_nvs()` (:1394); only the epoch map runs in a task (`imp_epoch`, 8,192 B, :1090) | `firmware/core/web-handler.h` |
| v3 writer for the import | `dev3_put_batch_(work, p, cache, points, count, replace)`; it takes no lock and moves no store-change counter: the caller does both | `nvs-persistence.h:2924`; `dev3_lock_()` :1948; `dev3_store_changed_()` :2020 |
| Valid epoch | at least 2024-01-01 (`HISTORY_VALID_EPOCH_MIN`) and at most now + `DEV3_FUTURE_SECONDS`; any epoch from 2024-01-01 on while the clock is unset | `nvs-persistence.h:1653`, `:1723-1726` |
| Key window | `DEV3_KEY_WINDOWS = 4096` (6-hour windows: 1,024 days); `DEV3_VERSION = 1`; the reader's low bound `top - DEV3_KEY_WINDOWS + 1` | `data-model.h:506`, `:510`; `nvs-persistence.h:3507` |
| Occupied key | the hourly writer passes it (`skip_occupied`); the migration fails on it | `nvs-persistence.h:2238`, `:2395` |
| Delete admission | `dev3_delete_admit_(int persist_index)` | `deferred-management.h:67` |
| Delete task | `schedule_delete_data_(int persist_index)`, `xTaskCreate(…, "hist_delete", 8192, …)`; RAM clear on the main loop `dev3_delete_ram_on_loop_()` | `deferred-management.h:89-90`, `:16` |
| Per-device delete | `handle_delete_device_history_()`; passes of `DEV3_DELETE_BATCH = 32` keys, one namespace scan a pass; counters `uint16_t` | `web-handler.h:855`; `nvs-persistence.h:2126`, `:2039-2040` |
| Key count | `handle_device_key_count_()` on the httpd task, `dev3_lock_(0)` or 409 `History store busy`, one iterator pass | `web-handler.h:1419`, `:1426`, `:1435` |
| Storage stats | `handle_storage_stats_()` | `web-handler.h:1465` |
| History routes | `handle_api_v2_history_()` :632, `handle_history_()` :1778, both through `dev_stream_history_()`; 503 `Migration in progress` (:701, :1824), 409 `Delete in progress` (:705, :1828) | `web-handler.h`; `nvs-persistence.h:3461` |
| `scripts/history_backup.py` (384 lines) | `export --host --output [--sensor] [--timeout]`; `import --host --input --username --password [--single-sensor] [--yes] [--timeout]`: the login is in the arguments | `scripts/history_backup.py:358-371` |
| HTTP override | no `#include <atomic>` in the `.cpp` (:3-14), `std::atomic` at :566 (the header includes it, `web_server_idf.h:10`); `max_open_sockets = 4` without PSRAM (:136); `case 202` (Patch 5, :297); a form body of at most `CONFIG_HTTPD_MAX_REQ_HDR_LEN` 1,024 B (`__init__.py:14`; `.cpp:211`) | `firmware/local_components/web_server_idf/` |
| Dashboard | `resetHistoryVisuals()` (`settings-panel/index.js:42`), called after a delete (:167); the import panel reads only `temp_c` and `humidity_pct` (`import-panel/index.js:178`) | `dashboard/components/` |
| Stress gate | minimum watermark at least 10,000 B | `scripts/stress-test-httpd-stack.sh:211` |
| Images at R12 round 2 (`ee34ed1da235`) | C3 1,462,368 B (82.6 %); C6 1,563,056 B (88.3 %, about 29 KB below the 90 % trigger, PLAN-077); S3 1,333,664 B (75.4 %), each of the OTA slot of 1,769,472 B; aggregator 960,496 B (30.5 % of 3,145,728 B) | `Docs/session-log-2026-12-14-v7.7.2.3.md:136-139` |
| Watermarks under stress | .184 11,648 B, .189 11,324 B | the same log, :143, :150 |
| `used_entries` at R12 round 2 | .184 7,942; .173 4,101; .189 9,607 | the same log, :140, :144, :147 |
| Fleet | .173, .184 and .189 on v7.7.2.3 (2026-12-14); .191 on v7.7.2.1 (2026-12-11), 16 MB, 8 MB PSRAM, 4 MiB history | `CURRENT-STATE.md:65`, `:68`, `:70`, `:71` |
| .191's content (old engine, ring of `wan_ping`, `used_entries`) | not recorded since 2026-12-09 (`wan_ping` only, 118 valid) | needs the operator's `/api/storage-stats` of .191: R14b |
| `CONFIG_HTTPD_MAX_URI_LEN` in the build | default 512, not overridden in the repository (grep) | to read from the build's `sdkconfig`: R14's gate |

## 1. Unverified assumptions

R14's expected results, which the rows below name: E1 after an export, a delete and the import, the device's export equals the one before on every epoch; E2 an import over newer points keeps them; E3 an import during a delete or a migration answers 409 and writes nothing; E4 no NVS call on the httpd task; E5 the other devices' charts stay after a delete; E6 the key count and the delete on .189 hold the httpd task for less than 1 s.

| Assumption | Status | Source of truth | How R14's bundle verifies it |
|---|---|---|---|
| `/api/v2/history/<id>/<metric>` stays headerless `epoch,value`, which the proxy and the dashboard parse | Holds today; R14 does not change it (PLAN-099) | `append_csv_line_chunk_` in `web-handler.h`; the proxy's fetch, `web-handler.h:2107` | a diff check of the route; the proxy on .191 after R14b; a browser test |
| The import's data fit the URL-path batches (under 512 B a request) | Holds by the Kconfig default; the build's value is not read | ESP-IDF Kconfig of `esp_http_server` (§5); `web_server_idf.h:117` | grep of `sdkconfig` after `esphome compile` in the gate |
| An import through `dev3_put_batch_()` under the v3 lock in one task of 8,192 B fits the heap and the watchdog of the boards without PSRAM | Not measured | `nvs-persistence.h:2924`; the migration's batches as the pattern | a host test that cuts the functions from the fragments (the H5 pattern); `min_free_heap` on .184 against the floor of 1,024 B (PLAN-046) |
| `dev3_put_batch_()` stops a whole batch on one invalid point, a full row or an occupied key | Holds in the code; the import must pre-filter each point and count each refusal (R13 design, `steps/R13/design.md` §2 item 3) | `nvs-persistence.h:2924-2952`; `steps/R13/facts/check-r14.md` row 13 | host cases: an invalid epoch, a full row, a window outside the kept range, each refused and counted, the rest written |
| `replace=false` keeps the points that `first_floor` recorded after R12's delete | Holds in the code | `dev3_row_put_` keeps the existing value when `!replace` (`steps/R13/facts/check-r14.md` row 12) | a host case; the round trip on .173 against R12's backups (#264 item 5) |
| A backup deeper than the free room: the put path never evicts | Holds in the code: it fails with `nvs_low` partway | `steps/R13/facts/r14facts.md` §5 (c) | a host case with short room; the refused count in `GET /api/import/status` |
| A device's range never reaches 4,096 windows with a true clock | Holds for every board today (about 1,024 days); a CSV back to 2024-01-01 or a clock that ran ahead (#259) can reach it | `data-model.h:510`; `nvs-persistence.h:1653`; #260 | a host case: such a write is refused and counted, nothing is erased (PLAN-099) |
| The delete task's 8,192 B is enough | Not measured (#264 item 4) | `deferred-management.h:90` | the task reports its stack watermark; read on .184 and .189 |
| The key count and the delete hold the httpd task about 17 s on .173 and 24 s on .189 | An estimate from review A's numbers, not a measurement (#265 item 1) | #265 | E6: on .189 neither holds the httpd task for 1 s or more |
| `history_backup.py` sends its POSTs with no body or Content-Type | Holds; the rewrite sends `a=1` form-encoded (`AGENTS.md` "POST Content-Type") | `scripts/history_backup.py` `request()` (`steps/R13/facts/check-r14.md`, missing 6) | a grep gate in the check file; a host run against a fake server |
| The new import reads the long format `device,metric,epoch,value` and still reads the old columns `temp_c`, `humidity_pct` of R12's .173 backups and the dashboard's own export | Required by the round trip of PLAN-099 and by PLAN-103 | `import-panel/index.js:178`; `scripts/history_backup.py` | the round trip on .173 with those backups |
| .191's old engine is empty and `wan_ping`'s history lives in its v2 ring only | Not verified since 2026-12-09 | Batch 3 audit §0; `steps/R13/facts/r14facts.md` §6 | R14b: the operator's `/api/storage-stats` of .191 before its upload |
| ESPHome 2026.4.1 and ESP-IDF 5.5.4 are pinned | By the toolchain and CI, not by the YAML (`min_version: 2025.11.0`, no `framework: version:`) | `steps/R13/facts/platform.md` "Pins" | the gate prints the versions of the build host |

## 2. Unimplemented postmortem items (R12's record §7 and the routed items)

R12's record (`prompts/phase7/v7.7.2.3-PR262-consolidated-audit-and-lessons.md`) is kept as merged. Its stale lines are named here and corrected nowhere else: ":5 _Merge commit pending_" (the merge is `3f57bc8`); criteria 14 and 16 "pending" (:89, :91), although `body final PASS` at the head and green CI at the head are recorded on PR #262 (`steps/R13/facts/r12close.md` §1); ":153" and ":161" say "in CURRENT-STATE.md", where no such row exists: #263 and PLAN-101 carry them.

| Item | Disposition (operator, 2026-12-15; PLAN-098 to PLAN-101) |
|---|---|
| #219, #224 | Implemented in v7.7.2.3 (PR #262) |
| #263 item 1: a device's delete clears every device's history view (Codex P2 4925384192) | In R14: that device only is cleared and reloaded; a browser test checks the others |
| #263 item 2: one active delete (review C Q5) | In R14 |
| #264 item 1: the import's begin erases the partition on the httpd task | In R14: the erasing begin goes, finish writes no `hist_meta` |
| #264 item 2: import and delete under one admission | In R14: import, delete and migration share one admission |
| #264 item 3: a timed-out RAM clear (review C Q2) | In R14: retried before the next persist |
| #264 item 4: the delete task's stack (review C Q4) | In R14: the task reports its watermark |
| #264 item 5: R12's .173 backups for the round trip | In R14 (PLAN-099, PLAN-103): .173 with `first_floor` first, then .189 with `wan_ping` after its export |
| #265 item 1: the key count holds the httpd task | In R14: it runs in a task, read only, its result in `/api/storage-stats` |
| #265 item 2: the delete scans the namespace once for every 32 keys | In R14: more keys a pass; it still matches every key of the device's hash, in any window |
| #265 items 3 and 4: Patch 4 after a lost work item; `<atomic>` | In R14: Patch 4 restarts; `web_server_idf.cpp` includes `<atomic>` |
| Reader consistency during writes (`CURRENT-STATE.md:169`, review B NF-1) | In R14: the import task moves the store-change counter; open history reads end early meanwhile |
| #260: NF-4's batch fitting (`CURRENT-STATE.md:170`) | In R14: in v7.7.3.1 with host tests |
| #260: the depth of 4,096 windows | In R14: a write that would reach 4,096 windows from the oldest is refused and counted, never erased (PLAN-089 (c) holds) |
| #260: the 503 during a migration, never seen on a board (`CURRENT-STATE.md:167`) | In R14b: seen and recorded on .191's migration |
| #260: `wan_ping` export, then .191's first v3 firmware | In R14 (the script exports every metric) and R14b (the export, the upload) |
| #258 item 2: the rings retire as whole rings | In R17 (PLAN-100, §7) |
| #258 comment 7727782273: the v2 erase ran only in host test H5; the `uint16_t` counters | In R17: a ring retirement on a board with live v2 keys (.173 or .191); the counters are rechecked if a sweep reuses them (`CURRENT-STATE.md:177`) |
| #259: the reader's lowest window from the clock (`CURRENT-STATE.md:165`) | In R17: the reader and the boot restore take the persisted range; the clock rule after v1.0 with its own milestone (PLAN-100) |
| Keys that nothing erases (`CURRENT-STATE.md:163`) | In R17: counted by the census and kept; erased only by a later decision per board (PLAN-100) |
| #266: the retrospective of R8 and R12 | In R17's reality check 1; R12's 4 producer sessions against MEDIUM's 2 go there, with no budget rule now (PLAN-098) |
| R12's lessons L1 to L14 (the record's candidate lesson :161 among them) | Implemented in R13: the producer contract and the audit template v2.2 (PLAN-101) |
| The R11 "Design" line, the venue of review A (PLAN-093), the `AGENTS.md` Rule 40 sentence on the import | Implemented in R13's PR (`steps/R13/facts/restart.md` (d) 1 and 2; PLAN-101, contract rule 4.7) |

## 3. Simplest thing that could go wrong

A client that takes the import queue's 409 for an end. The data handlers answer before the task writes; under load (a big CSV, .189 with no PSRAM) the bounded queue fills, and a client that does not retry loses points without an error. E1 catches it: after the export, the delete and the import, the device's export must equal the one before on every epoch. The design's own answers: the client retries on 409, and `GET /api/import/status` shows the written and refused counts, which R14's checks can compare with the points sent (R13 design, `steps/R13/design.md` §2 item 3). A second risk is the order of the round trip: .189's `wan_ping` is deleted only after its export and after the round trip on .173 has passed (PLAN-099).

## 4. Three weeks unattended

R14: the hourly writer as today (4 devices × 15 entries: 60 entries an hour). An import is a one-time write: each window it merges is rewritten once (15 entries a window), so NVS wear grows only while an import runs. The 4,096-window refusal counter stays 0 with a true clock, because no board holds 1,024 days; a count above 0 means an import of old points or a clock that ran ahead (#259). The import's refusals show in `GET /api/import/status`; R14's bundle names where the hourly writer's refusals show. The key count runs only on request, in a task, off the httpd task; while it holds the v3 lock the hourly cycle answers `busy` and catches up at the next cycle (`dev3_persist_cycle_`, `nvs-persistence.h:2583`). The RAM queue is bounded and empty outside an import; its heap on .184 is read in R14's board round. R14b: .191 writes v3 for `wan_ping` on 4 MiB, with its ring read only; NVS RAM grows with the keys (§5). R17: no action runs unattended; nothing is erased at boot; the census, the ring retirement and the left-overs run only on request.

## 5. Platform capabilities

Read 2026-12-15 by the planning session (`steps/R13/facts/platform.md`).

| Capability | Version | Source | Holds |
|---|---|---|---|
| ESP-IDF of the build | ESPHome 2026.4.1 maps `recommended` to 5.5.4 | https://raw.githubusercontent.com/esphome/esphome/2026.4.1/esphome/components/esp32/__init__.py; the installed toolchain reads 5.5.4 | Yes; pinned by the toolchain, not the YAML |
| NVS iterators (`nvs_entry_find_in_handle`, `nvs_entry_next`, `nvs_release_iterator`) | 5.5.4 | https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c3/api-reference/storage/nvs_flash.html | Yes |
| Erasing keys during an iteration | 5.5.4 | the same page; `components/nvs_flash/src/nvs_storage.cpp` at v5.5.4 | Not documented: collect, release the iterator, then erase (`nvs-persistence.h:2126-2152`), under the v3 lock |
| `nvs_erase_key`, applied at `nvs_commit` | 5.5.4 | the NVS page | Yes |
| Largest blob | 5.5.4: 508,000 B or 97.6 % of the partition minus 4,000 B | the NVS page | Yes; far above one window of 412 B |
| `nvs_get_stats`: `available_entries` leaves out the reserved page | 5.5.4 | the NVS page | Yes |
| Key length at most 15 characters | 5.5.4 | the NVS page | Yes |
| `httpd_req_recv` in chunks; no chunked request bodies | 5.5.4 | https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c3/api-reference/protocols/esp_http_server.html | Yes; R14 keeps the URL-path batches (PLAN-099) |
| Receive and send timeouts of 5 s | 5.5.4 | the same page | Yes |
| `HTTPD_MAX_URI_LEN` 512, `HTTPD_MAX_REQ_HDR_LEN` 1,024 | 5.5.4 | https://raw.githubusercontent.com/espressif/esp-idf/v5.5.4/components/esp_http_server/Kconfig | Yes |
| `max_open_sockets` with 3 reserved; LRU purge | 5.5.4 | the `esp_http_server` page; `src/httpd_main.c` at v5.5.4 | Yes; 4 without PSRAM, 7 with |
| POST dispatch of the local override: a form body in one read, at most 1,024 B; multipart not compiled; any other type reaches the handler with its body unread | ESPHome 2026.4.1 copy and Patches 1 to 5 | `web_server_idf.cpp:180-235` at `3f57bc8`; https://raw.githubusercontent.com/esphome/esphome/2026.4.1/esphome/components/web_server/ota/__init__.py | Yes |
| `xTaskCreate` stack and `uxTaskGetStackHighWaterMark` in bytes | 5.5.4 | https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c3/api-reference/system/freertos_idf.html | Yes |
| OTA slots 0x1B0000 (C3, C6, S3 4 MB) and 0x300000 (S3 N16R8) | partition tables at `3f57bc8` | https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c3/api-guides/partition-tables.html | Yes |

## 6. Decision changes

| Row | Decision (operator, 2026-12-15; PLAN-105 and PLAN-106 on 2026-12-16) | Amends |
|---|---|---|
| PLAN-098 | #263 and #265 go to R14, #265 before .191's first v3 firmware; R12's lessons go into the contract and the template in R13; R12's cell "planning 2 (4 producer sessions), operator 2"; R12's four producer sessions to #266; Codex (GPT-6.2 Sol, effort Medium) codes R13 and R14 | the planning count of PLAN-045 and PLAN-061 |
| PLAN-099 | R14 split into R14 (v7.7.3.1, .184, .173, .189) and R14b (.191, no code, no version); the import design; the 4,096-window refusal; the round trip on .173, then .189 | the R14 line "a round trip on the C3"; PLAN-089 (c) holds |
| PLAN-100 | The HIGH design of v7.7.3.3 (§7) | #258 item 2 (the reader goes once no ring is left); PLAN-092's "classified with the rings and erased with them"; the R17 line "2,000 B" |
| PLAN-101 | The producer contract and the audit template v2.2 take R12's lessons | the producer contract (its rule: it changes only through a PR with a decision row) |
| PLAN-102 | Review A of MEDIUM and HIGH in Claude Code on the second Claude account, with no backup; of LOW in the `agy` CLI, with Claude Code on the second Claude account as its backup | PLAN-093; PLAN-084's backup |
| PLAN-103 | `scripts/history_backup.py` exports and imports the long format `device,metric,epoch,value`; the dashboard's import reads it for every metric and still reads its own export and R12's backups, and its export does not change; the round trip on .189 uses `wan_ping` | the device of PLAN-099's round trip on .189 |
| PLAN-104 | `check` and `import` of `scripts/history_backup.py` print each device's range after the import and the windows left before the span limit, with a WARNING under 1,460 windows (365 days), and refuse nothing more; the import stops while the store still has room for every device's next window above the writer's eviction reserve (`dev3_min_free_()` + `DEV3_EVICT_ROOM` + one new window and its meta for every other persistent device), so the import alone does not make the next window's cycle evict; later growth evicts the oldest windows as on any full store | PLAN-099's import, its room test only |
| PLAN-105 | R14 after GPT Astra's audit of its bundle: the round trip's time slot (`trip WAIT`, the delete's `finished` in the export's quarter hour); a session number on the import's data and finish (`POST /api/import/d/<n>/<points>`, `POST /api/import/finish/<n>`, 409 `No import` for another number); the rerun rule (a fresh dated attempt only from a folder without a marker; a correction before .189's upload reruns every block of .184 and .173, after it the step stops); the override's recipe fixed; session 1's fourth internal round recorded as an overrun; the severities; the panel's unknown outcome on a malformed 2xx; a series of at most 8 points gone whole after the upload is a note | PLAN-099's import routes ("the URL-path batches of today") |
| PLAN-106 | A MEDIUM step may supply finished code of a vendor override (the copied ESPHome file and its patcher), which it prescribes and tests and the agent copies, as R12 did (PLAN-095 (2)); the tier rule binds the project's own code | rule 5.2 of the producer contract (a clause) |

R13's PR also writes PLAN-093 and PLAN-102 (review A of MEDIUM and HIGH in Claude Code on the second account; of LOW in the `agy` CLI, with that account as its backup) into every text that states the old venue, and rewrites the `AGENTS.md` Rule 40 sentence on the import before R14 runs (PLAN-101, contract rule 4.7).

## 7. HIGH design of v7.7.3.3 (R17)

**Version 3 replaces this section** (approved by the operator on 2026-12-22, import only for the old rings; PLAN-126). The design that binds R17 is `prompts/phase7/v7.7.3.3-design.md`. Its relative paths (`../`, `x0a-report.md`, `x0a-dispositions.md`) are working notes under `steps/R17/` in the private planning repository (PLAN-035), not sources. What changes against the text below:

- Rings (§7.2 items 2 and 4, §7.3, §7.5 item 1): R17 erases no ring. Each board with rings imports its own export on v7.7.3.2 before its upload; the ring keys stay in flash, unread, and the ring reader leaves.
- New in version 3: the boot order, the admission without the migration's state, the rule for a newest window in the future, #302 and #303. The census needs the login and shows no name read from flash.
- Closure checks (§7.4, §7.5 item 4): no ring retirement; .173, which has no ring, deletes and imports one device on the new firmware; the stack limit of .191 is 8,192 B; its baseline is R14b's file. The rows "#258 item 2" and "#258 comment 7727782273" of section 2 follow this.
- The text below is version 2, kept as the record of PLAN-100. Of it only the layouts of §7.1 and "After a write" of §7.3 still describe the store; the rest no longer binds.

_One page (PLAN-063), approved by the operator on 2026-12-15 with the choices of §7.5 (PLAN-100). Version 2: a blind check of version 1 against the code (`steps/R13/facts/check-r17.md`) found its HIGH and MEDIUM findings; each is fixed here or was put to the operator. The code wins where this text differs._

### 7.1 Layouts

| | Old engine | Rings v2 | v3 |
|---|---|---|---|
| Keys | `hist_meta`, `seg_NNN` | `dm_<hash>`, `ds_<hash>_<3hex>` | `m3_<hash>`, `d3_<hash>_<3hex>`, `m3_mig` |
| One blob | 1 h, 3 sensors | a slot of 10 entries, a meta of 4 (`nvs-persistence.h:3611-3612`) | 6 h, 1 device, 412 B (`data-model.h:565`), 15 entries |
| Before (expected at v7.7.3.2) | none: converted and erased in R11; .191 in R14b | read only, no writer since v7.7.2.2 (`firmware/esp32-c3-multi-sensor.yaml:235` calls only `persist_all_devices_v3`) | every board, `m3_mig` done |
| After | none | each ring that passed its check is gone; the rest stays, reported | unchanged |

`<hash>` is the FNV-1a hash of the device id (`nvs-persistence.h:58`); only a meta names the owner (`DeviceWindowMeta.device_id`, `data-model.h:542`). Possible left-overs: keys of a device that left the manifest, `seg_` without `hist_meta`, `d3_` or `ds_` without their meta, keys of older firmware.

### 7.2 What v7.7.3.3 does

Each action runs on an authenticated request, through the one admission; the handler answers before it creates the task (PLAN-096); the task holds the v3 lock; the history routes answer 409 meanwhile; the store-change counter moves.

1. **Census, read only.** Every key by family and owner: `owned` (the meta of a manifest device whose FNV hash, magic and version match the key), `orphan` (the same proof for a device outside the manifest), `headless` (no meta), `old` (`seg_` without `hist_meta`), `mig` (`m3_mig`), `unknown`; every ring slot by its read result. Shown in `/api/storage-stats`. Gate before the upload: every board has `m3_mig` done and no `hist_meta`.
2. **Ring retirement, per device.** Before R17's upload, each device's export taken on v7.7.3.2 (v3, ring and RAM) is imported, so the points that the reader served are in v3. The task then reads every slot of the ring. The ring is erased (slots, then its meta last) only when the ring is usable, every slot reads, and every ring point is in v3 at the same epoch with the same value. Otherwise it stays, with its meta and the ring reader, and is reported.
3. **Left-overs.** Kept and reported by default; erased only by a later decision per board (`orphan` and `old` cannot be exported).
4. **Code removal.** The old engine's restore, the migration, the v2 boot restore, the old engine's numbers in storage-stats and `?restore=1`; the dashboard and its tests move to the remaining fields (the settings panel reads `partition_size_bytes` there today). The ring reader stays while a ring stays.
5. **#259.** The reader and the boot restore take the persisted range, never a range from the clock.

### 7.3 Expected results

- **After a write:** the hourly cycle writes the meta when the range changes, then the window (`dev3_meta_cover_()` before `nvs_set_blob`, `nvs-persistence.h:2352`), and may evict the oldest windows for room (`dev3_evict_()`, :2439); no ring, left-over or census key changes.
- **After a cut:** in the census, nothing changed. In a ring's erase, its meta is last (the delete's order `d3_`, `ds_`, `dm_`, `m3_`, `nvs-persistence.h:2183-2188`), so the next run reads the remaining slots, checks again and finishes.
- **After a second boot:** the boot reads v3 and any remaining ring (`registration.h:17-19`); nothing is erased at boot.
- **Rollback** to v7.7.3.2 down to v7.7.2.2: v3 is read as written (`DEV3_VERSION` 1), and the migration stays idle (no `hist_meta`); a retired ring's points stay in v3; a rollback below v7.7.3.1 cannot import. To v7.7.2.1: not supported (it writes the old engine and erases the partition on some NVS errors).

### 7.4 Closure checks

The plan's set (regression, issue sweep, KPI row, early-warning numbers, reality check 1 with #266, the board guide merge, the WROOM gap recorded); a ring retirement on a board with live v2 keys (.173 or .191); the stress test at 10,000 B on .189 and .191, with a .191 reading before the upload; each device's series against R11's backups over the stored range, evicted windows as expected gaps, `first_floor` on .173 against R14's import.

### 7.5 The operator's choices (approved 2026-12-15)

1. Rings (Q5 a): §7.2 item 2: import, check every slot in firmware, erase only a ring that passes, keep the reader while any ring stays. Not chosen: every ring read only until after v1.0; a conversion in firmware.
2. Left-overs (Q6 a): census, keep and report; erase later only by a decision per board. Not chosen: erase `orphan` and `old` in R17, whose points cannot be exported.
3. #259 (Q7 a): R17 takes the reader's and the boot restore's range from the meta; the clock rule goes after v1.0 with its own milestone. Not chosen: all of #259 in R17.
4. Stress gate: the script's 10,000 B on .189 and .191 (live code wins, as in R12, PLAN-092), with a .191 reading before the upload.

## 8. v7.7.3.2 (R16): live-extract table and the six answers

_Written 2026-12-18 by planning session 44, R16's first producer session (PLAN-119). Read from `main` at `8826d63` (R14b, PR #297), in a clone at that commit, and in a scratch worktree of it for the version bump; board values from `CURRENT-STATE.md` and the operator's `fleet` output of 2026-12-18. Every line number is that of `8826d63`. Paths under `steps/R16/` are working notes in the private planning repository (PLAN-035), not sources._

| Value | Live value | Source |
|---|---|---|
| Commit of `origin/main` | `8826d63` (2026-12-18) | `git rev-parse --short origin/main` |
| `VERSION` | 7.7.3.1 | `git show origin/main:VERSION` |
| State lines | Last verified 2026-12-17 (.191 on v7.7.3.1, firmware `0c90e546acbb`, migration `none`, stress reading 9,880 B); next action R16 | `CURRENT-STATE.md:3-4` |
| Fragments | 9 | `ls firmware/core/*.h \| wc -l` |
| Critical Rules | 67 rows | `grep -c '^\| [0-9]' prompts/prompt-index-and-workflow.md` |
| Next decision id | PLAN-114 (the log ends with PLAN-113) | `Docs/decisions/decision-log.md:156` |
| Playwright specs | 14 files under `tests/browser/` | `find tests -name '*.spec.js'` |
| `tests/` folders | `browser`, `external-review`, `fixtures`, `lint-prompts`, `mock-server`, `scope-gate`, `scripts`; no `host` | `ls tests` |
| History handlers | `handle_api_v2_history_()` `firmware/core/web-handler.h:596`, `handle_history_()` :1286; routes at :227 and :249 | `grep -n` |
| Rule 61 delay | `pdMS_TO_TICKS(5)` in `maybe_yield_nvs_scan_()` | `grep` of `firmware/core/nvs-persistence.h` |
| Clock bound of v3 | `DEV3_FUTURE_SECONDS = 86400` (`nvs-persistence.h:1678`); `dev3_epoch_valid_()` accepts any epoch from 2024-01-01 on while the clock is not set (:1726); the import's batch tests a point with it (:2739) | `grep -n` |
| Import constants | `DEV3_IMPORT_QUEUE = 256` (:2141); `DEV3_IMPORT_ROOM` (:1687); `DEV3_EVICT_ROOM = 2 * 15 + 4` (:1686); the import's horizon uses `DEV3_FUTURE_SECONDS` (:2723) | `grep -n` |
| Override patches | six (`firmware/local_components/web_server_idf/PATCH_INFO.md:4`); the next is Patch 7 | `grep` |
| OTA slots | C3, C6 and S3 4 MB: `0x1B0000` = 1,769,472 B; the S3 16 MB aggregator: `0x300000` = 3,145,728 B | `partitions/*.csv` |
| C6 image at v7.7.3.1 | 1,566,448 B, 88.5 % (90 % is 1,592,524 B: 26,076 B of room) | `Docs/changelog.md`, v7.7.3.1 |
| Images of `main` in this session | C3 1,466,560 B (82.9 %), RAM 63,148 B; S3 (the build of .173) 1,336,464 B (75.5 %), RAM 69,468 B | the planning session's compile with ESPHome 2026.4.1, 2026-12-18 |
| Paths that `bash scripts/bump-version.sh 7.7.3.2` changes (it runs the pipeline and preflight) | 13: `VERSION`, `dashboard/core/app-shell.js`, `dashboard/dashboard.h`, `dashboard/dashboard.html`, `dashboard/dashboard.js`, `dashboard/sensor_history_multi.h`, `firmware/core/config.h`, `firmware/core/data-model.h` (its line `// ── SENSOR COUNT CONFIGURATION GUIDE (v<version>) ──`, `scripts/bump-version.sh:77-79`), `firmware/esp32-c3-multi-sensor.yaml`, `scripts/render_sensor_config.py`, `src/gateway_manifest.h`, `tests/fixtures/generate-fixtures.js`, `tests/fixtures/manifest.json` | `git status --porcelain` in a scratch worktree of `origin/main` after the bump; preflight needed a `firmware/secrets.yaml` with placeholders |
| Board .184 | `sat-c6-4m-184`, test, `esp32-c6-supermini-4m`, v7.7.3.1 (2026-12-16); `min_free_heap` 99,812 B, httpd watermark 11,520 B | `CURRENT-STATE.md:74`; `fleet` 2026-12-18 |
| Board .173 | `sat-s3-4m-173`, test, `esp32-s3-supermini-4m`, v7.7.3.1 (2026-12-16); `min_free_heap` 2,179,788 B (PSRAM counts), httpd watermark 11,256 B | `CURRENT-STATE.md:71`; `fleet` 2026-12-18 |
| Board .191 | `agg-s3-16m-1`, production aggregator, `esp32-s3-devkitc1-n16r8`, v7.7.3.1 (2026-12-17), migration `none`; `min_free_heap` 8,446,104 B, httpd watermark 9,880 B | `CURRENT-STATE.md:77`; `fleet` 2026-12-18 |
| Board .189 | `esp32-c3-multi`, production satellite, `esp32-c3-supermini`, v7.7.3.1 (2026-12-16); `min_free_heap` 8,088 B, httpd watermark 11,140 B | `CURRENT-STATE.md:76`; `fleet` 2026-12-18 |
| Boards out of the step | .170 (retired, PLAN-050; never polled), .180, .181, .192, .194 (unreachable or not on project firmware), .185 (reserve) | `CURRENT-STATE.md:70-79` |
| Issues of the step | #221, #273 to #279 and #298 open; #259 and #290 not closed by R16 | `gh api` of each, 2026-12-18 |

**1. Exact current state.** Above. Every board of the plan runs v7.7.3.1 (firmware `0c90e546acbb`). The import writes a point up to a day ahead of the board's clock, because its batch tests points with the hourly writer's bound (`nvs-persistence.h:2739`, `:1678`, `:1726`). A stuck event stream is deleted by the main loop while the HTTP server may still hold it (#276). `/api/v2/live` prints its `timestamp` through a float (#273). The script and the dashboard import one device and metric per session and stop the run at the first refused begin.

**2. What the step changes.** The import's clock guard in `nvs-persistence.h` (one constant, one function, one call in the batch) and the comment of `devices[].span`; the ping adapter (#278); two functions of `web-handler.h` (#279, #273); the BLE lambda of the generator and the C3 YAML that it renders (#277); Patch 7 of the HTTP override and its recipe, supplied finished (#276, PLAN-106); the script's totals, retries and stop rules and its warning of points ahead; the import panel's retries, totals, refusals and disabled Delete; the button "Backup (all devices)"; the mock's grammar; the host tests under `tests/host/`, a new kind of file; the check file's three fixes of #298; the version and its regenerated files; four boards flashed.

**3. Simplest thing that could go wrong.** Patch 7 closes a stuck event stream too early or never: a browser tab that sleeps on .189 or .191 then makes the board write freed memory or keep a socket for good. The host test `t16_event_stream` under AddressSanitizer and the block `stall` on .184 and .173 cover the known paths; no real browser sleeps on a board before .189 (PLAN-120), so the first such test is production. The operator page says what to watch after the merge: `min_free_heap`, the uptime and the live view of .191 and .189 for a day. The second: the non-destructive import on .189, whose `min_free_heap` reads 8,088 B, takes the heap below the floor of 1,024 B; the floor stops the step at that reading (PLAN-046, PLAN-120).

**4. Three weeks of continuous operation.** Nothing of the bundle runs on its own: the script and the panel run only when a person starts them. The hourly saves go on as on v7.7.3.1; the block `saved` reads the first cycles after each upload on every board and needs each one written. A save that meets a running import skips its cycle (`busy`) and catches up an hour later; R16 keeps its imports off minute 10 and documents the rest (a row of `CURRENT-STATE.md`). Patch 7's list of new streams holds a stream only until the main loop's next pass; a stream that the main loop never takes is freed when the source goes. A leak there would show as a falling `min_free_heap` over days on .189: the operator watches it.

**5. Platform capabilities.**

| Capability | Version | Source, read 2026-12-18 |
|---|---|---|
| The installed `web_server_idf` component is 2026.4.1's, by the hashes of its package's RECORD; the recipe of Patches 1 to 7 applies to it | ESPHome 2026.4.1 (PLAN-016) | the planning session's recipe run on the build toolchain |
| Upstream's own fixes of the stuck stream: ESPHome PRs #15967 (2026.5.0) and #17800 (2026.10.0); the residual R-1 (a send between IDF's close of the socket and `destroy()`) closed upstream in 2026.12.0 | ESPHome 2026.5.0 to 2026.12.0 | `firmware/local_components/web_server_idf/PATCH_INFO.md` as supplied; #276 |
| An unread connection holds up to 5,760 B of lwIP's send buffer until the stream is closed: the block `stall` closes its client before it reads the heap | ESP-IDF 5.5.4 | #276; the planning session's stand-in server |
| A request's path is cut at `CONFIG_HTTPD_MAX_URI_LEN` (512 by default, `URL_BUF_SIZE = CONFIG_HTTPD_MAX_URI_LEN + 1`): the 256-point cases of the parser's table are parser cases, not answers of a board | ESP-IDF 5.5.4 | `firmware/local_components/web_server_idf/web_server_idf.h:117`; `web_server_idf.cpp:277` |
| `g++` with the AddressSanitizer, UBSan and LeakSanitizer runtimes runs the host tests; the runner fails, never skips, without them | the build host's `g++` | `tests/host/run-host-tests.sh` as supplied |
| Playwright's Firefox for the browser specs' second project | Playwright's Firefox 142.0.1 | the planning session's runs of the three specs |

**6. Decision changes.** PLAN-114 to PLAN-121 record the operator's answers of 2026-12-17 and 2026-12-18 and the planning session's defaults: the clock guard (PLAN-114); the tolerance of 0.005, which amends PLAN-100 (PLAN-115); #290's departure from Rule 40, recorded (PLAN-116); a ping probe that could not run is unknown (PLAN-117); the work after v1.0, which amends section 9 of the plan of record (PLAN-118); R16's scope, design and cut line, which amend the block "R14 and R16" and row 19 of the plan of record (PLAN-119); R16's boards, their order and waits, which restate PLAN-077 for R16 and replace PLAN-105 (3) for R16 (PLAN-120). PLAN-121 records the independent audit of `main` `8826d63` of 2026-12-18 (27 findings, none fixed by R16 and none blocking it), R16's code scope as frozen, #302 and #303 as R17's first firmware items, the script-only step R16b (#300, #301, #270, the script part of #271) and the planning session's placements of #299 to #314; it amends sections 2, 3, 5 and 9 of the plan of record.

| Leftover | Source | Disposition |
|---|---|---|
| The three gate gaps of R14b's check file: `saved`, `body final`, the record's checkpoint | #298 items 1 to 3 | Implemented: R16's blocks `saved`, `body <PR#> final` and `D`, each with its negative test |
| The candidate lesson of R14b's record | #298 item 4 | Implemented by the agent: `Docs/lessons/operations.md`, numbered by the operator (`<LESSON-ID>`) |
| The 503 while a migration runs was never seen on a board | PR #261 review A M2; PLAN-113 | Implemented: `t16_http` drives the real response path of both history routes |
| Row 19's "Needs" names R14; the R17 line "every board has `m3_mig` done and no `hist_meta`" | review B of PR #297 | Implemented: row 19 needs R14b; the R17 line takes PLAN-113's exception for .191 |
| The C6 image near 90 % of its slot | PLAN-077 | Restated for R16 in PLAN-120; the block `image c6` stops above 1,592,524 B |
| #271 (the cleanup of R14's leftovers) | PLAN-112 | Not in R16; the stale comment of `scripts/stress-test-httpd-stack.sh:23-29` goes to #271 as a comment |
| `handle_add_satellite_()` writes NVS on the HTTP task | #290 | Recorded (PLAN-116); fixed with #295 after v1.0 |
| A CI job for `tests/host/` | R16 planning | Not in R16: a row of `CURRENT-STATE.md` |
