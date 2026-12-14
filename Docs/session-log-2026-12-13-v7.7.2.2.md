# R11 session log for v7.7.2.2

2026-12-13 · Codex, GPT-6 · PR #261 · base `f471381`

## Setup and firmware verification

The setup checksum, archive checksum and all nine payload checksums matched. The bootstrap and verbatim prompt commits preceded the implementation commits.

```text
the 7 pieces and the 10 short edits of the prompt have their SHA-256, and every anchor is in main once
secrets PASS: 4 boards
§2 PASS
scope list written: 39 paths
copied 7 files
CHECKPOINT 0 PASS
insert B1 PASS
insert N1 PASS
insert N2 PASS
insert N3 PASS
insert D2 PASS
H4 PASS
host PASS: H4, 269 checks, fragments 1c19c05ff75e
CHECKPOINT A PASS
insert W4 PASS
insert W5 PASS
7 files equal the text that the prompt gives them at Checkpoint B
CHECKPOINT B PASS
playwright_manifest_spec: PASS
H4 PASS
host PASS: H4, 269 checks, fragments 6190b09b225c
Checkpoints A and B still pass on the files with the version lines of bump-version.sh
c3 image: 1457248 B of the OTA slot of 1769472 B (82.4 %), firmware 0d4bacd848ad
image PASS
CHECKPOINT C PASS
```

## Compile results

### C3 .189

```text
RAM:   [==        ]  18.7% (used 61168 bytes from 327680 bytes)
Flash: [========  ]  82.3% (used 1456852 bytes from 1769472 bytes)
c3 image: 1457248 B of the OTA slot of 1769472 B (82.4 %), firmware 0d4bacd848ad
image PASS
```

### Aggregator build

```text
RAM:   [===       ]  30.1% (used 98472 bytes from 327680 bytes)
Flash: [===       ]  30.4% (used 955811 bytes from 3145728 bytes)
agg image: 956208 B of the OTA slot of 3145728 B (30.4 %), firmware 0d4bacd848ad
image PASS
```

### C6 .184

```text
RAM:   [==        ]  20.6% (used 67396 bytes from 327680 bytes)
Flash: [========= ]  88.0% (used 1557576 bytes from 1769472 bytes)
c6 image: 1557936 B of the OTA slot of 1769472 B (88.0 %), firmware 0d4bacd848ad
image PASS
```

### S3 .173, both v7.7.2.2 builds

```text
RAM:   [==        ]  20.5% (used 67188 bytes from 327680 bytes)
Flash: [========  ]  75.1% (used 1328983 bytes from 1769472 bytes)
s3 image: 1329392 B of the OTA slot of 1769472 B (75.1 %), firmware 0d4bacd848ad
image PASS
```

### S3 .173, tagged rollback build

```text
RAM:   [==        ]  20.5% (used 67020 bytes from 327680 bytes)
Flash: [=======   ]  74.5% (used 1318939 bytes from 1769472 bytes)
```

## Browser jobs

Build head `4a42a5b`, [GitHub browser-test run](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/49096708963).

| Fixture | Result |
|---|---|
| 1sensor | PASS |
| 2sensor | PASS |
| 3sensor | PASS |
| 4sensor | PASS |
| mixed | PASS |
| system | PASS |
| aggregator | PASS |

## Device test output

### 5.1 .184 before and after

