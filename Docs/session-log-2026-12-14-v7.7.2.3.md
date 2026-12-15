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
