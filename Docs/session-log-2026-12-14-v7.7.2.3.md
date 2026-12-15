# R12 session log — v7.7.2.3

December 14, 2026. Draft PR #262. Device block times are UTC. The operator's live-view line appears as supplied.

## Setup, host and browser checks

The setup SHA-256 and archive SHA-256 matched. I mistyped the expected audit-file hash on my first attempt at the file check. The command as written in the verified setup passed all twelve entries. The amended prompt and check file were pushed verbatim in `d7525d5`. The scope gate listed 44 paths.

```
the 22 anchors of Task Groups 1 to 3 are in main as often as the prompt quotes them
secrets PASS: 4 boards
§2 PASS
copied 10 files
CHECKPOINT 0 PASS
```

screen PASS at eda601c3c26f3fbfd43d8982bbd1423a2876840f

The first H5 run reported `H5: the delete waits for the main loop without end`. I reported it in PR comment 7717082756. The first implementation waited in 100 ms increments for a callback that had already claimed the work. Using the 10 ms completion interval modeled by H5 fixed the failing case.

screen of r12-host-failure.md: PASS

```
2.1: is_device_delete_route_() ROUTE PASS 9 cases
H5 PASS: every case
host: H5, 146 checks, fragments 3d4522f10f68
host PASS
CHECKPOINT A PASS
```

screen PASS at 502a2265de7d90defc1807e3c8d0f177009e2578

```
5 passed (13.6s)
the browser test tests/browser/storage-delete.spec.js passed on Chromium: 5 tests
CHECKPOINT B PASS
```

screen PASS at 80ed9581715a34acccf573c210e716a2bbbf31d0

## Version and builds

The version bump and the full post-bump pipeline passed, including `playwright_manifest_spec: PASS`. Checkpoint C reran Checkpoints A and B with the bumped version. All four builds compiled with ESPHome 2026.4.1 and passed their image checks.

| Build | RAM: used / available | Flash: used / slot | Image: bytes / slot share | Compile time |
|---|---|---|---|---|
| C3 .189 | 61,264 / 327,680 B (18.7%) | 1,461,942 / 1,769,472 B (82.6%) | 1,462,352 B / 82.6% | 527.94 s |
| C6 .184 | 67,500 / 327,680 B (20.6%) | 1,562,668 / 1,769,472 B (88.3%) | 1,563,024 B / 88.3% | 506.52 s |
| S3 .173 | 67,300 / 327,680 B (20.5%) | 1,333,235 / 1,769,472 B (75.3%) | 1,333,632 B / 75.4% | 556.86 s |
| S3 aggregator | 98,600 / 327,680 B (30.1%) | 960,063 / 3,145,728 B (30.5%) | 960,464 B / 30.5% | 477.09 s |

```
VERSION is 7.7.2.3, and the version lines of bump-version.sh are present
the assembled header is current
H5 PASS: every case
Checkpoints A and B still pass
image c3 PASS: 1462352 B (82.6 %)
CHECKPOINT C PASS
image c6 PASS: 1563024 B (88.3 %)
image s3 PASS: 1333632 B (75.4 %)
image agg PASS: 960464 B (30.5 %)
```

screen PASS at 074091c3a668a69102e8dcfe55265eb4dc5e09f2

GitHub browser jobs on `074091c`: 1sensor PASS, 2sensor PASS, 3sensor PASS, 4sensor PASS, mixed PASS, system PASS, aggregator PASS. Preflight and compile and prompt lint passed. The draft's PR body check failed with the placeholder present.

## Kept evidence

The uploads reused the checked build images. ESPHome reported successful OTA uploads in the order .184, .173, .189. Satellite provisioning restored the CI configuration after board-specific builds.

