# Record: the screen before each push and each post

Task: `tasks/screen.md`, standard tier. Pull request: [#339](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/339). Written on 2027-01-02, after the review of `b0d6f2a`.

## What changed

- `scripts/screen.py`: `push` screens each commit that `HEAD` holds and `origin/main` does not, `post <file>...` each line of the files. It stops at a login, a key or token, a secret value and an at-mention of a bot, and prints the place and the kind, never the text.
- `tests/scripts/test_screen.py`: 34 tests for cases 1 to 13.
- `scripts/preflight.sh`: the check `push_screen`, last in the file. So CI's job `preflight-and-compile` screens every pull request.
- `Docs/development-routine.md`, section 4: one line asks for both calls, in place of the two that waited for this step.
- `CURRENT-STATE.md`: the row 4891827598 is closed.

CI was green on `b0d6f2a`, all nine checks, with `push_screen: PASS` in the log. The head that holds this record adds four tests and this file.

## Decisions beyond the task

- The screen works on the checkout of the current directory, not on the one that holds the script: a call from another clone must not pass on an empty range.
- `$ESP_PASS` is read also when there is no `firmware/secrets.yaml`.
- A file of blanks only counts as empty.
- `KEY` stands without the `\w*` that began three of its alternatives. That changes no verdict and keeps long lines fast.
- In a posted diff a file name that git puts in quotes is not looked up in `origin/main`: its removed and context lines are read.
- A replace ref and a graft of the clone are ignored: they change what the history looks like there, not what a push sends.
- Operator: Copilot's finding on `GIT_DIR` is declined. A push with the same variable leaves the same repository, and with the variable cleared the acceptance check with `GIT_DIR=/dev/null` passes where it must stop.
- Operator: the gaps that the review found are closed by new tests only, so no second read was due.
- Operator: no commit, comment or body of this step holds the link to the coding session.

## Stops and their causes

- No precondition was false, and no acceptance check failed at the head of a push.
- Before the first push the screen stopped the step's own first commit: four lines of the test file read like a login or a key (case 16). They were reworded before the operator read the commit.
- Each push waited for the operator, who read its commits first: the two lines of the page bound this step until its merge.

## What a later step must know

- The screen and the push run in the same environment. A variable such as `GIT_DIR` that is set for only one of them makes the screen read another repository than the push sends.
- Preflight now needs git, `origin/main` and the history down to a common ancestor. In a shallow clone that lacks them it fails and prints what to fetch.
- In CI the dummies of `firmware/secrets.yaml` count as secret values. An added line that holds one of them stops there, and passes in a session without that file when no other rule stops it.
- `post` stops on a diff that removes an `update_interval:` line without an indent: the known false login of `login_literal()` (`CURRENT-STATE.md`, row "R5r planning (lint L11)"). No option skips it. An indented line passes.
- `login_literal()` is loaded from `scripts/external-review.py` at the top of `scripts/screen.py`. The step of `tasks/old-checks.md` moves it.
- A test that needs a hit builds it while it runs, or the commit that adds the test stops.