```text
office/temp: 4264 different epochs from 1793250000 to 1797156900, at most 24 in a 6-hour window, 1 newer than the last persisted epoch 1797156000: pre PASS
office/hum: 4264 different epochs from 1793250000 to 1797156900, at most 24 in a 6-hour window, 1 newer than the last persisted epoch 1797156000: pre PASS
first_floor/temp: 4166 different epochs from 1793250000 to 1797156900, at most 24 in a 6-hour window, 1 newer than the last persisted epoch 1797156000: pre PASS
first_floor/hum: 4166 different epochs from 1793250000 to 1797156900, at most 24 in a 6-hour window, 1 newer than the last persisted epoch 1797156000: pre PASS
outside/temp: 1676 different epochs from 1795645800 to 1797156900, at most 24 in a 6-hour window, 1 newer than the last persisted epoch 1797156000: pre PASS
outside/hum: 1676 different epochs from 1795645800 to 1797156900, at most 24 in a 6-hour window, 1 newer than the last persisted epoch 1797156000: pre PASS
wan_ping/ping_ms: 97 different epochs from 1797070500 to 1797156900, at most 24 in a 6-hour window, 1 newer than the last persisted epoch 1797156000: pre PASS
wan_ping/success_pct: 97 different epochs from 1797070500 to 1797156900, at most 24 in a 6-hour window, 1 newer than the last persisted epoch 1797156000: pre PASS
dev 192.168.120.184 before: version v7.7.2.1, uptime 182514 s, free_heap 131688 B, min_free_heap 134764 B; 8 series saved in /root/v7722/dev-192.168.120.184, each fit for the migration; used_entries 11780, the old engine's valid_segments 1080; the backup for the way back is /root/v7722/dev-192.168.120.184/backup.csv, 4284 rows, each series in it as saved
dev PASS
office/temp of /history: 4264 points before, newest 1797156900, persisted up to 1797156000; 4263 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
office/temp of /api/v2/history: 4264 points before, newest 1797156900, persisted up to 1797156000; 4263 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
office/hum of /history: 4264 points before, newest 1797156900, persisted up to 1797156000; 4263 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
office/hum of /api/v2/history: 4264 points before, newest 1797156900, persisted up to 1797156000; 4263 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
first_floor/temp of /history: 4166 points before, newest 1797156900, persisted up to 1797156000; 4165 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
first_floor/temp of /api/v2/history: 4166 points before, newest 1797156900, persisted up to 1797156000; 4165 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
first_floor/hum of /history: 4166 points before, newest 1797156900, persisted up to 1797156000; 4165 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
first_floor/hum of /api/v2/history: 4166 points before, newest 1797156900, persisted up to 1797156000; 4165 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
outside/temp of /history: 1676 points before, newest 1797156900, persisted up to 1797156000; 1675 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
outside/temp of /api/v2/history: 1676 points before, newest 1797156900, persisted up to 1797156000; 1675 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
outside/hum of /history: 1676 points before, newest 1797156900, persisted up to 1797156000; 1675 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
outside/hum of /api/v2/history: 1676 points before, newest 1797156900, persisted up to 1797156000; 1675 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
wan_ping/ping_ms of /api/v2/history: 97 points before, newest 1797156900, persisted up to 1797156000; 96 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
wan_ping/success_pct of /api/v2/history: 97 points before, newest 1797156900, persisted up to 1797156000; 96 equal after the migration, 1 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
dev 192.168.120.184 after: version v7.7.2.2, login 200, /api/status 200, migration done in 46 s (old_segments 1080, points 20206; dropped, invalid, occupied, no_room and old_unreadable 0), 503 while running not seen (the migration ended before a reading), 8 series equal, used_entries 11780 before and 7443 after, import 401 and 409, uptime 159 s, free_heap 130752 B, min_free_heap 128164 B, at 2026-12-13T10:31:31Z, firmware 0d4bacd848ad
dev PASS
```

### 5.2 .173 before and after

