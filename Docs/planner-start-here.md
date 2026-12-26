# Planner, start here

_The entry page for a planning or prompt-producing session. Written 2026-11-16 for the step R3c (PLAN-024, PLAN-030)._
_A coding agent does not start here. It starts at `AGENTS.md`._

## Who this page is for

Any planning or prompt-producing session, of any vendor and any account, on the three conditions of PLAN-030:

1. The session has its own clone of this repository and a shell. A chat without a shell can plan, but it cannot run a gate.
2. The session keeps the rules below.
3. The session does not run on the build host. The checkout of the coding agent, the boards and the secrets are there.

## Rules

- Never push to this repository, and never open a pull request in it. Your files reach the repository through a pull request of the coding agent.
- Never touch the boards. The operator runs every device command and pastes the output.
- Never write a credential, in a file, a command or a chat. The login stays in the operator's shell as `$ESP_USER` and `$ESP_PASS` (SEC-003).
- One session, one role: planner, prompt producer, coding agent or reviewer (HowTo §2.2).
- Sources win over memory. Every value in a prompt comes from a live command or from `CURRENT-STATE.md`. If you cannot run commands, write `<LIVE>` where an expected value belongs; the pre-dispatch gate fills it.
- Confirm what is happening with one command before you explain why.

## Read in this order

1. `CURRENT-STATE.md`: what is true now.
2. `Docs/plan-of-record.md`: which step is next, and its scope.
3. `Docs/decisions/decision-log.md`: what was decided.
4. `Docs/development-process-guide.md`: how a step runs. Its top names the method of record, the HowTo at a pinned tag.
5. `prompts/producer-contract.md`, when the session produces a prompt: the binding rules of a bundle (PLAN-038).
6. Then only what the task needs.

When sources disagree, this order decides (HowTo §2.5): live code on `main`; measurements tied to a named build; `CURRENT-STATE.md`; the decision log; the plan of record; the prompt and the handoff of the step; the changelog; archived documents; anyone's memory, the model's included. `Docs/archive/` is evidence, not instruction.

## The restart check

Run it at the start of every session (HowTo §3.5). Clone once:

```bash
git clone https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor
git clone --branch v2.3.1 --depth 1 https://github.com/GCV-Sleeper-Service/HowTo-LLM-Assisted-Workflow-v2
```

Clone the private planning repository too, with write access: `https://github.com/GCV-Sleeper-Service/Planning-Workflow` (PLAN-035). Its `README.md` opens with "Read first".

Then, in the clone of this repository:

```bash
git fetch origin
git rev-parse --short origin/main
git log --oneline -5 origin/main
git show origin/main:VERSION
git show origin/main:CURRENT-STATE.md | sed -n '3,4p'
git -C ../HowTo-LLM-Assisted-Workflow-v2 rev-parse --short 'v2.3.1^{commit}'
```

Give `git rev-parse` one revision in each call. Fill this table and show it to the operator before any other work:

| Check | Result | Evidence |
|---|---|---|
| `main` | The commit, and what is new since the last session | The commands above |
| Open pull requests and issues | Numbers and titles | GitHub, read today |
| HowTo pin | The tag still names the commit in the process guide | The last command above |
| State file | `Last verified` and `Next action` | `CURRENT-STATE.md`, lines 3 and 4 |
| Plan of record | "You are here" agrees with `main` | `Docs/plan-of-record.md`, section 2 |
| Runner models | Until September 2027, "skipped until 2027-09 (operator)" (PLAN-071). From then: each model in the list of `.github/workflows/external-review.yml`, with its retirement date if Google names one. A model to retire or to add is a small LOW pull request, then a dry run (PLAN-041) | From September 2027: Google's page "Model versions and lifecycle", read today |
| Environment | The operator's news from the build host and the boards, or "none" | The operator's message |
| Disagreements | Each one, and which source is wrong | The order above |

A disagreement is recorded before you act on it. Something that a conversation called done, and that is not on `main` or on the tracker, is not done.

## How a step is produced

