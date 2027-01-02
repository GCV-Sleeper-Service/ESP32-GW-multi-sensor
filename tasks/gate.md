# Task: the gate and the limits

Branch: task/gate
Approved by: the operator

## Goal

CI holds each pull request to the paths that `main` allows it, the rule files to their limits and each guard line of `AGENTS.md` to its bytes. Today no check does any of it: `scripts/scope-gate.py` reads its list from a file that the branch itself writes (`--allowed`, line 5), and no program measures a rule file. Line numbers here are of `main` at `b89e971`.

The step copies three tools of the guide into `scripts/`, byte for byte and under their names, and wires the first two: `templates/scope-gate.py`, `templates/method-check.py` and `templates/step-numbers.py` at the commit that the Preconditions fetch. No job calls the third: the closure runs it (`Docs/development-routine.md`, section 9). The header of each is its manual. They are not edited here.

Done means: the checks below pass, and each numbered case is a test in `tests/scripts/test_gate.py`, which `scripts/preflight.sh` runs in the required job (its check `script_tests`, `:830`). The tests run the lines of the two jobs as the workflows hold them, in repositories that they create and delete.

**Gate.** `.github/workflows/gate.yml` has one job, `gate`, on `pull_request_target` to `main`. For the branch of a task it gives the gate `--branch` and no other option: a path that the task does not list fails, and `tasks/` is protected.

1. A branch that one task on `main` names in its `Branch:` line, and that changes only paths of that task: exit 0, and the last line holds `PASS at <head>`.
2. With one more path, such as `AGENTS.md`, a workflow or its own task: exit 1, and the path is named.
3. On such a branch a changed path under `tasks/`: exit 1, also when the task lists it. Every other listed path: exit 0, such as a workflow, the gate, `AGENTS.md` or an added `scripts/board.py`.
4. A branch that no task names is held to `scripts/no-task-paths.md`, a list in the form of a task that the job gives the gate with `--task` and `--allow-protected`: the document paths of `.github/workflows/ci.yml:53-54` (`.github/instructions/` as a directory), `REVIEW.md`, `tasks/` and `scripts/limits`. A wave, new tasks with a new row in the decision log: exit 0. Any other path: exit 1. The gate reads paths only: that a limit rises only for a guard line, and that no task comes with a changed rule text, the review holds (`REVIEW.md`, point 5).
5. A task whose record `records/<its file name>` is on `main` names no branch: case 4 holds for a branch of its name.
6. The gate, the task and that list are read from `origin/main`. A branch that changes one of them is judged by the copy on `main`.
7. A file of the branch that has the name of a module the gate imports, such as `argparse.py` at the top, changes no verdict.
8. Two tasks with one `Branch:` line, no gate on `main`, a failed git command, or a checked-out commit that is not the head the event names: a non-zero exit and no `PASS` line.
9. A revert: a head whose tree is that of a commit on the first-parent line of `origin/main` gets exit 0 with no task, whatever paths it changes, and the output names that commit. With one more changed byte: cases 1 to 5.

A reviewer reads the workflow by hand. It checks out the head of the pull request with its full history and keeps no credential, runs no file of that checkout, names no secret, has a token that only reads, takes the branch name through `env`, holds no `if:` and no `continue-on-error:` key, and runs on `ubuntu-24.04` like the other workflows.

**Limits.** `scripts/limits` holds three lines. The third (PLAN-139) is for the files of `Docs/development-process-guide.md`, section 7.2, and the routine page:

```
each 8192 tasks/
file 10000 Docs/development-routine.md
sum 38912 AGENTS.md CLAUDE.md .github/copilot-instructions.md .github/instructions/ Docs/development-routine.md
```

