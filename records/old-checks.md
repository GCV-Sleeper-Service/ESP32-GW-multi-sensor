# Record: the old process checks leave

Task: `tasks/old-checks.md`, standard tier. Pull request: [#345](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/345). Written on 2027-01-02, after the review of `e25c886`, which has no findings.

## To do for the operator

After the merge remove the GitHub environment `external-review` and its sign-in at Google Cloud (PLAN-148). The page that describes their setup leaves with this step; git keeps it: `git show cd0346a:Docs/operator/R5r-review-runner.md`.

## What changed

- The prompt lint is gone: `scripts/lint-prompts.sh`, `tests/lint-prompts/` and `.github/workflows/prompt-lint.yml`.
- The check of the pull-request body is gone: `.github/workflows/pr-body-check.yml`.
- The review runner is gone: its script, its workflow, its template, its page and its tests.
- `scripts/screen.py` holds `login_literal()` itself, without its comment and else unchanged.
- `tests/scripts/test_screen.py`: one new test, `test_each_part_of_the_login_rule`. No existing test changed.
- `Docs/development-process-guide.md`, section 7.1, names the two workflows that can be started by hand, `ci.yml` and `browser-tests.yml`.
- `CURRENT-STATE.md`: six rows have lapsed, the one on `pr-body-check.yml` and five on the runner. The row "R5r planning (lint L11)" stays open and names `login_literal()`.

CI was green on `e25c886`, all checks, the two required ones included: `preflight-and-compile` and `gate`. The head that holds this record adds this file only.

## Decisions beyond the task

- The new test. Of 30 changes that each break one part of `login_literal()`, the tests of the screen missed 17, and some of those parts were held only by the fixtures of the lint. With the new test all 30 are caught.
- Operator: point 1 of the review, "unable to verify", is settled. Checked outside the session at `e25c886`: the function is the same but for its comment, and none of the three workflows is a required check of `main`.

## Stops and their causes

- No precondition was false, and no acceptance check failed at the head of a push.
- Before the push of this record the screen stopped its first draft: one line quoted the known false login finding word for word. It was reworded.

## What a later step must know

- The login rule stands in `scripts/screen.py` alone. A change of `login_literal()` changes what the required job stops on every pull request.
- Its known false finding is still there: a line that begins with `-u` and has a colon later in the same word stops the screen as a login, as the removed YAML key `update_interval` does when it has no indent.
- Nothing checks the form of a file under `prompts/` any more. The screen still reads each added line there.
- Three more rows of `CURRENT-STATE.md` wait for a next production of lint or prompt fixtures, which no longer comes: "PR #237 inline review (Gemini)", "PR #237 external review A" on the quoted Basic-auth cases, and the end of "R5 after-merge check". The task does not name them, so they stand as they were.
- `Docs/plan-of-record.md` still lists `Docs/templates/external-review-template.md` and `Docs/operator/R5r-review-runner.md` among the files that the documentation audit may not move. Both are gone.