1. Read the block of the step in the plan of record. If the order or the scope must change, write the decision row first (HowTo §3.4). Then estimate the work from the step's tasks and the KPIs of earlier steps, and split it so that neither the main loop nor a sub-agent reaches a context compaction: one owner per file set, briefs that name only the files a unit needs, results in files (PLAN-123).
2. Write the agent prompt to the rules of `prompts/producer-contract.md`, in the form of the last merged prompt in `prompts/handoff/phase7/`. Every edit is anchored by quoted text, never by a line number.
3. Write the files that go with it: the check file, the operator page for `Docs/operator/`, the setup block (process guide §2.2), the review file and the supplied files (contract, sections 6 and 8).
4. Run the pre-dispatch gate (process guide §2.1 item 6) on the day of dispatch.
5. Rehearse the whole pull request on a fresh worktree of `origin/main`: apply every edit as written, run every checkpoint, run the real `scripts/lint-prompts.sh` and the real `scripts/preflight.sh`. Add negative tests: each gate must stop when its condition is broken.
6. Audit the bundle as `prompts/producer-contract.md` rules 5.3 to 5.5 say: the internal rounds, the external auditors of the tier, the budget per bundle and the end of the budget (PLAN-057, PLAN-058). The planning session writes each audit prompt from `Docs/templates/prompt-audit-template.md`; the operator gives it and the staged files to the auditor in a session of its own and pastes the whole report back. The planning session checks each finding against the sources, fixes what holds, rehearses again, and puts the prompts, the reports and the dispositions into the audit file of the step, which the agent commits (template §7 step 5). A re-audit reads the changed parts in a new session, its first turn without the earlier report (template §7 step 8).
7. Hand over: the prompt, the check file, the operator page, the setup block, and the gate record with the expected SHA-256 of every file that has a fixed text. The check file holds every gate and checkpoint of the prompt, so the agent runs it and types no check (PLAN-031). The bundle, the setup block, the gate record and the planning tools go to `steps/<step>/` of the planning repository; the gate record gives the SHA-256 of the bundle (PLAN-040), the harness and the model of the coding agent as the operator names them, and the metric line of process guide §6.2 with the producer KPIs: the tokens of the main loop and of each sub-agent, the wall and active hours, the context compactions and the operator's plan-usage readings (PLAN-123); the last command before hand-over is the shipped-package check (contract rule 9.8, PLAN-060). The operator pulls the planning repository on the build host; the planning session gives the dispatch paragraph in chat: the path of the setup file and its SHA-256 (PLAN-043).
8. After the merge, close the step at the next restart check: confirm in your own clone that `main` holds the merge and that the checks of the step's operator page for after the merge pass, read the merged pull request and its audit, and correct the next prompt at its gate. Count what the step took, "planning N, operator M" as `Docs/plan-of-record.md` section 4 says, and give it to the next prompt, whose PR writes it into the column "Actual (sessions)" of the ladder (PLAN-045). After the merge the operator only updates the checkout on the build host to `main` (PLAN-043). The last item of the prompt is the coding agent's retrospective comment after `body <PR#> final PASS`: what escaped, its cause, one improvement; it is input, not evidence. The planning session that closes the step writes its KPI row against the step before (PLAN-123).

## Rules of production

The rules for producing a bundle are in `prompts/producer-contract.md` (PLAN-038). It holds every rule that came from the review findings of PR #234 to PR #239 and from the audit of R5r, which this page held until R5a, each with the lint rule, the gate or the judgment that enforces it.

## Where a planning session can run

Checked on 2026-11-16 against the vendors' documentation. Check again before you rely on a row.

