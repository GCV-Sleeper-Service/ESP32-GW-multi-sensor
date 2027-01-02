# The paths of a pull request without a task

The job `gate` holds each branch that no open task on `main` names to this list, as `main` has it (`.github/workflows/gate.yml`). It has the form of a task because `scripts/scope-gate.py` reads it. Its `Branch:` line is the name that the job gives the gate; no branch can have it, because it holds a blank.

Branch: no task

## Paths
- Docs/
- prompts/
- README.md
- CURRENT-STATE.md
- AGENTS.md
- CLAUDE.md
- .github/copilot-instructions.md
- .github/instructions/
- REVIEW.md
- tasks/
- scripts/limits