```text
host: H5, 146 checks, fragments a461a416f122
c3 image: 1462352 B of the OTA slot of 1769472 B (82.6 %), no PSRAM: at most 4 sockets, '202 Accepted' in it, SHA-256 ad8a225fc90e6218e87d374f9fd8a66416031bfbda3ea7183e3fbb812ee180ce, firmware c7dcc9455545
c6 image: 1563024 B of the OTA slot of 1769472 B (88.3 %), no PSRAM: at most 4 sockets, '202 Accepted' in it, SHA-256 7ef293fe1c566d22f9169e55018e6526dab8ace0056d2fc38d47b62434340cc6, firmware c7dcc9455545
s3 image: 1333632 B of the OTA slot of 1769472 B (75.4 %), PSRAM: 7 sockets, '202 Accepted' in it, SHA-256 780b5475de657dd71d56c19bf9e81f64f9b1fdff6bd7e1aee17581ad8f1ede41, firmware c7dcc9455545
agg image: 960464 B of the OTA slot of 3145728 B (30.5 %), PSRAM: 7 sockets, '202 Accepted' in it, SHA-256 b980a024c6d65a06bd6766ec7c5e7229958a394be3a059cc1d33521c28d552e2, firmware c7dcc9455545
dev 192.168.120.184 before: version v7.7.2.2, uptime 134804 s, free_heap 130228 B, min_free_heap 128164 B; migration done; 8 series of the persistent devices with 21598 points and /api/storage-stats saved in /root/v7723/dev-192.168.120.184-2026-12-14-before; used_entries 7882, at 2026-12-14T23:55:56Z
dev 192.168.120.184 after: version v7.7.2.3, migration done, delete none, login 200, /api/status 200, 8 series as saved in /root/v7723/dev-192.168.120.184-2026-12-14-before (24 of their newest points gone with the restart), used_entries 7882 before and 7882 after, uptime 28 s, free_heap 132184 B, min_free_heap 131920 B, at 2026-12-14T23:56:40Z, firmware c7dcc9455545
stream 192.168.120.184: the event stream stayed open (18182 B) through 6 new connections beside 3 idle ones, which closed 1 of them at the cap of 4; no restart, at 2026-12-14T23:57:30Z, firmware c7dcc9455545
stress 192.168.120.184: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11652 B, at least 10,000 B; 0 requests failed at the cap of 4 sockets; uptime 81 s before and 224 s after, no restart; free_heap 131300 B, min_free_heap 110948 B, at 2026-12-14T23:59:56Z, firmware c7dcc9455545
dev 192.168.120.173 before: version v7.7.2.2, uptime 106122 s, free_heap 101500 B, min_free_heap 2190316 B; migration done; 8 series of the persistent devices with 21138 points and /api/storage-stats saved in /root/v7723/dev-192.168.120.173-2026-12-14-before; used_entries 6756, at 2026-12-15T00:00:12Z
dev 192.168.120.173 after: version v7.7.2.3, migration done, delete none, login 200, /api/status 200, 8 series as saved in /root/v7723/dev-192.168.120.173-2026-12-14-before (32 of their newest points gone with the restart), used_entries 6756 before and 6756 after, uptime 29 s, free_heap 105816 B, min_free_heap 2187912 B, at 2026-12-15T00:01:01Z, firmware c7dcc9455545
delete 192.168.120.173: 401 without the login, 404 for nope and nas01, 202 Accepted scheduled for first_floor; done: erased 182, failed 0, finished 1797292888; keys of first_floor d3 181, ds 0, dm 0, m3 1 before and d3 0, ds 0, dm 0, m3 0 after; 409 Delete in progress on both history routes during the delete; 4 answers of first_floor with no point at or before 1797289200, its newest saved point; 6 other series as saved in /root/v7723/delete-173-2026-12-15-before; uptime 69 s, at 2026-12-15T00:01:40Z, firmware c7dcc9455545
dev 192.168.120.189 before: version v7.7.2.2, uptime 105937 s, free_heap 40760 B, min_free_heap 17736 B; migration done; 8 series of the persistent devices with 26972 points and /api/storage-stats saved in /root/v7723/dev-192.168.120.189-2026-12-15-before; used_entries 9547, at 2026-12-15T00:02:00Z
dev 192.168.120.189 after: version v7.7.2.3, migration done, delete none, login 200, /api/status 200, 8 series as saved in /root/v7723/dev-192.168.120.189-2026-12-15-before (32 of their newest points gone with the restart), used_entries 9547 before and 9547 after, uptime 20 s, free_heap 42580 B, min_free_heap 32308 B, at 2026-12-15T00:02:40Z, firmware c7dcc9455545
stream 192.168.120.189: the event stream stayed open (17306 B) through 6 new connections beside 3 idle ones, which closed 2 of them at the cap of 4; no restart, at 2026-12-15T00:03:30Z, firmware c7dcc9455545
stress 192.168.120.189: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11324 B, at least 10,000 B; 0 requests failed at the cap of 4 sockets; uptime 73 s before and 226 s after, no restart; free_heap 41796 B, min_free_heap 20984 B, at 2026-12-15T00:06:05Z, firmware c7dcc9455545
proxy PASS: .191, on v7.7.2.1, serves 92 points of .189's office/temp, from 23.9 h to 1.1 h before the read, at 2026-12-15T00:06:12Z, firmware c7dcc9455545
dev PASS: 192.168.120.184 before
dev PASS: 192.168.120.184 after
stream PASS: 192.168.120.184
stress PASS: 192.168.120.184 min watermark 11652 B
dev PASS: 192.168.120.173 before
dev PASS: 192.168.120.173 after
delete PASS: first_floor on 192.168.120.173, 182 keys
dev PASS: 192.168.120.189 before
dev PASS: 192.168.120.189 after
stream PASS: 192.168.120.189
stress PASS: 192.168.120.189 min watermark 11324 B
live view .189: ok, 12-14-2026, 6:35PM
```

