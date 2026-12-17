# R14 v7.7.3.1 session log

[PR #272](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/272) · December 16, 2026 Pacific

## Build and test results

| Build | RAM | Flash used | OTA image |
|---|---:|---:|---:|
| C3 .189 | RAM: 63,432 / 327,680 B (19.4%) | Flash: 1,465,320 / 1,769,472 B (82.8%) | 1,465,728 B (82.8%) |
| C6 .184 | RAM: 69,660 / 327,680 B (21.3%) | Flash: 1,566,094 / 1,769,472 B (88.5%) | 1,566,448 B (88.5%) |
| S3 .173 | RAM: 69,468 / 327,680 B (21.2%) | Flash: 1,335,979 / 1,769,472 B (75.5%) | 1,336,384 B (75.5%) |
| Aggregator | RAM: 100,744 / 327,680 B (30.7%) | Flash: 951,251 / 3,145,728 B (30.2%) | 951,648 B (30.3%) |

- H6 PASS: every case (291 checks).
- Chromium reported 17 passed in 32.3 s. Checkpoint B passed.
- Ran 43 tests in 5.400 s. The suite reported OK and Checkpoint S passed.
- At `56384d6`, all seven GitHub browser jobs passed (1sensor, 2sensor, 3sensor, 4sensor, aggregator, mixed and system). Preflight and compile and prompt lint passed. The PR body check failed while the draft held its bootstrap body.

## Firmware and device evidence

```text
host: H6, 291 checks, fragments 2497eed4eb97
c3 image: 1465728 B of the OTA slot of 1769472 B (82.8 %), 'Import queue full' in it, SHA-256 56bebc2caf25e39ea315024f0ee0b39b2d71887e663f7790b054a366701626c0, firmware 0c90e546acbb
c6 image: 1566448 B of the OTA slot of 1769472 B (88.5 %), 'Import queue full' in it, SHA-256 81e6fa2e0069ab7ea03831da6242c49774abcf6e8e21f4681904d26a542c9470, firmware 0c90e546acbb
s3 image: 1336384 B of the OTA slot of 1769472 B (75.5 %), 'Import queue full' in it, SHA-256 dc1b2fa5ea3aa5815aed6f5950a81a7ff53f9c852c055b704c2bc4ed2a8df545, firmware 0c90e546acbb
agg image: 951648 B of the OTA slot of 3145728 B (30.3 %), 'Import queue full' in it, SHA-256 d062c58ae70a640d6eafd735767367972cfef85445765a0791d52e1001c7991b, firmware 0c90e546acbb
dev 192.168.120.184 before: version v7.7.2.3, uptime 145573 s, free_heap 130716 B, min_free_heap 111992 B; migration done, delete none; 23038 points of 8 series exported to /root/v7731/192.168.120.184-2026-12-16-before.csv, check PASS; each series of the manifest in it or empty on the board; /api/storage-stats saved beside it, used_entries 8362, at 2026-12-16T22:05:29Z, firmware 0c90e546acbb
dev 192.168.120.184 after: version v7.7.3.1, migration done, delete none, keys none, import none; the export after the upload (/root/v7731/192.168.120.184-2026-12-16-after.csv) serves every point of /root/v7731/192.168.120.184-2026-12-16-before.csv up to the last save before the restart with its value: 8 series, 23038 saved points, 32 points newer than the last save at 2026-12-16 21:10:00 UTC gone; used_entries 8362 before and 8362 after, uptime 36 s, free_heap 129724 B, min_free_heap 124036 B, at 2026-12-16T22:06:23Z, firmware 0c90e546acbb
busy 192.168.120.184: 401 without the login, 404 Unknown device for nope/temp, 404 Unknown metric for office/nope; 202 open for office/temp, session 1;  while it was open, 409 Import in progress for outside/temp and for DELETE /api/v2/history/office; expired without data after 60 s with every count 0; 409 No import for a finish of session 1 after it;  then 202 open, session 2;  409 No import for data and a finish of session 1;  202 finishing, done with written 0 and stack_free 7104 B; no restart (uptime 45 s before, 111 s after), at 2026-12-16T22:07:38Z, firmware 0c90e546acbb
count 192.168.120.184: 401 without the login, 404 Unknown device for nope, 202 scheduled for office after 10 ms; persist_v3.keys of office done: d3 196, ds 24, dm 1, m3 1, total 222, stack_free 7508 B, at 2026-12-16T22:07:50Z, firmware 0c90e546acbb
stress 192.168.120.184: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11520 B, at least 10,000 B; 0 requests failed at the cap of 4 sockets; uptime 133 s before and 277 s after, no restart; free_heap 129284 B, min_free_heap 120612 B, at 2026-12-16T22:10:24Z, firmware 0c90e546acbb
dev 192.168.120.173 before: version v7.7.2.3, uptime 146016 s, free_heap 102616 B, min_free_heap 2188272 B; migration done, delete done; 13976 points of 8 series exported to /root/v7731/192.168.120.173-2026-12-16-before.csv, check PASS; each series of the manifest in it or empty on the board; /api/storage-stats saved beside it, used_entries 4521, at 2026-12-16T22:17:02Z, firmware 0c90e546acbb
dev 192.168.120.173 after: version v7.7.3.1, migration done, delete none, keys none, import none; the export after the upload (/root/v7731/192.168.120.173-2026-12-16-after.csv) serves every point of /root/v7731/192.168.120.173-2026-12-16-before.csv up to the last save before the restart with its value: 8 series, 13976 saved points, 8 points newer than the last save at 2026-12-16 22:10:00 UTC gone; used_entries 4521 before and 4521 after, uptime 15 s, free_heap 102000 B, min_free_heap 2185832 B, at 2026-12-16T22:17:39Z, firmware 0c90e546acbb
trip first_floor on 192.168.120.173: exported to /root/v7731/trip-192.168.120.173-2026-12-16/export.csv; DELETE /api/v2/history/first_floor 202, an import begin during it 409 Delete in progress; delete done: erased 9, failed 0, stack_free 6500 B, finished 22:18:05 UTC in the quarter hour from 22:15:00 UTC; keys d3 ds dm m3 total 8 0 0 1 9 before and 0 0 0 0 0 after; imports: export.csv: sessions sent written kept 2 324 324 0, stack_free 5376 B; delete-173-2026-12-15-before: sessions sent written kept 2 8554 8554 0, stack_free 5204 B; delete-173-2026-12-15-before-2: sessions sent written kept 2 40 40 0, stack_free 5408 B; dev-192.168.120.173-2026-12-14-before: sessions sent written kept 2 8562 8 8554, stack_free 5200 B; dev-192.168.120.173-2026-12-15-before: sessions sent written kept 2 44 4 40, stack_free 5408 B; history-173-2026-12-14.csv: sessions sent written kept 2 8510 0 8510, stack_free 5200 B; compare export.csv after.csv: PASS 13968 points of /root/v7731/trip-192.168.120.173-2026-12-16/export.csv are in /root/v7731/trip-192.168.120.173-2026-12-16/after.csv with the same value; compare delete-173-2026-12-15-before: PASS; compare delete-173-2026-12-15-before-2: PASS; compare dev-192.168.120.173-2026-12-14-before: PASS; compare dev-192.168.120.173-2026-12-15-before: PASS; again export.csv: sessions sent written kept 2 324 0 324; compare export.csv after2.csv: PASS 13968 points of /root/v7731/trip-192.168.120.173-2026-12-16/export.csv are in /root/v7731/trip-192.168.120.173-2026-12-16/after2.csv with the same value; no restart, at 2026-12-16T22:19:40Z, firmware 0c90e546acbb
dev 192.168.120.189 before: version v7.7.2.3, uptime 146103 s, free_heap 41200 B, min_free_heap 21664 B; migration done, delete none; 28404 points of 8 series exported to /root/v7731/192.168.120.189-2026-12-16-before.csv, check PASS; each series of the manifest in it or empty on the board; /api/storage-stats saved beside it, used_entries 10027, at 2026-12-16T22:20:12Z, firmware 0c90e546acbb
dev 192.168.120.189 after: version v7.7.3.1, migration done, delete none, keys none, import none; the export after the upload (/root/v7731/192.168.120.189-2026-12-16-after.csv) serves every point of /root/v7731/192.168.120.189-2026-12-16-before.csv up to the last save before the restart with its value: 8 series, 28404 saved points, 8 points newer than the last save at 2026-12-16 22:10:00 UTC gone; used_entries 10027 before and 10027 after, uptime 19 s, free_heap 40108 B, min_free_heap 27928 B, at 2026-12-16T22:20:45Z, firmware 0c90e546acbb
count 192.168.120.189: 401 without the login, 404 Unknown device for nope, 202 scheduled for office after 23 ms; persist_v3.keys of office done: d3 196, ds 24, dm 1, m3 1, total 222, stack_free 7464 B, at 2026-12-17T06:03:12Z, firmware 0c90e546acbb
trip wan_ping on 192.168.120.189: exported to /root/v7731/trip-192.168.120.189-2026-12-17/export.csv; DELETE /api/v2/history/wan_ping 202, an import begin during it 409 Delete in progress; delete done: erased 45, failed 0, stack_free 6936 B, finished 06:22:20 UTC in the quarter hour from 06:15:00 UTC; keys d3 ds dm m3 total 19 24 1 1 45 before and 0 0 0 0 0 after; imports: export.csv: sessions sent written kept 2 848 848 0, stack_free 6120 B; compare export.csv after.csv: PASS 28652 points of /root/v7731/trip-192.168.120.189-2026-12-17/export.csv are in /root/v7731/trip-192.168.120.189-2026-12-17/after.csv with the same value; again export.csv: sessions sent written kept 2 848 0 848; compare export.csv after2.csv: PASS 28652 points of /root/v7731/trip-192.168.120.189-2026-12-17/export.csv are in /root/v7731/trip-192.168.120.189-2026-12-17/after2.csv with the same value; no restart, at 2026-12-17T06:23:02Z, firmware 0c90e546acbb
stress 192.168.120.189: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11140 B, at least 10,000 B; 0 requests failed at the cap of 4 sockets; uptime 28962 s before and 29115 s after, no restart; free_heap 39328 B, min_free_heap 23416 B, at 2026-12-17T06:25:41Z, firmware 0c90e546acbb
proxy PASS: .191, on v7.7.2.1, serves 95 points of .189's office/temp, from 23.9 h to 0.2 h before the read, at 2026-12-17T06:25:49Z, firmware 0c90e546acbb
live view .189: ok, 10:30 p.m. Pacific on 2026-12-16
```

The live-view result came from the operator. The other lines above are build-host observations. Checkpoint C passed and the three uploads completed successfully. The before and after comparisons found 32, 8 and 8 missing points on .184, .173 and .189 respectively, all newer than the applicable last hourly save.

## Stops and recoveries

- Checkpoint H initially failed on the whole-history pending RAM clear because the cycle did not report every device as busy. The [failure comment](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/272#issuecomment-7785726152) passed screening. The one repair made the cycle skip every device and publish busy, and the rerun passed all 291 checks.
- The sandbox denied the Playwright listener on loopback during preflight and the version bump's built-in preflight. The reruns with loopback access passed.
- At approximately 2:21 p.m. Pacific the `.189` count gate stopped because its completion timestamp of 1797459654 was earlier than its request-clock reading of 1797459712. The [failure comment](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/272#issuecomment-7787670867) preserved the diagnostic. Correction 1 (#273) replaced the float-derived clock reference with host UTC bounds in the prompt and check file. Firmware remained `0c90e546acbb`. The corrected count passed with a 23 ms response and was [reported on the PR](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/272#issuecomment-7796870719).
- At approximately 10:03 p.m. Pacific `trip189` waited for the next eligible quarter hour, 10:16 p.m. Pacific. The resumed round trip passed at approximately 10:23 p.m. Pacific. The proxy passed at 10:25:49 p.m. Pacific and the turn ended awaiting the operator's live-view report.

## Screening

```text
screen PASS at e31fba773bc21785912b15015834c3eedd882da4
screen of r14-checkpoint-h-failure-272.md: PASS
screen PASS at 858218ce807fa6b755ff03d6224c44bc5b65eb3f
screen PASS at e9a822c195a0fbafc9dc6cea318b433a29d37574
screen PASS at 3d5147ec0619d8f1bccd059676e098c8dd396edf
screen PASS at e74ac5a8a0926ade876d28222c7afcf40c9fcd5a
screen PASS at 09aabe445ab50e9ec3e9440f3d7eaba4d4c405cf
screen of r14-count-189-failure-272.md: PASS
screen of r14-count-189-correction-result-272.md: PASS
```

Last push when this log was prepared: `56384d6a5568561cf500faf352b7e512c1042a1d`, the verbatim Correction 1 prompt and check file. The correction setup prescribed checksums before that push.

The PR body carries later push screens and round evidence starting with ec5d809. The first inline body check caught a CLI hint after the closing lines. The corrected body passed on d2dfaee.
