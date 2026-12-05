# Session log — v7.7.1.4 (R8), 2026-12-03

Coding agent: Codex, GPT-6, context window not shown, reasoning effort not shown.
PR #249, feature/v7.7.1.4-restore-budget. Dates in this log use America/Los_Angeles unless UTC is explicit.

This log preserves the initial implementation and dated review rounds as history. Amendment 1 below is the current item 5.7 disposition: .170 STOP/rollback and no further updates, .189 later PASS. Earlier pending references and the stored .170 boot argument are historical; do not run a .170 block again.

## Setup and execution

The setup checksum matched a8358374caab325771ebfee0aa7c9f5a0ca82f933677839afc851401e1896860 before reading or executing it. All eleven bundle files printed OK. No other planning-clone files were read except the bundle through the setup's authorized tar command. The prompt and check file were committed verbatim after the bootstrap commit. The nine copied documents passed their checksum gate. Firmware changes are exactly B1, R1, T4 and N1–N7, G1, W1 and W2; generated files came only from the pipeline. Version bump preflight ended with playwright_manifest_spec: PASS and all checks passed.

All four builds used ESPHome 2026.4.1, were cleaned before compilation and after upload, and passed their image gates. All uploads used timeout 300 and esphome upload, at permitted minutes: .173 at 18:26, .189 at 19:13, .170 at 19:26, .191 at 20:21. Satellite defaults were restored after each non-default target. git status --short printed nothing after .170 and .191 provisioning. Credentials stayed in the environment. No erase or manual persist request was made.

The first natural persist checks for .173, then .189 and .170, passed in order. After the .191 wait, the operator said to continue item 5.5. Its first observed v2 PASS was at uptime 9419 s with two successful writes; the reboot block then passed and restore with reboot ran immediately after it. No other device was uploaded. The 24-hour readings are pending item 5.7; run only after the operator's exact trigger. The wroom24 argument from 5.4 is 1796354821.

## Stops and command recoveries

No checkpoint or device gate failed. An anchored rg lookup incorrectly assumed PLAN-049 occupied the first column; a corrected lookup read the row. The first multi-hunk patch attempted an earlier hunk after a later-file hunk and failed atomically; ordered patches completed all ten edits before CHECKPOINT B, which passed. A connector read used repository_full_name where the tool required repo_full_name; the corrected read succeeded. These are agent command errors, not bundle defects. No known-tooling-defect recovery or checkpoint repair was used.

## Observed outputs

### Pre-implementation

```text
§2 PASS
scope list written: 40 paths
copied 9 files
CHECKPOINT 0 PASS
```

### CHECKPOINT B

```text
declaration order in dashboard/sensor_history_multi.h:
DEV_BUDGET_HAS_PSRAM             defined at line 1496, first used at line 1498
DEV_BUDGET_NO_PSRAM_SLOTS        defined at line 1501, first used at line 1555
DEV_BUDGET_PSRAM_MAX_SLOTS       defined at line 1503, first used at line 1555
DEV_NVS_PAGE_ENTRIES             defined at line 1505, first used at line 1521
DEV_NVS_ENTRY_BYTES              defined at line 1506, first used at line 1514
DEV_BUDGET_RESERVED_PAGES        defined at line 1508, first used at line 1531
DEV_TIER_SHARE                   defined at line 1510, first used at line 1551
dev_nvs_blob_entries_            defined at line 1513, first used at line 1531
dev_nvs_pages_for_               defined at line 1520, first used at line 1531
dev_budget_total_slots_          defined at line 1528, first used at line 1614
dev_tier_of_                     defined at line 1537, first used at line 1548
dev_budget_slots_                defined at line 1544, first used at line 1617
DevRingPlan                      defined at line 1567, first used at line 1574
dev_ring_plan_                   defined at line 1574, first used at line 1740
g_dev_budget_slots               defined at line 1590, first used at line 1594
g_dev_budget_total               defined at line 1591, first used at line 1598
dev_budget_get_                  defined at line 1593, first used at line 1727
dev_budget_total_get_            defined at line 1597, first used at line 5198
dev_tier_name_                   defined at line 1601, first used at line 1620
calculate_retention_budget_      defined at line 1606, first used at line 2225
dev_layout_mark_                 defined at line 1628, first used at line 1726
dev_ring_consistent_             defined at line 1647, first used at line 1731
DEV_META_MARKED_RING             defined at line 1655, first used at line 1757
DevRingSeen                      defined at line 1665, first used at line 1670
g_dev_ring_seen                  defined at line 1670, first used at line 1674
dev_ring_seen_put_               defined at line 1672, first used at line 1725
g_dev_ring_held                  defined at line 1684, first used at line 1688
dev_ring_hold_put_               defined at line 1686, first used at line 2071
dev_ring_held_                   defined at line 1691, first used at line 1791
dev_segment_newest_              defined at line 1698, first used at line 1797
dev_prepare_meta_                defined at line 1723, first used at line 1792
DevRestoreResult                 defined at line 1910, first used at line none
dev_restore_result_name_         defined at line 1922, first used at line 2251
DeviceRestoreReport              defined at line 1936, first used at line 1949
g_dev_restore                    defined at line 1949, first used at line 1952
dev_restore_get_                 defined at line 1951, first used at line 2264
dev_segment_valid_               defined at line 1961, first used at line 2131
dev_row_buffer_                  defined at line 1986, first used at line 2102
dev_buffer_newest_               defined at line 1998, first used at line 2180
dev_compare_point_               defined at line 2005, first used at line 2200
dev_ram_has_point_               defined at line 2023, first used at line 2215
DevRestoreSlot                   defined at line 2033, first used at line 2113
restore_device_v2_               defined at line 2067, first used at line 2248
restore_all_devices_v2           defined at line 2224, first used at line 6144
dev_restore_json_                defined at line 2262, first used at line 5219
CHECKPOINT B PASS
```