```text
office/temp: 4265 different epochs from 1793250000 to 1797157800, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797156000: pre PASS
office/hum: 4265 different epochs from 1793250000 to 1797157800, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797156000: pre PASS
first_floor/temp: 4167 different epochs from 1793250000 to 1797157800, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797156000: pre PASS
first_floor/hum: 4167 different epochs from 1793250000 to 1797157800, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797156000: pre PASS
outside/temp: 1677 different epochs from 1795645800 to 1797157800, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797156000: pre PASS
outside/hum: 1677 different epochs from 1795645800 to 1797157800, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797156000: pre PASS
wan_ping/ping_ms: 108 different epochs from 1797061500 to 1797157800, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797156000: pre PASS
wan_ping/success_pct: 108 different epochs from 1797061500 to 1797157800, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797156000: pre PASS
dev 192.168.120.173 before: version v7.7.2.1, uptime 181546 s, free_heap 103064 B, min_free_heap 2186672 B; 8 series saved in /root/v7722/dev-192.168.120.173, each fit for the migration; used_entries 11900, the old engine's valid_segments 1080; the backup for the way back is /root/v7722/dev-192.168.120.173/backup.csv, 4285 rows, each series in it as saved
dev PASS
office/temp of /history: 4265 points before, newest 1797157800, persisted up to 1797156000; 4263 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
office/temp of /api/v2/history: 4265 points before, newest 1797157800, persisted up to 1797156000; 4263 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
office/hum of /history: 4265 points before, newest 1797157800, persisted up to 1797156000; 4263 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
office/hum of /api/v2/history: 4265 points before, newest 1797157800, persisted up to 1797156000; 4263 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
first_floor/temp of /history: 4167 points before, newest 1797157800, persisted up to 1797156000; 4165 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
first_floor/temp of /api/v2/history: 4167 points before, newest 1797157800, persisted up to 1797156000; 4165 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
first_floor/hum of /history: 4167 points before, newest 1797157800, persisted up to 1797156000; 4165 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
first_floor/hum of /api/v2/history: 4167 points before, newest 1797157800, persisted up to 1797156000; 4165 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
outside/temp of /history: 1677 points before, newest 1797157800, persisted up to 1797156000; 1675 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
outside/temp of /api/v2/history: 1677 points before, newest 1797157800, persisted up to 1797156000; 1675 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
outside/hum of /history: 1677 points before, newest 1797157800, persisted up to 1797156000; 1675 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
outside/hum of /api/v2/history: 1677 points before, newest 1797157800, persisted up to 1797156000; 1675 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
wan_ping/ping_ms of /api/v2/history: 108 points before, newest 1797157800, persisted up to 1797156000; 106 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
wan_ping/success_pct of /api/v2/history: 108 points before, newest 1797157800, persisted up to 1797156000; 106 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 1 newer points: cmp PASS
dev 192.168.120.173 after: version v7.7.2.2, login 200, /api/status 200, migration done in 49 s (old_segments 1080, points 20206; dropped, invalid, occupied, no_room and old_unreadable 0), 503 while running not seen (the migration ended before a reading), 8 series equal, used_entries 11900 before and 7563 after, import 401 and 409, uptime 164 s, free_heap 102368 B, min_free_heap 2186388 B, at 2026-12-13T10:45:51Z, firmware 0d4bacd848ad
dev PASS
```

### 5.3 Test-board hourly cycles

```text
cycle 192.168.120.184: office ok 45 ms; first_floor ok 44 ms; outside ok 43 ms; wan_ping ok 43 ms; httpd_stack_watermark_bytes 11292 before and 11292 after one export of 4294 lines (/history/office/temp), 31 of them newer than the migration's end; 8 series still equal to dev 192.168.120.184 before; uptime 27403 s, at 2026-12-13T18:06:00Z
cycle PASS
cycle 192.168.120.173: office ok 41 ms; first_floor ok 42 ms; outside ok 96 ms; wan_ping ok 43 ms; httpd_stack_watermark_bytes 10896 before and 10896 after one export of 4293 lines (/history/office/temp), 30 of them newer than the migration's end; 8 series still equal to dev 192.168.120.173 before; uptime 26573 s, at 2026-12-13T18:06:28Z
cycle PASS
```

### 5.4 .173 rollback

