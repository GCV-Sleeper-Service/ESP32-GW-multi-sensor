# Record: the gate and the limits

Task: `tasks/gate.md`, standard tier. Pull request: [#341](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/341). Written on 2027-01-02, after the review of `6f662a0` and the second read, of the fixes at `1ecc414`.

## To do for the operator

1. Allow `pull_request_target` for `.github/workflows/gate.yml` in an Actions event policy (Settings, Actions, Policies). Since 2026-12-02 GitHub blocks that event in public repositories without such a policy, and a blocked run fails. The session could not read which policies the repository has.
2. `gate` first runs on the next pull request after the merge: GitHub takes that workflow from `main`. Look at that run, then make `gate` a required check. Before its first run a required check blocks every merge.

## What changed

- `.github/workflows/gate.yml`, new: the job `gate` holds a branch to the paths of its task, or to `scripts/no-task-paths.md` when no open task names it. It passes a head whose tree was on `main`.
- `.github/workflows/ci.yml`: three steps in `preflight-and-compile`, for the sizes of `scripts/limits`, the marked rules, and the guard lines of `AGENTS.md`.
- `scripts/scope-gate.py`, `scripts/method-check.py` and `scripts/step-numbers.py`: the three tools of the guide at `c5b9df3`, byte for byte.
- `tests/scripts/test_gate.py`: 41 tests for cases 1 to 12. They run the lines of the two workflows.
- `tests/scope-gate/run-tests.sh` is gone, and with it three lines of `.github/workflows/prompt-lint.yml`.
- `Docs/development-routine.md`: what waited for this step is gone, 212 bytes less.

CI was green on `1ecc414`. The head that holds this record adds this file only.

## Decisions beyond the task

- `Branch: no task` is the line of `scripts/no-task-paths.md`. No branch can have that name, because it holds a blank.
- Two tasks on `main` with one `Branch:` line stop the gate also when one of them has its record: case 8 goes before case 5.
- The job also stops on a tag named `origin/main`, which would win over the branch, and when the gate ends without its `PASS` line.
- The three steps of `ci.yml` have no condition, so they also run on a push to `main` and by hand.
- The tests of case 10 read their numbers from `scripts/limits`: a limit that rises for a guard line breaks no test.
- Operator: a row of the decision log is new only when its ID and its text are both new. The reviewer's proposal, that every old ID stays, would stop a revert that adds its own row.
- Operator: the finding on reverts is declined. Case 9 wants it: a revert is the quick way back, only the operator merges, and the guard lines are held in a revert too.
- Operator: one round of repairs. The two findings of the second read, not severe, stay as limits below.

## Stops and their causes

- No precondition was false. GitHub took the early push of a changed workflow.
- `method-check.py rules` and `step-numbers.py` first ended with exit 2: the clone of the session was shallow. They passed after `git fetch --unshallow origin`.
- The review found three faults, each fixed with a test that failed before it: a second file with more `Branch:` lines opened a closed task, a directory or a submodule counted as a record, and an old row with another ID counted as new.

## What a later step must know

- `gate` runs when a pull request is opened, reopened or pushed to. One that was open before the merge gets it with its next push.
- Each task needs a branch name of its own, a follow-up too: a closed task no longer opens its branch, and a second task with the same `Branch:` line stops the gate.
- `test_gate.py` finds the steps by the job keys `gate` and `preflight-and-compile` and the three step names, and wants no `if` in them. A step that renames one of them lists the test in its Paths.
- A task file with CRLF line ends is not found by `gate.yml`: its branch is held to the list, and its code fails.
- The guard line check cannot tell an edited old row from a new one when both its ID and its text changed. That a row decides the change is for the reviewer (`REVIEW.md`, point 5).
- `gate` fails for a pull request from a fork: `actions/checkout@v4` refuses such a head under `pull_request_target`.
- `tasks/gate.md` has 8,187 of 8,192 bytes, and the sum of the rule files 38,104 of 38,912.
- Not changed, because it is outside the task: `Docs/development-routine.md`, section 4, item 4, says that the gate fails on a changed gate, workflow, board script or `AGENTS.md`; it passes them when the task lists them (case 3). `Docs/development-process-guide.md`, section 7.1, does not name `gate.yml`.