10. With that file, `sizes` ends with exit 1 for a file of 8,193 bytes under `tasks/`, for the page at 10,001 bytes and for a sum one byte over.
11. The job `preflight-and-compile` of `ci.yml` runs `sizes`, `rules --target origin/main Docs/development-routine.md AGENTS.md` and the check of case 12 on every pull request, the fast path included. A failure of one fails the job. The job keeps its name: it is a required check.
12. Guard lines: each line of `AGENTS.md` at `origin/main` that holds `[guard]`, a mark that `rules` lists, is a line of the head's file, byte for byte: exit 0, also when such a line moved or a new one joined. One changed byte in such a line, or the line gone: a non-zero exit that names the line, for a revert of case 9 too. The same with a new row in the table of `Docs/decisions/decision-log.md`: exit 0. A failed git command, such as a missing `origin/main`: a non-zero exit.

**Old gate.** Its test `tests/scope-gate/run-tests.sh` goes, and with it the lines `:10`, `:12` and `:62` of `.github/workflows/prompt-lint.yml`, which start that workflow for the gate and its test and run the test. No other line of that workflow changes.

**Page.** `Docs/development-routine.md` loses what this step makes untrue and ends shorter. Section 4, item 4: "Valid from: tooling units CI and limits." becomes "Valid from: tooling unit CI.", and the line under it loses "the reviewer holds the diff against the task's Paths, and". Section 8: "Valid from: tooling unit limits." goes, and the whole line under it, which begins "Until then a reviewer runs". Section 9, item 1, loses ", which tooling unit limits brings".

## Tier, limits, targets

- Tier: standard. A revert of the merge undoes every change. No board, no stored data and no secret is touched.
- Actions that cannot be undone: none
- Limits: everything outside Paths. The three tools keep the guide's bytes. In `ci.yml` only the lines of case 11 are new.
- Targets: none. The step changes workflows and the gate, so it uploads to no board.
- Production targets: none
- Budget: one 5-hour window of the coding session. Reached: the step returns to be cut smaller.

## Preconditions

```sh
git fetch -q origin
git fetch -q https://github.com/GCV-Sleeper-Service/HowTo-LLM-Assisted-Workflow-v2 c5b9df34d0c2d2c9f506e7ab66ab3f55d8623eef:refs/guide/tools
git cat-file -e refs/guide/tools:templates/step-numbers.py  # that commit holds the tools
git cat-file -e origin/main:records/screen.md  # the screen is on main
test "$(grep -c -F 'Valid from: tooling units CI and limits.' Docs/development-routine.md)" = 1  # the page still waits for this step
test "$(grep -c -F 'Valid from: tooling unit limits.' Docs/development-routine.md)" = 1
```

## Acceptance checks

```sh
python3 -I scripts/scope-gate.py --branch task/gate  # this change stays in Paths: the last line holds PASS at <head>
python3 -m unittest tests/scripts/test_gate.py  # cases 1 to 12
python3 scripts/method-check.py sizes --limits scripts/limits
python3 scripts/method-check.py rules Docs/development-routine.md AGENTS.md
python3 scripts/step-numbers.py --target origin/main
test "$(grep -c -F -e 'and limits' -e 'reviewer holds the diff' -e 'tooling unit limits' -e 'a reviewer runs' Docs/development-routine.md)" = 0  # the page no longer waits for this step
test "$(grep -c -F 'Valid from: tooling unit CI.' Docs/development-routine.md)" = 1  # and still waits for CI
test "$(git hash-object scripts/scope-gate.py)" = "$(git rev-parse refs/guide/tools:templates/scope-gate.py)"
test "$(git hash-object scripts/method-check.py)" = "$(git rev-parse refs/guide/tools:templates/method-check.py)"
test "$(git hash-object scripts/step-numbers.py)" = "$(git rev-parse refs/guide/tools:templates/step-numbers.py)"
```

Evidence from the deployed or released product: none. `pull_request_target` takes the workflow from `main`, so the job `gate` first runs on the next pull request. The record says so and asks the operator to make it a required check then.

## Paths
- scripts/scope-gate.py
- scripts/method-check.py
- scripts/step-numbers.py
- scripts/limits
- scripts/no-task-paths.md
- .github/workflows/gate.yml
- .github/workflows/ci.yml
- .github/workflows/prompt-lint.yml
- tests/scripts/test_gate.py
- tests/scope-gate/run-tests.sh
- Docs/development-routine.md
- records/gate.md