### Host test H2

```text
H2: all checks passed
host PASS
```

### C3 compile

```text
Total image size: 1442436 bytes (.bin may be padded larger)
RAM:   [==        ]  18.6% (used 60960 bytes from 327680 bytes)
Flash: [========  ]  81.5% (used 1442180 bytes from 1769472 bytes)
======================== [SUCCESS] Took 524.80 seconds ========================
INFO Successfully compiled program.
```

### C3 image

```text
C3 image: 1442576 B of the OTA slot of 1769472 B (81.5 %)
CHECKPOINT E PASS
```

### S3 compile

```text
Total image size: 1315447 bytes (.bin may be padded larger)
RAM:   [==        ]  20.4% (used 66988 bytes from 327680 bytes)
Flash: [=======   ]  74.3% (used 1315191 bytes from 1769472 bytes)
======================== [SUCCESS] Took 555.06 seconds ========================
INFO Successfully compiled program.
```

### S3 image

```text
s3 image: 1315600 B of the OTA slot of 1769472 B (74.3 %)
image PASS
```

### WROOM compile

```text
Total image size: 1289915 bytes (.bin may be padded larger)
RAM:   [==        ]  22.1% (used 72416 bytes from 327680 bytes)
Flash: [=======   ]  72.9% (used 1289659 bytes from 1769472 bytes)
======================== [SUCCESS] Took 516.34 seconds ========================
INFO Successfully compiled program.
```

### WROOM image

```text
wroom image: 1290064 B of the OTA slot of 1769472 B (72.9 %)
image PASS
```

### Aggregator compile

```text
Total image size: 944327 bytes (.bin may be padded larger)
RAM:   [===       ]  33.9% (used 111072 bytes from 327680 bytes)
Flash: [===       ]  30.0% (used 944071 bytes from 3145728 bytes)
======================== [SUCCESS] Took 472.13 seconds ========================
INFO Successfully compiled program.
```

### Aggregator image

```text
agg image: 944480 B of the OTA slot of 3145728 B (30.0 %)
image PASS
```

### dev173before

```text
dev 192.168.120.173: version v7.7.1.3, uptime 687462 s, free_heap 97448 B, min_free_heap 2191136 B, boot 1795663103
dev PASS
```

### v2173before

```text
v2 192.168.120.173 before: version v7.7.1.3, used_entries 3300, free_entries 12828, old engine segments 232, last_persist_epoch 1796349600, boot 1795663104, rings {'office': 24, 'first_floor': 24, 'outside': 24, 'wan_ping': 24} (-1: not known)
v2 PASS (before)
```

### dev173after

```text
dev 192.168.120.173: version v7.7.1.4, uptime 155 s, free_heap 104748 B, min_free_heap 2201708 B, boot 1796351181
dev PASS
```

