# Development Process Guide — ESP32-GW Multi-Sensor Gateway

_Version 1.0 — 2026-05-06 (Phase VY)_
_Of this guide section 7 is left: CI and the agent instruction files. Sections 1 to 6 are in git history: `git show 166b4bb:Docs/development-process-guide.md`._
_Method of record: `Docs/development-routine.md`; the guards are in `AGENTS.md` (PLAN-132)._

---

## 7. CI and Automation

### 7.1 CI Path Filtering

The CI workflow (`.github/workflows/ci.yml`) has two jobs (`tasks/ci.md`). `build` runs once for each of the boards `c3`, `c6`, `s3` and `agg`, side by side: `scripts/build-board.sh` compiles the firmware of the board, and the job fails when the build changed a file that git holds. After it `c3` runs `tests/host/run-host-tests.sh`, and `c6` runs `tests/host/run-xver-test.sh` against the tag in `tests/host/old-version.txt`. `preflight-and-compile` waits for `build`, builds nothing, runs preflight and the checks of the rule files, and fails unless all four builds passed.

Both jobs run on every pull request to `main`, documentation-only ones too: branch protection requires the check `preflight-and-compile`, and a required check that a path filter skips blocks the merge (PLAN-020). On a push to `main` the workflow still runs only for changes to code, config, scripts and build files.

The job `build` takes a fast path for documentation (PLAN-028). Its step "List changed paths" reads the paths that the pull request changes. When every path is under `Docs/` or `prompts/`, or is `README.md`, `CURRENT-STATE.md`, `AGENTS.md`, `CLAUDE.md`, `.github/copilot-instructions.md` or a file `.github/instructions/*.instructions.md`, no later step of `build` runs: no install, no compile and no host test. `preflight-and-compile` runs in full. Any other path, an empty diff, a push to `main` and a manual run take the full job.

Every workflow runs on `ubuntu-24.04`, not `ubuntu-latest`, so the operating system of a job changes only through a pull request (PLAN-034). `ci.yml`, `browser-tests.yml` and `prompt-lint.yml` can also be started by hand from the Actions tab (`workflow_dispatch`); `pr-body-check.yml` cannot, because it checks a pull request. A manual run of `prompt-lint.yml` lints every prompt without a baseline, so it fails while old prompts hold violations.

### 7.2 Agent Instructions Files

`Docs/development-routine.md` holds the method and `AGENTS.md` the guards (PLAN-132). The other files point to `AGENTS.md` and repeat a rule only where their reader needs it. The files of the table below and `Docs/development-routine.md` share one limit in bytes (PLAN-139), and a PR that changes a rule changes every file that states it (PLAN-029).

| File | Who loads it by itself (vendors' documentation, checked 2026-11-16) |
|---|---|
| `AGENTS.md` | Codex; GitHub Copilot (code review and cloud agent on GitHub, VS Code chat, CLI); Claude Code through the import line in `CLAUDE.md` |
| `CLAUDE.md` | Claude Code; GitHub Copilot (code review and cloud agent on GitHub, CLI). Not Codex |
| `.github/copilot-instructions.md` | GitHub Copilot only, in every Copilot feature |
| `.github/instructions/*.instructions.md` | GitHub Copilot only (code review and cloud agent on GitHub, VS Code chat, CLI); `applyTo` names the paths |

No file copies a part of `AGENTS.md` any more: `.gemini/styleguide.md` is gone with the inline review that read it (PLAN-137). Copilot's code review reads the instruction files from the head branch of the PR, so a PR that edits one of them changes its own Copilot review.

### 7.3 Verifying Agents Follow Rules

To confirm agents are consuming the instruction files:

1. **Copilot inline review:** On the next PR, check if review comments reference project-specific rules (deferred task pattern, generated file warnings). If Copilot flags a generated file edit or mentions `authFetch()`, the instructions are working.
2. **Agent execution in VSC:** Ask the agent "What files should you never edit directly?" It should list the generated artifacts.
3. **CI on pull requests:** Submit a docs-only PR. The `preflight-and-compile` check must start; if it does not, the merge stays blocked (PLAN-020).
4. **Path-specific instructions:** Submit a PR touching `firmware/core/`. If Copilot mentions assembly script or deferred task pattern, the firmware-specific instructions are being consumed.

If any of these checks fail, verify the instruction files are committed, correctly named, and in the right locations.

---

_This document is updated at every phase closure to reflect process improvements._
