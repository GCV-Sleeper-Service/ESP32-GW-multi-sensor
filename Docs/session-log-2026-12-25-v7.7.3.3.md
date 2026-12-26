# R17 v7.7.3.3 session log

Codex, based on GPT-6. Times are UTC.

The operator's dispatch record identifies the intended agent as Codex in VS Code, GPT-6.2 Sol, with Medium reasoning effort. The active harness identifies the agent as Codex, based on GPT-6, and does not expose a more specific model name, context window, or effort.

The [operator's confirmation](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/329#issuecomment-8082823149) confirms the dispatch identity on both accounts and restates the original .191 observation in the exact UTC form.

## Build and verification

- The setup and bundle hashes matched. The draft PR opened at bootstrap commit `7d77555`, and the checked dispatch files were pushed at `81daca8`.
- `§2 PASS`, `CHECKPOINT 0 PASS`, and `copy verify PASS` completed. The shared checkout moved to `main` at 19:40:31. The reflog records the branch change. Its initiator is unknown. At 19:45:52 the operator-authorized switch restored the feature branch and carried the uncommitted edit.
- The old history engine removal passed the C3 compile and cross-version format gate. Task Groups 1 through 3 were committed at `2acebab`, `ca4136a`, and `528eca5`.
- `CHECKPOINT C PASS` on `eab3636` repeated the source, host, format, Python, and browser checks and passed preflight and lint.
- Saved gate results at 20:16:50 (format), 20:19:14 (host), 20:25:15 (tests), 20:34:12 (C3 image), 20:43:10 (C6 image), 20:53:00 (S3 satellite image), 21:01:35 (aggregator image), and 21:25:53 (local CI).
- After the session interruption, the working tree was clean, all four image hashes matched, and the local CI result was saved. The push screen passed and the implementation was pushed to draft PR #329.

## Board 192.168.120.184

- 21:30:13 `dev before` passed on v7.7.3.2. The migration was done. The partition had 5,606 free entries and 10,522 used entries.
- 21:30:33 `count before` passed. 21:32:24 `ring` passed. The two exports matched and held the older file. The import wrote 16 points and kept 29,838.
- 21:32:32 `window` passed and OTA succeeded. The board restarted at 21:32:42.
- 21:33:15 `dev after` passed on v7.7.3.3. The export matched all 29,854 saved points across eight series, with zero points cut or lost.
- 21:33:25 `live` passed. 21:33:49 `count after` passed with all 100 ring keys accounted for and 740 keys in the census.
- 21:36:19 `stress` passed with a minimum HTTP stack watermark of 11,792 B, zero failed requests, and no restart.
- 21:36 `saved` returned WAIT for the 22:10 hourly save. The gate names 22:12 UTC for the next run.
- 22:28 `saved` passed. All four devices wrote successfully at 22:10. The export held 29,878 points, matched 29,838 points from the pre-upload backup and 20,406 from the older baseline, and reported zero evicted windows.

## Board 192.168.120.173

- 22:28:33 `dev before` passed on v7.7.3.2. The migration was done. The partition had 6,732 free entries and 9,396 used entries.
- 22:28:49 `count before` passed. 22:30:55 `ring` passed with zero ring keys. Both exports matched and held the older file. The import wrote 8 points and kept 29,430.
- 22:31:04 `window` passed and OTA succeeded. The board restarted at 22:31:20.
- 22:31:54 `dev after` passed on v7.7.3.3. The export matched all 29,438 saved points across eight series.
- 22:32:04 `live` passed. 22:32:23 `count after` passed with 630 keys in the census.
- 22:35:00 `stress` passed with a minimum HTTP stack watermark of 11,064 B, zero failed requests, and no restart.
- 22:36:36 `trip` passed. The `first_floor` delete erased all 226 counted keys with zero failures, then the import restored all 10,646 points.
- 22:36 `saved` returned WAIT for the 23:10 hourly save. The gate names 23:12 UTC for the next run.
- 23:14:03 `saved` passed after the 23:10 hourly save. All four devices wrote successfully, including `first_floor` after its delete. The export matched 29,430 pre-upload points and 22,574 older baseline points. Zero windows were evicted.

## Board 192.168.120.191

- 23:14:18 `dev before` passed on v7.7.3.2. Migration was `none`. The partition had 124,425 free entries and 4,599 used entries.
- 23:14:30 `count before` passed. 23:15:01 `ring` passed. Both exports matched and held the older file. The import kept all 4,150 points, and all 328 ring keys remained.
- 23:15:22 `window` passed and OTA succeeded. The board restarted at 23:15:31.
- 23:16:01 `dev after` passed on v7.7.3.3. The export matched all 4,150 saved points across two series.
- 23:16:09 `live` passed. 23:16:19 `count after` passed with 417 keys in the census and all 328 ring keys accounted for.
- 23:16:25 `proxy` passed. It served all 96 office temperature points requested from .189. The HTTP stack watermark read 9,928 B after the proxy requests.
- 23:18:38 `stress` passed at the aggregator's 8,192 B floor. The underlying script exited 1 at its 10,000 B threshold and measured 9,928 B, with zero failed waves, zero failed requests, and no restart.
- 23:18 `saved` returned WAIT for the 00:10 UTC hourly save on 2026-12-26. The gate names 00:12 UTC for the next run.
- 2026-12-26 00:16:42 `saved` passed after the 00:10 hourly save. The export held 4,158 points, matched all 4,150 pre-upload points and 2,600 older baseline points, and reported zero evicted windows.

## Board 192.168.120.189

- 2026-12-26 00:37:33 `dev before` passed on v7.7.3.2. Migration was done. The partition had 4,125 free entries and 12,003 used entries.
- 00:37:50 `count before` passed. 00:40:36 `ring` passed. Both exports matched and held the older file. The import wrote 16 points and kept 35,324, with all 75 ring keys unchanged.
- 00:40:46 `window` passed and OTA succeeded. The board restarted at 00:40:59.
- 00:41:40 `dev after` passed on v7.7.3.3. The export matched all 35,340 saved points across eight series.
- 00:41:48 `live` passed. `count after` returned WAIT because the count window had closed. The gate names 01:12 UTC for the next run.
- 01:14:00 `count after` passed. The census counted 830 keys, including all 75 ring keys and one migration record.
- 01:16:36 `stress` passed with a minimum HTTP stack watermark of 11,712 B, zero failed requests, and no restart.
- 01:16:57 `saved` passed after the 01:10 hourly save. All four devices wrote successfully. The export held 35,364 points, matched 35,324 pre-upload points and 26,028 older baseline points, and reported zero evicted windows.

## The operator's lines

live view .191: ok, 2026-12-26 00:26 UTC

The operator reported 4:26 PM PST on 2026-12-25. The line above records the same time in UTC.

Original operator message, preserving its code spans and time zone: `live view .191: ok, 2026-12-25 4:26PM `PST

## Inline review

The inline rerun passed on `31370f2`. Gemini and the automatic Codex review completed. Copilot posted an incomplete review with two findings. Four findings required no code change. The four-digit legacy key and hash-collision ownership findings were routed to the operator and planning session because the supplied census oracle also encodes the existing rules.

## External and requested Codex reviews

Reviews A and C led to a documentation fix cycle, and Review B led to a second one to record the operator's answers and reconcile the audit counts. The requested Codex review returned receipt 8083476062 with zero P0–P3 findings on `3b6cf31ce60357645ca99d1d77c7b805439789af`. All review-round commits retained firmware identity `3f74831bbca5`.

## Kept evidence lines

host PASS: run-host-tests PASS (20 runs: 10 tests, plain and ASan); the old reader rule fails t17_reader, firmware 3f74831bbca5
format PASS: the layout, the keys and the rules of the v3 store equal v7.7.3.2, firmware 3f74831bbca5
tests PASS: Ran 106 tests, OK; the supplied files equal their supplied texts; dashboard/sensor_history_multi.h and the manifest header fit their sources
ci PASS: CI-PARITY PASS 8 of 8 at eab3636c4ff121f0624ae5bb0a04c05fd218bfef
image c3 PASS: 1452608 B of the OTA slot of 1769472 B (82.1 %), the markers of this version in it, none of the removed engine, SHA-256 29ed500cb0e2457d80c4af0a918aa8e9ea6ddf808d76152ee818b8124cb75240, firmware 3f74831bbca5
image c6 PASS: 1553280 B of the OTA slot of 1769472 B (87.8 %), the markers of this version in it, none of the removed engine, SHA-256 7dfbe16165aec10892f0ac4a8f1eac9950b7dcf27a8e2f981a6a127e7bf9cd1a, firmware 3f74831bbca5
image s3 PASS: 1323680 B of the OTA slot of 1769472 B (74.8 %), the markers of this version in it, none of the removed engine, SHA-256 6960f3ba1390a84067547cd05ed7e7e71fd7e3a057788cc7c23fd7a965ce6259, firmware 3f74831bbca5
image agg PASS: 942528 B of the OTA slot of 3145728 B (30.0 %), the markers of this version in it, none of the removed engine, SHA-256 14182c0dfd94d5f04adf0464f79fc24c17f0e1fd2cef4237dc7e290c9bcd3170, firmware 3f74831bbca5
count PASS: 192.168.120.184: office d3 232 ds 24 dm 1 m3 1; first_floor d3 227 ds 24 dm 1 m3 1; outside d3 121 ds 24 dm 1 m3 1; wan_ping d3 55 ds 24 dm 1 m3 1
ring PASS: 192.168.120.184: 29854 points in two equal exports, 635 windows for 635 d3 keys, older file held, import sent 29854 written 16 kept 29838 cut 0, ring keys ds 96 dm 4 unchanged
dev PASS: 192.168.120.184 after, firmware 3f74831bbca5
live PASS: 192.168.120.184: timestamp 1798234400, within 30 s of the host's clock, +5 s after 5 s, firmware 3f74831bbca5
count PASS: 192.168.120.184: office d3 232 ds 24 dm 1 m3 1; first_floor d3 227 ds 24 dm 1 m3 1; outside d3 121 ds 24 dm 1 m3 1; wan_ping d3 55 ds 24 dm 1 m3 1, firmware 3f74831bbca5
stress PASS: 192.168.120.184: minimum 11792 B, limit 10000 B, firmware 3f74831bbca5
saved PASS: 192.168.120.184: first hourly save ok on every device, compare PASS 29838 points, 0 evicted, firmware 3f74831bbca5
count PASS: 192.168.120.173: office d3 230 ds 0 dm 0 m3 1; first_floor d3 225 ds 0 dm 0 m3 1; outside d3 121 ds 0 dm 0 m3 1; wan_ping d3 49 ds 0 dm 0 m3 1
ring PASS: 192.168.120.173: 29438 points in two equal exports, 625 windows for 625 d3 keys, older file held, import sent 29438 written 8 kept 29430 cut 0, ring keys ds 0 dm 0 unchanged
dev PASS: 192.168.120.173 after, firmware 3f74831bbca5
live PASS: 192.168.120.173: timestamp 1798237918, within 30 s of the host's clock, +6 s after 5 s, firmware 3f74831bbca5
count PASS: 192.168.120.173: office d3 230 ds 0 dm 0 m3 1; first_floor d3 225 ds 0 dm 0 m3 1; outside d3 121 ds 0 dm 0 m3 1; wan_ping d3 49 ds 0 dm 0 m3 1, firmware 3f74831bbca5
stress PASS: 192.168.120.173: minimum 11064 B, limit 10000 B, firmware 3f74831bbca5
trip PASS: 192.168.120.173: first_floor, free 6732, erased 226 of 226, failed 0, left 0, session 1138556337, 10646 points back, firmware 3f74831bbca5
saved PASS: 192.168.120.173: first hourly save ok on every device, compare PASS 29430 points, 0 evicted, firmware 3f74831bbca5
count PASS: 192.168.120.191: wan_ping d3 88 ds 327 dm 1 m3 1
ring PASS: 192.168.120.191: 4150 points in two equal exports, 88 windows for 88 d3 keys, older file held, import sent 4150 written 0 kept 4150 cut 0, ring keys ds 327 dm 1 unchanged
dev PASS: 192.168.120.191 after, firmware 3f74831bbca5
live PASS: 192.168.120.191: timestamp 1798240563, within 30 s of the host's clock, +6 s after 5 s, firmware 3f74831bbca5
count PASS: 192.168.120.191: wan_ping d3 88 ds 327 dm 1 m3 1, firmware 3f74831bbca5
proxy PASS, firmware 3f74831bbca5
stress PASS: 192.168.120.191: minimum 9928 B, limit 8192 B, firmware 3f74831bbca5
saved PASS: 192.168.120.191: first hourly save ok on every device, compare PASS 4150 points, 0 evicted, firmware 3f74831bbca5
count PASS: 192.168.120.189: office d3 232 ds 24 dm 1 m3 1; first_floor d3 232 ds 24 dm 1 m3 1; outside d3 232 ds 24 dm 1 m3 1; wan_ping d3 54 ds 0 dm 0 m3 1
ring PASS: 192.168.120.189: 35340 points in two equal exports, 750 windows for 750 d3 keys, older file held, import sent 35340 written 16 kept 35324 cut 0, ring keys ds 72 dm 3 unchanged
dev PASS: 192.168.120.189 after, firmware 3f74831bbca5
live PASS: 192.168.120.189: timestamp 1798245702, within 30 s of the host's clock, +5 s after 5 s, firmware 3f74831bbca5
count PASS: 192.168.120.189: office d3 232 ds 24 dm 1 m3 1; first_floor d3 232 ds 24 dm 1 m3 1; outside d3 232 ds 24 dm 1 m3 1; wan_ping d3 54 ds 0 dm 0 m3 1, firmware 3f74831bbca5
stress PASS: 192.168.120.189: minimum 11712 B, limit 10000 B, firmware 3f74831bbca5
saved PASS: 192.168.120.189: first hourly save ok on every device, compare PASS 35324 points, 0 evicted, firmware 3f74831bbca5
