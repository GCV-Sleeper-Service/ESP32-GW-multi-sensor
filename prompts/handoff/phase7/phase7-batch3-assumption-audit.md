# Phase 7 Batch 3: assumption audit

_Written by the planning sessions 25 to 27 (2026-12-09) for R9, the documentation PR of Batch 3 (process guide §4.1; PLAN-063, PLAN-066). Read from `main` `7d3ee4b`. Rolling: it covers the batch, R10's live values (§0) and the design of v7.7.2.2 that the operator approved (§7); the bundles of R11 and R12 add their live values when they are written._

## 0. Live-extract table for v7.7.2.1 (R10)

Read on 2026-12-09 from `origin/main` at `7d3ee4b`. Values that need the build host or a board are filled by R10's pre-dispatch gate.

| Value | Live value | Source |
|---|---|---|
| `VERSION` | 7.7.1.5 | `git show origin/main:VERSION` |
| Fragments | 9 (6,172 lines) | `ls firmware/core/*.h`; `wc -l` |
| Hourly persist | `persist_hourly_segment(now.timestamp);` then `persist_all_devices_v2(now.timestamp);` | `firmware/esp32-c3-multi-sensor.yaml` |
| Boot restore order | `restore_from_nvs()` then `restore_all_devices_v2()` (read-only, budget first) | `firmware/core/registration.h`; `nvs-persistence.h` |
| `/api/history/<id>/<type>` | streams the old engine's NVS segments, then RAM (environmental devices) | `handle_history_()` in `web-handler.h` |
| `/api/v2/history/<id>/<metric>` | streams RAM only (`send_history_buffer_chunk_`), all devices; the aggregator proxies it | `handle_api_v2_history_()`; `web-handler.h` "/api/v2/history/%s/%s" |
| `/api/storage-stats` | old engine block + `persist_v2` per device | `handle_storage_stats_()`; the operator's output 2026-12-09 |
| .189 | psram false, `budget_total` 408, 4 rings full at 24; old 1,080/1,080; 11,780 of 16,128 entries | the operator's `/api/storage-stats`, 2026-12-09 |
| .191 | psram true, `budget_total` 11,928; old engine empty; `wan_ping` only, 118 valid | the same, 2026-12-09 |
| .173 | S3, 4 MB, PSRAM 2 MB, 512 KiB history; budget 119 per HIGH device | `CURRENT-STATE.md` fleet; the code's formula |
| .184 | C6, 4 MB, no PSRAM, v7.6.10.1; new secrets and v7.7.1.5 over USB before R10's dispatch (PLAN-054, PLAN-068) | `CURRENT-STATE.md` fleet |
| ESPHome | 2026.4.1 (PLAN-016) | `.github/workflows/ci.yml` |
| Playwright specs | 12 | `find tests -name '*.spec.js'` |
| C3 image and RAM at `7d3ee4b` | RAM 60,708 B; image 1,444,172 B, 81.6 % of the OTA slot of 1,769,472 B | the planning session's compile, ESPHome 2026.4.1, 2026-12-09 |
| C6 .184 image at `7d3ee4b` | with `api:` 1,632,288 B (92.2 %, above the trigger of 90 %, PLAN-047); without `api:` 1,544,368 B (87.3 %) | the planning session's compiles of `config/gateway-sat-c6-4m-184.json.bak`, 2026-12-09 |

## 1. Unverified assumptions