### restore173

```text
restore 192.168.120.173: psram True, budget_total 408
restore 192.168.120.173 office: budget_slots 119, restore compared, meta slots 24, segments 24, rejected 0, points 192, newest 1796349600, old points 192, old newest 1796349600, compared 192, matched 192
restore 192.168.120.173 first_floor: budget_slots 119, restore compared, meta slots 24, segments 24, rejected 0, points 192, newest 1796349600, old points 192, old newest 1796349600, compared 192, matched 192
restore 192.168.120.173 outside: budget_slots 119, restore compared, meta slots 24, segments 24, rejected 0, points 192, newest 1796349600, old points 192, old newest 1796349600, compared 192, matched 192
restore 192.168.120.173 wan_ping: budget_slots 51, restore filled, meta slots 24, segments 24, rejected 0, points 192, newest 1796349600, old points 0, old newest 0, compared 0, matched 0
restore PASS: 192.168.120.173, boot 1796351180, office compared 24 segments 192 points, 192 of 192 match; first_floor compared 24 segments 192 points, 192 of 192 match; outside compared 24 segments 192 points, 192 of 192 match; wan_ping filled 24 segments 192 points
```

### v2173after

```text
v2 192.168.120.173 office: ok, meta_key dm_aa8eba31, valid_segments 24, next_slot 7, last_persist_epoch 1796353200, writes ok 1 skipped 0 failed 0
v2 192.168.120.173 first_floor: ok, meta_key dm_9ed41104, valid_segments 24, next_slot 7, last_persist_epoch 1796353200, writes ok 1 skipped 0 failed 0
v2 192.168.120.173 outside: ok, meta_key dm_c38eecc4, valid_segments 24, next_slot 7, last_persist_epoch 1796353200, writes ok 1 skipped 0 failed 0
v2 192.168.120.173 wan_ping: ok, meta_key dm_7a81c392, valid_segments 24, next_slot 7, last_persist_epoch 1796353200, writes ok 1 skipped 0 failed 0
v2 192.168.120.173 nvs: used_entries 3310 (before 3300), free_entries 12818, old engine segments 233, last_persist_epoch 1796353200 (before 1796349600), uptime 2810 s
v2 PASS: 192.168.120.173, the first after the upload, boot 1796351180, uptime 2810 s
```

### dev189before

```text
dev 192.168.120.189: version v7.7.1.3, uptime 687605 s, free_heap 39540 B, min_free_heap 21892 B, boot 1795666394
dev PASS
```

### v2189before

```text
v2 192.168.120.189 before: version v7.7.1.3, used_entries 11780, free_entries 4348, old engine segments 1080, last_persist_epoch 1796353200, boot 1795666394, rings {'office': 24, 'first_floor': 24, 'outside': 24, 'wan_ping': 24} (-1: not known)
v2 PASS (before)
```

### dev189after

```text
dev 192.168.120.189: version v7.7.1.4, uptime 137 s, free_heap 41748 B, min_free_heap 33416 B, boot 1796354016
c3heap: the uptime is 137 s; waiting 43 s until 180 s
c3heap reading 1: uptime 180 s, free_heap 42100 B, min_free_heap 33416 B
c3heap reading 2: uptime 211 s, free_heap 42100 B, min_free_heap 33416 B
c3heap: the higher free_heap is 42100 B; before the upload 39540 B; no more than 2,048 B below it
dev PASS
```

### restore189

```text
restore 192.168.120.189: psram False, budget_total 408
restore 192.168.120.189 office: budget_slots 24, restore compared, meta slots 24, segments 24, rejected 0, points 192, newest 1796353200, old points 192, old newest 1796353200, compared 192, matched 192
restore 192.168.120.189 first_floor: budget_slots 24, restore compared, meta slots 24, segments 24, rejected 0, points 192, newest 1796353200, old points 192, old newest 1796353200, compared 192, matched 192
restore 192.168.120.189 outside: budget_slots 24, restore compared, meta slots 24, segments 24, rejected 0, points 192, newest 1796353200, old points 192, old newest 1796353200, compared 192, matched 192
restore 192.168.120.189 wan_ping: budget_slots 24, restore filled, meta slots 24, segments 24, rejected 0, points 192, newest 1796353200, old points 0, old newest 0, compared 0, matched 0
restore PASS: 192.168.120.189, boot 1796354016, office compared 24 segments 192 points, 192 of 192 match; first_floor compared 24 segments 192 points, 192 of 192 match; outside compared 24 segments 192 points, 192 of 192 match; wan_ping filled 24 segments 192 points
```

