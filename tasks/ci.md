# Task: CI builds all four boards side by side and runs the host tests

Branch: task/ci
Approved by: the operator

## Goal

CI holds every change of code against a build of each of the four boards and against the host tests, and the wait stays near six minutes. Today the job `preflight-and-compile` builds the C3 image only, and no job runs a host test (`.github/workflows/ci.yml`, step "Compile firmware"; `CURRENT-STATE.md`, row "R16 planning (CI)"). It serves the operator, who merges on that check. Line numbers are of `main` at `b89e971`.

Done means:

The build script

1. `bash scripts/build-board.sh <board>` makes the board's configuration from files in git, runs `esphome compile` on its YAML and exits 0 only when the compile does.

   | `<board>` | Configuration | YAML |
   |---|---|---|
   | `c3` | the default | `firmware/esp32-c3-multi-sensor.yaml` |
   | `c6` | `config/gateway-sat-c6-4m-184.json.bak` copied to `config/gateway.json`, then `python3 scripts/render_sensor_config.py --write` | `firmware/esp32-c6-supermini-4m-gw.yaml` |
   | `s3` | the same with `config/gateway-sat-s3-4m-173.json.bak` | `firmware/esp32-s3-supermini-4m-gw.yaml` |
   | `agg` | `bash scripts/provision.sh aggregator` | `firmware/esp32-s3-devkitc1-n16r8-gw.yaml` |
   | `agg-test` | as `c6`, with the two files of item 5 as `config/gateway.json` and `config/aggregator.json` | the YAML of `agg` |

2. It refuses with a non-zero exit, before it changes a file: no argument, an argument that is not one of the five names, a tree that holds `config/gateway.json` or `config/aggregator.json`, and `agg` in a tree without `node_modules/`.
3. When it ends, after a failure or an interrupt too, the default configuration is back: from a clean tree `git status --short` prints nothing. The YAML and the image stay for an upload.
4. `tests/scripts/test_build_board.py` shows items 1 to 3 with a stand-in `esphome` first on `PATH`: each refusal, after which every file is as it was, the configuration file included; for each board but `agg` the YAML that is compiled, with its name and address, and the two satellites of `agg-test`; a failed or interrupted compile gives a non-zero exit and the default back. From `ci.yml` it shows the four boards of `build`, its `git status` line, no `continue-on-error`, and item 8, whose line on `needs.build.result` exits 0 for `success` alone. The tests run the script on a copy of the tree, never on the checkout, and pass where preflight runs them: without `esphome` and without `node_modules/`.
5. `agg-test` is the test aggregator `192.168.120.192`, for which `config/` has no file yet. CI does not build it. `config/gateway-agg-s3-16m-192.json.bak` and `config/aggregator-agg-s3-16m-192.json.bak` are the files of `agg` (`agg-s3-16m-1`) with other values: the name `agg-s3-16m-192`, the friendly name `S3 test aggregator`, its address, the gateway id `gw-aggregator-192`, and as satellites `sat-s3-4m-173` at `192.168.120.173` and `sat-c6-4m-184` at `192.168.120.184`, never a protected board. `secrets/secrets-example.yaml` names its API key and its OTA password.

The workflow `ci.yml`, two jobs

6. `build` is a matrix of `c3`, `c6`, `s3` and `agg` with `fail-fast: false`. The step "List changed paths" moves here with its rule: for documents only, no step after it runs. Else the job runs `npm ci`, installs ESPHome, writes the dummy secrets and runs the build script for its board. It fails when `git status --short` then prints a line: so a stale `dashboard/dashboard.h` in git fails `agg`.
7. After its build the job of `c3` runs `tests/host/run-host-tests.sh`, and the job of `c6` runs `tests/host/run-xver-test.sh` with `firmware/core` of the tag in the new file `tests/host/old-version.txt`: `v7.7.3.2`. So a later step changes that tag and no workflow.
8. `preflight-and-compile`, a required check, keeps its name. It has `needs: build` and `if: ${{ always() }}`, because a skipped job counts as passed. On every pull request it runs preflight and each line that the step of `tasks/gate.md` added, and it fails unless `needs.build.result` is `success`. It builds nothing.
9. The step "Create temporary compile secrets" keeps its name. It reads the names from `secrets/secrets-example.yaml` and makes each value at run time: no line holds one.
10. A failure fails its job, also in a step that pipes its output. The steps "Minify dashboard", "Regenerate dashboard.h from minified source" and the five after "Compile firmware" go: `agg` runs the whole pipeline, and the log holds each compile.
11. On one head `secrets/secrets-example.yaml` lacks the OTA password of the C6: its build fails, preflight passes, and `preflight-and-compile` is red for the build alone. On the last head before the record it is green, and the logs of `build` hold `run-host-tests PASS`, `run-xver-test PASS` and `Successfully compiled program` for each board. The record names both runs and the time of the second.

