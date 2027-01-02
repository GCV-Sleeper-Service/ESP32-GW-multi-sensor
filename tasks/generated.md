# Task: the generated files leave git

Branch: task/generated
Approved by: the operator

## Goal

Git holds five files that the pipeline makes from sources: `AGENTS.md`, "Generated Files", 19,243 lines. Every step that changes a fragment, a dashboard module or the version commits them again, so two such steps cannot be open together. After this step git holds none, and one command makes them wherever they are read: for a build, in CI, for the browser tests. Line numbers are of `main` at `b89e971`.

Done means:

1. Git holds none of the five, and `.gitignore` names each.
2. `bash scripts/pipeline.sh` writes the five for the active configuration, anew each time, whether the tree held none, a stale one or an edited one. It holds the steps of `scripts/provision.sh:199-222` in their order; no other file in Paths runs a step that writes one. In the default configuration it changes no tracked file but a stale one. When a step fails it exits non-zero and leaves no `dashboard/dashboard.h`.
3. `scripts/provision.sh` makes the files through it for each target, reads none before, and runs its check of a switch (`:306`) after it. `scripts/bump-version.sh` loses its own steps (`:81-105`): its preflight makes the files. `scripts/change_sensor_number.py` uses the command in place of the renderer (`:44`, `:199`, `:216`), which fails in a tree without the five.
4. `bash scripts/build-board.sh <board>` (`tasks/ci.md`) runs it for the board's configuration before each compile, so no generated file that lay in the tree reaches an image. When it fails, no compile starts. In a tree without `node_modules/.bin/html-minifier-terser` the script refuses every board before it changes a file.
5. `scripts/preflight.sh` runs the command first and changes in nothing else. So it passes in a fresh clone, and a stale header cannot pass it.
6. `tests/scripts/test_pipeline.py` shows item 2 and, by reading the three sources, item 3. `tests/scripts/test_build_board.py` keeps every case and shows item 4. Both work on a copy of the tree with a stand-in minifier in its `node_modules/.bin/`, so they pass wherever preflight runs them.
7. `ci.yml`: before preflight the job `preflight-and-compile` runs `npm ci --omit=dev`, its only npm install: with Playwright's package preflight starts a browser (`preflight.sh:810`), and the job installs none. So `html-minifier-terser`, which a build needs, moves from `devDependencies` to `dependencies`, still at 7.2.0. A stale file that git tracks, such as the C3 YAML, turns each job of `build` red by its `git status` line.
8. `browser-tests.yml`: every job of the matrix installs PyYAML and runs the command before its tests; the steps "Generate fixture variants", "Verify dashboard bundle sync" and "Verify dashboard HTML matches build" go. The workflow also starts on a change of `scripts/pipeline.sh`, `scripts/render_sensor_config.py` and `scripts/sensor_manifest_lib.py`.
9. On the last head before the record, `preflight-and-compile`, the jobs of `build` and those of `Browser Tests` are green, and the logs of `build` hold `Successfully compiled program` for each board. The record names both runs.
10. `AGENTS.md` says: git holds none of the five; the command makes them; an image is built with `scripts/build-board.sh`, because a bare `esphome compile` takes what lies in the tree; a diff that adds one of them rates Blocking ("Code Review Checklist", item 1; "Severity Classification"). "Pipeline" names preflight in place of its eight lines, and `build-board.sh c3` as the compile-test; "CI Safety" stays. No marked line (`[guard]`, `[added rule`) changes: "Pipeline" ends with one. The five instruction files of `.github/` in Paths follow where they speak of a generated file's diff, of a command after an edit or of the pipeline's order.
11. `README.md`: the Quick Start (`:59-61`) and "After editing sensors.json" (`:86-93`) run the command.
12. `Docs/development-routine.md`, section 7: "Valid from: tooling unit generated files." and the "Until then" line under it go. Nothing is added.

To know first:

- `render_sensor_config.py --write` reads the assembled header and the bundle before it writes them (`:587`, `:601`), and `provision.sh` runs it first when it switches (`:506`, `:572`, `:641`). So in a tree without the five `provision.sh aggregator` stops and leaves `config/gateway.json` and `config/aggregator.json` behind.
- Without `node_modules/` the `npx` of `minify-dashboard.sh:42` fetches the newest minifier. Without a minified page `generate-header.sh` takes the plain one (`:31-38`): 368,677 bytes against 253,199, under preflight's limit of 400,000 (`:157`).
- `bump-version.sh` ends in preflight (`:109`), which runs `tests/scripts/`: a test that runs either starts itself again.

## Tier, limits, targets

- Tier: standard. A revert of the merge brings the five back. No board, no stored data and no secret is touched.
- Actions that cannot be undone: none
- Limits: everything outside Paths. The seven programs that the pipeline calls keep their content. `src/aggregator_config.h` and `tests/fixtures/` stay in git. `provision.sh` keeps its targets, `--dry-run`, its stop without `node_modules/` (`:66-71`) and its printed hints. The two workflows change only as items 7 and 8 say.
- Targets: none. The step changes two workflows and `AGENTS.md`: a reviewer reads those diffs by hand, and the step uploads to no board.
- Production targets: none
- Budget: one 5-hour window of the coding session. Reached: the step returns to be cut smaller.

## Preconditions

```sh
test -f records/ci.md   # the step of tasks/ci.md is merged
grep -q 'tooling unit generated files' Docs/development-routine.md   # the page waits for this unit
test "$(gh api 'repos/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pulls?state=open&per_page=100' --jq '[.[] | select(.head.ref != "task/generated")] | length')" = 0   # no other pull request is open
npm ci
npx playwright install chromium   # for preflight's browser test
bash scripts/preflight.sh
```

The third line holds for one moment: until the merge the operator starts no other step that changes code.

## Acceptance checks

On the committed head, in one shell, in order; a failed line ends the checks. After a stop behind `provision.sh aggregator`, run `provision.sh satellite` first.

```sh
G="dashboard/sensor_history_multi.h dashboard/dashboard.js dashboard/dashboard.html dashboard/dashboard.h src/gateway_manifest.h"
test -z "$(git ls-files $G)"   # item 1
rm -f dashboard/dashboard.min.html; for f in $G; do echo x > $f; done
bash scripts/preflight.sh   # items 2 and 5
test "$(for f in $G; do git show origin/main:$f | sha256sum; done)" = "$(for f in $G; do sha256sum < $f; done)"   # item 2: the bytes that git held
test -z "$(git status --short)"   # items 1 and 2
rm -f $G
bash scripts/provision.sh aggregator   # item 3
rm -f $G
bash scripts/provision.sh satellite
test -z "$(git status --short)"
python3 -m unittest tests/scripts/test_pipeline.py tests/scripts/test_build_board.py   # items 2 to 4
test "$(grep -c -E 'tooling unit generated files|one such step is open' Docs/development-routine.md)" = 0   # item 12
```

Evidence from the deployed or released product: none: nothing is deployed or released

## Paths
- .gitignore
- dashboard/sensor_history_multi.h
- dashboard/dashboard.js
- dashboard/dashboard.html
- dashboard/dashboard.h
- src/gateway_manifest.h
- scripts/pipeline.sh
- scripts/preflight.sh
- scripts/provision.sh
- scripts/bump-version.sh
- scripts/change_sensor_number.py
- scripts/build-board.sh
- tests/scripts/test_pipeline.py
- tests/scripts/test_build_board.py
- .github/workflows/ci.yml
- .github/workflows/browser-tests.yml
- package.json
- package-lock.json
- AGENTS.md
- .github/copilot-instructions.md
- .github/instructions/dashboard.instructions.md
- .github/instructions/firmware.instructions.md
- .github/instructions/playwright.instructions.md
- .github/instructions/scripts.instructions.md
- README.md
- Docs/development-routine.md
- records/generated.md