### dev170before

```text
dev 192.168.120.170: version v7.7.1.3, uptime 683631 s, free_heap 24700 B, min_free_heap 1316 B, boot 1795670629
dev PASS
```

### v2170before

```text
v2 192.168.120.170 before: version v7.7.1.3, used_entries 11780, free_entries 4348, old engine segments 1080, last_persist_epoch 1796353200, boot 1795670629, rings {'office': 24, 'first_floor': 24, 'outside': 24, 'wan_ping': 24} (-1: not known)
v2 PASS (before)
```

### dev170after

```text
dev 192.168.120.170: version v7.7.1.4, uptime 150 s, free_heap 27368 B, min_free_heap 18968 B, boot 1796354821
dev PASS
```

### restore170

```text
restore 192.168.120.170: psram False, budget_total 408, no restore report (not asked on .170)
restore 192.168.120.170 heap: free_heap 27368 B, min_free_heap 18968 B before /api/storage-stats (without ?restore=1); free_heap 27284 B, min_free_heap 17876 B after it and the history reads; uptime 156 s
restore PASS: 192.168.120.170, boot 1796354820, wan_ping 96 and 96 points older than the boot in RAM; office history 4320 points; no restore report (not asked on .170)
```

### v2189after

```text
v2 192.168.120.189 office: ok, meta_key dm_aa8eba31, valid_segments 24, next_slot 7, last_persist_epoch 1796356800, writes ok 1 skipped 0 failed 0
v2 192.168.120.189 first_floor: ok, meta_key dm_9ed41104, valid_segments 24, next_slot 7, last_persist_epoch 1796356800, writes ok 1 skipped 0 failed 0
v2 192.168.120.189 outside: ok, meta_key dm_c38eecc4, valid_segments 24, next_slot 7, last_persist_epoch 1796356800, writes ok 1 skipped 0 failed 0
v2 192.168.120.189 wan_ping: ok, meta_key dm_7a81c392, valid_segments 24, next_slot 7, last_persist_epoch 1796356800, writes ok 1 skipped 0 failed 0
v2 192.168.120.189 nvs: used_entries 11780 (before 11780), free_entries 4348, old engine segments 1080, last_persist_epoch 1796356800 (before 1796353200), uptime 3572 s
v2 PASS: 192.168.120.189, the first after the upload, boot 1796354016, uptime 3572 s
```

### v2170after

```text
v2 192.168.120.170 office: ok, meta_key dm_aa8eba31, valid_segments 24, next_slot 7, last_persist_epoch 1796356800, writes ok 1 skipped 0 failed 0
v2 192.168.120.170 first_floor: ok, meta_key dm_9ed41104, valid_segments 24, next_slot 7, last_persist_epoch 1796356800, writes ok 1 skipped 0 failed 0
v2 192.168.120.170 outside: ok, meta_key dm_c38eecc4, valid_segments 24, next_slot 7, last_persist_epoch 1796356800, writes ok 1 skipped 0 failed 0
v2 192.168.120.170 wan_ping: ok, meta_key dm_7a81c392, valid_segments 24, next_slot 7, last_persist_epoch 1796356800, writes ok 1 skipped 0 failed 0
v2 192.168.120.170 nvs: used_entries 11780 (before 11780), free_entries 4348, old engine segments 1080, last_persist_epoch 1796356800 (before 1796353200), uptime 2772 s
v2 192.168.120.170 heap: free_heap 26576 B, min_free_heap 7252 B before /api/storage-stats; free_heap 26584 B, min_free_heap 7252 B after it; uptime 2772 s
v2 PASS: 192.168.120.170, the first after the upload, boot 1796354821, uptime 2772 s
```

### dev191before

```text
dev 192.168.120.191: version v7.7.1.1, uptime 461555 s, free_heap 63628 B, min_free_heap 8445964 B, boot 1795896058
dev PASS
```

### v2191before

```text
v2 192.168.120.191 before: version v7.7.1.1, used_entries 0, free_entries 129024, old engine segments 0, last_persist_epoch 0, boot 1795896058, rings none (-1: not known)
v2 PASS (before)
```

