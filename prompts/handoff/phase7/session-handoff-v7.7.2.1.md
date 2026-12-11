# Session handoff - v7.7.2.1 (R10)

_Written 2026-12-11 by the planning session for R10, from the template of HowTo v2.3.1 `templates/session-handoff.template.md`. Amend it inside any later PR that changes these assumptions._

## State snapshot this step was written against

| Item | Value | Source |
| --- | --- | --- |
| Version on main | 7.7.1.5 | `VERSION` |
| Commit on main (SHA) | `231cd31` at production; the pre-dispatch gate records it again on the day of dispatch | `git rev-parse --short origin/main` |
| Last verified | 2026-12-08: .173, .189 and .191 on v7.7.1.5 | `CURRENT-STATE.md`, line 3 and "Board Fleet" |
| Deployment targets (name → address → deployed version) | `sat-c6-4m-184` → 192.168.120.184 → v7.7.1.5 (the operator flashes it over USB with its new secrets before the dispatch); `sat-s3-4m-173` → 192.168.120.173 → v7.7.1.5; `esp32-c3-multi` → 192.168.120.189 → v7.7.1.5; `agg-s3-16m-1` → 192.168.120.191 → v7.7.1.5. Not a target: `sat-esp32-4m-170` (v7.7.1.3, retired, PLAN-050); `sat-c5-8m-180` (v7.6.10.1) | `CURRENT-STATE.md`, "Board Fleet"; the operator's `fleet` output on the day of dispatch |
| Measurements this step depends on | Compiled by the planning session on 2026-12-09 with ESPHome 2026.4.1, placeholder secrets, at `main` `7d3ee4b`: C3 RAM 60,708 B, image 1,444,560 B (81.6 % of 1,769,472 B); C6 of .184 with the native API 1,632,288 B (92.2 %), without it 1,544,368 B (87.3 %); with the reference change of this step C3 RAM 60,708 B, flash 1,446,436 B. The operator's `/api/storage-stats` of 2026-12-09: .189 old engine 1,080 of 1,080 segments, 11,780 of 16,128 entries, four rings full at 24 slots; .191 no old data, `wan_ping` alone, 118 slots and growing | the gate record of R10; the planning session's notes of 2026-12-09 |

## What this step does