Paused for the operator's live-view check at 16:11 PST on December 14. The operator supplied the successful observation above.

```
state PASS: CURRENT-STATE.md holds the lines of item 6.1 for PR #262
plan PASS: Docs/plan-of-record.md holds item 6.2 for PR #262
```

The final implementation push before the documentation commit was `074091c3a668a69102e8dcfe55265eb4dc5e09f2`. The PR body records the documentation push and subsequent gates.

## Amendment 1 and second device round (PLAN-097)

The setup, archive and seven members matched their SHA-256 values. The block `copy amend` passed with five replacements and all ten files matching the supplied texts. The amended prompt, check file and five supplied files were committed verbatim.

screen PASS at c02db08edc2514a72949d97f7d0b21bf5a38df72

The `state 262` block replaced line 8 of supplied text CS and passed. The firmware change holds the v3 lock from before NVS open through iterator release and handle close. Checkpoint A verified the non-waiting 409 branch and the unlock before the response. H5 passed all 146 checks, the dashboard pipeline passed, and Checkpoint B passed five Chromium tests in 13.1 seconds. Version checks and preflight passed. Checkpoint C passed after the C3 image. The commit preceded the secondary builds as §4.3 and the aggregator image gate require. All four image gates passed before the firmware push.

screen PASS at 02f00ff937121a577e315a4e2eee7c6f846adbbb

On `02f00ff`, the GitHub browser-test jobs for 1sensor, 2sensor, 3sensor, 4sensor, mixed, system and aggregator passed.

| Build | RAM: used / available | Flash: used / slot | OTA image | Compile time |
|---|---|---|---|---|
| C3 .189 | 61,264 / 327,680 B (18.7%) | 1,461,970 / 1,769,472 B (82.6%) | 1,462,368 B (82.6%) | 520.92 s |
| C6 .184 | 67,500 / 327,680 B (20.6%) | 1,562,696 / 1,769,472 B (88.3%) | 1,563,056 B (88.3%) | 498.22 s |
| S3 .173 | 67,300 / 327,680 B (20.5%) | 1,333,259 / 1,769,472 B (75.3%) | 1,333,664 B (75.4%) | 556.45 s |
| S3 aggregator | 98,600 / 327,680 B (30.1%) | 960,099 / 3,145,728 B (30.5%) | 960,496 B (30.5%) | 468.10 s |

The three OTA uploads reused the checked images in order .184, .173, .189. The first-round board evidence and verified first delete marker for firmware `c7dcc9455545` are archived in `/root/v7723/round1-c7dcc9455545`. Round 2 used firmware `ee34ed1da235`. The second .173 delete saved 40 points accumulated since the first delete in `/root/v7723/delete-173-2026-12-15-before-2` and removed two keys with zero failures.