### dev191after

```text
dev 192.168.120.191: version v7.7.1.4, uptime 149 s, free_heap 63584 B, min_free_heap 8451264 B, boot 1796358123
dev PASS
```

### restore191initial

```text
restore 192.168.120.191: psram True, budget_total 11928
restore 192.168.120.191 wan_ping: budget_slots 360, restore empty, meta slots 0, segments 0, rejected 0, points 0, newest 0, old points 0, old newest 0, compared 0, matched 0
restore PASS: 192.168.120.191, boot 1796358123, wan_ping empty 0 segments 0 points
```

### v2191after

```text
v2 192.168.120.191 wan_ping: ok, meta_key dm_7a81c392, valid_segments 2, next_slot 2, last_persist_epoch 1796364000, writes ok 2 skipped 0 failed 0
v2 192.168.120.191 nvs: used_entries 25 (before 0), free_entries 128999, old engine segments 0, last_persist_epoch 0 (before 0), uptime 9419 s
v2 PASS: 192.168.120.191, the first after the upload, boot 1796358123, uptime 9419 s
```

### reboot191

```text
reboot PASS: 192.168.120.191, boot 1796367552
```

### restore191reboot

```text
restore 192.168.120.191: psram True, budget_total 11928
restore 192.168.120.191 wan_ping: budget_slots 360, restore filled, meta slots 360, segments 2, rejected 0, points 14, newest 1796364000, old points 0, old newest 0, compared 0, matched 0
restore PASS: 192.168.120.191, boot 1796367552, wan_ping filled 2 segments 14 points
```

## Browser-test jobs

The last completed PRE-PR before this final Review B commit names 0012627ba0f12e0c5b453d0c79137d2df52e5a0b. All seven browser jobs on that head succeeded in run 47499233161. The table records that already-tested input head; final commit validation is in the PR body and closing comments after commit.

| Job | Head | Result |
|---|---|---|
| browser-tests (3sensor) | 0012627ba0f12e0c5b453d0c79137d2df52e5a0b | success |
| browser-tests (1sensor) | 0012627ba0f12e0c5b453d0c79137d2df52e5a0b | success |
| browser-tests (2sensor) | 0012627ba0f12e0c5b453d0c79137d2df52e5a0b | success |
| browser-tests (4sensor) | 0012627ba0f12e0c5b453d0c79137d2df52e5a0b | success |
| browser-tests (mixed) | 0012627ba0f12e0c5b453d0c79137d2df52e5a0b | success |
| browser-tests (aggregator) | 0012627ba0f12e0c5b453d0c79137d2df52e5a0b | success |
| browser-tests (system) | 0012627ba0f12e0c5b453d0c79137d2df52e5a0b | success |

## Remaining gates

CHECKPOINT F and PRE-PR on 9a8e436 passed. The inline block printed inline PASS before any review-round edit or push. The first run and subsequent runs printed inline WAIT until Copilot posted; no file changed during that wait. Gemini review 6184885487 and Copilot review 6185094808 both name 9a8e436; Codex status comment 7404290425 completed on that head with no findings. All reviews and comments were refreshed and the single review thread read; all pagination flags were false. Copilot C1 (Low, discussion 4796790934) was warranted: the agent's plan-of-record sentence described R8 as both merged and pending. It now states R6 is last merged while PR #249 is open, and R8 becomes last merged on this PR's merge, preserving item 6.2's destination and next step. Copilot withdrew its arithmetic-test candidate as incorrect; no fixed firmware text changed. Gemini and Codex had no findings. Copilot explicitly could not complete its selected-tier review due to model policy or plan restrictions; no complete Copilot review is claimed. External reviews A, C and B have not posted.

The latest pr-body-check, prompt-lint and preflight-and-compile succeeded on 9a8e436. An earlier pr-body-check failed before the required draft body was populated; two newer runs passed. This is CI/body timing, not a failed supplied checkpoint. The round-completion commit will run F and PRE-PR, update the PR body and run body before posting the assessment. The operator-triggered wroom24 and both later v2 checks remain pending; their PASS lines will be copied unchanged after item 5.7. No accepted exception and no new board reading for the inline round.

## Review A/C round — 2026-12-04

