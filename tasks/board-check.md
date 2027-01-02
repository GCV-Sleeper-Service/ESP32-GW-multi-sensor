# Task: the board check, and an export that never replaces a file

Branch: task/board-check
Approved by: the operator

## Goal

`python3 scripts/board_check.py <folder> <address>` makes a new export of a board and proves that the board lost nothing of what it had stored. The board script of a later step calls it around each upload (`AGENTS.md`, "Device Testing"), and the operator runs it by hand. It exports with `scripts/history_backup.py`, which today replaces a file that lies at its `--out` path; after this step an export by hand never does.

The operator's first message brings three files, this once (PLAN-141): `scripts/board_check.py`, `tests/scripts/test_board_check.py`, and `tests/fixtures/board-check-fields.txt`, the names of the fields that a real board answered. The first commit holds them as they came, but for a line that the screen stops: so a reviewer sees what you changed in a supplied test (`REVIEW.md`, point 2). When one is missing, stop: the third is recorded from a board, and one made here would hold the model against itself. They are a start and no proof: hold them against the cases, change what does not hold, and answer for all of it. Line numbers are of `main` at `b89e971`.

Done means:

The board check

1. One call for each use, without an option. It sends GET requests only. The login comes from `ESP_USER` and `ESP_PASS`, and no argument, no printed line and no file holds it. It starts in minutes 12 to 55 of an hour: then the key count, which holds the lock of the store, makes no save skip.
2. It writes one new export, `<address>-<UTC time>.csv`, and beside it a `.json` with the board's own answers and whether cases 3 and 4 held. Only an export for which both held counts later. A point is stored up to the last minute 10; a newer one lies in RAM and is never compared.
3. The save. Each run of the hourly save adds one to `writes_ok`, `writes_skipped` or `writes_failed` of each device. Their sum grew by one for each minute 10 since the newest `.json` of the address in the folder from before the last save, of a run that counts or not, or since the counts began, if that is later: at the start of the board, or at the end of a delete of that device or of all whose `state` is `done`; a `refused` one sets no count back. The last `result` is `ok`, and `writes_failed`, `rejected` and `span` did not grow. When the counts began after the last minute 10, an earlier run of the same hour holds the proof; without one nothing is proven.
4. The board serves what it stores: each device has exactly one record, its own, and as many 6-hour windows in the export as the key count found. No device of an earlier export that counts is missing. No window and no record belongs to an unknown device (its old ring keys are no fault), and `foreign_over` is 0: the board lists only four of them.
5. The comparison, with every earlier export of the address in the folder that counts. Each stored point is served with the value that it had first. Whole windows may be gone, and each one counts for the last run that still had it. None of them is younger than one that is left. No more are gone than the board counted as `evicted` for that device between that run and the next one that counts. What a save evicted between a run and a restart nobody counted: two windows for each such save are allowed once the run that had them last is a day old, and none before. And none is gone while the store has 1,500 free entries for each 512 KiB of its size, or had them less than a day before.
6. Exit 0: all of it holds. Exit 1: the save is proven, and case 4 or 5 does not hold. Exit 2: the save, or the run itself, proves nothing: also after an unexpected error, a wrong call, a cut answer or a restart during the run, and when the clocks of the board and of the computer differ by more than a minute. Each fault is printed with its device, a loss with exit 2 too.
7. One folder serves all runs, so a loss stays in sight until it is repaired; a board's files leave it only after a delete on that board, or when the operator accepts its loss. The header of the program says so. In a folder without an earlier export that counts it says that there is nothing to compare with: exit 0 then stands for cases 3 and 4 alone.
8. The tests show cases 1 to 7 against a model board on the same computer. Each stop and each loss is planted once, among them: a read that fails, whose printed line holds no login; a key count that never ends, while one that ends late passes; an earlier run of the hour whose save was not good; a loss after a `refused` delete, in `BoardCheck.test_a_refused_delete`; a value that became empty, or changed by half a degree; windows that only the `evicted` of another device would excuse. The fields of the model are held against the third file (`AGENTS.md`, "Code Review Checklist", item 11).

An export by hand

9. `history_backup.py export` creates its `--out` file exclusively, after its last read of the board as today (`:357`): a path that exists gives a non-zero exit and keeps its content. The test `ExportTests.test_export_never_replaces_a_file` in `tests/scripts/test_history_backup.py` shows it. Nothing is cleaned up: a write that fails leaves its file as today, and the next try takes a new name.
10. `scripts/change_sensor_number.py` no longer says that a change of the sensors makes the stored history invalid (`:48`), and no longer tells the operator to delete it and to import it again (`:136-139`, and the import in `:140`): the store keeps each device under its own id, so the history of the others stays. The export before the change stays too, and its two lines (`:51`, `:131`) name `<esp-ip>-<date>-<time>.csv`: with the fixed name of today the export before a second change is refused.

## Tier, limits, targets

- Tier: standard
- Actions that cannot be undone: none
- Limits: everything outside Paths. In `history_backup.py` and `change_sensor_number.py` only cases 9 and 10; every test of today stays.
- Targets: none. No board is contacted in this step.
- Production targets: none
- Budget: one 5-hour window of the coding session. Reached: the step returns to be cut smaller.

## Preconditions

```sh
test -f records/screen.md   # the screen is on main: no other step starts before it
grep -q -F '| PLAN-141 |' Docs/decisions/decision-log.md   # the row that lets the operator supply the three files is on main
test -f scripts/board_check.py && test -f tests/scripts/test_board_check.py && grep -q -x -F .status.min_free_heap tests/fixtures/board-check-fields.txt   # the three files are in place, and a board answered the third: the model of the tests has no such field
test "$(grep -c -F "args.out.open('w'" scripts/history_backup.py)" = 1   # case 9 is due
bash scripts/preflight.sh
```

## Acceptance checks

```sh
python3 -m unittest tests.scripts.test_board_check.BoardCheck.test_a_refused_delete tests.scripts.test_history_backup.ExportTests.test_export_never_replaces_a_file   # cases 3 and 9; it fails without either test
test "$(grep -c -F '<esp-ip>-<date>-<time>.csv' scripts/change_sensor_number.py)" = 2 && ! grep -q -e delete-data -e 'backup.py import' -e invalidate scripts/change_sensor_number.py   # case 10
bash scripts/preflight.sh   # all other tests of cases 1 to 9
```

Evidence from the deployed or released product: none: nothing is deployed or released. The third file comes from the operator's own run of the program on a board.

## Paths
- scripts/board_check.py
- tests/scripts/test_board_check.py
- tests/fixtures/board-check-fields.txt
- scripts/history_backup.py
- tests/scripts/test_history_backup.py
- scripts/change_sensor_number.py
- records/board-check.md
