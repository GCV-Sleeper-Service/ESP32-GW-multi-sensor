# Task: the screen before each push and each post

Branch: task/screen
Approved by: the operator

## Goal

The screen of a push or a post stood in a step's check file (`prompts/phase7/v7.7.3.3-checks.sh`: `screen_added`, `messages_ok`, `b_screen`), and a step has none any more (PLAN-132). CI looks for a login only under `prompts/` (rule L11 of `scripts/lint-prompts.sh`). This step adds one script, `scripts/screen.py`, for every session that pushes or posts, and CI runs it on every pull request. It needs Python's standard library and PyYAML only: the fast path of CI installs nothing else before preflight (`.github/workflows/ci.yml:78-83`). The check file and the line numbers are those of tag `v7.7.3.3`.

Done means the cases below. `tests/scripts/test_screen.py` shows cases 1 to 13.

Calls

1. `python3 scripts/screen.py push` screens the commits that `HEAD` holds and `origin/main` does not, each one by itself: every added line, the name of every file it adds or changes, every line of its message.
2. `python3 scripts/screen.py post <file>...` screens every line of each file: a text before it is posted, or data before a run sends it to an outside service. In a file that begins with `diff --git`, case 5 reads each line as it stands and without its sign, case 8 each line, and cases 6 and 7 skip a removed or a context line only when `origin/main` holds it in the file that the diff names: so CI's dummy values (`.github/workflows/ci.yml:102`, `:104`) in the context of a diff do not stop its review, and a text behind the diff is read like any other.
3. Exit 0 only when all of it was read and nothing was found. A stop prints one line for each place (commit, file, line number) with the kind of hit. It never prints the value or the text of the line, also when the value stands in a file name. A pass prints what was screened, for call 1 the head commit and the number of commits, and whether values were read. A line that the screen printed passes call 2.
4. No option skips a rule, a file or a commit. Without one of the two words, and for `post` without a file or with an empty one, the screen stops: a post whose file name got lost cannot pass.

What stops

5. A login: every line that `login_literal()` of `scripts/external-review.py` stops, used and not copied; and a name with a literal password before the host of a URL.
6. A key or token: every line that the pattern `KEY` of the check file stops (in `keyscreen_py`); a literal after `Authorization: Bearer`, by the rule for `Basic`; the first line of a PEM private key.
7. A value: when the checkout holds `firmware/secrets.yaml`, each of its values of 8 or more characters, except `wifi_ssid` and `gateway_mgmt_username`, and `$ESP_PASS` of that length when it is set, anywhere in a line. A file that is there and cannot be read as a mapping stops the screen. When there is none, the other rules run and the pass line says that no value was read. No coding agent holds a real value (`Docs/development-routine.md`, section 10): the rule serves the one program that does, the board script of a later step, which screens its own post by call 2.
8. An at-mention of a bot: the pattern of `screen_added`.
9. The safe forms pass: `curl -u "$ESP_USER:$ESP_PASS"`, `!secret <name>`, a `<placeholder>`, a `{template}`.

What is added, and what is read

10. A line is added when no parent's copy of that file holds it; blanks at its ends do not count. A file whose whole content a parent or a commit of `origin/main` holds under any name adds no line. So a merge adds only what is new to all its parents, and a file that moved unchanged adds its name only; one that is moved and changed in the same commit adds all its lines.
11. Call 1 reads names and content from git's objects, never from a patch text. So a value stops the screen in a file that an attribute marks `-diff`, under any `.gitattributes`, `GIT_ATTR_SOURCE`, `attr.tree`, diff driver or textconv of the host or of the branch, and in a file name with a quote, a backslash or a control character.
12. A file is read as bytes and cut at line feeds; a byte that is no UTF-8 is replaced. So every rule runs on every file, one with a NUL byte included.
13. When `origin/main`, a common ancestor with it or a parent of a commit in the range is missing, as can happen in a shallow clone, the screen stops and says what to fetch. It never screens a shorter range. A shallow clone that holds all of them passes.

Where it runs

14. `scripts/preflight.sh` runs call 1 as the check `push_screen`, in the form of its check `script_tests`: it prints the screen's lines, on a pass too, and fails when the screen stops. CI's job `preflight-and-compile` runs preflight on every pull request: that run, which knows no real value (its secrets file holds dummies, `.github/workflows/ci.yml:97-106`), is the proof that the pushed lines passed cases 5, 6 and 8. No text is asked to carry a line that says so. The row of `CURRENT-STATE.md` that stands open for this unit (4891827598) closes with that: its last cell names `push_screen`.
15. In `Docs/development-routine.md` the line that ends "Valid from: tooling unit screen." and the line under it, which ends "and no other step starts", become this one line:

```text
- Before each push run `python3 scripts/screen.py push`, before each post `python3 scripts/screen.py post <file>`; push or post only after exit 0. Preflight runs the first.
```

16. The tests build every value, login and mention that must stop while they run. No file of this step holds a line that the screen stops.

## Tier, limits, targets

- Tier: standard
- Actions that cannot be undone: none
- Limits: everything outside Paths. `scripts/external-review.py`, `scripts/lint-prompts.sh` and every workflow stay as they are; preflight gets the one check and no other change. Until this step is merged the two lines of the page still bind it: the operator reads each diff before it is pushed.
- Targets: none
- Production targets: none
- Budget: one 5-hour window of the coding session. Reached: the step returns to be cut smaller.

## Preconditions

```sh
bash scripts/preflight.sh
test "$(git show origin/main:Docs/development-routine.md | grep -c -F 'Valid from: tooling unit screen.')" = 1   # the page on main still waits for this unit
test "$(grep -c -F "unittest discover -s tests/scripts -p 'test_*.py'" scripts/preflight.sh)" = 1   # preflight runs the new tests
test "$(grep -c -F 'fetch-depth: 0' .github/workflows/ci.yml)" -ge 1   # CI has the history that call 1 reads
```

## Acceptance checks

```sh
python3 scripts/screen.py push   # the commits of this branch pass their own screen (case 16)
python3 -m unittest tests/scripts/test_screen.py   # cases 1 to 13
mkdir -p build-logs && bash scripts/preflight.sh > build-logs/preflight.log && grep -q '^push_screen: PASS$' build-logs/preflight.log   # case 14
mkdir -p build-logs && ! GIT_DIR=/dev/null bash scripts/preflight.sh > build-logs/preflight-stop.log 2>&1 && grep -q '^push_screen: FAIL$' build-logs/preflight-stop.log   # case 14: preflight fails when the screen cannot read git
grep -F 4891827598 CURRENT-STATE.md | grep -F push_screen | grep -q -v -F '**Open**'   # case 14: the open row is closed
grep -q -F 'python3 scripts/screen.py post <file>' Docs/development-routine.md && test "$(grep -c -F -e 'tooling unit screen' -e 'no other step starts' Docs/development-routine.md)" = 0   # case 15
```

Evidence from the deployed or released product: none: nothing is deployed or released

## Paths
- scripts/screen.py
- tests/scripts/test_screen.py
- scripts/preflight.sh
- Docs/development-routine.md
- CURRENT-STATE.md
- records/screen.md