Reviewed head: bf0d2d8a9f5ccea9437c31f523b1394e1c70cbb6. Review A: Claude Opus 5.5, effort xhigh, comment 7405593885. Review C: Muse Spark 1.3, effort not shown, comment 7405601232. The later Gemini review 6185499808 and thread 4797112660 also address bf0d2d8. All reviews, comments and both threads were refreshed; pagination has no further pages. Copilot's earlier review remains incomplete. Review B has not posted.

A-L1 and A-L2 (Low) and A-C1 (Cosmetic) are warranted. Item 6.2's intended post-merge plan wording and simple Done in PR #249 row are restored; temporary inline history is kept in the audit instead. All six recommendation description cells were restored verbatim from main, retaining their current status cells and original historical measurements. Criterion 13 now records the already observed inline PASS and body PASS on bf0d2d8. These are agent documentation errors, not a bundle defect or firmware fix.

Gemini G-M1 is not warranted: handle_storage_stats_ declares char num[160], not 128. For dev_restore_json_, part 0 has four uint16_t numeric fields and the longest result name collision (9 characters), for at most 120 characters; part 1 has four uint16_t counts and two uint32_t epochs, for at most 141. Including NUL they require 121 and 142 bytes, both below 160. A temporary string-length calculation confirmed these bounds without changing code or adding a permanent test. The existing parsed restore PASS outputs are additional live evidence of valid JSON for the actual reports.

Question dispositions:

- A-Q1: no earlier post-upload v2 .191 invocation occurred before the saved PASS at uptime 9419 s. No WAIT or ERROR was omitted. The post-upload dev and initial restore ran, then the wait; after the operator's resume instruction, the first v2 PASS recorded two successful writes, followed by reboot PASS and immediate restore reboot PASS. No measurements are being inferred or replaced.
- A-Q2: the R10 plan does not explicitly specify the retained-history reader beyond the newest 24-slot RAM restore window. Routed to CURRENT-STATE.md, row "PR #249 review A Q2", for R10 production. No future reader is implemented here.
- C-Q1: dev_buffer_newest_ uses the last logical epoch; it is not a maximum scan for arbitrary pre-populated out-of-order buffers. R8 invokes restore once at boot after the old restore; this is not proof of the helper's correctness for future reuse. Routed as a question, without asserting a live-board defect, to CURRENT-STATE.md, row "PR #249 review C Q1" for R10 production/tests. Fixed R1 and H2 stay unchanged.
- C-Q2: the .170 before and after lines came from commands addressed to 192.168.120.170, independently of .189. The recorded boot epochs and heap lines identify .170. Matching full-ring NVS totals and persist epochs reflect matching configurations and scheduled writes; nothing was copied from .189.
- C-Q3: the body block explicitly excludes Bot authors and logins ending in [bot] when scanning discussion text; bot boilerplate does not permit agent/operator mentions or new bot tasks. The checked agent-authored text remains compliant.

Review C reports no findings. Its readiness advice is evidence, not authorization to merge or a waiver of issue #248 before R10. No board was contacted, no upload or reboot performed, and no 24-hour block run for this round. The explicit item 5.7 trigger and review B remain pending.

All required checks on the reviewed head succeeded: seven browser jobs in run 47290040623, preflight-and-compile in 47290040605, prompt-lint in 47290040651 and latest pr-body-check in 47290255304. The browser table above now names that last PRE-PR head before this commit. The new round head is validated by F, PRE-PR and body before its assessment comment; no audit commit is claimed to test itself.

Tooling recovery: the PR metadata connector expects repository_full_name, unlike the comments connector's repo_full_name; a failed parameter-validation read was corrected immediately. A gh API read also appended its event-listener hint to the combined terminal output. The PR body was fetched again through structured connector metadata so that this local CLI hint is never copied into the body.

## Amendment 1 — 2026-12-05, operator decision after the .170 stop

The original wroom24 failure stopped the step exactly as required; neither later writer check ran at that stop. The operator rolled .170 back to v7.7.1.3 by OTA and decided it is unsuitable for further development and receives no further firmware update. The checksum-verified amendment authorizes resumption under a changed acceptance contract, not a rerun of .170 or a claim that its 24-hour gate passed.