```text
office/temp: 26 points newer than the migration's end 1797158638 and not after the reboot, 26 with a value: newer PASS
office/hum: 26 points newer than the migration's end 1797158638 and not after the reboot, 26 with a value: newer PASS
first_floor/temp: 26 points newer than the migration's end 1797158638 and not after the reboot, 26 with a value: newer PASS
first_floor/hum: 26 points newer than the migration's end 1797158638 and not after the reboot, 26 with a value: newer PASS
outside/temp: 26 points newer than the migration's end 1797158638 and not after the reboot, 26 with a value: newer PASS
outside/hum: 26 points newer than the migration's end 1797158638 and not after the reboot, 26 with a value: newer PASS
rollback export: 192.168.120.173 on v7.7.2.2, started again by POST /api/reboot (uptime 5 s); 156 points with a value newer than the migration's end 1797158638; /root/v7722/rb/export.csv with 4309 rows (outside/hum: 1701 points saved, 1673 with a value, each in the backup with its value; no other value: bkchk PASS) and the six series saved
rollback export PASS
rollback import: 192.168.120.173 on v7.7.2.1, started again, no point of the time of v7.7.2.2 in its history; Import complete: 1087 segments, 20306 accepted, 0 rejected
rollback import PASS
office/temp: 4289 points saved; 4261 equal in the export, 26 of them newer than the migration's end, 28 of hours older than the newest 1,080 gone, 0 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
office/hum: 4289 points saved; 4261 equal in the export, 26 of them newer than the migration's end, 28 of hours older than the newest 1,080 gone, 0 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
first_floor/temp: 4191 points saved; 4163 equal in the export, 26 of them newer than the migration's end, 28 of hours older than the newest 1,080 gone, 0 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
first_floor/hum: 4191 points saved; 4163 equal in the export, 26 of them newer than the migration's end, 28 of hours older than the newest 1,080 gone, 0 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
outside/temp: 1701 points saved; 1673 equal in the export, 26 of them newer than the migration's end, 0 of hours older than the newest 1,080 gone, 28 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
outside/hum: 1701 points saved; 1673 equal in the export, 26 of them newer than the migration's end, 0 of hours older than the newest 1,080 gone, 28 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
rollback check: the export of 192.168.120.173 on v7.7.2.1 after the import holds the six saved series
rollback check PASS
office/temp: 4289 points saved; 4261 equal in the export, 26 of them newer than the migration's end, 28 of hours older than the newest 1,080 gone, 0 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
office/hum: 4289 points saved; 4261 equal in the export, 26 of them newer than the migration's end, 28 of hours older than the newest 1,080 gone, 0 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
first_floor/temp: 4191 points saved; 4163 equal in the export, 26 of them newer than the migration's end, 28 of hours older than the newest 1,080 gone, 0 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
first_floor/hum: 4191 points saved; 4163 equal in the export, 26 of them newer than the migration's end, 28 of hours older than the newest 1,080 gone, 0 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
outside/temp: 1701 points saved; 1673 equal in the export, 26 of them newer than the migration's end, 0 of hours older than the newest 1,080 gone, 28 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
outside/hum: 1701 points saved; 1673 equal in the export, 26 of them newer than the migration's end, 0 of hours older than the newest 1,080 gone, 28 gaps, 0 outside the import's range and 0 beyond four in an hour not imported, 0 newer points: back PASS
rollback PASS: 192.168.120.173: one reboot and the export on v7.7.2.2, v7.7.2.1 with no point of the time of v7.7.2.2, Import complete: 1087 segments, 20306 accepted, 0 rejected, six series equal on v7.7.2.1 and again after the second migration, with the points newer than the first migration's end (done in 40 s; old_segments 1080, points 20194), at 2026-12-13T18:33:39Z, firmware 0d4bacd848ad
```

### 5.5 .189 before and after

```text
office/temp: 4308 different epochs from 1793258100 to 1797186600, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797184800: pre PASS
office/hum: 4308 different epochs from 1793258100 to 1797186600, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797184800: pre PASS
first_floor/temp: 4308 different epochs from 1793258100 to 1797186600, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797184800: pre PASS
first_floor/hum: 4308 different epochs from 1793258100 to 1797186600, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797184800: pre PASS
outside/temp: 4308 different epochs from 1793258100 to 1797186600, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797184800: pre PASS
outside/hum: 4308 different epochs from 1793258100 to 1797186600, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797184800: pre PASS
wan_ping/ping_ms: 98 different epochs from 1797099300 to 1797186600, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797184800: pre PASS
wan_ping/success_pct: 98 different epochs from 1797099300 to 1797186600, at most 24 in a 6-hour window, 2 newer than the last persisted epoch 1797184800: pre PASS
dev 192.168.120.189 before: version v7.7.2.1, uptime 205682 s, free_heap 40292 B, min_free_heap 22120 B; 8 series saved in /root/v7722/dev-192.168.120.189, each fit for the migration; used_entries 11780, the old engine's valid_segments 1080; the backup for the way back is /root/v7722/dev-192.168.120.189/backup.csv, 4308 rows, each series in it as saved
dev PASS
office/temp of /history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
office/temp of /api/v2/history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
office/hum of /history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
office/hum of /api/v2/history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
first_floor/temp of /history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
first_floor/temp of /api/v2/history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
first_floor/hum of /history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
first_floor/hum of /api/v2/history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
outside/temp of /history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
outside/temp of /api/v2/history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
outside/hum of /history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
outside/hum of /api/v2/history: 4308 points before, newest 1797186600, persisted up to 1797184800; 4306 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
wan_ping/ping_ms of /api/v2/history: 98 points before, newest 1797186600, persisted up to 1797184800; 96 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
wan_ping/success_pct of /api/v2/history: 98 points before, newest 1797186600, persisted up to 1797184800; 96 equal after the migration, 2 newer than the last persisted epoch gone with the restart, 0 newer points: cmp PASS
dev 192.168.120.189 after: version v7.7.2.2, login 200, /api/status 200, migration done in 75 s (old_segments 1080, points 25836; dropped, invalid, occupied, no_room and old_unreadable 0), 503 while running not seen (the migration ended before a reading), 8 series equal, used_entries 11780 before and 9228 after, import 401 and 409, uptime 160 s, free_heap 41440 B, min_free_heap 17736 B, at 2026-12-13T18:38:48Z, firmware 0d4bacd848ad
c3heap: the uptime is 160 s; waiting 20 s until 180 s
c3heap reading 1: uptime 180 s, free_heap 41440 B, min_free_heap 17736 B
c3heap reading 2: uptime 210 s, free_heap 41440 B, min_free_heap 17736 B
c3heap: the higher free_heap is 41440 B; before the upload 40292 B; no more than 2,048 B below it
dev PASS
```