| Assumption | Status | Source or check |
|---|---|---|
| The rings of .189 are full at 24 slots and .191's at 360 by R10's dispatch | Not verified since 2026-11-27 (.189 full at 24; `used_entries` 11,780 of 16,128) | `prompts/handoff/phase7/session-handoff-v7.7.1.4.md`; needs the operator's `/api/storage-stats` of .189 and .191 |
| Which devices .191 persists (its manifest is the private `config/aggregator.json`) | Not known to the planner | the operator's `/api/storage-stats` of .191 |
| The 24-slot cap without PSRAM rests on .170's RAM (PLAN-049); .170 is retired (PLAN-050) | The cap still binds .189; .189's own heap headroom (21,892 B, 2026-11-27) is not a measured limit for more slots | `CURRENT-STATE.md` row "PR #247 review A F1"; plan of record §11 risk 11 |
| The old history export streams up to 1,080 old segments; the new engine has no reader beyond the 24 newest slots | Verified in code | `web-handler.h` (the loop over `meta.valid_segments`); #248 B15 |
| Critical Rule 40 says no NVS work in an HTTP handler; `handle_history_()` has streamed old segments read-only on the HTTP task since v7.7.1.1 (PR #226) | Practice of `main`: read-only streaming reads stay in the handler; R10's reader (B15) follows `handle_history_()`. No write, init or erase in a handler (B10) | `prompts/prompt-index-and-workflow.md` rule 40; `web-handler.h` `handle_history_()` |

## 2. Unimplemented postmortem items (#248, PLAN-049 (20))

| Item | Disposition (operator, 2026-12-09; PLAN-068) |
|---|---|
| A1 ring ownership after a rollback to v7.7.1.3 (HIGH) | Moved to R11 (operator, 2026-12-09): R11's migration reads each v2 ring once, checks it by the export and erases it. It cannot occur before R11: no board goes back to v7.7.1.3 (.170 is retired on it, PLAN-050), and R10's rollback target is v7.7.1.5. The procedural stop of R8 stays. The one open deferred HIGH; the operator confirms it again at R10's dispatch (PLAN-058) |
| B1 boot comparison proves membership, not equality | R10, in part: the restore compares each row with RAM by its kept points, position by position, from the later of the two oldest points on; a repeated time is compared at its first occurrence. The pairing of repeated times moves to R11, whose migration checks each device by its export (PLAN-058, PLAN-068) |
| B2 to B7 (clock back, cut at cursor, clock ahead, stale slot 0, 16-bit mark, corrupt interior epoch) | Moved to R11, same reason as A1: ring provenance ends when the migration erases the rings |
| B8 `persist_v2` shows a count and cursor for a cycle that saved no meta | R10: storage-stats per device reports the committed meta only |
| B9 boot restore feeds no watchdog | Moved to R11: R10 reads the same 24 newest slots at boot; R11's migration task yields and feeds the watchdog |
| B10 `/api/storage-stats` can erase an uninitialised partition on the HTTP task | R10: storage-stats opens the partition read-only and never initialises or erases it |
| B11 far-future clock holds the last persisted epoch | Moved to R11 (the v3 writer) |
| B12 host test H2 assertions | R10, with the restore change of B1 |
| B13 the hold lasts the whole boot | R10: release the hold when a later read succeeds and when the device has no meta |
| B14 `dev_buffer_newest_()` returns the last point | R10: the newest point at any position, with a test |
| B15 reader beyond the 24 newest slots | R10 (operator, 2026-12-09): `/api/v2/history` streams the old segments, then the v2 ring, then RAM, by epoch, without duplicates |
| C1 stale keys of a shrunk ring | R11: the migration removes the v2 rings and the old keys |
| The finish of an import (`handle_import_finish_()`) calls `restore_from_nvs()`, which clears the RAM of every device, wan_ping included, until the next boot (`prompts/handoff/phase7/session-handoff-v7.7.1.4.md`, "Context that carries forward") | R10 keeps the import as it is (PLAN-068); R11's rollback by import inherits it; R14, where the import changes |
| R8r inline findings (secret extractor names, `reviewb` fetch, at-mention and key screens in `screen <file>`); R18a lessons 1 to 4 | R10's bundle (`CURRENT-STATE.md`, rows "R18a lessons (R8r record, §5)" and "PR #252 reviews (check file)") |


## 3. Simplest thing that could go wrong

The switchover in R10 serves the history from the rings alone: .189's export drops from 45 days to 24 hours, and no check compares the export before and after. R10's check file must byte-compare a device's export before and after the upload (minus new points).

## 4. Three weeks unattended

R10: as today (both writers; 50 entries an hour on .189). After R11 (option D): 60 entries an hour (4 open 6-hour blobs rewritten hourly); retention grows to 72 days on .189 before the oldest window is overwritten; key RAM falls (992 blobs against 1,176). The open question is .184's heap after the migration and 24 h later (the floor 1,024 B, PLAN-046).

## 5. Platform capabilities

Read 2026-12-09 by the planning session.

| Capability | Value | Source |
|---|---|---|
| ESP-IDF of the build | ESPHome 2026.4.1 maps `recommended` to ESP-IDF 5.5.4 | `esphome/components/esp32/__init__.py`, `ESP_IDF_FRAMEWORK_VERSION_LOOKUP`, wheel `esphome-2026.4.1` from PyPI; firmware YAML `framework: type: esp-idf` with no version |
| NVS key | at most 15 characters ("the maximum key length is currently 15 characters") | docs.espressif.com, ESP-IDF v5.5.4, NVS, "Keys and Values" |
| NVS page | 4,096 B; header, bitmap and entries 0 to 125 of 32 B: 126 entries a page | the same page, "Structure of a Page" |
| Blob cost | "2 overhead and 1 entry per each 32 bytes of new data"; a blob may span pages in chunks with a "blob index" | the same page, `nvs_set_blob`; "Structure of Entry" |
| `nvs_get_stats` | `free_entries` "includes also reserved entries"; `available_entries` "for data storage"; the number reserved is not stated | the same page, `nvs_stats_t` |
| RAM of NVS | "each 1000 keys consumes 5.5 KB of RAM"; 128 to 640 B extra a page | the same page, "Large Amount of Data in NVS", "Item Hash List" |
| Iterator | `nvs_entry_find(part, namespace, type, &it)`, `nvs_entry_next`, `nvs_entry_info`, `nvs_release_iterator` | the same page, "NVS Iterators" |
| Overwrite | the new pair is appended, the old marked erased; a cut loses only the pair being written | the same page, "Log of Key-Value Pairs", "Security, Tampering, and Robustness" |
| Concurrent reads from two tasks | not stated on the page | to treat as unverified: R10's reader opens its own read-only handle, as `handle_history_()` does |

## 6. Decision changes

| Row | Decision (operator, 2026-12-09) |
|---|---|
| PLAN-067 | Option D for v7.7.2.2 (§7): R11 converts and erases the old keys and the v2 rings; rollback by export and import; retention by tiers; the cap without PSRAM by .184's heap |
| PLAN-068 | R10's scope: the ring fills RAM at boot with the old restore as fallback; the reader B15 with `?hours=N`; the proxy's 24 hours; #248 B1 in part, B8, B10, B12 to B15; the rest of A, B and C to R11; .184 first, built without the native API, then .173, .191, .189 |
| PLAN-069 | The retired .170 leaves the LAN before any Internet route |
| PLAN-070 | Review B of R9 in the local `agy` CLI as a trial; a later row decides |
| PLAN-071 | The restart check's row "Runner models" is skipped until September 2027 |
| PLAN-072 | One routine documentation PR between R9 and R10 with review rules for Codex in `AGENTS.md` |

`/api/history` and the CSV import stay as they are until R14, so that R11's rollback by export and import keeps working. The coding agent of R10 is R18a's.

## 7. HIGH design

_Option D, one page (PLAN-063), approved by the operator on 2026-12-09 with the choices of §7.5 (PLAN-067). Numbers come from the code's budget formula (`dev_budget_total_slots_`), which reproduces .189's `budget_total` 408 and .191's 11,928. The code wins where this text differs._

### 7.1 Layouts

| | Old engine (v7) | Rings v2 (v7.7.1.3–v7.7.2.1) | New v3 (v7.7.2.2) |
|---|---|---|---|
| Keys | `hist_meta`, `seg_NNN` (1,080) | `dm_<hash>`, `ds_<hash>_<3hex>` | `m3_<hash>`, `d3_<hash>_<3hex>` (15 chars) |
| One blob | 1 h, 3 sensors, 232 B, 10 entries | 1 h, 1 device, 6 metric places, 228 B, 10 entries | **6 h, 1 device, 2 metrics, 24 points each (15 min), 412 B, 15 entries** |
| Devices | office, first_floor, outside | + wan_ping | all 4 |
| Retention on 512 KiB | 45 days | 24 h (no PSRAM), 119 (PSRAM) | 992 blobs: by the tiers 70/20/10, **72 days** for each HIGH device, **31 days** for wan_ping; 4 MiB (.191, wan_ping alone): capped at 365 days (choice 1) |

Granularity does not change: a 6-hour blob holds all 24 quarter-hour points of each metric. The blob is only the container. The open window's blob is rewritten every hour (4 new points a metric), so a cut loses at most the hour in progress, as today. Writes: 4 × 15 = 60 entries an hour after the switch, against 50 today (old 10 + v2 40).

### 7.2 The migration (one time, resumable)

1. Before the upload, the operator exports each device's history (`scripts/history_backup.py export`) and saves `/api/storage-stats`: the rollback data. wan_ping has no CSV export before R14 (`/history/<id>/<type>` serves the old engine's devices only, and the import holds no wan_ping): its check reads `/api/v2/history`, and a rollback loses its history after the upload. R11's bundle states this.
2. At boot, v7.7.2.2 stops both old writers. A deferred FreeRTOS task (Rule 40; 8,192 B stack; it yields between blobs) converts, **oldest window first**: read the 6 old (or v2) blobs of a window, write the v3 blob of each device, read it back and compare, then lower `hist_meta.valid_segments` by 6 (the old ring's oldest moves forward), then erase the 6 old blobs. Each window frees about 60 − 45 = 15 entries net, so the space never runs out (.189 has 4,348 free today).
3. Resume: a migration meta `m3_mig` holds the cursor. After a cut, the task redoes the current window: the v3 write is idempotent (same key, same data), and a blob erased but still counted is skipped. A blob that fails to read is counted and logged, never retried in a loop.
4. The end: `hist_meta` removed, v2 rings removed, the migration meta set to done. Budget from then on: v3 only. The 24-slot cap of boards without PSRAM (PLAN-049) is replaced by the v3 budget only if .184's heap readings pass (choice 3); v3 needs 992 blobs, fewer than the 1,176 that .189 holds today.
5. The reader of R10 (B15), which R11 extends to v3, reads v3, v2 and old blobs by epoch, so the history API serves the same points during the migration.

### 7.3 Expected results (derived without code, PLAN-059)

- **After the migration** on .189: old `valid_segments` 0; v3 ≈ 180 windows for each environmental device (45 days), 4 for wan_ping (its 24 h); `used_entries` about 8,180 (from 11,780); each device's export equals the export before the upload, point by point (100 %, the 95 % check met).
- **After a write**: the open window's v3 blob has 4 more points a metric; nothing else changes.
- **After a cut** during the migration: at the next boot the task resumes at its cursor; the final export equals the one before; no epoch twice.
- **After a second boot**: RAM holds the newest 24 h from v3; the export is unchanged for every epoch before the boot.
- **Rollback** to v7.7.2.1: it finds no old and no v2 data, so it shows an empty history; the operator restores the export of step 1 through the old import. Points written on v7.7.2.2 come back only if exported on v7.7.2.2 first: v7.7.2.2's export stays in the CSV format that v7.7.2.1 imports. Exercised once on .173.

### 7.4 What changes in the plan (PLAN-067, PLAN-068)

- The R11 block: "the old keys stay read-only until R17" becomes "the old keys are converted and erased in R11; rollback is export, then import". R17 keeps the removal of the old engine's code, not of its keys.
- R10 (MEDIUM) keeps both writers; it adds the reader (B15) and makes the new engine primary for reads. R11 brings the v3 format and the migration.
- .184 (C6, 4 MB, no PSRAM) gets new secrets (PLAN-054) and v7.7.1.5 over USB before R10's dispatch, and is R10's first test board (PLAN-068); R10's PR adds it to `AGENTS.md` "Device Testing" as a test board.

### 7.5 The operator's choices (approved 2026-12-09)

1. Retention: by the tiers, 72 days for each HIGH device and 31 days for wan_ping on 512 KiB, with a cap of 365 days on 4 MiB (chosen; equal shares would give 62 days each).
2. Rollback by export and import (chosen); keeping the old keys until R17 does not fit: old 10,800 + v3 8,100 entries > 16,128.
3. The cap without PSRAM goes only if .184 keeps `min_free_heap` ≥ 1,024 B after the migration and 24 h later (the floor of PLAN-046; chosen).