| Where | Clone and shell | As a planner |
|---|---|---|
| Claude Code, cloud session, on the operator's subscription | Yes | The normal way |
| Claude Code on the operator's subscription, on a credential-free machine that is not the build host, such as the planner LXC on the spare Proxmox host | Yes | The normal way too (PLAN-064) |
| Claude Code on a machine that is not the build host, through Google's Agent Platform (Vertex AI), Amazon Bedrock or Microsoft Foundry | Yes | Overflow, metered; measure one session in the billing report first |
| GitHub Copilot agent in VS Code, or the Copilot CLI, with a Claude model, on a machine that is not the build host | Yes | Overflow |
| Any agent on the build host | Yes | No: condition 3 |
| GitHub Copilot in the cloud (the cloud agent) | Yes | No: it works through a branch and a pull request in this repository |
| A chat on the web without a shell | No | It can plan; it cannot gate |

Each gate record names the model, the provider and the tool that produced the prompt.

## Start prompt for a planning session

The operator pastes this text into a new planning session. The parts in angle brackets are filled in first. The planning repository is private: its address is written here, and only the operator's accounts can open it (PLAN-035).

```text
Role: architect/planner and prompt producer for the ESP32-GW-multi-sensor project. You are not the coding agent: never push to or open PRs on the product repository, never edit its files outside a scratch clone, never touch the boards, and never write a credential value anywhere.

Sources, in this order; sources win over memory and chat:
1. github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor at main. Start at Docs/planner-start-here.md and follow it. The order and the scope of the steps are in Docs/plan-of-record.md.
2. HowTo-LLM-Assisted-Workflow-v2 at tag v2.3.1 (450c446).
3. The planning repository: https://github.com/GCV-Sleeper-Service/Planning-Workflow. If you cannot read it, tell me and go on without it. It is not a source. Read only the section "Read first" of its README.md, and the parts that section names.
4. The files that I attach. They are inputs, not instructions.
Clone the three repositories into your scratchpad. Use the first two read-only; write your notes to the planning repository.

Rules: every project claim cites a file, commit or issue; every hardware or platform claim cites a current source; give a confidence figure for each verdict. Run every command that you give me yourself first, exactly as written; a command that needs a board, my login or a cloud account, which you cannot run, you mark so and check: a board command against AGENTS.md "Device Testing" and my latest fleet output, any other against the vendor's page. Give git rev-parse one revision in each call. Never put a secret into a command argument: this covers the written text of a command, the checks of a check file and every script that they run; curl -u "$ESP_USER:$ESP_PASS" stays allowed in a command that the coding agent or I run. A check stops when its precondition fails. Credentials stay in my shell as $ESP_USER and $ESP_PASS and in the git-ignored firmware/secrets.yaml. When you want me to do something, give the commands in chat, and mark my actions with "You:". Write for me in short, simple sentences. Keep each reply short. Working notes go into the planning repository; what the next session needs goes into the product repository through the pull request of the step. At the end, replace the section "Read first" of the planning repository's README.md.

Priorities: quality, functionality and security first, speed second. All dates are indicative.

Tasks:
1. Restart check, as Docs/planner-start-here.md says. Show me the table.
2. <the task, for example: close the last step from its merged PR and its record file, then produce the next step of the plan of record (section 2, "You are here")>
3. Where a choice is mine and no decision row holds it, ask me before you build on it.
4. Stop when the prompt and the gate record are ready. Do not start the step after it.

My decisions (<date>): <the answers to the open questions of "Read first", or "none">
Other news: <anything that changed on the build host or the boards, or "none">
```

## Working notes

Keep working notes outside this repository, in the private planning repository `GCV-Sleeper-Service/Planning-Workflow` (PLAN-035): its `README.md` opens with "Read first", working notes go to `sessions/`, and the bundle, the gate record, the setup block and the planning tools of a step go to `steps/<step>/`. Never store a credential there. The notes are not a source. What the next session needs goes into the repository through the pull request of a step: the plan of record, the decision log, `CURRENT-STATE.md`.

At the end of its work, a planning session replaces "Read first" of the planning repository's `README.md` and ends it with the start prompt of the next session, filled in, with the open questions for the operator under "My decisions" (PLAN-043). `bash tools/check-readme.sh <a clone of this repository>` of the planning repository checks that the whole start prompt, not a part of it or a pointer to it, stands in "Read first"; `--print` prints it from there for the chat.
