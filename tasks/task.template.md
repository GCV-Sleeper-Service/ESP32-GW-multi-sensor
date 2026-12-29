# Task: <title>

<!-- Fill every <blank> or keep its default. Delete the comments and, at the standard tier, the three "high tier" lines.
Home: tasks/<name>.md on the protected branch (default). No product code stands here.
Size limit: 8192 bytes (default) for each file in tasks/, a design note included. Over it: split the step. Once the tooling unit limits is on `main`: the line "each 8192 tasks/" in the limits file is checked by `method-check.py sizes`, and
the gate reads the "Branch:" line, whose name no other task file holds, and the last block: only "- <path>" lines, a trailing "/" for a directory, nothing after them. No record line if the record goes into the change request. -->

Branch: <name>
Approved by: <who approves tasks>

## Goal

<What changes, and for whom.> Done means: <what can be observed when it works; if you cannot write it, the task is not ready>.

## Tier, limits, targets

- Tier: <standard (default) | high: the code or any command below does what a revert, with a redeploy, does not undo>
- Actions that cannot be undone: <none (default) | each action with its command>
- Rollback (high tier): <command | none, and why>, run once on <the target where it is most likely to fail> before a production target changes
- Before each action (high tier): the independent review of the diff, then the go of <who gives it>
- Design note (high tier): <its file in tasks/>
- Limits: <what must stay as it is; default: everything outside Paths>
- Targets: <none (default) | each environment, data store or registry the step may act on>
- Production targets: <none (default) | each one>
- Budget: <none (default) | an amount in a unit the project can read; reached: a smaller scope, or a returned step>

## Preconditions

<!-- Commands that fail when the step cannot start: the expected value stands inside the command. -->

```sh
<build command (default, where there is a build)>
test "$(<command>)" = "<expected value>"
```

## Acceptance checks

<!-- A few commands that call scripts already in the repository; each exits non-zero when the behavior is missing. Anything longer is a test in the project's suite, added in this step's diff: no check code for one use. A check observes: a command that changes a target is named above, as a target or as an action that cannot be undone. -->

```sh
<command>  # <the behavior it shows>
```

Evidence from the deployed or released product: <command | none (default): nothing is deployed or released>

## Paths
- <path/to/file>
- <path/to/directory>/
- records/<name>.md
