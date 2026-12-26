# Session handoff - v7.7.3.3 (R17)

_Written 2026-12-22 by planning session 49, from the template of HowTo v2.3.1 `templates/session-handoff.template.md`, in the form of `prompts/handoff/phase7/session-handoff-v7.7.3.2.md`. It states the design and the decisions of the step, not its results: those are in the session log and the record of v7.7.3.3. Amend it inside any later PR that changes these assumptions._

## State snapshot this step was written against

| Item | Value | Source |
| --- | --- | --- |
| Version on main | 7.7.3.2 | `VERSION` |
| Commit on main (SHA) | `4f7384f` (R16b, PR #321). If `main` moves before the day of dispatch, the planning session renders the package again | `git rev-parse --short origin/main` |
| Last verified | 2026-12-22, the operator's `fleet`: .184, .173, .191 and .189 on v7.7.3.2 | the gate record; the head of `CURRENT-STATE.md` |
| Deployment targets (name → address → deployed version and commit), in this order | `sat-c6-4m-184` → 192.168.120.184 → v7.7.3.2; `sat-s3-4m-173` → 192.168.120.173 → v7.7.3.2; `agg-s3-16m-1` → 192.168.120.191 → v7.7.3.2; `esp32-c3-multi` → 192.168.120.189 → v7.7.3.2. The commit of each: tag v7.7.3.2 (c4c1502); the board reports no commit. Not a target: .170 (retired, PLAN-050), .180, .181, .192 and .194 (unreachable on 2026-12-22), the reserve .185 | `CURRENT-STATE.md`, "Board Fleet"; `fleet`; `git rev-parse v7.7.3.2` |
| Measurements this step depends on | Lowest free stack of the web server, 2026-12-22: .191 9,876 B, .173 10,980 B, .189 11,196 B, .184 11,524 B. `min_free_heap` of .189: 6,660 B, the lowest. Ring keys: .184 100, .189 75, .191 328, .173 none. The builds of the package, by its block `image` in the rehearsal of a gate run (ESPHome 2026.4.1, 2026-12-24): C3 1,453,872 B, C6 1,553,776 B (the stop is 1,592,524 B), S3 1,323,792 B, aggregator 942,672 B. The C3 size moves by some tens of bytes between builds of the same code (1,453,840 B in an earlier run): the code of two such builds differs only in constants that ESPHome generates for each build, among them the ids of the web page's sorting groups, which only the C3's YAML has. The agent measures its own images | `fleet`; the design's Evidence; the gate record |
| Backups this step reads | R11's `after-v2-*.csv` (`/root/v7722`) for .184 and .189, R14's `after.csv` (`/root/v7731`) for .173, R14b's `after` file (`/root/r14b`) for .191, R16's `*-saved.csv` (`/root/v7732`) for all; beside them this step's own two exports of each board | `prompts/phase7/v7.7.3.3-design.md`, "Baselines" |

## What this step does

- **The old engine leaves (PLAN-126; #222).** The oldest store with its migration, the ring writer, the rings' boot restore, the ring reader, and the old numbers of `/api/storage-stats`. A device's delete still erases its ring keys. The boot starts the history partition, loads v3 and opens the routes; it erases no history. A delete or an import asks no more for the state of a migration, so the answers 409 `Migration not done` and 503 `Migration in progress` are gone.
- **Census (PLAN-126).** `GET /api/storage-stats?census=1`, behind the login: 202 first, then a task reads every key of the partition once. The public JSON shows the counts by kind and by owner, and for an unknown owner a hash, never a name read from flash.
- **#302.** After a failed send the board closes the connection without the end mark. **#303.** The first import after a boot takes a random session number. **#259, reader part.** A read goes from the oldest to the newest window of the device's record; it stops one day ahead of a valid clock, because later points stay hidden.
- **Boot restore.** It loads the record's five newest windows, also those in the future. RAM then lacks the oldest 6 hours of the last day for each window ahead; flash keeps every saved point.
- **Scripts.** #325: an import fails when points were sent and none was written or kept, or when a finished session's counters do not add up. #324: the validator refuses more than eight satellites.
- **#322.** A name or a description that breaks the generated files is refused.
- **Dashboard.** #311: "Export All" saves a partial file that names the failed device. #320: the Import panel shows the causes when every point of a file is dropped. #316 item 1 and the rest of #271.
- **The rings: import only (PLAN-127; closes #258).** On v7.7.3.2, before each upload: two equal exports, the import of the first, cut below each device's oldest window, where every point counts as kept, written or cut (the cut points stay in the export files and in the ring keys), and a key count before and after. No delete on .184, .191 or .189. The ring keys stay, unread.
- **Boards (PLAN-128).** One run without a planned pause: .184, .173, .191, .189. .191 starts only after .184 and .173 passed every check and their first hourly save, .189 only after .191 did, and after the operator's line `live view .191: ok, ...`. On .173 only, on v7.7.3.3: one device deleted and imported back, with at least 1,500 free entries and two equal files on the build host.

## What this step does NOT do

- No change of the store: no new key, no change of a blob, a magic or a version. v7.7.3.2 reads what v7.7.3.3 writes, so the way back is v7.7.3.2's image.
- No new route that erases rings, no ring reader, no erase of keys without an owner: the census only reports them. Ring keys go only with a device's delete or with `/api/delete-data`, which erases all history.
- No clock rule for the reader and the boot (#259 goes to v1.1, PLAN-130). No change of the partition table.
- No closure analysis, no reality check, no KPI row, no method text: the Phase 7 closure review and the method pull request take them (PLAN-124).

## Risk tier and why

HIGH: the step removes the engine that wrote the history before v7.7.2.2, and runs on both production boards. One pull request, with a list of what can leave it: #322 first, then #311 with #320, #316 item 1 and #271 (PLAN-129). Never the boot test, #302, #303, #325, the two equal exports, a gate, a review round or an auditor.

## Critical rules that apply

| # | Rule | Why here |
| --- | --- | --- |
| 40 | No NVS write, erase, initialization or commit on the HTTP task (PLAN-075) | The census answers first and reads in a task of 8,192 B; the delete and the import keep their tasks |
| `AGENTS.md`, "Generated Files" | Edit the fragments, never `dashboard/sensor_history_multi.h` | The removal touches most fragments |
| `AGENTS.md`, "Auth Pattern" | Management routes behind the login | The census and the key count |
| `AGENTS.md`, "Streamed Responses" | History is streamed in chunks | #302 changes how a failed stream ends |
| `AGENTS.md`, "external_components Block" | The 16 KB httpd stack override must be compiled | The stress limits: 8,192 B on .191, 10,000 B on the others |
| SEC-003 | No secret in a command argument | Scripts and blocks read the login from the environment |
| PLAN-046, PLAN-047, PLAN-077 | The heap floor of 1,024 B; an image above 95 % of its slot stops, the C6 image above 90 % | .189's heap is the lowest of the fleet |

## Risks and mitigations

| Risk | Trigger | Mitigation |
| --- | --- | --- |
| The removal takes away something that the boot needs | A first boot of v7.7.3.3 | The supplied host test `tests/host/t17_boot.cpp` boots the committed firmware code; test boards first; `dev after` compares with the export from before the upload |
| History is lost on .173 | A power cut between the delete and the end of `trip` | Two equal files on the build host before the delete; the keys counted at once; the repair on the operator page; never a second `trip` from the top |
| An export looks complete and is not | A failed send on v7.7.3.2 (#302 is not in it) | Two equal exports, the count of windows, the older file of R16 |
| Points are refused on a nearly full board | Fewer than 1,130 free entries, on .189 from about 2027-01-07 (calculated) | `ring` stops on `room`; the same file is imported again after the next hourly save, cut below each device's oldest window |
| Production is flashed too early | An upload to .191 or .189 before the boards before it passed | `dev <IP> before` needs the kept lines of the earlier boards, and .189 also the operator's line |
| A board that still holds the oldest store loses it | .180 flashed with v7.7.3.3 | It goes through v7.7.3.2 first, with its migration `done` (PLAN-126) |
| Old keys without an owner | A board that once had other devices | The census reports them; the operator decides later, for each board |

## Context that carries forward to the next step

- The order after this step (PLAN-124): the Phase 7 closure review, the method pull request, R15b, the documentation audit, the tag v1.0. The milestone "Phase 7" closes at R18, not here.
- The rings' keys cost about 4 days of history on .184 and 3 on .189 once the store is full (calculated). The partition step of v1.1 is expected to end that; it is not designed. PLAN-130 asks it to decide the C6's partition size anew.
- From about 2027-01-08 the boards erase their oldest windows for room, as designed. A later compare starts at the device's oldest stored window.
- The host tests under `tests/host/` still have no CI job.
- `/api/status/full` still prints `persist_days` 45, a number of the old engine; it goes to v1.1.

## Open questions for the operator (answer before dispatch)

None. Answered on 2026-12-22 (operator): row 19a's Actual cell (R16b) is `planning 1, operator 1`, as this PR's `Docs/plan-of-record.md` writes it (the question was found by the check of session 49).

Also answered on 2026-12-22 (operator): review C stays in Muse Spark, always; review B runs in `agy`, which has two accounts with room (the operator's readings: a review takes at most 10 % of a 5-hour allocation, an audit with a lead and three sub-agents at most 55 %), so the second account is the fallback.

Every other choice is decided: the operator's answers of 2026-12-22 (PLAN-124 to PLAN-131).
