# R16 session log — v7.7.3.2, PR #319

Coding agent Codex, GPT-6. Baseline `8826d63`. Firmware inputs `f2cf629b92f1` at `b8ab455`.

## Setup and local verification

The dispatched setup and all 35 hashes in the extracted bundle verified. The pre-implementation gate ended with `§2 PASS`. The supplied files and decision rows passed Checkpoint 0. The host suite ended with `run-host-tests PASS (12 runs: 6 tests, plain and ASan)`. The store-format and patch gates passed. The Python suite reported `Ran 58 tests` and `OK`, and the mock reported `T16_MOCK_GRAMMAR PASS: every case`.

Checkpoint A passed. Checkpoint B reported `42 passed` on Chromium and `42 passed` on Firefox. The whole Chromium suite reported 145 passed and 46 skipped. The §7 count discrepancy stopped work after the browser gate. [Checkpoint report](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/319#issuecomment-7884396194)

Operator Amendment A1 (2026-12-20) resolves the stale count in §7 and review S6. The acceptance criterion keeps its dispatched wording and gains the authorized evidence suffix. The browser evidence is 42 passes per project. The consolidated record counts one MEDIUM prompt-gate escape for A1. The prompt, check file and review file hashes matched after the amendment.

## Task Group 6 verification

`bash scripts/bump-version.sh 7.7.3.2` ended with `Version bumped to 7.7.3.2. All checks passed.` Satellite provisioning and the prescribed pipeline passed through `playwright_manifest_spec: PASS`. Checkpoint C verified the 19 version paths, reran `host`, `format`, `A`, `patch`, `B` and `py`, and ended with `CHECKPOINT C PASS` after the C3 image gate.

| Build | Compile RAM | Compile flash | OTA image | Slot |
|---|---|---|---|---|
| C3 .189 | 19.4% (63496 of 327680 B) | 82.9% (1467506 of 1769472 B) | 1467904 B | 83.0% |
| C6 .184 | 21.3% (69700 of 327680 B) | 88.6% (1568316 of 1769472 B) | 1568672 B | 88.7% |
| S3 .173 | 21.2% (69500 of 327680 B) | 75.6% (1338195 of 1769472 B) | 1338592 B | 75.6% |
| Aggregator .191 | 30.8% (100800 of 327680 B) | 30.3% (953463 of 3145728 B) | 953872 B | 30.3% |

All four builds compiled with ESPHome 2026.4.1. All four `image` blocks passed. Each nondefault build was followed by satellite provisioning and an empty `git status --short`.

```text
C3 .189
RAM:   [==        ]  19.4% (used 63496 bytes from 327680 bytes)
Flash: [========  ]  82.9% (used 1467506 bytes from 1769472 bytes)
image c3 PASS: 1467904 B (83.0 %)
C6 .184
RAM:   [==        ]  21.3% (used 69700 bytes from 327680 bytes)
Flash: [========= ]  88.6% (used 1568316 bytes from 1769472 bytes)
image c6 PASS: 1568672 B (88.7 %)
S3 .173
RAM:   [==        ]  21.2% (used 69500 bytes from 327680 bytes)
Flash: [========  ]  75.6% (used 1338195 bytes from 1769472 bytes)
image s3 PASS: 1338592 B (75.6 %)
Aggregator .191
RAM:   [===       ]  30.8% (used 100800 bytes from 327680 bytes)
Flash: [===       ]  30.3% (used 953463 bytes from 3145728 bytes)
image agg PASS: 953872 B (30.3 %)
```

## Screen runs

```text
screen PASS at e3e16541587407c831f32c184da8698cd88c01f6
screen PASS at 480f4112cae6901c5a38c3afae0d8426b69ebcde
screen PASS at 9c4700474598b42284cffa96f33130ea3195b1ad
screen PASS at 7e11730f9e782a7803098ff8fab0460bf5d8737d
screen of r16-pr319-browser-count-stop.md: PASS
screen of r16-pr319-browser-count-stop.md: PASS
screen PASS at 4997453104aeeabb0648dfcbae33aa4134bd6dea
screen PASS at b8ab455cd1be24c6505a707aa5e3e4e5268e3e64
screen of r16-pr319-browser-fixture-stop.md: PASS
screen PASS at f66467cada2f10ecccc94df6a86f1462472692ec
screen of r16-pr319-body.md: PASS
screen of r16-pr319-gemini-review.md: PASS
screen PASS at eb41dc47b31e8d9738d6d475a130c32855570628
screen of r16-o1-import-thread.md: PASS
screen of r16-o1-lesson-thread.md: PASS
screen of r16-o1-ping-thread.md: PASS
screen of r16-pr319-body.md: PASS
screen of r16-o1-assessment.md: PASS
screen PASS at f5fb0138ff32700dff1d20de910279dafdee1797
screen of r16-pr319-body.md: PASS
screen of r16-pr319-ac-assessment.md: PASS
screen PASS at 15ce9bde8a2859ed56eb4954bab650c615a88ae1
screen of r16-pr319-body.md: PASS
screen of r16-pr319-b-assessment.md: PASS
```

## Kept evidence lines

host PASS: run-host-tests PASS (12 runs: 6 tests, plain and ASan); the base's web_server_idf.cpp fails t16_event_stream
format PASS: the store format, the layout functions and the v3 compile-time tests equal v7.7.3.1
c3 image: 1467904 B of the OTA slot of 1769472 B (83.0 %), 'Import queue full' and 'shutting it down on the httpd task' in it, SHA-256 1f2a1ac3a11f409ab1f9471dfc1050f0493532c5caaeedaf55c4467c16db3167, firmware f2cf629b92f1
c6 image: 1568672 B of the OTA slot of 1769472 B (88.7 %), 'Import queue full' and 'shutting it down on the httpd task' in it, SHA-256 b800b43b18c9de2a057eab06abb88a29814309905890c8f22ee63d07f032da74, firmware f2cf629b92f1
s3 image: 1338592 B of the OTA slot of 1769472 B (75.6 %), 'Import queue full' and 'shutting it down on the httpd task' in it, SHA-256 5dc265bf1353465ddcc26a466a614f59b94d23b8d02a27834d173c0b62d700ff, firmware f2cf629b92f1
agg image: 953872 B of the OTA slot of 3145728 B (30.3 %), 'Import queue full' and 'shutting it down on the httpd task' in it, SHA-256 2eb9b8bfdae9363bd819d80ea57d380b08cce89e4b771232929f32de2eb0e7cf, firmware f2cf629b92f1
dev PASS: 192.168.120.184 before, firmware f2cf629b92f1
dev PASS: 192.168.120.184 after, firmware f2cf629b92f1
live PASS: 192.168.120.184: timestamp 1797763005, within 30 s of the host's clock, +5 s after 5 s, firmware f2cf629b92f1
count PASS: 192.168.120.184: office d3 210 ds 24 dm 1 m3 1; first_floor d3 205 ds 24 dm 1 m3 1; outside d3 99 ds 24 dm 1 m3 1; wan_ping d3 33 ds 24 dm 1 m3 1, firmware f2cf629b92f1
stall PASS: 192.168.120.184: closed by the board after 133 s without reading (6895 B drained), a new stream answered 200, uptime 55 -> 194 s, free_heap 129696 -> 129116 B, min_free_heap 125704 B, firmware f2cf629b92f1
stream PASS: 192.168.120.184, firmware f2cf629b92f1
stress PASS: 192.168.120.184 min watermark 11524 B, firmware f2cf629b92f1
bundle PASS: 192.168.120.184: 8 sessions done, written 22, kept 25800, invalid 0, span 0, full 0; compare PASS 25822 points, firmware f2cf629b92f1
saved PASS: 192.168.120.184: 4 hourly cycles since the boot, each device ok, firmware f2cf629b92f1
dev PASS: 192.168.120.173 before, firmware f2cf629b92f1
dev PASS: 192.168.120.173 after, firmware f2cf629b92f1
live PASS: 192.168.120.173: timestamp 1797777253, within 30 s of the host's clock, +6 s after 5 s, firmware f2cf629b92f1
count PASS: 192.168.120.173: office d3 209 ds 0 dm 0 m3 1; first_floor d3 204 ds 0 dm 0 m3 1; outside d3 100 ds 0 dm 0 m3 1; wan_ping d3 28 ds 0 dm 0 m3 1, firmware f2cf629b92f1
stall PASS: 192.168.120.173: closed by the board after 120 s without reading (6895 B drained), a new stream answered 200, uptime 56 -> 182 s, free_heap 100424 -> 96760 B, min_free_heap 2182696 B, firmware f2cf629b92f1
bundle PASS: 192.168.120.173: 8 sessions done, written 0, kept 25382, invalid 0, span 0, full 0; compare PASS 25382 points, firmware f2cf629b92f1
trip PASS: first_floor and wan_ping on 192.168.120.173, firmware f2cf629b92f1
saved PASS: 192.168.120.173: 2 hourly cycles since the boot, each device ok, firmware f2cf629b92f1
dev PASS: 192.168.120.191 before, firmware f2cf629b92f1
dev PASS: 192.168.120.191 after, firmware f2cf629b92f1
live PASS: 192.168.120.191: timestamp 1797784282, within 30 s of the host's clock, +5 s after 5 s, firmware f2cf629b92f1
count PASS: 192.168.120.191: wan_ping d3 16 ds 327 dm 1 m3 1, firmware f2cf629b92f1
stress PASS: 192.168.120.191 reading 10980 B (R17's gate: 10,000 B), firmware f2cf629b92f1
bundle PASS: 192.168.120.191: 2 sessions done, written 2410, kept 736, invalid 0, span 0, full 0; compare PASS 3146 points, firmware f2cf629b92f1
saved PASS: 192.168.120.191: 1 hourly cycles since the boot, each device ok, firmware f2cf629b92f1
dev PASS: 192.168.120.189 before, firmware f2cf629b92f1
dev PASS: 192.168.120.189 after, firmware f2cf629b92f1
live PASS: 192.168.120.189: timestamp 1797787254, within 30 s of the host's clock, +5 s after 5 s, firmware f2cf629b92f1
count PASS: 192.168.120.189: office d3 210 ds 24 dm 1 m3 1; first_floor d3 210 ds 24 dm 1 m3 1; outside d3 210 ds 24 dm 1 m3 1; wan_ping d3 32 ds 0 dm 0 m3 1, firmware f2cf629b92f1
stream PASS: 192.168.120.189, firmware f2cf629b92f1
stress PASS: 192.168.120.189 min watermark 11196 B, firmware f2cf629b92f1
bundle PASS: 192.168.120.189: 8 sessions done, written 0, kept 31300, invalid 0, span 0, full 0; compare PASS 31300 points, firmware f2cf629b92f1
saved PASS: 192.168.120.189: 1 hourly cycles since the boot, each device ok, firmware f2cf629b92f1
proxy PASS, firmware f2cf629b92f1

## The operator's lines

live view .191: ok, 2026-12-20 17:18 UTC
live view .189: ok, 2026-12-20 18:25 UTC

## Board verification

### C6 .184

```text
dev 192.168.120.184 before: version v7.7.3.1, uptime 304154 s, free_heap 128692 B, min_free_heap 99812 B; migration done, delete none; /api/v2/live timestamp in the float form; 25710 points of 8 series exported to /root/v7732/192.168.120.184-2026-12-20-before.csv (tag v7.7.3.1's script, the recovery copy) and to /root/v7732/192.168.120.184-2026-12-20-before-branch.csv (the branch's), both passing tag v7.7.3.1's check, PASS 25710 points of /root/v7732/192.168.120.184-2026-12-20-before.csv are in /root/v7732/192.168.120.184-2026-12-20-before-branch.csv with the same value
dev PASS: 192.168.120.184 before
window PASS: 192.168.120.184: minute 35 UTC, the block dev before 0 min ago; the upload starts now
INFO Upload took 4.01 seconds, waiting for result...
INFO OTA successful
INFO Successfully uploaded program.
dev 192.168.120.184 after: version v7.7.3.2, restarted at 2026-12-20T10:36:08Z, after the block window; migration done, delete none, keys none, import none; the export after the upload (/root/v7732/192.168.120.184-2026-12-20-after.csv) serves every point of /root/v7732/192.168.120.184-2026-12-20-before.csv up to the last save before the restart with its value: 8 series, 25710 saved points, 16 points newer than the last save at 2026-12-20 10:10:00 UTC gone; used_entries 9202 before and 9202 after, free_heap 129844 B, min_free_heap 125704 B
dev PASS: 192.168.120.184 after
live PASS: 192.168.120.184: timestamp 1797763005, within 30 s of the host's clock, +5 s after 5 s
count: 192.168.120.184 office: 202 after 12 ms; d3 210, ds 24, dm 1, m3 1, total 236, stack_free 7420 B
count: 192.168.120.184 first_floor: 202 after 9 ms; d3 205, ds 24, dm 1, m3 1, total 231, stack_free 7416 B
count: 192.168.120.184 outside: 202 after 12 ms; d3 99, ds 24, dm 1, m3 1, total 125, stack_free 7408 B
count: 192.168.120.184 wan_ping: 202 after 9 ms; d3 33, ds 24, dm 1, m3 1, total 59, stack_free 7420 B
count PASS: 192.168.120.184: office d3 210 ds 24 dm 1 m3 1; first_floor d3 205 ds 24 dm 1 m3 1; outside d3 99 ds 24 dm 1 m3 1; wan_ping d3 33 ds 24 dm 1 m3 1
stall: 192.168.120.184 runs v7.7.3.2, uptime 55 s, free_heap 129696 B; opening /events and reading nothing for 120 s
stall: reading again after 120 s
stall: closed by the board after 133 s (6895 B drained); opening a new /events
stall PASS: 192.168.120.184: closed by the board after 133 s without reading (6895 B drained), a new stream answered 200, uptime 55 -> 194 s, free_heap 129696 -> 129116 B, min_free_heap 125704 B
stream 192.168.120.184: the event stream stayed open (18598 B) through 6 new connections beside 3 idle ones, which closed 1 of them at the cap of 4; uptime 202 s before and 248 s after, no restart
stream PASS: 192.168.120.184
stress 192.168.120.184: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11524 B (at least 10,000 B), failed waves 0, 0 requests failed; uptime 249 s before and 394 s after, no restart; free_heap 129004 B, min_free_heap 112212 B
stress PASS: 192.168.120.184 min watermark 11524 B
bundle WAIT: 192.168.120.184: minute 42 UTC is outside minute 12 to minute 40; run again at 11:12:00 UTC
check: PASS /root/v7732/bundle-192.168.120.184-2026-12-20/export.csv: 25822 points in 8 series
import: first_floor/hum: done sent=4843 requests=156 queued=0 written=2 kept=4841 invalid=0 span=0 full=0 room=0
import: first_floor/temp: done sent=4843 requests=174 queued=0 written=2 kept=4841 invalid=0 span=0 full=0 room=0
import: office/hum: done sent=4941 requests=163 queued=0 written=2 kept=4939 invalid=0 span=0 full=0 room=0
import: office/temp: done sent=4941 requests=182 queued=0 written=2 kept=4939 invalid=0 span=0 full=0 room=0
import: outside/hum: done sent=2353 requests=85 queued=0 written=2 kept=2351 invalid=0 span=0 full=0 room=0
import: outside/temp: done sent=2353 requests=83 queued=0 written=2 kept=2351 invalid=0 span=0 full=0 room=0
import: wan_ping/ping_ms: done sent=774 requests=29 queued=0 written=5 kept=769 invalid=0 span=0 full=0 room=0
import: wan_ping/success_pct: done sent=774 requests=26 queued=0 written=5 kept=769 invalid=0 span=0 full=0 room=0
import: TOTAL 8 session(s): sent=25822 written=22 kept=25800 invalid=0 span=0 full=0 room=0
import: PASS 8 session(s) done
compare: PASS 25822 points of /root/v7732/bundle-192.168.120.184-2026-12-20/export.csv are in /root/v7732/bundle-192.168.120.184-2026-12-20/after.csv with the same value
bundle PASS: 192.168.120.184: 8 sessions done, written 22, kept 25800, invalid 0, span 0, full 0; compare PASS 25822 points
saved 192.168.120.184: boot at 2026-12-20 10:36:10 UTC, 4 hourly cycles since, the last at 14:10:00 UTC; every device of persist_v3: result ok, writes_ok 4, writes_failed 0; 25822 points of 8 series exported to /root/v7732/192.168.120.184-2026-12-20-saved.csv, with every point of /root/v7732/192.168.120.184-2026-12-20-after.csv and its value
saved PASS: 192.168.120.184: 4 hourly cycles since the boot, each device ok
```

The stall evidence records the close observed by the client and recovery on the patched board. The exact gate wording and the client-clock warning are tracked in [#316](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/issues/316).

### S3 .173

```text
dev 192.168.120.173 before: version v7.7.3.1, uptime 317709 s, free_heap 96344 B, min_free_heap 2179788 B; migration done, delete done; /api/v2/live timestamp in the float form; 25398 points of 8 series exported to /root/v7732/192.168.120.173-2026-12-20-before.csv (tag v7.7.3.1's script, the recovery copy) and to /root/v7732/192.168.120.173-2026-12-20-before-branch.csv (the branch's), both passing tag v7.7.3.1's check, PASS 25398 points of /root/v7732/192.168.120.173-2026-12-20-before.csv are in /root/v7732/192.168.120.173-2026-12-20-before-branch.csv with the same value
dev PASS: 192.168.120.173 before
window PASS: 192.168.120.173: minute 33 UTC, the block dev before 0 min ago; the upload starts now
INFO Upload took 6.81 seconds, waiting for result...
INFO OTA successful
INFO Successfully uploaded program.
dev 192.168.120.173 after: version v7.7.3.2, restarted at 2026-12-20T14:33:38Z, after the block window; migration done, delete none, keys none, import none; the export after the upload (/root/v7732/192.168.120.173-2026-12-20-after.csv) serves every point of /root/v7732/192.168.120.173-2026-12-20-before.csv up to the last save before the restart with its value: 8 series, 25398 saved points, 16 points newer than the last save at 2026-12-20 14:10:00 UTC gone; used_entries 8136 before and 8136 after, free_heap 100424 B, min_free_heap 2184228 B
dev PASS: 192.168.120.173 after
live PASS: 192.168.120.173: timestamp 1797777253, within 30 s of the host's clock, +6 s after 5 s
count: 192.168.120.173 office: 202 after 24 ms; d3 209, ds 0, dm 0, m3 1, total 210, stack_free 6724 B
count: 192.168.120.173 first_floor: 202 after 24 ms; d3 204, ds 0, dm 0, m3 1, total 205, stack_free 6708 B
count: 192.168.120.173 outside: 202 after 22 ms; d3 100, ds 0, dm 0, m3 1, total 101, stack_free 6708 B
count: 192.168.120.173 wan_ping: 202 after 18 ms; d3 28, ds 0, dm 0, m3 1, total 29, stack_free 6708 B
count PASS: 192.168.120.173: office d3 209 ds 0 dm 0 m3 1; first_floor d3 204 ds 0 dm 0 m3 1; outside d3 100 ds 0 dm 0 m3 1; wan_ping d3 28 ds 0 dm 0 m3 1
stall: 192.168.120.173 runs v7.7.3.2, uptime 56 s, free_heap 100424 B; opening /events and reading nothing for 120 s
stall: reading again after 120 s
stall: closed by the board after 120 s (6895 B drained); opening a new /events
stall PASS: 192.168.120.173: closed by the board after 120 s without reading (6895 B drained), a new stream answered 200, uptime 56 -> 182 s, free_heap 100424 -> 96760 B, min_free_heap 2182696 B
check: PASS /root/v7732/bundle-192.168.120.173-2026-12-20/export.csv: 25382 points in 8 series
import: first_floor/hum: done sent=4816 requests=155 queued=0 written=0 kept=4816 invalid=0 span=0 full=0 room=0
import: first_floor/temp: done sent=4816 requests=173 queued=0 written=0 kept=4816 invalid=0 span=0 full=0 room=0
import: office/hum: done sent=4908 requests=162 queued=0 written=0 kept=4908 invalid=0 span=0 full=0 room=0
import: office/temp: done sent=4908 requests=181 queued=0 written=0 kept=4908 invalid=0 span=0 full=0 room=0
import: outside/hum: done sent=2320 requests=84 queued=0 written=0 kept=2320 invalid=0 span=0 full=0 room=0
import: outside/temp: done sent=2320 requests=83 queued=0 written=0 kept=2320 invalid=0 span=0 full=0 room=0
import: wan_ping/ping_ms: done sent=647 requests=24 queued=0 written=0 kept=647 invalid=0 span=0 full=0 room=0
import: wan_ping/success_pct: done sent=647 requests=22 queued=0 written=0 kept=647 invalid=0 span=0 full=0 room=0
import: TOTAL 8 session(s): sent=25382 written=0 kept=25382 invalid=0 span=0 full=0 room=0
import: PASS 8 session(s) done
compare: PASS 25382 points of /root/v7732/bundle-192.168.120.173-2026-12-20/export.csv are in /root/v7732/bundle-192.168.120.173-2026-12-20/after.csv with the same value
bundle PASS: 192.168.120.173: 8 sessions done, written 0, kept 25382, invalid 0, span 0, full 0; compare PASS 25382 points
trip WAIT: 192.168.120.173: 426 s to the next quarter hour, fewer than the 780 s of the key counts and the reads (30 s), two exports of 90 s and two deletes of 240 s with their margins and the key count between them; run again at 14:46:00 UTC
trip WAIT: 192.168.120.173: 770 s to the next quarter hour, fewer than the 780 s of the key counts and the reads (30 s), two exports of 90 s and two deletes of 240 s with their margins and the key count between them; run again at 15:16:00 UTC
check: PASS /root/v7732/trip-192.168.120.173-2026-12-20/export.csv: 25406 points in 8 series
check: PASS /root/v7732/trip-192.168.120.173-2026-12-20/export2.csv: 25406 points in 8 series
import: first_floor/hum: done sent=4819 requests=156 queued=0 written=4819 kept=0 invalid=0 span=0 full=0 room=0
import: first_floor/temp: done sent=4819 requests=174 queued=0 written=4819 kept=0 invalid=0 span=0 full=0 room=0
import: office/hum: done sent=4911 requests=163 queued=0 written=1 kept=4910 invalid=0 span=0 full=0 room=0
import: office/temp: done sent=4911 requests=181 queued=0 written=1 kept=4910 invalid=0 span=0 full=0 room=0
import: outside/hum: done sent=2323 requests=84 queued=0 written=1 kept=2322 invalid=0 span=0 full=0 room=0
import: outside/temp: done sent=2323 requests=83 queued=0 written=1 kept=2322 invalid=0 span=0 full=0 room=0
import: wan_ping/ping_ms: done sent=650 requests=25 queued=0 written=650 kept=0 invalid=0 span=0 full=0 room=0
import: wan_ping/success_pct: done sent=650 requests=22 queued=0 written=650 kept=0 invalid=0 span=0 full=0 room=0
import: TOTAL 8 session(s): sent=25406 written=10942 kept=14464 invalid=0 span=0 full=0 room=0
import: PASS 8 session(s) done
check: PASS /root/v7732/trip-192.168.120.173-2026-12-20/after.csv: 25406 points in 8 series
compare: PASS 25406 points of /root/v7732/trip-192.168.120.173-2026-12-20/export.csv are in /root/v7732/trip-192.168.120.173-2026-12-20/after.csv with the same value
trip 192.168.120.173: keys before: first_floor 204 0 0 1 205 wan_ping 28 0 0 1 29; first_floor deleted: erased 205, stack_free 6340 B, keys d3 ds dm m3 total 0 0 0 0 0 after; wan_ping deleted: erased 29, stack_free 6452 B, keys d3 ds dm m3 total 0 0 0 0 0 after; import of /root/v7732/trip-192.168.120.173-2026-12-20/export.csv: sessions sent written kept invalid span full warning 8 25406 10942 14464 0 0 0 0; PASS 25406 points of /root/v7732/trip-192.168.120.173-2026-12-20/export.csv are in /root/v7732/trip-192.168.120.173-2026-12-20/after.csv with the same value
trip PASS: first_floor and wan_ping on 192.168.120.173
saved WAIT: 192.168.120.173: the first hourly save after the delete of first_floor, at 16:10:00 UTC, has not been counted yet; run again at 16:12:00 UTC
check: PASS /root/v7732/192.168.120.173-2026-12-20-saved.csv: 25438 points in 8 series
saved 192.168.120.173: boot at 2026-12-20 14:33:37 UTC, 2 hourly cycles since, the last at 16:10:00 UTC; every device of persist_v3: result ok, writes_ok 2, writes_failed 0; first_floor: writes_ok 1 since its delete at 2026-12-20 15:17:11 UTC; wan_ping: writes_ok 1 since its delete at 2026-12-20 15:17:19 UTC; 25438 points of 8 series exported to /root/v7732/192.168.120.173-2026-12-20-saved.csv, with every point of /root/v7732/192.168.120.173-2026-12-20-after.csv and its value
saved PASS: 192.168.120.173: 2 hourly cycles since the boot, each device ok
```

### Aggregator .191

```text
dev 192.168.120.191 before: version v7.7.3.1, uptime 246946 s, free_heap 67724 B, min_free_heap 8446104 B; migration none, delete none; /api/v2/live timestamp in the float form; 3150 points of 2 series exported to /root/v7732/192.168.120.191-2026-12-20-before.csv (tag v7.7.3.1's script, the recovery copy) and to /root/v7732/192.168.120.191-2026-12-20-before-branch.csv (the branch's), both passing tag v7.7.3.1's check, PASS 3150 points of /root/v7732/192.168.120.191-2026-12-20-before.csv are in /root/v7732/192.168.120.191-2026-12-20-before-branch.csv with the same value
dev PASS: 192.168.120.191 before
window PASS: 192.168.120.191: minute 30 UTC, the block dev before 0 min ago; the upload starts now
INFO Upload took 3.38 seconds, waiting for result...
INFO OTA successful
INFO Successfully uploaded program.
dev 192.168.120.191 after: version v7.7.3.2, restarted at 2026-12-20T16:31:02Z, after the block window; migration none, delete none, keys none, import none; the export after the upload (/root/v7732/192.168.120.191-2026-12-20-after.csv) serves every point of /root/v7732/192.168.120.191-2026-12-20-before.csv up to the last save before the restart with its value: 2 series, 3150 saved points, 4 points newer than the last save at 2026-12-20 16:10:00 UTC gone; used_entries 3519 before and 3519 after, free_heap 69420 B, min_free_heap 8449752 B
dev PASS: 192.168.120.191 after
live PASS: 192.168.120.191: timestamp 1797784282, within 30 s of the host's clock, +5 s after 5 s
count: 192.168.120.191 wan_ping: 202 after 20 ms; d3 16, ds 327, dm 1, m3 1, total 345, stack_free 6792 B
count PASS: 192.168.120.191: wan_ping d3 16 ds 327 dm 1 m3 1
stress 192.168.120.191: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 10980 B (at least 10,000 B), failed waves 0, 0 requests failed; uptime 33 s before and 164 s after, no restart; free_heap 68184 B, min_free_heap 8443172 B
stress PASS: 192.168.120.191 reading 10980 B (R17's gate: 10,000 B)
check: PASS /root/v7732/bundle-192.168.120.191-2026-12-20/export.csv: 3146 points in 2 series
import: wan_ping/ping_ms: done sent=1573 requests=59 queued=0 written=1205 kept=368 invalid=0 span=0 full=0 room=0
import: wan_ping/success_pct: done sent=1573 requests=53 queued=0 written=1205 kept=368 invalid=0 span=0 full=0 room=0
import: TOTAL 2 session(s): sent=3146 written=2410 kept=736 invalid=0 span=0 full=0 room=0
import: PASS 2 session(s) done
check: PASS /root/v7732/bundle-192.168.120.191-2026-12-20/after.csv: 3146 points in 2 series
compare: PASS 3146 points of /root/v7732/bundle-192.168.120.191-2026-12-20/export.csv are in /root/v7732/bundle-192.168.120.191-2026-12-20/after.csv with the same value
bundle PASS: 192.168.120.191: 2 sessions done, written 2410, kept 736, invalid 0, span 0, full 0; compare PASS 3146 points
saved WAIT: 192.168.120.191: the first hourly save after the boot, at 17:10:00 UTC, has not been counted yet; run again at 17:12:00 UTC
export: 3150 points of 2 series to /root/v7732/192.168.120.191-2026-12-20-saved.csv
check: range wan_ping: windows 83164 to 83230 (2026-12-04 to 2026-12-20); 4029 window(s), 1007 day(s), left before the span limit of 4096 windows by this host's clock
check: PASS /root/v7732/192.168.120.191-2026-12-20-saved.csv: 3150 points in 2 series
saved 192.168.120.191: boot at 2026-12-20 16:31:02 UTC, 1 hourly cycles since, the last at 17:10:00 UTC; every device of persist_v3: result ok, writes_ok 1, writes_failed 0; 3150 points of 2 series exported to /root/v7732/192.168.120.191-2026-12-20-saved.csv, with every point of /root/v7732/192.168.120.191-2026-12-20-after.csv and its value
saved PASS: 192.168.120.191: 1 hourly cycles since the boot, each device ok
```

### C3 .189

```text
dev 192.168.120.189 before: version v7.7.3.1, uptime 327544 s, free_heap 39280 B, min_free_heap 8088 B; migration done, delete done; /api/v2/live timestamp in the float form; 31308 points of 8 series exported to /root/v7732/192.168.120.189-2026-12-20-before.csv (tag v7.7.3.1's script, the recovery copy) and to /root/v7732/192.168.120.189-2026-12-20-before-branch.csv (the branch's), both passing tag v7.7.3.1's check, PASS 31308 points of /root/v7732/192.168.120.189-2026-12-20-before.csv are in /root/v7732/192.168.120.189-2026-12-20-before-branch.csv with the same value
dev PASS: 192.168.120.189 before
window PASS: 192.168.120.189: minute 20 UTC, the block dev before 0 min ago; the upload starts now
INFO Upload took 8.16 seconds, waiting for result...
INFO OTA successful
INFO Successfully uploaded program.
dev 192.168.120.189 after: version v7.7.3.2, restarted at 2026-12-20T17:20:32Z, after the block window; migration done, delete none, keys none, import none; the export after the upload (/root/v7732/192.168.120.189-2026-12-20-after.csv) serves every point of /root/v7732/192.168.120.189-2026-12-20-before.csv up to the last save before the restart with its value: 8 series, 31308 saved points, 8 points newer than the last save at 2026-12-20 17:10:00 UTC gone; used_entries 10683 before and 10683 after, free_heap 40164 B, min_free_heap 28904 B
dev PASS: 192.168.120.189 after
live PASS: 192.168.120.189: timestamp 1797787254, within 30 s of the host's clock, +5 s after 5 s
count: 192.168.120.189 office: 202 after 21 ms; d3 210, ds 24, dm 1, m3 1, total 236, stack_free 7420 B
count: 192.168.120.189 first_floor: 202 after 72 ms; d3 210, ds 24, dm 1, m3 1, total 236, stack_free 7420 B
count: 192.168.120.189 outside: 202 after 75 ms; d3 210, ds 24, dm 1, m3 1, total 236, stack_free 7420 B
count: 192.168.120.189 wan_ping: 202 after 21 ms; d3 32, ds 0, dm 0, m3 1, total 33, stack_free 7404 B
count PASS: 192.168.120.189: office d3 210 ds 24 dm 1 m3 1; first_floor d3 210 ds 24 dm 1 m3 1; outside d3 210 ds 24 dm 1 m3 1; wan_ping d3 32 ds 0 dm 0 m3 1
stream 192.168.120.189: the event stream stayed open (19016 B) through 6 new connections beside 3 idle ones, which closed 2 of them at the cap of 4; uptime 43 s before and 90 s after, no restart
stream PASS: 192.168.120.189
stress 192.168.120.189: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11196 B (at least 10,000 B), failed waves 0, 0 requests failed; uptime 91 s before and 248 s after, no restart; free_heap 37360 B, min_free_heap 6660 B
stress PASS: 192.168.120.189 min watermark 11196 B
check: PASS /root/v7732/bundle-192.168.120.189-2026-12-20/export.csv: 31300 points in 8 series
import: first_floor/hum: done sent=4965 requests=160 queued=0 written=0 kept=4965 invalid=0 span=0 full=0 room=0
import: first_floor/temp: done sent=4965 requests=177 queued=0 written=0 kept=4965 invalid=0 span=0 full=0 room=0
import: office/hum: done sent=4965 requests=164 queued=0 written=0 kept=4965 invalid=0 span=0 full=0 room=0
import: office/temp: done sent=4965 requests=183 queued=0 written=0 kept=4965 invalid=0 span=0 full=0 room=0
import: outside/hum: done sent=4965 requests=154 queued=0 written=0 kept=4965 invalid=0 span=0 full=0 room=0
import: outside/temp: done sent=4965 requests=152 queued=0 written=0 kept=4965 invalid=0 span=0 full=0 room=0
import: wan_ping/ping_ms: done sent=755 requests=28 queued=0 written=0 kept=755 invalid=0 span=0 full=0 room=0
import: wan_ping/success_pct: done sent=755 requests=26 queued=0 written=0 kept=755 invalid=0 span=0 full=0 room=0
import: TOTAL 8 session(s): sent=31300 written=0 kept=31300 invalid=0 span=0 full=0 room=0
import: PASS 8 session(s) done
check: PASS /root/v7732/bundle-192.168.120.189-2026-12-20/after.csv: 31300 points in 8 series
compare: PASS 31300 points of /root/v7732/bundle-192.168.120.189-2026-12-20/export.csv are in /root/v7732/bundle-192.168.120.189-2026-12-20/after.csv with the same value
bundle PASS: 192.168.120.189: 8 sessions done, written 0, kept 31300, invalid 0, span 0, full 0; compare PASS 31300 points
saved WAIT: 192.168.120.189: the first hourly save after the boot, at 18:10:00 UTC, has not been counted yet; run again at 18:12:00 UTC
check: PASS /root/v7732/192.168.120.189-2026-12-20-saved.csv: 31332 points in 8 series
saved 192.168.120.189: boot at 2026-12-20 17:20:31 UTC, 1 hourly cycles since, the last at 18:10:00 UTC; every device of persist_v3: result ok, writes_ok 1, writes_failed 0; 31332 points of 8 series exported to /root/v7732/192.168.120.189-2026-12-20-saved.csv, with every point of /root/v7732/192.168.120.189-2026-12-20-after.csv and its value
saved PASS: 192.168.120.189: 1 hourly cycles since the boot, each device ok
proxy: .191 v7.7.3.2 serves 95 points of .189's office/temp, from 23.9 h to 0.1 h before the read, row by row as .189's own; GET /api/aggregator/proxy/sat-c3-4m-189/history/office/nope answers 502 Bad Gateway with error upstream_fetch_failed and .189's http_status 404
proxy PASS
```

## Documentation and GitHub checks

After the operator's .189 observation, `state` and `plan` passed for PR #319 and firmware `f2cf629b92f1`.

The Browser Tests runs [50611421766](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50611421766) and [50611424297](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50611424297) passed on `1sensor`, `2sensor`, `4sensor`, `aggregator`, `mixed`, and `system`. The `3sensor` job failed in both runs. Chromium and Firefox both failed the supplied backup round-trip assertion at line 253 of `tests/browser/backup-all.spec.js`. The root fixture expects `1741608900,48.35` for `first_floor/hum`; the `3sensor` mock serves `1741608900,50.35`, which the import request preserved. Stopped before Checkpoint D pending operator disposition of the fixed test.

Operator Amendment A2 (2026-12-20) authorized replacing the supplied spec and the check file's hash entry. Old backup spec SHA-256 `5903c976e61390e022b47d84570b8a6c1c33dbd07b0e621e41b5dd362c4540d9`. New backup spec SHA-256 `8a5d60d7af52a4d97165b92771c090315966f257876ebc971aac122bf304759e`. Amended check file SHA-256 `eef93f0d3b7116d86e57292ae42e28e5cd42a65b1520f45cd6fe477f65ae3712`. The firmware inputs retain fingerprint `f2cf629b92f1`.

```text
copy verify PASS: 33 files and the rows PLAN-114 PLAN-115 PLAN-116 PLAN-117 PLAN-118 PLAN-119 PLAN-120 PLAN-121
the three supplied browser specs passed on chromium: 42 tests
the three supplied browser specs passed on firefox: 42 tests
46 skipped
145 passed (2.7m)
the whole browser suite passed on chromium
CHECKPOINT B PASS
```

### Inline round evidence

`body 319` printed `body PASS` after the Inline Round Summary update and before the inline assessment was posted.

The [seven-job PR matrix on f66467c](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50669551543) passed on `1sensor`, `2sensor`, `3sensor`, `4sensor`, `aggregator`, `mixed`, and `system`. The separate push-event failure from O1 occurred during browser installation.

The reviewed head `eb41dc4` also passed all seven browser jobs.

- browser-tests (1sensor) — [PASS](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50687586450/job/156407131535)
- browser-tests (2sensor) — [PASS](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50687586450/job/156407131581)
- browser-tests (3sensor) — [PASS](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50687586450/job/156407131467)
- browser-tests (4sensor) — [PASS](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50687586450/job/156407131186)
- browser-tests (aggregator) — [PASS](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50687586450/job/156407131688)
- browser-tests (mixed) — [PASS](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50687586450/job/156407131480)
- browser-tests (system) — [PASS](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50687586450/job/156407131620)

### Reviews A and C evidence

`body 319` printed `body PASS` after the Reviews A and C update. The [assessment](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/319#issuecomment-7903985107) records that result. The [PR browser matrix on f5fb013](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50743217730) passed on `1sensor`, `2sensor`, `3sensor`, `4sensor`, `aggregator`, `mixed`, and `system`.

### Review B and requested Codex evidence

`body 319` printed `body PASS` before posting the [Review B assessment](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/319#issuecomment-7904592781). The [PR browser matrix on 15ce9bd](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/50747808931) passed on `1sensor`, `2sensor`, `3sensor`, `4sensor`, `aggregator`, `mixed`, and `system`. The requested code review returned a [receipt for 15ce9bd](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/319#issuecomment-7904629981).

```text
codexask PASS: the request is posted on PR #319 once (comment 7904594043), after the assessment of review B; head 15ce9bde8a2859ed56eb4954bab650c615a88ae1
codex PASS: Codex reviewed 15ce9bde8a2859ed56eb4954bab650c615a88ae1 after the request; findings P0 0, P1 0, P2 0, P3 0
```

The final evidence commit's screen, PRE-PR, PR body and CI results are recorded in the PR body.

## Waits

2026-12-20 10:43 UTC — Waiting: bundle WAIT: 192.168.120.184: minute 42 UTC is outside minute 12 to minute 40; run again at 11:12:00 UTC. Resume with: Run the block bundle again.
2026-12-20 14:38 UTC — Waiting: trip WAIT: 192.168.120.173: 426 s to the next quarter hour, fewer than the 780 s of the key counts and the reads (30 s), two exports of 90 s and two deletes of 240 s with their margins and the key count between them; run again at 14:46:00 UTC. Resume with: Run the block trip173 again.
2026-12-20 14:47 UTC — Waiting: trip WAIT: 192.168.120.173: 770 s to the next quarter hour, fewer than the 780 s of the key counts and the reads (30 s), two exports of 90 s and two deletes of 240 s with their margins and the key count between them; run again at 15:16:00 UTC. Resume with: Run the block trip173 again.
2026-12-20 15:18 UTC — Waiting: saved WAIT: 192.168.120.173: the first hourly save after the delete of first_floor, at 16:10:00 UTC, has not been counted yet; run again at 16:12:00 UTC. Resume with: Run the block saved again.
2026-12-20 16:34 UTC — Waiting: saved WAIT: 192.168.120.191: the first hourly save after the boot, at 17:10:00 UTC, has not been counted yet; run again at 17:12:00 UTC. Resume with: Run the block saved again.
2026-12-20 17:12 UTC — Waiting: the operator's two minutes on .191's dashboard. Resume with: live view .191: <ok | not ok>, <YYYY-MM-DD HH:MM> UTC
2026-12-20 17:26 UTC — Waiting: saved WAIT: 192.168.120.189: the first hourly save after the boot, at 18:10:00 UTC, has not been counted yet; run again at 18:12:00 UTC. Resume with: Run the block saved again.
2026-12-20 18:21 UTC — Waiting: the operator's two minutes on .189's dashboard. Resume with: live view .189: <ok | not ok>, <YYYY-MM-DD HH:MM> UTC
