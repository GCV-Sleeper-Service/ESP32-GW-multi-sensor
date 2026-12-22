# Record — R16b: manifest validators and script fixes (2026-12-21)

_The record of step R16b (row 19a of `Docs/plan-of-record.md`; PLAN-121 to PLAN-123; #300, #301, #270, the script part of #271, the decision row of #318). Sections 1 to 5 are a supplied text that planning session 47 wrote on 2026-12-21; the coding agent writes sections 6 to 10._

## §1 Why

The independent audit of `main` `8826d63` found two script defects that R17's check file depends on: the manifest validators of `scripts/sensor_manifest_lib.py` accept manifests that the generator turns into wrong firmware (#300), and `compare` and `import` of `scripts/history_backup.py` end PASS when `--device` matches no series (#301). PLAN-121 put both, with #270 (`scripts/change_sensor_number.py` cannot run) and the script part of #271, into one script-only step before R17, with no firmware, no flash and no version change.

A BLE sensor's place in the generated YAML is its place in the list of BLE sensors (`render_yaml_file()` of `scripts/render_sensor_config.py`), and its slot in the firmware's `devices[]` array is its place in the manifest (`render_entity_block()`); `build_segment_snapshot` of `firmware/core/nvs-persistence.h` reads the first `NUM_SENSORS` slots as the BLE sensors. Both agree only when every BLE sensor comes first, so the validator requires that order (PLAN-122, A3). The ping adapter probes one target (`PING_DEVICE_INDEX`, the first `icmp_ping` device), so a second ping device is refused; probing more than one is a feature after v1.0 (A5). The texts that the generator writes into C and JavaScript literals, and the satellite fields that the aggregator copies into fixed buffers, get the limits of those literals and buffers (C4, C5, A6).

The step is LOW (PLAN-121): one internal round, no external audit. Its reviews are the inline round, review A in the `agy` CLI, review C in Muse Spark, review B in the `agy` CLI and the one Codex request.

## §2 What changes, item by item

| Item | What | Where |
|---|---|---|
| (a) | The rules of #300 in `canonicalize_sensors()` and `validate_aggregator_config()`, with fixed messages, and `save_manifest()` | `scripts/sensor_manifest_lib.py` |
| (b) | Three FAIL lines of #301 in `compare` and `import` | `scripts/history_backup.py` |
| (c) | #270: the import, a device without a MAC, a new BLE sensor after the last BLE sensor | `scripts/change_sensor_number.py` |
| (d) | #271, its script part: the hints name `esphome compile` and `timeout 300 esphome upload`; the stale comment goes | `scripts/provision.sh`, `scripts/render_sensor_config.py`, `scripts/bump-version.sh` |
| (e) | The supplied tests (copied by the block `copy`, run by the block `tests` and, in CI, by the new check `script_tests` of `scripts/preflight.sh`) | `tests/scripts/`, `scripts/preflight.sh` |
| (f) | The decisions: R16b's design (PLAN-122) and the producer KPIs with the lean retrospective (PLAN-123, #318) | `Docs/decisions/decision-log.md` |
| (g) | "You are here", row 19's count `planning 3, operator 2`, row 19a, block R16b, one message of the diagram of section 7 (a `;` that GitHub cannot render) and a new line of section 9; the state, the issues and .189's watched row; the estimate and the retrospective in "How a step is produced" | `Docs/plan-of-record.md`, `CURRENT-STATE.md`, `Docs/planner-start-here.md` |
| (h) | This record, the review file, the operator page, the prompt and the check file | `prompts/handoff/phase7/`, `Docs/operator/R16b-script-fixes.md` |

No firmware, workflow or generated file changes; no board is read or flashed. There is no changelog entry (no version), no session log (not a firmware step, contract rule 7.8), no session handoff and no tag.

## §3 The checks of this PR

- The block `tests`: the supplied test files equal their supplied texts, and `python3 -m unittest discover -s tests/scripts -p 'test_*.py' -v` runs 97 tests and passes; from this PR on, CI runs them through `scripts/preflight.sh` (PLAN-122).
- The block `ci`: every job that this PR starts in GitHub Actions, run on the committed head with the commands of its workflow, before the first push (8 jobs).
- The blocks `copy` and `docs`, CHECKPOINT D and the PRE-PR gate, as the prompt says.
- The blocks `codexask` and `codex`: the one Codex request after the assessment of review B, and the Codex review of the head (PLAN-078).

## §4 R16's close

R16 (PR #319, `c4c1502`, tag `v7.7.3.2`), actual: planning 3, operator 2. After its merge the operator watched .191 and .189 (PLAN-120): in the readings of the day neither had restarted, and .189's `min_free_heap` read 6,660 B on 2026-12-21 at an uptime of 89,553 s (8,088 B before R16), the reading that `CURRENT-STATE.md` now holds: the minimum that R16's stress test set in the same boot at an uptime of 248 s (`Docs/session-log-2026-12-20-v7.7.3.2.md`); it did not fall overnight.

## §5 What runs here for the first time

1. The script tests of `tests/scripts/` as a gate of the check file and, through `scripts/preflight.sh`, of CI.
2. A CI-parity gate before the first push (the block `ci`), and the coding agent's retrospective comment as the prompt's last item (PLAN-123).

## §6 The kept evidence lines

_The agent pastes here each line that a block kept, verbatim, one per paragraph, in this order: `tests` and `ci`. CHECKPOINT D compares them with the kept files._

`tests PASS: Ran 97 tests, OK; the supplied test files equal their supplied texts; the generated files are main's`

`ci PASS: CI-PARITY PASS 8 of 8 at e2655869b98b44f7b882e25eeb28a77f169c4c71`

## §7 Review findings by severity

| Round | Reviewers | Head reviewed | Findings by severity | Disposition |
|---|---|---|---|---|
| Inline | Copilot, Gemini | `7522df5` | 3 medium comments: satellite normalization and two name-length comments. Automatic Codex: no findings | Normalized satellite ID and URL, shared the name-length constant. The existing CLI guard already prevented the reported loop. Copilot review incomplete |
| Review A | Claude Opus 5.5 in the agy CLI (planned), Claude Opus 5.6 in Claude Code (posted backup) | `27063f3` | 1 medium, 2 low | Fixed normalized ID length and record classification. Routed regression coverage to #322 |
| Review C | Muse Spark | `27063f3` | 1 medium, 4 low | Fixed path spelling, malformed input diagnostics and record classification. Operator routed renderer findings to #322 |
| Review B | Gemini 4 Neon in the agy CLI | `374c3f3` | 1 low: malformed board measurement entries | Fixed manifest validation for the measurement lists consumed by history import and export |
| Codex | Codex, asked through the block codexask | `dd7c61ed7f10f837cdce9f153b97fd59422d867a` | P0 0, P1 0, P2 0, P3 0 | No findings to address |

_The agent adds each screen line under the table, then the line `The Codex review after review B:` and, on a line of its own below it, the line `codex PASS: ...` as the block `codex` printed it._

screen of r16b-ci-checkpoint-321.md: PASS

screen of r16b-ci-runner-recovery-321.md: PASS

screen PASS at 0c3c1892b7d1574d3f43e8724c763a5ddeee1492

screen PASS at 7522df56f77090d524888579acee5f5126468790

screen of r16b-pr-321-body.md: PASS

screen of r16b-gemini-review-321.md: PASS

screen PASS at 13e0bb4b0e87f3f2d46931bed5bfac34b4ba10a7

screen PASS at 27063f3dee0b3db1b37be8034e2d666fc017a59c

screen of r16b-pr-321-body.md: PASS (inline round update)

screen of r16b-inline-assessment-321.md: PASS

screen PASS at 631a5bb42e0af9ff3e1bc554b7300a69aa6406a6

screen PASS at 374c3f3be08d6434a04bcc6ae54284e34e00d383

screen of r16b-pr-321-body.md: PASS (reviews A and C update)

screen of r16b-ac-assessment-321.md: PASS

screen PASS at e2655869b98b44f7b882e25eeb28a77f169c4c71

screen PASS at 27fda5a75567c14f04463a32c5a377c8149d83d9 (local commit before the operator's routing update)

screen PASS at dd7c61ed7f10f837cdce9f153b97fd59422d867a

screen of r16b-pr-321-body.md: PASS (review B update)

screen of r16b-b-assessment-321.md: PASS

The Codex review after review B:

`codex PASS: Codex reviewed dd7c61ed7f10f837cdce9f153b97fd59422d867a after the request; findings P0 0, P1 0, P2 0, P3 0`

## §8 Agent autonomous decisions

_Each decision that the agent took without the operator, classified helpful, harmful or neutral (process guide §2.5 item 4 (b)), or `none`._

- Harmful: I transcribed the first step 0 checksum command and dropped two characters from the review file digest. I reran step 0 directly from the verified setup file when the operator supplied the extraction command. The archive and all nine files then returned OK.
- Helpful: The sensor tool checks the proposed name and export prefix before the MAC prompt so a name error can be corrected at the name prompt. It shares the manifest library's character rule.

## §9 Process metrics

| Metric | Value |
|---|---|
| Producer sessions for this step's prompt (n of N); internal rounds; external rounds (m of M); auditor sessions (PLAN-061) | 1 (planning session 47, which wrote this bundle; LOW has no session budget, PLAN-057); 1 (LOW, contract rule 5.4); 0 of 0 (LOW: no external audit, contract rule 5.3, PLAN-122); 0 |
| Producer KPIs: tokens, hours, context compactions, plan usage (PLAN-123) | Planning session 47, Claude Code cloud session, model `claude-opus-5-5`, to 20:22 UTC on 2026-12-21: main loop 122,648 output, 441,106 new input, 30,853,753 cache-read tokens, 11.2 h wall, 1.6 h active, 1 context compaction (automatic, at 219,106 tokens); 9 sub-agent runs (U1 to U8; U5 twice) 579,011 output, 5,523,745 new input, 128,629,740 cache-read tokens, 0 compactions; 1 allowance stop (the 5-hour limit, reset 10:10 UTC); plan usage: 2 standard 5-hour allocations (the operator's reading; estimate 150 % to 250 % of one). Tokens from the harness's transcripts (new input = uncached input + cache writes) |
| Allowance stops; plan usage before and after each session; open deferred HIGH (PLAN-058, PLAN-061) | 0 allowance stops observed. Coding-session plan usage before and after is not shown in the harness. No new deferred HIGH finding. |
| Fix-cycle commits after the first review round | 3 code-fix commits (`13e0bb4`, `631a5bb`, `e265586`). Separate documentation commits record the review evidence. |
| Defects that escaped the prompt gates into agent execution | 1: the pre-implementation gate checked `python3` but the local CI runner skips `actions/setup-python` and also needed `python`. The operator linked `/usr/local/bin/python` to `/usr/bin/python3` and authorized an unchanged rerun on `0c3c189`, which passed all eight jobs. |
| Defects that escaped to devices | 0 |

_One line after the table: the summary judgment of the step (process guide §2.5 item 4 (c))._

The script tests and all eight CI parity jobs passed on the initial implementation and each code-fix head before its push. All review rounds have been assessed, and the requested Codex code review found no issues. The operator routed the renderer delimiter finding to #322 within the existing R16b scope.

## §10 Recommendations and where each was routed

_Each recommendation of the reviews and of the agent, with the place that it goes: a GitHub issue or a row of "Unimplemented Recommendations" in `CURRENT-STATE.md`, no third place (process guide §5.2). Then the candidate lessons of this step, for the operator._

- #322: Review C Medium 1 and Low 3, Review A F1, and Review C Q3 and Q4. Covers the manifest literal delimiter, gateway friendly-name handling, normalization regression coverage and validator and downstream syntax questions. The operator retained the existing R16b scope.
- #323: Review A Q1, satellite export-prefix collisions.
- #324: Review C Q5, validator and generator satellite caps.
- #325: Review C Q2, import success when no sent points were written.
- #326: Review C Q1, Review A Q2 and the local CI runner's missing `python` command. Covers CI parity evidence across review rounds, review venue and runner setup.

Candidate lesson tracked in #326 for the operator's R17 process update (#318): preflight the executable names used by workflow steps when local CI parity skips the actions that normally provide them.