```text
host: H5, 146 checks, fragments a461a416f122
c3 image: 1462368 B of the OTA slot of 1769472 B (82.6 %), no PSRAM: at most 4 sockets, '202 Accepted' in it, SHA-256 98468b6a620c8c1f50ffade16379ff686f452b1ae2b5231601d4d08648de49da, firmware ee34ed1da235
c6 image: 1563056 B of the OTA slot of 1769472 B (88.3 %), no PSRAM: at most 4 sockets, '202 Accepted' in it, SHA-256 17ce5481c2926304d8753524629ebb6f532d735837cc65510e26dc6a8ea22a86, firmware ee34ed1da235
s3 image: 1333664 B of the OTA slot of 1769472 B (75.4 %), PSRAM: 7 sockets, '202 Accepted' in it, SHA-256 1c70d62a6e7cbae323ca0feffcc05e267ca68a62259cb8213907a662056ff81b, firmware ee34ed1da235
agg image: 960496 B of the OTA slot of 3145728 B (30.5 %), PSRAM: 7 sockets, '202 Accepted' in it, SHA-256 add1c6496a1de10bdcc7fb624d8400dbe26be5d4a5c8f8246ac33d48589d4823, firmware ee34ed1da235
dev 192.168.120.184 before: version v7.7.2.3, uptime 20522 s, free_heap 130924 B, min_free_heap 110948 B; migration done; 8 series of the persistent devices with 21758 points and /api/storage-stats saved in /root/v7723/dev-192.168.120.184-2026-12-15-before; used_entries 7942, the second round (amendment 1; its first round ran the firmware c7dcc9455545, kept in /root/v7723/round1-c7dcc9455545), at 2026-12-15T05:38:27Z
dev 192.168.120.184 after: version v7.7.2.3, migration done, delete none, login 200, /api/status 200, 8 series as saved in /root/v7723/dev-192.168.120.184-2026-12-15-before (16 of their newest points gone with the restart), used_entries 7942 before and 7942 after, uptime 34 s, free_heap 131920 B, min_free_heap 125732 B, at 2026-12-15T05:39:23Z, firmware ee34ed1da235
stream 192.168.120.184: the event stream stayed open (21213 B) through 6 new connections beside 3 idle ones, which closed 1 of them at the cap of 4; no restart, at 2026-12-15T05:40:10Z, firmware ee34ed1da235
stress 192.168.120.184: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11648 B, at least 10,000 B; 0 requests failed at the cap of 4 sockets; uptime 81 s before and 225 s after, no restart; free_heap 131188 B, min_free_heap 111992 B, at 2026-12-15T05:42:34Z, firmware ee34ed1da235
dev 192.168.120.173 before: version v7.7.2.3, uptime 20529 s, free_heap 104732 B, min_free_heap 2187912 B; migration done; 8 series of the persistent devices with 12728 points and /api/storage-stats saved in /root/v7723/dev-192.168.120.173-2026-12-15-before; used_entries 4101, the second round (amendment 1; its first round ran the firmware c7dcc9455545, kept in /root/v7723/round1-c7dcc9455545), at 2026-12-15T05:42:52Z
dev 192.168.120.173 after: version v7.7.2.3, migration done, delete none, login 200, /api/status 200, 8 series as saved in /root/v7723/dev-192.168.120.173-2026-12-15-before (16 of their newest points gone with the restart), used_entries 4101 before and 4101 after, uptime 32 s, free_heap 105804 B, min_free_heap 2188272 B, at 2026-12-15T05:43:40Z, firmware ee34ed1da235
delete 192.168.120.173: 401 without the login, 404 for nope and nas01, 202 Accepted scheduled for first_floor; done: erased 2, failed 0, finished 1797313436; keys of first_floor d3 1, ds 0, dm 0, m3 1 before and d3 0, ds 0, dm 0, m3 0 after; 409 Delete in progress on both history routes during the delete; 4 answers of first_floor with no point at or before 1797310800, its newest saved point; 6 other series as saved in /root/v7723/delete-173-2026-12-15-before-2; uptime 61 s, at 2026-12-15T05:44:09Z, firmware ee34ed1da235
dev 192.168.120.189 before: version v7.7.2.3, uptime 20517 s, free_heap 41244 B, min_free_heap 20984 B; migration done; 8 series of the persistent devices with 27116 points and /api/storage-stats saved in /root/v7723/dev-192.168.120.189-2026-12-15-before-2; used_entries 9607, the second round (amendment 1; its first round ran the firmware c7dcc9455545, kept in /root/v7723/round1-c7dcc9455545), at 2026-12-15T05:44:33Z
dev 192.168.120.189 after: version v7.7.2.3, migration done, delete none, login 200, /api/status 200, 8 series as saved in /root/v7723/dev-192.168.120.189-2026-12-15-before-2 (16 of their newest points gone with the restart), used_entries 9607 before and 9607 after, uptime 20 s, free_heap 42552 B, min_free_heap 25720 B, at 2026-12-15T05:45:05Z, firmware ee34ed1da235
stream 192.168.120.189: the event stream stayed open (18434 B) through 6 new connections beside 3 idle ones, which closed 2 of them at the cap of 4; no restart, at 2026-12-15T05:45:53Z, firmware ee34ed1da235
stress 192.168.120.189: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11324 B, at least 10,000 B; 0 requests failed at the cap of 4 sockets; uptime 69 s before and 220 s after, no restart; free_heap 41712 B, min_free_heap 21664 B, at 2026-12-15T05:48:25Z, firmware ee34ed1da235
proxy PASS: .191, on v7.7.2.1, serves 90 points of .189's office/temp, from 23.8 h to 0.1 h before the read, at 2026-12-15T05:48:28Z, firmware ee34ed1da235
live view .189: ok, 12-14-2026, 9:55PM
```

