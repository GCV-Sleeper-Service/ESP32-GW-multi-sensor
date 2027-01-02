# Record: CI builds all four boards and runs the host tests

Task: `tasks/ci.md`, standard tier. Pull request: [#343](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/343). Written on 2027-01-02, after the review of `aa57457`.

## What changed

- `scripts/build-board.sh`, new: makes the configuration of `c3`, `c6`, `s3`, `agg` or `agg-test` from files in git, compiles its firmware and puts the default back, after a failure or an interrupt too.
- `.github/workflows/ci.yml`: the job `build` runs that script for `c3`, `c6`, `s3` and `agg` side by side and fails when a build changes a file that git holds. Then `c3` runs the host tests, and `c6` runs `run-xver-test.sh` with the tag of the new file `tests/host/old-version.txt`. `preflight-and-compile` keeps its name, waits for `build`, builds nothing and is green only when all four builds are.
- `config/gateway-agg-s3-16m-192.json.bak` and `config/aggregator-agg-s3-16m-192.json.bak`, new: the test aggregator .192 with its satellites .173 and .184. `secrets/secrets-example.yaml` names its two secrets.
- `tests/scripts/test_build_board.py`, new: 18 tests for items 1 to 9.
- `Docs/development-routine.md` no longer waits for this step. `Docs/development-process-guide.md` and `CURRENT-STATE.md` say what CI does now.

Item 11, the two runs:

- Red on purpose: [53274246668](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/53274246668) on `a5ad82e`, whose `secrets/secrets-example.yaml` lacks the OTA password of the C6. The build of `c6` fails, preflight passes, and `preflight-and-compile` is red for the build alone.
- Green: [53281367244](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/actions/runs/53281367244) on `24e1803`, the last head before this record, in 6 min 49 s. Its logs hold `Successfully compiled program` for each board, `run-host-tests PASS` and `run-xver-test PASS`.

The head that holds this record adds this file only.

## Decisions beyond the task

- The script also refuses a second argument, and it renders the configuration for `c3` too.
- After a signal to the script alone the way back waits until the compile ends, so that no file changes under it.
- The job `preflight-and-compile` does not install ESPHome. Preflight skips its YAML parse check there; each compile parses the YAML of its board.
- The step "Prepare working directories" and the copy of preflight's output went with the steps that read them. CI uploads no artifact any more.
- The row of .192 in `CURRENT-STATE.md` names its two files: it said that they were not in `config/` yet.
- Operator: the finding on the temporary log file is declined. The file stays only after a failed way back, and there it helps.
- Operator: the missing test of item 7 is added, and one for the step "List changed paths". Both are new tests only, so no second read was due.

## Stops and their causes

- No precondition was false. The first compile of the session stopped at the certificate of its proxy, and passed after the operator's fix.
- `pip install esphome==2026.4.1` first failed in the session: the `setuptools` of its image cannot build two of the packages. A newer `setuptools` was enough.
- The session's own check, changes that each break one behavior, found that no test held the three traps for a signal. The tests were extended before the review, and the script's exit code after an interrupt was made right.

## What a later step must know

- One tree, one build. Two builds that start in the same second in one tree can give an image with the configuration of another board, and the script then still ends with `PASS` and exit 0. Seen with the real ESPHome: `c6` and `s3` together gave an image of `s3` with the default's `gw-main`. The end of one build in the second in which another starts does the same. The script does not always refuse the second build, because `c3` leaves no file in `config/`.
- A build of `agg` replaces an uncommitted change of `config/sensors-agg-s3-16m-1.json` with its `.bak` file, without a warning and with exit 0. Make the change in both files. `agg-test` reads the file and leaves it as it is.
- After a `kill -9` during `agg`, `bash scripts/provision.sh satellite` brings the default back: so it did at each of 14 moments. A power cut can also leave files empty. Tried by emptying them: the first run can then fail, a second one passes, and `config/sensors-agg-s3-16m-1.json` comes back only from git. So run it until it passes, and then look at `git status --short`.
- `agg` and `agg-test` write the same YAML, `firmware/esp32-s3-devkitc1-n16r8-gw.yaml`. An upload takes the one that was built last.
- The image of `agg-test` holds the `dashboard/dashboard.h` of git, the image of `agg` the one of its own pipeline. They differ in the built-in list of sensors, which the page uses only without a manifest: three BLE sensors, or none. A step that lets a run on .192 count for .191 has to weigh that.
- Another tag in `tests/host/old-version.txt` needs a change of `tests/host/run-xver-test.sh` too: it holds the SHA-256 of four files of `v7.7.3.2`.
- A new board in `build` needs its secrets in `secrets/secrets-example.yaml`, or its build fails.
- A push to `main` that changes only `tests/` or `secrets/` starts no `ci.yml`: the triggers were outside the limits of this step. The pull request before it does.
- `test_build_board.py` finds the steps of `ci.yml` by their lines, and "List changed paths" and "Create temporary compile secrets" by name. A step that changes one of them lists the test in its Paths.