### 5.6 Production cycle and proxy

```text
cycle 192.168.120.189: office ok 45 ms; first_floor ok 72 ms; outside ok 45 ms; wan_ping ok 146 ms; httpd_stack_watermark_bytes 10956 before and 10956 after one export of 4309 lines (/history/office/temp), 3 of them newer than the migration's end; 8 series still equal to dev 192.168.120.189 before; uptime 3014 s, at 2026-12-13T19:26:55Z
cycle PASS
proxy PASS: .191 serves 94 points of .189's office/temp, 23.8 h
```

Satellite provisioning passed after the device work and `git status --short` returned no paths. The .184 24-hour reading passed on December 14.

The .184 and .173 cycle checks ran at 10:06 PST on their original upload boots, about 7 hours and 35 minutes and 7 hours and 21 minutes after the respective migration readings. They establish successful later persists and preserved history. The first hourly writes were unobserved. The operator accepted the cycle evidence with the passing 24-hour check. The .191 proxy transcript establishes the matching history response. The operator separately read `"version": "v7.7.2.1"` on December 13.

### 5.8 .184 24-hour check

```text
c6day: 192.168.120.184 on v7.7.2.2, uptime 87457 s, 87304 s after the line of dev 192.168.120.184 after; migration done; 4 devices ok, unchanged or empty with writes_failed 0; min_free_heap 128164 B, at least 1,024 B; free_heap 130332 B, at 2026-12-14T10:46:35Z
c6day PASS
```

## Stops and resumptions

- Around 02:46 PST the turn ended at the required test-board hourly-cycle wait. The operator resumed at 10:05 PST.
- Around 10:40 PST the turn ended at the required production hourly-cycle wait. The operator resumed at 11:26 PST.
- No gate failure or recovery occurred during implementation or the device work.

## Push screening

```text
screen PASS at 79462dba947b61a47533be80fe242dec9c3a9f64
screen PASS at e1b24ccb40e9a568297baa5358450f40d01d509e
screen PASS at 50f0af008f74f8c8046f3ed46c6d0c83d1b89a22
screen PASS at 4a42a5b9bce321c75accce9d22058d271ebc8853
```

The documentation commit closes the implementation log. Its screen and subsequent checks are recorded in the PR body.

## Requested Codex review

The original block returned `codex WAIT` twice. The operator supplied a checksum-verified planning tool to validate the requested-head receipt against the single posted request. The tool kept the following result in `/root/v7722/ev-codex.txt`.

```text
codex PASS: Codex reviewed 57a97b33727195f36b15e56de3baacb7f4014695 after the request; findings P0 0, P1 0, P2 0, P3 0; no review posted: receipt 7680479517, no major issues (planning tool codex-receipt.sh; the summary's has_any_findings counts the whole PR)
```
