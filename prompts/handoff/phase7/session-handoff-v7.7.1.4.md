# Session handoff - v7.7.1.4 (R8)

_Written 2026-11-27 and amended 2026-11-28, 2026-12-01, 2026-12-02 and 2026-12-03 by the planning session for R8 (PLAN-044, PLAN-049), from the template of HowTo v2.3.1 `templates/session-handoff.template.md`. It replaces the May 2026 handoff of this step, which is source material only. Amend it inside any later PR that changes what it says._

## State snapshot this step was written against

| Item | Value | Source |
| --- | --- | --- |
| Version on main | 7.7.1.3 | `VERSION` |
| Commit on main (SHA) | `aa77d9e` (PR #247, tag `v7.7.1.3`) at production; the commit at dispatch is in the gate record | `git rev-parse --short origin/main` |
| Last verified | 2026-11-27: wroom24 and both later writer checks PASS on v7.7.1.3 | `CURRENT-STATE.md`, line 3 |
| Deployment targets (name → address → deployed version) | `sat-s3-4m-173` → 192.168.120.173 → v7.7.1.3; `esp32-c3-multi` → 192.168.120.189 → v7.7.1.3; `sat-esp32-4m-170` → 192.168.120.170 → v7.7.1.3; `agg-s3-16m-1` → 192.168.120.191 → v7.7.1.1 | `CURRENT-STATE.md`, "Board Fleet"; the operator's `fleet` output of 2026-11-27 |
| Measurements this step depends on | .170 `min_free_heap` 1,824 B at 38.7 h on v7.7.1.3 (1,288 B at 35.5 h on v7.7.1.2); .189 21,892 B; rings of .189 and .170 full at 24 slots, `used_entries` 11,780 of 16,128; C3 image of `aa77d9e` with the code of this step at planning commit `eef8239` 1,442,576 B (81.5 %), RAM 60,644 B, in the planning session's compiles of 2026-11-28; this revision (2026-12-03) C3 image 1,443,136 B (81.6 %), RAM 60,676 B, in the planning session's compiles of 2026-12-03 (the gate record gives all four); the R7 gate measures it on the build host | PR #247 (comment 7227353696); the operator's `fleet` of 2026-11-27; the planning session's compiles with ESPHome 2026.4.1 |

## What this step does

- Computes at boot a retention budget for each persistent device from the history partition, the room of the old engine and the priority tiers, and logs one line per device. A board without PSRAM keeps the ring of 24 slots (C3, WROOM); a board with PSRAM gets the flash budget, at most 360 slots (.173: 119, 119, 119 and 51; .191: 360).
- Sizes each ring by the budget at its next write, keeping the order of its segments: a ring grows at once when it never wrapped, after its newest slot when it is full at slot 0, otherwise when its cursor comes back to slot 0; a shrink that does not fit starts a fresh ring that keeps the last persisted epoch. A meta whose ring changes is saved before the segment of its first slot; a segment whose newest point is not newer than the last persisted epoch is a dedup, so that epoch never goes back.
- Marks each meta and each segment's header with the layout of its device's history metrics (a 16-bit FNV-1a mark in the field `reserved`); a fresh ring takes only segments of its mark.
- Restores at boot, after the old engine: the devices that the old engine keeps are compared with it, point by point (epoch and value), and their RAM stays as it is; wan_ping, which the old engine does not keep, gets its newest 24 segments in RAM. The restore opens the partition read-only and writes nothing.
- Reports the budget in `persist_v2` of `/api/storage-stats`, and the restore of each device with `?restore=1`, which the dashboard does not ask for, and which the block `restore` never asks of .170 (operator, 2026-11-28).
- Makes a failed `nvs_get_stats()` in the write path an error (PR #247, Copilot C1).
- Tests the budget and the ring plan at compile time (T4) and the engine on the host (H2); bumps to 7.7.1.4; flashes .173 first, then .189 and .170, then .191, and restarts .191 once.

## What this step does NOT do

- No switchover: the old engine stays what the dashboard reads for office, first_floor and outside until R10.
- No erase of a key: the stale keys of a shrunk ring stay (no board shrinks in this step; routed to R10). With them goes a rarer case for R10: a fresh ring that starts because its meta is missing keeps a last persisted epoch of 0, so a restart between its first meta and its first segment lets the restore take a stale segment of the same layout at slot 0 (internal round 5, Q1). It needs a restart between that first meta and segment, and an older ring of the same layout mark that left slot 0: after a meta lost to flash damage or other firmware, an inconsistent meta, or a return to an earlier layout with readable metas (A, B, A: GPT Astra's second re-audit, M2); the mark is a 16-bit fingerprint, so two layouts can share it (second re-audit, L1).
- No migration of the old engine's data (R11), no removal of the old engine (R17).
- No EventLog persist: the manifest has no binary metric.
- No change of the partition tables, the RAM window (PLAN-011), the persist minute or the old engine.

## Risk tier and why

HIGH (plan of record, R8): the per-device engine is read at boot for the first time. A crash in the restore stops the board from starting until it is flashed over USB; a wrong ring size decides how long history stays. The restore is read-only, bounded and checked field by field; the test board goes first; the code was compiled before dispatch (R7).

## Critical rules that apply

| # | Rule | Why here |
| --- | --- | --- |
| 2 | Version bump through `bump-version.sh` | The step bumps to 7.7.1.4 |
| 5, 58 | No hand edit of generated files; code in `firmware/core/` | Three fragments change |
| 11, 61 | NVS loops yield with `maybe_yield_nvs_scan_()` | The restore yields before each segment read |
| 24 | `esp_get_free_heap_size()` includes PSRAM | The floor of 1,024 B is for .170 only |
| 26 | The aggregator boots through the satellite's path | The restore call is in the shared `register_history_handler()` |
| 40 | No NVS operation on the httpd task | W1 and W2 add no NVS call: the new members come from RAM; the restore runs before the handler exists |
| 62 | Fragment order unchanged | No fragment is added |
| 63 | Session log in the PR | Firmware step |
| 64 | Counts from the prompt's text | CHECKPOINT B rebuilds the fragments from the prompt |

## Risks and mitigations

| Risk | Trigger | Mitigation |
| --- | --- | --- |
| A board boot-loops after the upload | `restore` cannot read `/api/storage-stats` within 120 s; the board starts again and again | .173 first; the USB cable and the build of the version before (plan of record, R8, "Recovery"); the R7 backups. A board that went back to the version before gets v7.7.1.4 again only from a new bundle, which first handles the rings that the older firmware wrote (GPT Astra's third re-audit, H1 and H2; issue #248, item A1) |
| The WROOM runs out of heap | `min_free_heap` of .170 below 1,024 B | Its ring stays at 24 slots (no new key RAM); +112 B of static RAM at `eef8239`, and 8 B more for each persistent device in the code of 2026-12-03 (C3 RAM 60,676 B in the planning session's compile; the R7 gate measures it); the floor stop at every reading and at 24 hours (PLAN-046, PLAN-049) |
| The restore and the old engine disagree | `restore_newest` differs from `old_newest`, or a compared point does not match, for office, first_floor or outside | The block `restore` stops on .173 and .189; both engines wrote the same points in the same cycles in R6; after a clock that went back they keep different points of the repeated times (the old engine dedups on an equal last epoch, v2 on the newest point): if the board's clock went back by 30 minutes or more in the day before a reading, a run of the block `restore` other than the one right after an upload over a history that v7.7.1.3 wrote can stop a healthy board, and after a repeat upload of v7.7.1.4 even that run can (internal rounds 6 and 7; GPT Astra's third re-audit, M2; issue #248). A match of every compared point shows that those ring points are in RAM, not that the two copies are equal (third re-audit, H3; issue #248, before R10) |
| A segment written without its meta (power loss, or a failed meta write) | A newer segment at the cursor | The restore takes it, and the next write takes it into the ring first: the cursor moves past it, the count grows and the last persisted epoch rises to the newest point that the restore saw, saved before the next segment; in a full ring of v7.7.1.3 after a clock that ran ahead, that segment may be the ring's oldest write, which is kept, and the next write replaces the slot after it, whatever its epoch (internal round 5, L2; second re-audit, T2-M1); a segment of the same times as another and other values is taken too (second re-audit, H1); a ring of a new size has its meta saved first, so its cursor is the slot of that segment (external audit H1, re-audit H1) |
| The boot restore cannot read a ring | A failed meta read; a first read that fails for another reason than a missing key or a blob of another size, of the cursor slot or of any slot of a ring of v7.7.1.3; or a failed allocation or open at boot | The device writes nothing until the next restart, so a write can neither replace a segment whose meta write did not happen nor go behind the ring's newest point; its result is `error`, which stops the block `v2`, and a failed slot read counts as a refused segment, which stops the block `restore` on .173, .189 and .191 (on .170, which is never asked for the restore report, `v2` stops on `error`) (GPT Astra's third re-audit, H5; internal rounds 8 and 9). A failed read of another slot of a ring of v7.7.1.4 is only refused: that slot cannot raise the last persisted epoch, because a newer one there is refused anyway |
| The clock goes back | A device's newest point is older than its last persisted epoch | The write is a dedup until the clock passes that epoch, so the restore never takes a stale segment (external audit H2; operator, 2026-11-28); the epoch is a segment's newest point at any position of its rows (second re-audit, H3); a far-future clock would hold it ahead until the data is deleted, which also clears what the restore noted (Gemini 4 Neon's second re-audit, M1; routed to R10) |
| The budget of .173 fills its partition | `nvs_low` in `persist_v2` | The budget leaves the old engine's full ring and two pages free, and the guard of 252 free entries stays |

## Context that carries forward to the next step

- The rings of .173 and .191 grow only after the upload of this step (their cursors reach slot 0 within a day; wan_ping on .191 needs 15 days to fill 360 slots). The first reading of `/api/storage-stats` after a few days shows it.
- R10 (switchover): the restore of the devices that the old engine keeps moves from `compared` to `filled`, and the old engine's restore goes; decide there the cleanup of the stale keys of a shrunk ring (the row "PLAN-049 (v7.7.1.4 design)" of `CURRENT-STATE.md`).
- The layout mark is in every meta and every segment header written by this step; 0 means a meta of v7.7.1.3, accepted as the current layout.
- `/history/<id>/{temp,hum}` still streams the old engine's segments; R10 decides how it reads the per-device rings.
- The finish of an import (`handle_import_finish_()`, `firmware/core/web-handler.h`) calls `restore_from_nvs()`, which clears the RAM of every device, wan_ping included; the v2 restore runs only at boot, so wan_ping's RAM stays empty until the next boot. As on v7.7.1.3; R10 decides it with the switchover (internal round 1 of R8, L13).
- `persist_v2.slots` stays the constant 24 of v7.7.1.3; the size of a ring at boot is `restore_meta_slots` in `/api/storage-stats?restore=1`, and no member shows a ring's size after it grows until the next boot (internal round 1 of R8, Q2).
- Issue #248 tracks every defect and limit that the audits of this bundle routed, with the step that fixes each (operator, 2026-12-04, PLAN-049 (20)); the planning session that produces R10's bundle reads it at its restart check. For R10, from the external audits of the bundle (row "PLAN-049 (v7.7.1.4 design)" of `CURRENT-STATE.md`): `persist_v2` can show a ring's new count and cursor (`valid_segments`, `next_slot`) for a cycle that saved no meta (a dedup, `nvs_low`, a failed `nvs_get_stats` or a failed first meta write), and again in each such cycle after it; the boot restore yields every two reads but feeds no watchdog, which needs a look before many more devices; `/api/storage-stats` opens the history partition through `ensure_history_nvs_ready_()`, which can erase an uninitialised partition on the HTTP task (from before R6); a wrong far-future clock would hold the last persisted epoch ahead.
- A board without PSRAM gets a longer ring only when the old engine's keys go (R11, R17) and its key RAM returns.
- v7.7.1.5 (R18a) is next: new board secrets (SEC-003, plan of record section 8).

## Open questions for the operator (answer before dispatch)

- [ ] The R7 compile gate passed on this prompt (`gate PASS`, recorded on #216), and the R7 backups are off the build host.
- [ ] The operator's latest `fleet` output on the day of dispatch: .173, .189 and .170 report v7.7.1.3, .191 v7.7.1.1.
- [ ] The USB cable and the serial ports of .173, .189, .170 and .191 are ready (plan of record, R8, "Recovery").
- [ ] The harness and the model of the coding agent, for the gate record (PLAN-043).