Amendment setup SHA-256: 11f3aeee13d8bfdae6cce8d0a64b3c25ec8d75efa13ea119b45a76616e4cb64f. All eleven bundle files printed OK. Amended prompt SHA-256: 74115b7c4c24dc3ce5dfd803bebcfa29f90472787dda52467d0ae55a54412543; check file: cd1c05e0bd2dad3a6f3e371a28745dcf9dcbfd213d9ac609ebd995d9cde9c357. Both were committed verbatim in 695d29a. The nine supplied copied documents and all firmware texts remain unchanged.

The only live board command in this amendment was v2 192.168.120.189 later. It passed on the upload boot: 104947 s uptime, free_heap 39004 B, min_free_heap 26832 B; all four devices have 29 successful writes and zero skipped or failed writes, and the old engine advanced. No .170 block, wroom24 rerun, later .170 check, upload or reboot was performed.

The stop lines and C3 PASS line are preserved unchanged:

```text
wroom24 192.168.120.170: version v7.7.1.4, uptime 101194 s, free_heap 25092 B, min_free_heap 880 B, boot 1796354822
⛔ CHECKPOINT FAILED - wroom24: min_free_heap of .170 is 880 B, below the floor of 1,024 B (PLAN-046): STOP and report
v2 192.168.120.189 PASS (later): boot 1796354016, uptime 104947 s, free_heap 39004 B, min_free_heap 26832 B, since the first v2 PASS at 1796357588: old engine last_persist_epoch 1796356800 -> 1796457600, writes_ok grew for office, first_floor, outside, wan_ping
```

Operator's supplied post-rollback fleet reading, dated 2026-12-05 (not an agent device read):

```text
sat-esp32-4m-170  192.168.120.170 production project  v7.7.1.3 min_free_heap=11428 httpd_wm=12740
```

The lower since-boot minimum is an acceptance failure, not proof of a memory leak or a diagnosed firmware root cause. Amendment 1 replaces the missing .170 PASS lines with this stop evidence, rollback and operator decision; it retains .189's actual later PASS. Future retirement work is routed to CURRENT-STATE.md, row "Operator decision 2026-12-05 (.170)": R18a's planning session removes .170 from later flash targets, decides whether .191 keeps polling it, and writes the decision row. No copied decision log, future board list or aggregator configuration is changed here.

The record, state, changelog and log now distinguish .170's historical v7.7.1.4 validation from its operator-reported v7.7.1.3 rollback. Review A/C history remains unchanged. This operator amendment is not a review finding or another firmware fix cycle. Review B and the final body gate remain pending.

### C3 later block — full verbatim output

```text
v2 192.168.120.189 office: ok, meta_key dm_aa8eba31, valid_segments 24, next_slot 11, last_persist_epoch 1796457600, writes ok 29 skipped 0 failed 0
v2 192.168.120.189 first_floor: ok, meta_key dm_9ed41104, valid_segments 24, next_slot 11, last_persist_epoch 1796457600, writes ok 29 skipped 0 failed 0
v2 192.168.120.189 outside: ok, meta_key dm_c38eecc4, valid_segments 24, next_slot 11, last_persist_epoch 1796457600, writes ok 29 skipped 0 failed 0
v2 192.168.120.189 wan_ping: ok, meta_key dm_7a81c392, valid_segments 24, next_slot 11, last_persist_epoch 1796457600, writes ok 29 skipped 0 failed 0
v2 192.168.120.189 nvs: used_entries 11780 (before 11780), free_entries 4348, old engine segments 1080, last_persist_epoch 1796457600 (before 1796353200), uptime 104947 s
v2 192.168.120.189 since the first v2 PASS (uptime 3572 s): old engine last_persist_epoch 1796356800 -> 1796457600; writes_ok grew for ['office', 'first_floor', 'outside', 'wan_ping']
v2 192.168.120.189 PASS (later): boot 1796354016, uptime 104947 s, free_heap 39004 B, min_free_heap 26832 B, since the first v2 PASS at 1796357588: old engine last_persist_epoch 1796356800 -> 1796457600, writes_ok grew for office, first_floor, outside, wan_ping
```

The original wroom24 command exited 1 and its prescribed failure comment is 7434229442 on PR #249. Amendment 1 is the operator's authorization to resume; the failed check was not silently waived or repaired. The operator's supplied fleet output is the sole post-rollback source for .170 and also includes the .173 and .191 lines reproduced in the Review B section below. Only .189 was read by the agent during this amendment; no further .170 or other fleet-address read was requested. Operator-supplied evidence is distinct from agent device requests. Current copied method, decision, review, operator and handoff files remain the original supplied texts; only the amended prompt/check file and authorized state records change. Scope remains the 40-path list.