- Uploads in the order .184, .173, .191, .189: .191 before .189, so that its proxy never asks .189 for more than 24 hours (operator, 2026-12-09).
- Makes each device's ring the source of its RAM at boot; the old engine's restore still runs first and is the fallback when a ring gives nothing or is held (PLAN-049 (8) ends). For a device that the old engine keeps, the ring is first compared with the old engine's RAM, point by point in the order written (#248 B1 in part: a repeated time is compared at its first occurrence only; B12), and the result is in `/api/storage-stats?restore=1`.
- `dev_buffer_newest_()` returns the newest point at any position (#248 B14).
- A held ring is read again before each persist cycle, and the hold ends when the reads succeed or the meta is gone (#248 B13); `persist_v2` shows only a meta that NVS holds (#248 B8).
- `/api/v2/history/<id>/<metric>` serves the whole history: the old engine's segments where the ring does not reach, the ring, then RAM, with no duplicate, and takes `?hours=N` (#248 B15). The charts of wan_ping read this endpoint; the charts of office, first_floor and outside read `/history/<id>/<type>`, which does not change.
- `/api/storage-stats` opens the partition read-only and never initializes or erases it (#248 B10), and reports `budget_slots` and `ram_source` for each device.
- The aggregator asks its satellite for `?hours=24`, so its 32 KB proxy buffer is enough.
- The generator leaves the native API out of a board whose gateway config holds `"native_api": false`; .184 builds that way.
- .184 and .173 become the test boards of `AGENTS.md`.

## What this step does NOT do

- No change to a blob format, a key name, the old engine or either writer; R11 converts and erases them (option D).
- No change to the export `/history/<id>/<type>` or to the CSV import: R11's rollback is an export, then an import, and R14 changes the export.
- No item of #248 that moved to R11: A1, B2 to B7, B9, B11, C1.
- No 24-hour reading (PLAN-052).

## Risk tier and why

MEDIUM (PLAN-017, plan of record row 14): the read paths of the firmware change, the writers do not. The risks are a restore that puts wrong points into RAM, a reader that serves duplicates, gaps or a stalled HTTP task, and a handler that touches the partition. The prompt gives intent, the interfaces and the host test H3; the agent writes the code.

## Critical rules that apply

- Rule 40 (PLAN-075): no NVS write, erase, initialization or commit in a handler; the reader opens its own read-only handle, streams in chunks and yields between reads, which the rule allows.
- BUG-082 (`AGENTS.md`): chunked answers, never a whole history in RAM.
- PLAN-049 (8) ends; PLAN-050 and PLAN-054: .184 first, then .173, .191, .189; never .170.
- `AGENTS.md`: `esphome upload --device=<IP>` only, `esphome clean` before and after.
- Rule 2, Rule 4, Rule 5 and 58, Rule 63, Rule 64 of `prompts/prompt-index-and-workflow.md`.

## Risks and mitigations

| Risk | Mitigation |
| --- | --- |
| The ring puts other points into RAM than the old engine had | The comparison of 1.3, reported per device; the block `restore` needs every compared point to match on each board |
| The reader serves a duplicate or a gap, or blocks the HTTP task | H3's cases Q1 to Q12; the block `hist` checks strictly rising epochs and the tail of `?hours=24`; a yield a read, as `handle_history_()` |
| The aggregator's proxy overflows | `?hours=24`; the block `proxy` |
| The export changes before R11 relies on it | `dev <IP> after` compares each export with the one before the upload |
| .184 is above 90 % of its slot | the build without the native API; the block `image c6` stops above 90 % for .184 alone (PLAN-051) |
| .191's proxy answers 502 for .189's whole history | .191 goes before .189; v7.7.1.5 on .189 ignores `?hours` and answers 24 hours |
| A board does not start after its upload | .184 and .173 first; the operator stands by with a USB cable; the v7.7.1.5 build |
| With the ring as the source of RAM, #248 B7 (a corrupt interior epoch) and B11 (a far-future clock) of a ring reach RAM at boot | Accepted by decision 3 until R11 erases the rings; `restore` compares each device that the old engine keeps with its RAM, and stops on a point that does not match |
| An upload before minute 10 of the hour loses the points of the last hour, and the 24-hour answer is shorter | Each upload starts between minute 12 and minute 55 of the hour (5.1), as in R8 |

## Context that carries forward to the next step

- R15 comes first (PLAN-079): a LOW documentation PR that evaluates `AGENTS.md` for obsolete content and writes the rules of PLAN-078, PLAN-080 and PLAN-081 into the texts. R11's bundle is produced after it merges.
- R11 (v7.7.2.2, HIGH) starts from the approved design (option D, `prompts/handoff/phase7/phase7-batch3-assumption-audit.md` section 7): its compile gate on `main` at 7.7.2.1, a rehearsal on .173 and on .184 (the no-PSRAM board whose heap decides the 24-slot cap), then the migration.
- R11 reads every ring and every old segment once; the reader of this step reads them by the same rules, so the migration can check itself against `/api/v2/history`.
- R11 fixes or closes A1, B2 to B7, B9, B11 and C1 of #248, and the rest of B1 (the pairing of repeated times), which its export check covers.
- .184 runs without the native API: Home Assistant cannot reach it; every other board keeps it.
- The reader takes the old engine only before the cut, the ring's first point of the metric: an hour that the ring skipped inside its span (`nvs_low`, a hold, an error) is not filled from the old engine. R11 checks itself against the export, which does not depend on the cut (internal round 2, Q1).
- After a single-sensor CSV import (unchanged until R14), the next boot fills RAM from the ring, which lacks the imported points; `/history` serves them. R11's rollback by export and import must hold with this (internal round 2, Q3).

## Open questions for the operator (answer before dispatch)

None. The operator decided on 2026-12-09: the scope of the reads, the split of #248, .184 as the first test board, the proxy's 24 hours. On 2026-12-10 and 2026-12-11: A1 and the rest of B1 wait for R11; .185 for .184 if the C6 build does not fit (PLAN-077); the rows PLAN-078 to PLAN-082; the coding agent, which the gate record names.
