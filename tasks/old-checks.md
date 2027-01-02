# Task: the old process checks leave

Branch: task/old-checks
Approved by: the operator

## Goal

A step runs from a task, and its record is a file (`Docs/development-routine.md`, section 4). No agent prompt is written any more. The checks that held the form of a prompt, and of the pull-request body that went with it, hold nothing: they go. So does the one rule among them that still held something, the login rule L11 of the prompt lint: the screen holds it on every added line of every path, in the required job (`tasks/screen.md`, cases 5 and 14). Every later step gains: the login rule stands once, where it stood twice and had to stay equal, and no workflow, script or fixture checks a text that nobody writes. Line numbers are of `main` at `b89e971`.

Done means:

1. The workflow `.github/workflows/pr-body-check.yml` is gone. It asks a pull request that changes `prompts/` for one heading in its body (`pr-body-check.yml:36-45`).
2. The prompt lint is gone whole: `scripts/lint-prompts.sh`, the folder `tests/lint-prompts/` and the workflow `.github/workflows/prompt-lint.yml`. Its rules L1 to L10 hold the form of an agent prompt, one old address and one wrong YAML name of the retired WROOM board, and a number that a prompt copies from the firmware. L11 is a second copy of the login rule: `login_literal()` keeps the same matching rules (`scripts/external-review.py:182`), and the screen uses that function.
3. The review runner is gone (PLAN-148): `scripts/external-review.py`, `.github/workflows/external-review.yml`, `Docs/templates/external-review-template.md`, its page `Docs/operator/R5r-review-runner.md` and the folder `tests/external-review/`. It asks for an agent prompt (`external-review.yml:11-14`). `login_literal()` moves into `scripts/screen.py`, its one user, without its comment (`external-review.py:182`) and else unchanged.
4. `Docs/development-process-guide.md`, section 7.1, last paragraph: `prompt-lint.yml` leaves the workflows that can be started by hand, and the clause on `pr-body-check.yml` and the sentence on a manual run of `prompt-lint.yml` go.
5. `CURRENT-STATE.md`: the last cell of the row that names `pr-body-check.yml` begins `**Lapsed**` and says that the workflow is gone. The row "R5r planning (lint L11)" keeps its status and names no script that is gone: its finding is that of `login_literal()` in `scripts/screen.py`. The last cells of the five open rows on the runner begin `**Lapsed**`: "R5r audit" (finding 9) and the four that wait for a runner-hardening step. The row "R5c planning (CI logs)" loses its sentence on `external-review.yml`.

To know first:

- A required check that does not run blocks the merge (`pr-body-check.yml:5-6`, of a check that a path filter skips). Two places can require a check of `main`, the branch rule and a ruleset: the last two preconditions, run in one shell, read both, and neither workflow that leaves may stand there.
- Of the workflows and scripts only `prompt-lint.yml` runs the lint and its fixtures. `scripts/preflight.sh` runs neither.

## Tier, limits, targets

- Tier: standard. A revert of the merge undoes every change. No board, no stored data and no secret is touched.
- Actions that cannot be undone: none
- Limits: everything outside Paths. Nothing is added in the lint's place. In `scripts/screen.py` only the place of `login_literal()` changes.
- Targets: none. The step removes three workflows: a reviewer reads that diff by hand, and the step uploads to no board.
- Production targets: none
- Budget: one 5-hour window of the coding session. Reached: the step returns to be cut smaller.

## Preconditions

```sh
bash scripts/preflight.sh
test -f records/screen.md   # the step of tasks/screen.md is merged: the required job holds the login rule
test -f records/gate.md   # the step of tasks/gate.md is merged: the lint workflow no longer runs the old gate's test
C=$(gh api repos/GCV-Sleeper-Service/ESP32-GW-multi-sensor/branches/main --jq '.protection.required_status_checks.contexts[]' && gh api repos/GCV-Sleeper-Service/ESP32-GW-multi-sensor/rules/branches/main --jq '.[].parameters.required_status_checks[]?.context')   # the required checks of main: those of the branch rule, then those of a ruleset
echo "$C" | grep -q -x preflight-and-compile && ! echo "$C" | grep -q -x -e pr-body-check -e prompt-lint   # neither workflow that leaves is one of them
```

## Acceptance checks

```sh
test ! -e .github/workflows/pr-body-check.yml && test ! -e .github/workflows/prompt-lint.yml && test ! -e scripts/lint-prompts.sh && test ! -e tests/lint-prompts   # items 1 and 2
test ! -e scripts/external-review.py && test ! -e .github/workflows/external-review.yml && test ! -e Docs/templates/external-review-template.md && test ! -e Docs/operator/R5r-review-runner.md && test ! -e tests/external-review   # item 3
test "$(grep -c -e lint-prompts -e prompt-lint Docs/development-process-guide.md CURRENT-STATE.md | grep -c ':0$')" = 2   # items 4 and 5: neither names the lint
test "$(grep -c -F pr-body-check Docs/development-process-guide.md)" = 0 && test "$(grep -F pr-body-check.yml CURRENT-STATE.md | grep -c -F '**Lapsed**')" = 1   # items 4 and 5
grep -F 'R5r planning (lint L11)' CURRENT-STATE.md | grep -F 'login_literal()' | grep -q -F '**Not implemented**'   # item 5: the open finding stays open
test "$(grep -c -e runner-hardening -e external-review.yml -e scripts/external-review.py CURRENT-STATE.md)" = 0 && grep '^| R5r audit' CURRENT-STATE.md | grep -q -F '**Lapsed**'   # item 5: no open row waits for the runner
test "$(grep -c 'def login_literal(' scripts/screen.py)" = 1 && ! grep -q external-review scripts/screen.py   # item 3: the screen holds the rule itself
bash scripts/preflight.sh   # the screen and its tests pass without the lint
```

Evidence from the deployed or released product: none: nothing is deployed or released

## Paths
- .github/workflows/pr-body-check.yml
- .github/workflows/prompt-lint.yml
- scripts/lint-prompts.sh
- tests/lint-prompts/
- scripts/external-review.py
- .github/workflows/external-review.yml
- Docs/templates/external-review-template.md
- Docs/operator/R5r-review-runner.md
- tests/external-review/
- scripts/screen.py
- tests/scripts/test_screen.py
- Docs/development-process-guide.md
- CURRENT-STATE.md
- records/old-checks.md