The documents

12. In `Docs/development-routine.md`, section 4, item 4, two things go and nothing is added: the sentence "Valid from: tooling unit CI." and the whole line under it, which begins "Until then" and ends "but for no protected board". `CURRENT-STATE.md`, row "R16 planning (CI)", says that CI runs the host tests. `Docs/development-process-guide.md`, section 7.1, names the two jobs and the fast path of `build`.

To know first:

- `scripts/provision.sh` stops without `node_modules/` (`:67`), and `provision.sh aggregator` leaves the aggregator's configuration in the tree. For the others, removing the copied files and rendering again gives the default back.
- The test `t17_boot` and `run-xver-test.sh` read ESP-IDF's NVS sources from the toolchain that a compile installs (`tests/host/run-boot-test.sh:14-16`, `tests/host/run-xver-test.sh:27-28`). The second checks its `v7.7.3.2` tree by SHA-256.
- The toolchains of all boards take about 9 GB of disk.

## Tier, limits, targets

- Tier: standard
- Actions that cannot be undone: none
- Limits: everything outside Paths. In `ci.yml` also: the triggers; each job's `permissions` and runner; `esphome==2026.4.1`; what each line of the step of `tasks/gate.md` does.
- Targets: none. This step changes a workflow: a reviewer reads that diff by hand, and no command of the step, the script or the workflow uploads to a board.
- Production targets: none
- Budget: one 5-hour window of the coding session. Reached: the step returns to be cut smaller.

## Preconditions

Where the checkout has no `firmware/secrets.yaml`, which git ignores, first write one with dummy values under the names of `secrets/secrets-example.yaml`. A file that is there keeps its values; before the acceptance checks the two names of item 5 join it.

```sh
grep -q -F 'Valid from: tooling unit CI.' Docs/development-routine.md   # the routine waits for this unit
test -f records/gate.md                                       # the step of tasks/gate.md is merged
test "$(esphome version)" = "Version: 2026.4.1"               # the version that ci.yml installs
bash scripts/preflight.sh
esphome compile firmware/esp32-c3-multi-sensor.yaml           # it brings the toolchain
bash tests/host/run-host-tests.sh
O=$(mktemp -d) && git archive v7.7.3.2 firmware/core | tar -x -C "$O" && bash tests/host/run-xver-test.sh . "$O"
```

## Acceptance checks

On the committed head, with `node_modules/` from `npm ci`:

```sh
( for b in c3 c6 s3 agg agg-test; do bash scripts/build-board.sh $b || exit 1; done ) && test -z "$(git status --short)"   # items 1, 3 and 5
python3 -m unittest tests/scripts/test_build_board.py   # items 1 to 3, and 8
test "$(grep -c -E 'tooling units? CI|but for no protected board' Docs/development-routine.md)" = 0   # item 12
```

Evidence from the deployed or released product: none: nothing is deployed or released

## Paths
- .github/workflows/ci.yml
- scripts/build-board.sh
- tests/scripts/test_build_board.py
- tests/host/old-version.txt
- config/gateway-agg-s3-16m-192.json.bak
- config/aggregator-agg-s3-16m-192.json.bak
- secrets/secrets-example.yaml
- Docs/development-routine.md
- Docs/development-process-guide.md
- CURRENT-STATE.md
- records/ci.md