The operator supplied the second live-view observation after the amended .189 upload. The turn had paused for that result on December 14 at 9:53 PM PST (December 15 at 05:53 UTC).

### Second-round device block details

```text
dev PASS: 192.168.120.184 before

bash /root/v7723/v7.7.2.3-checks.sh dev 192.168.120.184 after
office/temp: 4433 saved points, 4431 served with their value, 2 of the newest gone, 0 newer: cmp PASS
office/hum: 4433 saved points, 4431 served with their value, 2 of the newest gone, 0 newer: cmp PASS
first_floor/temp: 4335 saved points, 4333 served with their value, 2 of the newest gone, 0 newer: cmp PASS
first_floor/hum: 4335 saved points, 4333 served with their value, 2 of the newest gone, 0 newer: cmp PASS
outside/temp: 1845 saved points, 1843 served with their value, 2 of the newest gone, 0 newer: cmp PASS
outside/hum: 1845 saved points, 1843 served with their value, 2 of the newest gone, 0 newer: cmp PASS
wan_ping/ping_ms: 266 saved points, 264 served with their value, 2 of the newest gone, 0 newer: cmp PASS
wan_ping/success_pct: 266 saved points, 264 served with their value, 2 of the newest gone, 0 newer: cmp PASS
dev 192.168.120.184 after: version v7.7.2.3, migration done, delete none, login 200, /api/status 200, 8 series as saved in /root/v7723/dev-192.168.120.184-2026-12-15-before (16 of their newest points gone with the restart), used_entries 7942 before and 7942 after, uptime 34 s, free_heap 131920 B, min_free_heap 125732 B, at 2026-12-15T05:39:23Z, firmware ee34ed1da235
dev PASS: 192.168.120.184 after

bash /root/v7723/v7.7.2.3-checks.sh stream 192.168.120.184
stream 192.168.120.184: the event stream stayed open (21213 B) through 6 new connections beside 3 idle ones, which closed 1 of them at the cap of 4; no restart, at 2026-12-15T05:40:10Z, firmware ee34ed1da235
stream PASS: 192.168.120.184

bash /root/v7723/v7.7.2.3-checks.sh stress 192.168.120.184
  watermark=11648  free_heap=131408  min_free_heap=125132
  watermark=11648  free_heap=128496  min_free_heap=118888
  watermark=11648  free_heap=131448  min_free_heap=118888
  watermark=11648  free_heap=131360  min_free_heap=118888
  watermark=11648  free_heap=131188  min_free_heap=111992
  Minimum under stress: 11648 bytes
  Failed waves:         0
  PASS - minimum watermark 11648 >= 10000 bytes
stress 192.168.120.184: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11648 B, at least 10,000 B; 0 requests failed at the cap of 4 sockets; uptime 81 s before and 225 s after, no restart; free_heap 131188 B, min_free_heap 111992 B, at 2026-12-15T05:42:34Z, firmware ee34ed1da235
stress PASS: 192.168.120.184 min watermark 11648 B

bash /root/v7723/v7.7.2.3-checks.sh dev 192.168.120.173 before
dev 192.168.120.173 before: version v7.7.2.3, uptime 20529 s, free_heap 104732 B, min_free_heap 2187912 B; migration done; 8 series of the persistent devices with 12728 points and /api/storage-stats saved in /root/v7723/dev-192.168.120.173-2026-12-15-before; used_entries 4101, the second round (amendment 1; its first round ran the firmware c7dcc9455545, kept in /root/v7723/round1-c7dcc9455545), at 2026-12-15T05:42:52Z
dev PASS: 192.168.120.173 before

bash /root/v7723/v7.7.2.3-checks.sh dev 192.168.120.173 after
office/temp: 4397 saved points, 4395 served with their value, 2 of the newest gone, 0 newer: cmp PASS
office/hum: 4397 saved points, 4395 served with their value, 2 of the newest gone, 0 newer: cmp PASS
first_floor/temp: 22 saved points, 20 served with their value, 2 of the newest gone, 0 newer: cmp PASS
first_floor/hum: 22 saved points, 20 served with their value, 2 of the newest gone, 0 newer: cmp PASS
outside/temp: 1809 saved points, 1807 served with their value, 2 of the newest gone, 0 newer: cmp PASS
outside/hum: 1809 saved points, 1807 served with their value, 2 of the newest gone, 0 newer: cmp PASS
wan_ping/ping_ms: 136 saved points, 134 served with their value, 2 of the newest gone, 0 newer: cmp PASS
wan_ping/success_pct: 136 saved points, 134 served with their value, 2 of the newest gone, 0 newer: cmp PASS
dev 192.168.120.173 after: version v7.7.2.3, migration done, delete none, login 200, /api/status 200, 8 series as saved in /root/v7723/dev-192.168.120.173-2026-12-15-before (16 of their newest points gone with the restart), used_entries 4101 before and 4101 after, uptime 32 s, free_heap 105804 B, min_free_heap 2188272 B, at 2026-12-15T05:43:40Z, firmware ee34ed1da235
dev PASS: 192.168.120.173 after

bash /root/v7723/v7.7.2.3-checks.sh delete
delete: the marker and the kept line of the first round (firmware c7dcc9455545) stay in /root/v7723/round1-c7dcc9455545; this round sends its own delete, once
delete: 8 series with 12712 points saved in /root/v7723/delete-173-2026-12-15-before-2, 40 of them of first_floor; keys of first_floor: d3 1, ds 0, dm 0, m3 1
delete: 401 without the login, 404 for nope and 404 for nas01, 202 Accepted, scheduled for first_floor
delete: done after 4 s: erased 2, failed 0, finished 1797313436; 409 Delete in progress on both history routes during the delete
delete: keys of first_floor before d3 1, ds 0, dm 0, m3 1; after d3 0, ds 0, dm 0, m3 0
office/temp: 4395 saved points, 4395 served with their value, 0 of the newest gone, 0 newer: cmp PASS
office/hum: 4395 saved points, 4395 served with their value, 0 of the newest gone, 0 newer: cmp PASS
/api/v2/history/first_floor/temp: 0 points, none at or before 1797310800: none PASS
/history/first_floor/temp: 0 points, none at or before 1797310800: none PASS
/api/v2/history/first_floor/hum: 0 points, none at or before 1797310800: none PASS
/history/first_floor/hum: 0 points, none at or before 1797310800: none PASS
outside/temp: 1807 saved points, 1807 served with their value, 0 of the newest gone, 0 newer: cmp PASS
outside/hum: 1807 saved points, 1807 served with their value, 0 of the newest gone, 0 newer: cmp PASS
wan_ping/ping_ms: 134 saved points, 134 served with their value, 0 of the newest gone, 0 newer: cmp PASS
wan_ping/success_pct: 134 saved points, 134 served with their value, 0 of the newest gone, 0 newer: cmp PASS
delete 192.168.120.173: 401 without the login, 404 for nope and nas01, 202 Accepted scheduled for first_floor; done: erased 2, failed 0, finished 1797313436; keys of first_floor d3 1, ds 0, dm 0, m3 1 before and d3 0, ds 0, dm 0, m3 0 after; 409 Delete in progress on both history routes during the delete; 4 answers of first_floor with no point at or before 1797310800, its newest saved point; 6 other series as saved in /root/v7723/delete-173-2026-12-15-before-2; uptime 61 s, at 2026-12-15T05:44:09Z, firmware ee34ed1da235
delete PASS: first_floor on 192.168.120.173, 2 keys

bash /root/v7723/v7.7.2.3-checks.sh dev 192.168.120.189 before
dev 192.168.120.189 before: version v7.7.2.3, uptime 20517 s, free_heap 41244 B, min_free_heap 20984 B; migration done; 8 series of the persistent devices with 27116 points and /api/storage-stats saved in /root/v7723/dev-192.168.120.189-2026-12-15-before-2; used_entries 9607, the second round (amendment 1; its first round ran the firmware c7dcc9455545, kept in /root/v7723/round1-c7dcc9455545), at 2026-12-15T05:44:33Z
dev PASS: 192.168.120.189 before

bash /root/v7723/v7.7.2.3-checks.sh dev 192.168.120.189 after
office/temp: 4442 saved points, 4440 served with their value, 2 of the newest gone, 0 newer: cmp PASS
office/hum: 4442 saved points, 4440 served with their value, 2 of the newest gone, 0 newer: cmp PASS
first_floor/temp: 4442 saved points, 4440 served with their value, 2 of the newest gone, 0 newer: cmp PASS
first_floor/hum: 4442 saved points, 4440 served with their value, 2 of the newest gone, 0 newer: cmp PASS
outside/temp: 4442 saved points, 4440 served with their value, 2 of the newest gone, 1 newer: cmp PASS
outside/hum: 4442 saved points, 4440 served with their value, 2 of the newest gone, 1 newer: cmp PASS
wan_ping/ping_ms: 232 saved points, 230 served with their value, 2 of the newest gone, 1 newer: cmp PASS
wan_ping/success_pct: 232 saved points, 230 served with their value, 2 of the newest gone, 1 newer: cmp PASS
kept line of dev 192.168.120.189 after: see above
dev PASS: 192.168.120.189 after

bash /root/v7723/v7.7.2.3-checks.sh stream 192.168.120.189
stream 192.168.120.189: the event stream stayed open (18434 B) through 6 new connections beside 3 idle ones, which closed 2 of them at the cap of 4; no restart, at 2026-12-15T05:45:53Z, firmware ee34ed1da235
stream PASS: 192.168.120.189

bash /root/v7723/v7.7.2.3-checks.sh stress 192.168.120.189
  watermark=11324  free_heap=41516  min_free_heap=24208
  watermark=11324  free_heap=41500  min_free_heap=24208
  watermark=11324  free_heap=41348  min_free_heap=22564
  watermark=11324  free_heap=41712  min_free_heap=21664
  watermark=11324  free_heap=41712  min_free_heap=21664
  Minimum under stress: 11324 bytes
  Failed waves:         0
  PASS - minimum watermark 11324 >= 10000 bytes
stress 192.168.120.189: scripts/stress-test-httpd-stack.sh --concurrent=8 exit 0, minimum watermark 11324 B, at least 10,000 B; 0 requests failed at the cap of 4 sockets; uptime 69 s before and 220 s after, no restart; free_heap 41712 B, min_free_heap 21664 B, at 2026-12-15T05:48:25Z, firmware ee34ed1da235
stress PASS: 192.168.120.189 min watermark 11324 B

bash /root/v7723/v7.7.2.3-checks.sh proxy
proxy PASS: .191, on v7.7.2.1, serves 90 points of .189's office/temp, from 23.8 h to 0.1 h before the read, at 2026-12-15T05:48:28Z, firmware ee34ed1da235
```

The first Amendment 1 Checkpoint D run rejected the capitalized word “Stress” in the last-verified line. The check expects lowercase “stress”. I reported the failure in PR comment 7725223480 and corrected the line before retrying.

screen of r12-amend1-d-recovery.md: PASS

The retry stopped at §6.4 because Checkpoint D looked for the operator's live-view observation after the last copy of the round-2 .189 kept line. The observation followed the first copy, and the detailed output repeated the line later. The stop is recorded in PR comment 7725234503. Planning confirmed a defect in the check. The operator authorized one retry after replacing the later duplicate with a cross-reference. The earlier kept line, the operator's observation and all other kept lines are preserved.

The final firmware push before the Amendment 1 evidence commit was `02f00ff937121a577e315a4e2eee7c6f846adbbb`. The PR body records the evidence push and subsequent gates.
