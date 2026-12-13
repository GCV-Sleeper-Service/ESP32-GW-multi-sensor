# Current Project State

_Last verified: 2026-12-13 — .184, .173 and .189 run v7.7.2.2. Their first migrations took 46 s, 49 s and 75 s, respectively, and each matched all eight persisted series. .191 runs v7.7.2.1 and passed the proxy check._
_Next action: R12. The planning session produces R12's bundle (v7.7.2.3, the per-device delete and the socket cap, MEDIUM) now that R11 is on `main`; R12's PR writes R11's count of sessions into the plan of record (PLAN-045). The operator tested the sandbox of `agy` in the LXC under the second user on 2026-12-11 (PLAN-080). The WROOM .170 is retired on v7.7.1.3 (PLAN-050): no step flashes, tests or polls it, and it leaves the LAN before any Internet route (PLAN-069)._

---

## Version and Phase

- **Current version:** 7.7.2.2
- **Active phase:** Phase 7 implementation underway
- **Last completed phase:** Phase VX (board onboarding + auth refactor, 4 steps, 3 PRs)
- **Next implementation phase:** Phase 7 (per-device persistence engine)
- **ESPHome version:** 2026.4.1 (ESP-IDF 5.5.4, upgraded in Phase VX v7.6.10.0)
- **Method of record:** HowTo-LLM-Assisted-Workflow-v2 v2.3.1 (450c446), bound in PR #234 (PLAN-017).
- **Development paused:** 2026-05-10 to 2026-11-14, for reasons outside the project. The May 2026 Batch 2 prompts (v7.7.1.2 to v7.7.1.4) are not dispatched: they are re-produced under the method of record and audited at their tier first (PLAN-017).

## What Just Shipped (last 3 steps)

| Step | PR | Summary |
|---|---|---|
| v7.7.2.2 | #261 | The v3 store writes one window per device per six hours. Three satellites migrated the old engine and passed history comparisons. .173 passed the rollback rehearsal and .191 passed the proxy check on v7.7.2.1. |
| v7.7.2.1 | #256 | Per-device rings fill RAM at boot with the old engine as fallback. The v2 history endpoint serves retained history and accepts an hours filter. All four boards passed restore and history, and the aggregator proxy passed its 24-hour check. |
| v7.7.1.5 | #251 | Per-board native API and OTA secrets, rotated management login on .173, .189 and .191, and .189 as .191's sole satellite. All three boards passed login, history and OTA password checks |

## What's Next

The order, the scope and the status of every step are in `Docs/plan-of-record.md` (PLAN-024). In short:

1. **R12, then Phase 7 Steps v7.7.3.1 to v7.7.3.3** — R11 is merged: v7.7.2.2, the v3 store and the one-time migration of the old engine (HIGH; PLAN-067, PLAN-087, narrowed by PLAN-089): the v2 rings stay until R12 and R17 (#258); nothing is erased by the clock (#259); .191 stays on v7.7.2.1 until R14 (#260). R12: v7.7.2.3, the per-device delete and the socket cap (MEDIUM), with the tag `v1.0-rc1`; then export and import, and closure. v7.7.3.3 is v1.0 (PLAN-015).
2. **After v1.0** — the ESPHome upgrade spike; v1.1 with the partition layouts and the former optimisation sprint; then Phases 8 and 9.

## Open Issues (by severity)

| Issue | Severity | Description | Target |
|---|---|---|---|
| BUG-084 | High | Non-PSRAM boards crash under 8 concurrent HTTP connections. Safe limit: 4 concurrent. | Phase 7 (socket limit config) |
| #137 | Low | Board-type SVG diagrams for documentation. Cosmetic. | Phase 7+ or standalone |
| A-004 | Medium | C5 WROOM-1U BLE not verified. The external antenna is fitted (operator, 2026-11-05). The re-test needs a BLE-capable build on .180. | Test-board check |
| WROOM heap | Medium | R6's 24-hour minimum was 1,824 B at 139,314 s; before R8 OTA it was 1,316 B at 683,631 s. On v7.7.1.4 it fell to 880 B at 101,194 s in wroom24, below the 1,024 B floor, and the step stopped. A lower minimum alone is not proof of a leak. | **Closed** — .170 went back to v7.7.1.3 and is retired (PLAN-050, PLAN-051); no step flashes, tests or polls it. |
| C6 flash | Medium | C6 SuperMini uses 91.6% of OTA partition on 4MB flash with the native API; v7.7.2.1 builds .184 without it (`"native_api": false`), below the 90 % of the block `image c6`; the image of each step that builds .184 is in its session log (v7.7.2.1, v7.7.2.2). Phase 7 firmware growth may exceed. | Phase 7 planning; the image of each step that builds .184 (PLAN-047, PLAN-051) |

## Recently Resolved

| Issue | Version | Resolution |
|---|---|---|
| #139 / BUG-082 | v7.7.1.1 | Replaced full-CSV-in-RAM history responses with chunked HTTP streaming in `handle_history_()` and `handle_api_v2_history_()`, kept aggregator proxy compatibility by dechunking upstream `/api/v2/history`, hardened the parser for case-insensitive `Transfer-Encoding` handling and truncation drain, and restored NI-002 `HEALTH:` validation coverage on WROOM/C3. |

## Phase 7 Device Validation Snapshot

_Observed on 2026-12-03 on .189, before and after the upload of v7.7.1.4 (PLAN-046); before the upload it ran v7.7.1.3._

| Metric | Before the upload | v7.7.1.4 (c3heap, the higher reading) | Delta |
|---|---|---|---|
| `free_heap` | 39,540 B | 42,100 B | +2,560 B |
| `min_free_heap` | 21,892 B | 33,416 B | +11,524 B |

## Board Fleet and Measurements

_Fleet: nine boards (BOARD-002) and the reserve board .185 (PLAN-077). Identity comes from the operator's board file and esptool output of 2026-11-04; for .185, from the operator's bench list and esptool output of 2026-12-10. `firmware_now` comes from the operator's `fleet` output of 2026-11-11 and readings of 2026-11-14; the date is in each cell._

| device_id | Board | Chip (esptool) | Module | Flash MB | PSRAM MB | USB | IP | Role | board_profile | firmware_now | Antenna | Notes |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| sat-esp32-4m-170 | ESP32 dev board | ESP32-D0WD-V3, rev v3.1 | WROOM-32D (module marking not checked) | 4 | 0 | USB-UART bridge | 192.168.120.170 | retired (PLAN-050) | `esp32-wroom-32d` | v7.7.1.3 (operator fleet 2026-12-05, after rollback) | fitted | formerly at .190; no further firmware update; out of the plan and of .191's polling |
| sat-s3-4m-173 | ESP32-S3 SuperMini | ESP32-S3 (QFN56), rev v0.2 | none (flash and PSRAM in the chip package) | 4 | 2 | native USB-Serial/JTAG | 192.168.120.173 | test | `esp32-s3-supermini-4m` | v7.7.2.2 (2026-12-13) | fitted | operator flashed over USB with the project's partition table before R6; marginal as an aggregator |
| sat-c5-8m-180 | ESP32-C5 dev board | ESP32-C5, rev v1.0 | WROOM-1U | 8 | 8 | USB-UART bridge | 192.168.120.180 | test | `esp32-c5-wroom1u-8m` | v7.6.10.1 (2026-11-11) | external, fitted | BLE not verified (A-004); new secrets when it next gets project firmware (PLAN-054) |
| sat-c5-8m-181 | Seeed XIAO ESP32C5 | ESP32-C5, rev v1.0 | ESP32-C5-WROOM-1 | 8 | 8 | native USB-Serial/JTAG | 192.168.120.181 | not yet on project firmware | none yet | minimum firmware (2026-11-14) | external, fitted | needs a board profile |
| sat-c6-4m-184 | ESP32-C6 SuperMini | ESP32-C6FH4 (QFN32), rev v0.2 | none | 4 | 0 | native USB-Serial/JTAG | 192.168.120.184 | test | `esp32-c6-supermini-4m` | v7.7.2.2 (2026-12-13) | fitted | the build without the native API (v7.7.2.1); new secrets (PLAN-054); a test board of R10 and R11 |
| sat-c6-8m-185 | ESP32-C6 board (model not recorded) | ESP32-C6 (QFN40), rev v0.2 | not recorded (8 MB flash detected by esptool) | 8 | 0 (esptool lists none) | not recorded | 192.168.120.185 | reserve: takes .184's place if .184 lacks the flash (PLAN-077) | none yet | minimum firmware (2026-12-10) | not recorded | needs a board profile, and new secrets when it gets project firmware (PLAN-054) |
| esp32-c3-multi | ESP32-C3 SuperMini | ESP32-C3 (QFN32), rev v0.4 | none | 4 | 0 | native USB-Serial/JTAG | 192.168.120.189 | production satellite | `esp32-c3-supermini` | v7.7.2.2 (2026-12-13) | fitted | renamed sat-c3-4m-176 at .176 after v1.0 |
| agg-s3-16m-1 | ESP32-S3-DevKitC-1 N16R8 | ESP32-S3 (QFN56), rev v0.2 | N16R8 | 16 | 8 | USB-UART bridge | 192.168.120.191 | production aggregator | `esp32-s3-devkitc1-n16r8` | v7.7.2.1 (2026-12-11) | fitted | renamed agg-s3-16m-191 after v1.0 |
| agg-s3-16m-192 | ESP32-S3-DevKitC-1 N16R8 | ESP32-S3 (QFN56), rev v0.2 | N16R8 | 16 | 8 | USB-UART bridge | 192.168.120.192 | test aggregator | `esp32-s3-devkitc1-n16r8` | minimum firmware (2026-11-14) | fitted | its web page has an OTA upload form and no login |
| agg-c5-8m-194 | Seeed XIAO ESP32C5 | ESP32-C5, rev v1.0 | ESP32-C5-WROOM-1 | 8 | 8 | native USB-Serial/JTAG | 192.168.120.194 | not yet on project firmware | none yet | minimum firmware (2026-11-14) | external, fitted | needs a board profile |

_Minimum firmware is a plain ESPHome build without the project firmware. Such a board does not answer `/api/status`. The private columns (MAC, hub port, tty) are in the git-ignored `config/fleet.local.csv` on the build host._

### Measurements (2026-05-05)

_Source: `Docs/board-measurement-log-v7.6.10.md` (2026-05-05)_

| Board | IP | Chip | PSRAM | free_heap (boot) | min_free_heap | httpd_wm | Role |
|---|---|---|---|---|---|---|---|
| C3 SuperMini | .189 | ESP32-C3 | None | 58,456 | 47,616 | 12,924 | Satellite (production) |
| WROOM-32D | .170 | ESP32 | None | 38,760 | 15,936 | 13,188 | Satellite (production) |
| S3 DevKitC N16R8 | .191 | ESP32-S3 | 8 MB | 53,432 | 8,398,704 | 10,036 | Aggregator (production) |
| S3 SuperMini | .173 | ESP32-S3 | 2 MB | 123,156 | 2,209,636 | 12,512 | Test (marginal aggregator) |
| C6 SuperMini | .184 | ESP32-C6 | None | 150,332 | 152,820 | 12,820 | Test (flash-constrained) |
| C5 WROOM-1U | .180 | ESP32-C5 | 8 MB | 32,908 | 8,420,784 | 12,728 | Test (BLE pending A-004) |

Credentials: `$ESP_USER` / `$ESP_PASS` in the operator's shell; the firmware reads `gateway_mgmt_username` / `gateway_mgmt_password` and, per board, `api_encryption_key_<name>` and `ota_password_<name>` from the git-ignored `firmware/secrets.yaml` (SEC-004); `secrets/secrets-example.yaml` lists the names

## Unimplemented Recommendations

_Items from postmortems or phase closures that have NOT been acted on._

| Source | Recommendation | Status |
|---|---|---|
| PR #246 review A Q3–Q5, endorsed by review B (comments 7089320312 and 7089569051) | Persisted metric positions follow metrics with history buffers, and persistent devices are resolved by full id. The blob contract remains the full fixed-size DeviceSegment; a shorter prefix needs a separate format/retention-budget decision. EventLog export/load entries remain a candidate persisted interface. | Q3 and Q4 **Implemented in v7.7.1.3**; Q5 **Decided**: the full 228-byte `DeviceSegment` in R6, with blob size and EventLog persistence returning in v7.7.1.4 (PLAN-046). |
| PR #246 c3heap stop and operator decision dated 2026-11-23 (comment 7088682835) | Refresh the May 2026 C3 `free_heap` baseline before a later step uses it as a deployment gate. | **Implemented in v7.7.1.3** (PLAN-046): compare the higher post-upload reading with the same board just before upload. Repeat measured 43,316 B versus 42,144 B, a +1,172 B delta; the snapshot above replaces the May baseline, and the session log preserves the initial readings. |
| BUG-075-076 postmortem | Add periodic health-check task logging stack HWM, heap stats, socket usage, NVS stats | **Partially implemented in v7.7.1.0** — heap, stack HWM, NVS stats, and uptime now logged; socket counters remain deferred |
| BUG-075-076 postmortem | Monitor `nvs_get_stats()` for partition pressure | **Implemented in v7.7.1.0** |
| BUG-075-076 postmortem | Monitor socket exhaustion under load via lwIP counters | **Not implemented** |
| BUG-075-076 postmortem | Audit ESPHome component defaults for hardcoded-too-small values | **Not implemented** — proposed as Phase 7 Step -1 |
| Phase V closure | Show `min_free_heap` instead of `free_heap` on dashboard | **Not implemented** — deferred post-v7.6.9.0 |
| v7.6.10.4 session log | 10 prompt recommendations for writing guide | **Not implemented** — pending Phase VY |
| Restart check 2026-11 | Full-length WROOM history export at 60 % NVS fill or more, with peak heap recorded (BUG-082 acceptance evidence) | **Coverage gap** (PLAN-053) — no WROOM board stays in the plan; R17 records the gap. A full-length export completed on 2026-11-11 without a reboot; peak heap and NVS fill were not recorded |
| Restart check 2026-11 | Firmware `.bin` size checkpoint against the OTA slot in every Phase 7 prompt from v7.7.1.3 on (C6 4 MB at 91.6 %) | **Implemented in v7.7.1.3** — CHECKPOINT E and the block `image` measure all three images and enforce the 95 % stop (PLAN-047). |
| Restart check 2026-11 | Test counts disagree across README (402 and 117), `AGENTS.md` (~370; R15 removed the count from it, PLAN-083) and this file (~370+); reconcile all three with `npx playwright test --list` | **Not implemented** — routed to the v7.7.3.3 documentation rewrite |
| Restart check 2026-11 | Make `dashboard/dashboard.h` reproducible: `scripts/generate-header.sh` compresses with `gzip -9 -c`, which stores a file name and a time, so every build changes the file (for example use `gzip -n`) | **Implemented in R5** — `scripts/generate-header.sh` compresses with `gzip -n`; the pipeline wrote the header once (PLAN-031) |
| PR #234 | `scripts/preflight.sh` sends the browser test's report to `/dev/null`, so a failure leaves no evidence | **Implemented in R5** — preflight prints the report when the browser test fails (PLAN-020) |
| Issue #228 §D | Phase-closure prompt refinements | **Deferred** — folded into the v7.7.3.3 closure prompt |
| PR #235 review (Muse) | Literal management login remains in live test scripts and historical records; the housekeeping scrub covers only seven named files | **Implemented in v7.7.1.5** — the three device-test scripts take the login from `$ESP_USER` and `$ESP_PASS`; `scripts/stress-test-httpd-stack.sh` (R5) and `scripts/exporters/system-metrics-exporter.sh`, which reads `METRICS_USER` and `METRICS_PASS` without a default, hold no login; .173, .189 and .191 run new secrets (SEC-004); historical records and git history keep the old values; R9 removed the old login from the four commands of `Docs/board-measurement-protocol-v7.6.10.md` (whose command for the retired .170 goes) and from `prompts/handoff/methodology-audit-findings-for-planning.md`, and the WROOM (.170) column from `prompts/phase7/consolidated-audit-template-phase7.md` |
| PR #235 review (Gemini) | Retire the superseded RV-04 narrative and resolution target in SEC-ADR-001; the restart amendment now states that v7.7.1.1 resolved it | **Implemented in v7.7.1.5** — the RV-04 section and its row of "Resolution Tracking" state the resolution of v7.7.1.1 (SEC-ADR-001, amendment 2026-12) |
| PR #237 inline review (Gemini) | Add temporary-resource cleanup to the scope-gate test fixture and the workflow/body helpers of prompt check files; give malformed run blocks a bounded extraction diagnostic | **Deferred** — next prompt check-file and fixture production (PLAN-031); the supplied R5 files remain byte-identical to their dispatched hashes |
| PR #237 CI | Browser Tests cannot install browsers: Playwright 1.56.0 does not support the runner's `ubuntu26.04-x64` platform | **Implemented in R5c** — the four workflows run on `ubuntu-24.04` (PLAN-034); `browser-tests.yml` also starts when its own file changes |
| PR #237 external review A | Add quoted Basic-auth token pass/fail regression cases, including variable and placeholder exceptions, in normal and baseline lint modes | **Deferred** — next fixture production under PLAN-031, alongside the Gemini fixture follow-ups; the supplied R5 fixtures and check file remain byte-identical |
| PR #237 external review A | Exercise the documentation CI fast path on a clean GitHub runner after the PyYAML fix | **Done after the R5 merge** — in the operator's PR #238 (closed, never merged) `preflight-and-compile` took the fast path and passed in 26 seconds |
| R5 after-merge check | Lint baseline mode sorted the violation keys with `LC_ALL=C` but ran `comm` in the shell's locale; in `en_US.UTF-8` `comm` stopped with "not in sorted order", and one fixture case failed on the build host (12 passed, 1 failed). CI runs in `C.UTF-8` and did not show it. R5c reviews A/B also found a cosmetic check-file diagnostic: CHECKPOINT C correctly expects 16 added lines in the plan of record, but its failure message says 17; correcting that message is deferred to the next check-file production (PLAN-031), preserving the dispatched check file | **Implemented in R5c** — `LC_ALL=C comm -23` (PLAN-034); a fixture run in a non-C locale joins the next fixture production (PLAN-031) |
| R5c planning (CI logs) | The actions `checkout@v4`, `setup-node@v4`, `setup-python@v5`, `cache@v4` and `upload-artifact@v4` target Node.js 20; the runner forces them to Node.js 24 and warns that Node.js 20 is deprecated. `setup-node` also installs Node.js 20 for the jobs. `.github/workflows/external-review.yml` pins `actions/checkout` at v4.4.0, which gives the same warning (run 44861784463) | **Not implemented** — no job fails yet; the operator decides when a CI maintenance step updates them |
| PR #239 review A | Four helper scripts print `esphome run` advice: `scripts/provision.sh`, `scripts/render_sensor_config.py`, `scripts/change_sensor_number.py`, `scripts/patch-esphome-httpd-stack.sh`; `AGENTS.md` allows only `esphome upload` and `esphome compile` | **Not implemented** — the advice is printed, not run; routed to a later script-cleanup step that the operator schedules |
| R5r audit (GPT, finding 9) | The tests of the review runner run in no CI job: `.github/workflows/ci.yml` calls `scripts/preflight.sh`, which does not run `tests/external-review/test_external_review.py` | **Not implemented** — it needs a change of `ci.yml` outside R5r; routed to a later tooling step that the operator schedules |
| R5r planning (lint L11) | Rule L11 of `scripts/lint-prompts.sh` reports a false login literal on a quoted diff line that begins with `-u` and has a colon later in the same word, as a removed YAML key `update_interval` with its colon has; the login check of `scripts/external-review.py` (item 2.1) uses the same rule, so it refuses such a line too | **Not implemented** — a false finding, not a leak; routed to a later tooling step that the operator schedules |
| R5r | Prove the review runner on GitHub: a dry run on PR #239 that posts nothing and writes three turns to the run summary, then one posting run that posts one comment | **Done 2026-11-21** — dry run 44828100924 (`gemini-4-argon`, 2026-11-20) wrote three turns to its summary; posting run 44861784463 (`gemini-4-hydrogen`, 2026-11-21) posted one comment on PR #239; the sign-in used direct federation, with no service account. The last condition of R5r in plan of record section 5, that the next code step uses the runner for review B, is checked at R4 |
| PR #240 inline review and review A M1 | The three inline fixes of the runner (thought parts screened before reuse, the raw PR title screened, every Link header read) and the fix of review A finding M1 (encoded at signs and slashes) have no permanent test: their regression tests ran from a temporary file, because the supplied test file was fixed | **Not implemented** — routed to a later runner-hardening tooling step that the operator schedules |
| PR #240 review A L1, Q1 and Q2 | L1 (LOW): the runner reads the diff and the file list of the PR without pinning them to the two commits that its header prints; reading them through the compare endpoint, pinned to both commits, closes it. Q1: hidden HTML (comments, `<details>`) in the model's answer. Q2: Unicode spaces before a slash. Q1 and Q2 are not verified | **Not implemented** — routed to the runner-hardening step |
| R5r runs (2026-11-21) | The runner sends no check-run data, so review B marks the CI gates UNCLEAR and advises FIX FIRST on every step whose review file has CI gates; a data block with the check runs of the PR head (name, status, conclusion, head commit) fixes it | **Not implemented** — routed to the runner-hardening step; until then the operator's merge checklist covers the CI gates |
| R5r runs (2026-11-21) | A second profile (step 4 of "Add a profile" in `Docs/operator/R5r-review-runner.md`); a comparison of the runner's models on a PR with seeded defects; and, for the operator page, deleting an earlier runner comment before a new run, so that the model does not review its own earlier output | **Not implemented** — routed to the runner-hardening step |
| R5a internal audit (2026-11-21) | `AGENTS.md`, "PR Title and Body — Preservation Rules" item 2, names an "Audit Gate Notice" among the sections of a PR body. No document under `Docs/` defines it. The May 2026 prompt `prompts/handoff/phase7/issue-228-CDE-producer-session-prompt.md` gave a text for the PR of issue #228 §C to §E, which no longer holds, because the Batch 2 prompts are re-produced first (PLAN-017); §8 of the prompts of the restart steps does not ask for it, and R5a does not use it. Rule 7.10 of `prompts/producer-contract.md` asks for it only when a prompt gives its text | **Implemented in R5b** — item 2 names the sections of §8 of the step's prompt and no Audit Gate Notice; contract rule 7.10 no longer names it (PLAN-044) |
| R5a review A (PR #241) | A check in preflight or lint that the four parts of `.gemini/styleguide.md` still equal `AGENTS.md` word for word, as CHECKPOINT A of R5a compared them; today only contract rule 1.4 and PLAN-039 keep the two files in step, by reading (issue #242, comment 7060767358) | **Not implemented** — routed to a later tooling step that the operator schedules |
| R5a.1 process review (2026-11-21) | A `.gemini/config.yaml` with `code_review.pull_request_opened.code_review: false`, so that Gemini reviews only after `/gemini review` and posts nothing when a draft PR opens (Google's page "Customize Gemini Code Assist behavior in GitHub", read 2026-11-21); one test PR must show that `/gemini review` still works. It changes PLAN-039, "No `.gemini/config.yaml`" | **Not implemented** — routed to a later tooling step that the operator schedules (PLAN-043) |
| R5a.1 process review (2026-11-21) | The required check `pr-body-check.yml` also checks what the block `body` of a check file checks (the last `PRE-PR PASS at <commit>` names the head; no ticked criterion says pending; one Round Summary row for each round), so that GitHub enforces the PR body, edits after the merge included | **Not implemented** — routed to a later tooling step that the operator schedules (PLAN-043) |
| R5a.2 production (2026-11-21) | `AGENTS.md`, "PR Description Standards", still says "Use PRs #176-178 as reference for description format"; those PRs have no Round Summary, and process guide §2.2 item 7 no longer names them. Until it changes, §8 of the step's prompt governs the PR body | **Implemented in R5b** — the section says to follow §8 of the step's prompt (PLAN-044) |
| R5b internal audit (2026-11-22) | `AGENTS.md`, "PR Description Standards", keeps its list after "Include:" ("Files modified (source files, not generated)", "Known limitations or deferred items"), which differs from §8 of the step prompts; §8 governs the PR body | **Implemented in v7.7.1.4** — the supplied AGENTS.md names the required sections and closing line. |
| Operator decision 2026-11-24 (PLAN-047) | C6 test board .184: its 4 MB build was at 91.6 % of the OTA slot on 2026-05-05, above the trigger of 90 % that applies to every board. First measure a build without the native `api:` for this board alone; if it stays above 90 %, retire the board and use one with 8 MB of flash | **Implemented in v7.7.2.1** — .184 builds without the native API (`"native_api": false` in its gateway config); the image is in the session log of v7.7.2.1. |
| PR #247 inline Copilot C1 | Distinguish a failed `nvs_get_stats()` from actual low free space in the per-device writer's result and counters | **Implemented in v7.7.1.4** — edit N4 reports a failed call as error; actual low space remains nvs_low. |
| PR #247 review A F1 | Base the v7.7.1.4 WROOM RAM budget on the measured v7.7.1.2 low of 1,288 B by 127,785 s (35.5 h), against the 2,252 B historical low in the supplied planning texts. Allow for the estimated 1.0–1.5 KB retained NVS key RAM when rings fill. | **Decided in v7.7.1.4** — PLAN-049 keeps 24 slots without PSRAM and the 1,024 B floor stop at every reading. 24-hour reading of .170: 880 B at 101194 s, below the floor; the operator rolled .170 back to v7.7.1.3 by OTA and retired it from further firmware updates (amendment 1). |
| PR #247 review A Q1–Q2 | In the v7.7.1.4 budget, distinguish NVS free entries (including reserved entries) from allocatable entries; installed ESP-IDF 5.5.4 subtracts one 126-entry page for `available_entries`. Include transient `/api/storage-stats` response-string capacity alongside retained per-key RAM. | **Decided in v7.7.1.4** — the budget counts pages; the guard stays at 252 free entries, or 126 allocatable. The dashboard poll grows by about 35 B; ?restore=1 adds about 250 B per device, requested only by the restore block once after uploads of .173, .189 and .191, and never of .170 (operator, 2026-11-28). |
| PR #247 reviews A/C restore contract | Define meta-first full-device-id validation; header validation and epoch ordering; treatment of segment writes newer than durable meta; deduplication and epoch-zero rejection; compact buffered-metric row mapping; layout changes with the same metric count; and stale segment/key cleanup budgeting. Test interrupted segment/meta updates, full-ring overwrite, shared-handle commits, overlap, missed cycles, and an unbuffered metric before a buffered metric. | **Implemented in v7.7.1.4** — R1 and H2. v7.7.2.2 stops the ring writer and writes v3 only; the rings stay on flash, and the reader serves them as v7.7.2.1 did, until a device's delete (R12) and their retirement (R17) erase them as whole rings (#258; PLAN-089). |
| PLAN-049 (v7.7.1.4 design) | The defects and limits that the audits of the v7.7.1.4 bundle routed instead of fixing are tracked in issue #248, each with the step that fixes it (operator, 2026-12-04, PLAN-049 (20)). Before v7.7.1.4 runs again on a board that went back to v7.7.1.3, and at the latest in R10: the ownership of a ring that v7.7.1.3 wrote after v7.7.1.4 (third re-audit, H1 and H2). In R10, before the new engine is primary: the boot comparison shows that the compared ring points are in RAM, not that the copies are equal (H3); after a clock that went back the two engines keep different points of the repeated times, so a later run of the block `restore`, or the first after a repeat upload of v7.7.1.4, can stop a healthy board; in a ring of v7.7.1.3, a write cut at the cursor after a clock that went back, and the next write after a clock that ran ahead; a fresh ring can take a stale slot 0 of its own layout mark; the mark has 16 bits; a corrupt interior epoch that NVS's CRC did not catch; `persist_v2` can show a new count and cursor for a cycle that saved no meta; the boot restore feeds no watchdog; `/api/storage-stats` can erase an uninitialised partition through `ensure_history_nvs_ready_()` on the HTTP task; a far-future clock holds the last persisted epoch ahead; a device held by a failed read at boot stays held for the whole boot; stronger assertions in H2. In R10 or R11: the stale keys of a shrunk ring (no board shrinks in v7.7.1.4). | **Implemented in v7.7.2.1 and v7.7.2.2** — R10 fixed B1 in part, B8, B10 and B12 to B15 (PLAN-068). v7.7.2.2 closes, on the v3 side, B6, B11 and the v3 parts of B7 and B9: the v3 store has no ring, no cursor and no mark of the last persisted epoch; its layout mark has 32 bits; a point outside its window, or more than a day ahead of a valid clock, is not valid; the boot restore reads at most 5 blobs a device. The rings stay (PLAN-089): A1, the rest of B1, B2 to B5, C1 and the ring parts of B7 and B9 move to #258 (R12 and R17); issue #248 stays open for them |
| Operator decision 2026-12-05 (.170) | The WROOM .170 (no PSRAM) stopped R8's 24-hour reading on v7.7.1.4 with `min_free_heap` 880 B at 101,194 s, below the floor of 1,024 B. The operator decided that .170 is unsuitable for further development: it went back to v7.7.1.3 by OTA and gets no further firmware update | **Decided** (PLAN-050) — .170 stays on v7.7.1.3 and leaves firmware updates, the plan, .191's polling and every check; v7.7.1.5 removed it from .191's satellites |
| PR #249 review A Q2 | Define how the new engine serves retained NVS history beyond the newest 24-slot RAM restore window, while preserving the history API/export contract. R10 currently names engine switchover without specifying this reader. | **Implemented in v7.7.2.1** — `/api/v2/history` streams the whole retained history, with no duplicate, and takes `?hours=N` (#248 B15). From v7.7.2.2 both history routes, `/api/v2/history` and the export `/history/<id>/<type>`, read the v3 store through one reader, and the CSV import answers 409 until R14 (PLAN-087). |
| PR #249 review C Q1 | Verify the precondition for dev_buffer_newest_(): it returns the last logical epoch, not the maximum of a pre-populated out-of-order filled buffer. Decide maximum-epoch seeding or an enforced empty/ordered-buffer precondition before reuse. | **Implemented in v7.7.2.1** — `dev_buffer_newest_()` returns the newest point at any position, tested by H3 (#248 B14). |
| Process review after R8 (operator, 2026-12-08) | Try Gemini 4 Hydrogen as a coding agent: replay a completed public step on a machine that is not the build host, and compare its diff and its usage with Codex's PR | **Deferred** — revisit at R17; the Antigravity extension is disabled on the build host |
| SEC-ADR-001 amendment 2026-12 (v7.7.1.5) | ESPHome's OTA page now recommends encryption in place of a password, from ESPHome 2026.9.0 on; ESPHome 2026.4.1, pinned through v1.0 (PLAN-016), offers only the password | **Deferred** — the upgrade spike U1 |
| R18a review C Q1 | Move live device-test authentication out of curl command arguments to reduce local exposure during process startup | **Deferred** — script hardening. R18a updates the login source and preserves the existing curl call sites. |
| R18a lessons (R8r record, §5) | For the next bundles: the operator page and the agent check test the login loader by its SHA-256; the operator page gives the one-line requests of reviews A and C, as for B; a whole-file checkpoint names a changed final newline; the session log records each `screen` run before a push or a post | **Implemented in v7.7.2.1** — R10's operator page checks the loader by its SHA-256 (R10 has no agent check) and gives the one-line requests of reviews A and C; the checks of the plan of record and of `AGENTS.md` name a changed end of the file; the session log records each `screen` run |
| PR #252 reviews (check file) | The check file's screens: the secret values come only from YAML names with `password` or `key` (Copilot); `reviewb` reads `origin/main` without a fetch (Gemini); `screen <file>` runs no key or at-mention screen (review B NF-6); a stale message of R18a (NF-8) | **Implemented in v7.7.2.1** — the screens take every value of the secrets file but the two names; `reviewb` fetches first; `screen <file>` runs the key and at-mention screens; the message of `reviewb` names no removed literal |
| PR #252 review C, questions 1 to 4 | LOW has no session budget; who counts a reconciliation writer; amend targets of new rows; a fresh budget after a split | **Open** — R17's reality check (PLAN-062) |
| R18a inline Copilot 4847751770 | Reorder the allowed punctuation in the management password placeholder in `secrets/secrets-example.yaml` so the final hyphen cannot be mistaken for part of the closing delimiter | **Implemented in R9** — the placeholder names the characters in words |
| R10 internal audit round 2, F11 | `handle_history_()` opens the history partition through `open_history_nvs_()`, which runs `ensure_history_nvs_ready_()`: on the HTTP task it can initialize, or erase, the partition (`firmware/core/nvs-persistence.h`); #248 B10 names `/api/storage-stats` only | **Implemented in v7.7.2.2** — `handle_history_()` reads through `dev_stream_history_()`, which opens its own read-only handle and never initializes or erases the partition (PLAN-087). The import handlers still open through `open_history_nvs_()`: `POST /api/import/begin` answers 409 until R14, which changes them with the import |
| PR #256 Amendment 1 | In multi-role bundle rehearsals, verify that the kept image evidence survives restoring the CI-safe checkout after building each role. | **Open** — next multi-role firmware bundle rehearsal. Amendment 1 corrected R10's aggregator fingerprint. |
| PR #256 review A Q1–Q2 | The old writer can persist ring-derived RAM after an R10 boot. Verify R11 against a fresh pre-upload export, which reflects that provenance. R10's v2 reader uses the old engine only before the per-metric ring cut, so gaps inside the ring span can be present in the v2 response while the old export still holds those points. | **Implemented in v7.7.2.2** — the device checks compare each board's history after the migration with an export taken right before its upload. The migration converts the old engine only; the reader serves a ring point at a time that v3 lacks; at a time that both hold, the old engine's point wins (issue #254; PLAN-087, PLAN-089). |
| PR #256 review C F1 and Q1 | A far-future ring point can advance the v2 reader's epoch filter and suppress the following tail, including RAM. Consider the reader effect alongside #248 B7 and B11 when deciding how to handle invalid or future epochs. | **Implemented in v7.7.2.2** — a point before 2024, outside its window, or more than a day ahead of a valid clock is not written, not migrated and not served, so it hides no later point (#248 B7 and B11; PLAN-087). |
| PR #256 review A L1–L3 | Update the old import snapshot-size comment, explain the storage-stats yield cadence, and document the public v2 route and positional restore counters at their definitions. | **Deferred to the next firmware change touching those comments** — R14 for the HTTP handler, and the next restore edit for the counters. R10 retains the fingerprint covered by the deployed device evidence. |
| PR #256 review B | The agy session could read the staged diff but could not fetch live GitHub evidence. Evaluate staging snapshots of the PR metadata, body, check runs and discussion for the reviewed head along with the diff. | **Implemented in R15** — the transport script stages `review-github.md` beside the diff: the PR's title, body, discussion and the check runs of the head, from the data that the block `reviewb` has just screened (PLAN-086). R15's review B is the trial; R11 uses it for reviews A and B. |
| R15 planning (2026-12-11) | `README.md`, "Firmware Core Modules", lists 8 fragments with old line counts; `main` has 9 (`health-check.h` since v7.7.1.0). `Docs/architecture-overview.md` now holds the list (PLAN-083) | **Not implemented** — a README update that the operator schedules; R18's README PR can take it |
| R15 inline Copilot (4891827598), high | CHECKPOINT B `final` of R15's check file accepts a line that records a `screen` run and does not check where the line came from | **Open** — R17's reality check (PLAN-062): stronger evidence of a `screen` run |
| R15 inline Gemini (4891798405 and 4891798444), medium | Python diagnostics of a check file end with the default exit status; the callers find the missing `OK` or the explicit `ERROR` and stop the block | **Open** — R17's reality check (PLAN-062): explicit non-zero exits, with the shell handling that goes with them |
| R15 review C (7631021282), low | Plan of record §7: the summary of review A omits the GPT fallback of PLAN-026 for a step that Claude Code codes; process guide §2.4 keeps the exception | **Open** — R17's reality check (PLAN-062), with the review C finding of PR #255 |
| R15 review B (7632215830), low | "Architecture Quick Reference" counted 12 core modules; `dashboard/core/` holds 11 JavaScript modules and `base.css`, as `Docs/architecture-overview.md` says | **Implemented in the PR of v7.7.2.2** — the line names 11 JavaScript modules and `base.css` |
| R15 review B (7632215830), the staged GitHub data | `review-github.md` held no list of the pull request's commits, and its check-run snapshot showed a check that was still running | **Implemented in R11** — the staged file lists the commits of the pull request and names the check runs that were not complete when the build host read them (PLAN-086) |
| Operator decision 2026-12-12 (PLAN-087) | The dashboard's settings panel reads `history.valid_segments`, `history.capacity_segments` and `history.retention_days` of `/api/storage-stats`, the old engine's numbers: after the migration it shows "0 / 1080" segments and "45 days" | **Routed to R12** — v7.7.2.3 shows the v3 store's values; v7.7.2.2 does not change the dashboard |
| R11 planning (review of the reference code, 2026-12-11) | Keys that nothing erases: the `d3_`, `m3_` and `ds_` keys of a device that left a board's manifest, and `seg_` keys without `hist_meta`. No firmware up to v7.7.2.1 leaves such keys on the four boards | **Routed to R12** — the per-device delete |
| PR #261 inline Copilot | An hourly migration retry after a failed run can acquire the v3 lock between acceptance of a delete and the delete task. In that order the handler acknowledges the delete and the task skips it. | **Open, operator disposition** — coordinate delete acceptance with migration admission. The supplied D2 code and the fixed delete edit need an authorized firmware revision. |
| PR #261 inline Codex | The v3 history reader's clock-relative lower bound can hide retained windows after a forward jump of about 1,024 days or an equally long outage. Both endpoints can complete without those points. | **Open, operator disposition** — bound the scan by persisted windows and apply the requested time and future-point filters. Related clock behavior is tracked in #259. The supplied N2 needs an authorized firmware revision. |

## Stale Documents Requiring Update Before Use

| Document | Written | Issue |
|---|---|---|
| `Docs/v7.7-v7.8-persistence-architecture.md` | 2026-03-19 | §5 and §6 now carry v7.7.1.2 implementation notes matching the code: explicit reserved fields, 33-byte device id, compiler-measured layouts and a three-hex-digit slot suffix. The historical examples remain; the code wins where they differ. Memory budget (§15) still needs measured values during later Phase 7 prompt production. Its rules that keep the old keys for rollback (R8; §13, "DO NOT delete old seg_* or hist_meta keys") are superseded: v7.7.2.2 converts and erases them, and the rollback is export, then import (PLAN-067). Its storage layouts are history from v7.7.2.2 on, the old engine's segments at once and the per-device rings of §5 to §7 when R17 retires them (#258): the store is v3, one blob for each device and 6 hours (`prompts/handoff/phase7/phase7-batch3-assumption-audit.md` §7; `prompts/handoff/phase7/session-handoff-v7.7.2.2.md`). |
| `Docs/phase-7-review-and-rewrite.md` | 2026-05-07 | Its section "Partition Table Changes" plans the USB reflash for v7.7.1.4. The partition change moves to v1.1 as its own step (PLAN-015). Its "Keep old engine read-only" for v7.7.2.1 and "old keys preserved for rollback" are superseded by PLAN-068 and PLAN-067. Its "v7.7.2.2 — v7→v8 Migration" is superseded by the v3 store and its migration (PLAN-067, PLAN-087). |
| `Docs/phase-E-captive-portal-plan.md` | 2026-05-07 | Phase E is deferred until after Phase 9, and step E-b waits for the Zigbee spike (PLAN-014). Re-check the plan against the current ESPHome release before use. |
| `Docs/board-measurement-protocol-v7.6.10.md` | 2026-05-05 | Its board table and baselines are of v7.6.10 (operator, 2026-12-10); R9 removed its old login and its commands for .170. A step measures from its own prompt and check file, not from this protocol, until it is rewritten or moved to `Docs/archive/`. |
| `Docs/phase-9-cloud-upload-plan.md` | 2026-05-07 | The primary upload target is now the Azure tier-2 ingest endpoint, not InfluxDB Cloud (PLAN-013). Rewrite at Phase 9 start. |
| `prompts/handoff/phase7-batch-production-prompt.md` (version 1), `prompts/handoff/phase7-batch-production-prompt-update.md` (version 2.0), and the banner of `prompts/handoff/phase7-prompt-production-instructions.md`, which names version 2.0 as current | 2026-05 | **Superseded** by `prompts/producer-contract.md` and `prompts/handoff/phase7-batch-production-prompt-v3.md` (PLAN-038). History only. |
| `prompts/handoff/phase7/phase7-batch3-assumption-audit.md` | 2026-12-09 | §1, rows 1 and 2 (the rings of .189 and .191; the devices that .191 persists) still say "Not verified" and "Not known", while §0 of the same file holds the operator's readings of 2026-12-09 that answer both (PR #253, review B NF-2). From v7.7.2.2 on the old engine's keys are gone, and the rings stay read-only until R17 (#258): §0 to §2 are history. §7 is the design of v7.7.2.2; PLAN-087 fills it in. |


_Documents that are history only are in `Docs/archive/`. `Docs/archive/README.md` lists what moved there on 2026-11-16 and on 2026-11-21 (PLAN-025, PLAN-038)._

## Architecture Quick Reference

- **Firmware:** 9 C++ fragments in `firmware/core/`, assembled by `scripts/assemble-sensor-history.sh` → `dashboard/sensor_history_multi.h` (generated, never edit directly)
- **Dashboard:** 11 core JavaScript modules and `base.css` in `dashboard/core/`, 9 component directories in `dashboard/components/`, built by `scripts/bundle-dashboard.sh` → `dashboard/dashboard.js` and `dashboard/dashboard.html` (generated, never edit directly)
- **Pipeline:** `provision.sh <role>` → `assemble-sensor-history.sh` → `render_sensor_config.py` → `bundle-dashboard.sh` → `build-dashboard.sh` → `minify-dashboard.sh` → `generate-header.sh` → `esphome compile` → `esphome upload`
- **Auth:** Application-level via `dashboard/core/auth.js` with `authFetch()` wrapper. Management endpoints require Basic Auth. `/api/status` is public.
- **Tests:** ~370+ Playwright tests across 12 spec files, 4 fixture sets (3sensor, mixed, system, aggregator)
- **Httpd stack:** Uniform 16 KB via local component override in `firmware/local_components/web_server_idf/`. Must re-apply after ESPHome upgrades via `scripts/patch-esphome-httpd-stack.sh`.


## Planning Documents

| Document | Purpose |
|---|---|
| `Docs/plan-of-record.md` | Plan of record: the ladder of steps to v1.0, the scope and done-when of each step, open findings and risks (PLAN-024) |
| `Docs/planner-start-here.md` | Entry page for planning and prompt-producing sessions (PLAN-030) |
| `prompts/producer-contract.md` | Producer contract: the binding rules of a prompt bundle (PLAN-038) |
| `Docs/phase-7-review-and-rewrite.md` | Rewritten Phase 7 plan (supersedes `Docs/archive/planning-2026-05/v7.7-implementation-plan.md`) |
| `Docs/phase-E-captive-portal-plan.md` | Phase E scoping — WiFi provisioning, sensor discovery |
| `Docs/phase-8-notifications-plan.md` | Phase 8 scoping — Telegram, ntfy.sh, threshold alerts |
| `Docs/phase-9-cloud-upload-plan.md` | Phase 9 scoping — InfluxDB, MQTT, store-and-forward |
| `Docs/phase-10-dashboard-ui-plan.md` | Phase 10 scoping — responsive UI, i18n |
| `Docs/board-selection-guide-expansion.md` | Board capability matrix with Phase 7 retention numbers |


## KPI Baselines (for tracking)

| Metric | Phase Y | Phase V | Phase VX |
|---|---|---|---|
| Steps in phase | 9 | 10 (5 planned + 5 mitigation) | 4 |
| Fix cycles per step (avg) | 0.3 | 0.5 | 1.0 |
| Wall-clock per step (est.) | ~2h | ~2.5h | ~3h |
| New bugs discovered | 3 | 5 | 2 |
| New critical rules added | 12 | 8 | 4 |
| Verification : production sessions | not recorded | not recorded | not recorded |

---

_This file is updated as a mandatory in-PR deliverable for every step that changes shipped state (per Docs/development-process-guide.md §2.5)._
_If the "Last verified" date is more than 1 step old, run verification checks before trusting values._