The amendment setup, bundle hashes, branch and clean tree checks passed; both amendment files were copied verbatim and pushed before reading the changed task instructions. No amendment command failed and no recovery was needed. This round updates the records, then commits/pushes and runs F, PRE-PR, the PR body update and body 249 before assessment. Review B and body final remain for the next operator-led round.

## Review B — Gemini 4 Neon, High, reviewed head 0012627

Review comment 7435292046 names head 0012627ba0f12e0c5b453d0c79137d2df52e5a0b, model Gemini 4 Neon in Google Antigravity, effort High, context window/tokens not shown, no compaction. All comments, reviews and both threads were refreshed; pagination has no further pages. B independently reconstructed the fixed fragments and ran H2 with optimization and sanitizers; no firmware finding was raised. Its G11/G31 failures are documentation findings, addressed below.

| ID | Severity | Assessment | Disposition |
|---|---|---|---|
| B-M1 | Medium | Warranted public evidence gap. The operator did supply the .173 and .191 fleet lines in the amendment dispatch, so the dates are supported; the PR records previously included only the .170 line. | Added the exact three relevant operator lines to this record, session log and PR body; clarified the log's distinction between operator-supplied evidence and agent device requests. Kept the correct 2026-12-05 fleet dates. No board read. |
| B-L1 | Low | Warranted: temporary pending-observation/review sentences in the release changelog contradicted amendment 1. | Removed stale pending sentences from the v7.7.1.4 entry and recorded completed A/C/B assessments without claiming the WROOM gate passed. |
| B-L2 | Low | Warranted: §4's note ignored the device floor stop; §5 cited old bf0d2d8 evidence as current; the A/C fix commit was unnamed. | Separated zero prompt/code-edit checkpoint saves from the one device acceptance failure, named bf0d2d8 and 4d10a01, counted this B documentation fix cycle, and refreshed evidence to verified input head 0012627. The final commit hash and its post-commit validation are in the PR body and closing comments, avoiding a self-referential audit hash. |
| B-C1 | Cosmetic | Warranted final-round housekeeping: CURRENT-STATE.md still called review B pending. | Marked A/C/B assessed, removed the pending-B shipping-row phrase, and made the next action R18a bundle production after the operator's merge. |

Operator-supplied fleet lines in the amendment dispatch dated 2026-12-05, verbatim (not agent reads):

```text
sat-esp32-4m-170  192.168.120.170 production project  v7.7.1.3 min_free_heap=11428 httpd_wm=12740
sat-s3-4m-173     192.168.120.173 test       project  v7.7.1.4 min_free_heap=2191624 httpd_wm=12000
agg-s3-16m-1      192.168.120.191 production project  v7.7.1.4 min_free_heap=8445344 httpd_wm=12404
```

The full operator output was already available in the task conversation. Only these in-scope lines are repeated; no other fleet address was contacted or changed. .170's post-rollback version/heap comes solely from the operator. .173 and .191's fleet dates are likewise operator evidence; the direct agent readings remain dated 2026-12-03. .189's later reading was taken directly under amendment 1.

Earlier review findings retain their dispositions. Copilot's initial review remains incomplete; Gemini, Codex, A, C and B all posted and were assessed. No reviewer is absent. R10 questions remain routed, not implemented. The WROOM stop/rollback and C3 later PASS remain unchanged, and no board command, firmware edit, bot task, merge or approval was performed for review B.

The latest completed PRE-PR before this final documentation commit is 0012627; all ten required jobs passed on it (browser run 47499233161, compile 47499233233, lint 47499233465, latest body check 47499455229). After committing this round, F and PRE-PR run on its actual hash, the PR body and Review B row name that hash, body runs before assessment, and body final runs only after all final-head checks complete. The PR body and the final PASS comment hold the final head's evidence; this audit commit does not claim to know its own hash in advance.


Final-round validation sequence: commit and push these documentation/evidence fixes; run amended F and PRE-PR on that actual commit; update the PR body and Review B summary; run body before posting the assessment; wait for every final-head check to complete; tick the final CI criterion, run body 249 final and post its exact final PASS line. The final commit hash is in those external closing records rather than a self-referential source-file hash. No board commands or firmware changes are part of this round.


