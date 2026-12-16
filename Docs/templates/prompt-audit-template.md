# Prompt-Bundle Audit Template

_Canonical audit-prompt skeleton for the ESP32-GW-multi-sensor prompt-audit gate._

- **Template version:** v2.2
- **Authority:** [Docs/archive/methodology-audits-2026-05/prompt-producing-methodology-audit-claude-opus-4.7-2026-05-10.md](../archive/methodology-audits-2026-05/prompt-producing-methodology-audit-claude-opus-4.7-2026-05-10.md) §6 (as revised by §11)
- **Worked example this template was extracted from:** [prompts/handoff/phase7/pr-233-third-independent-audit-prompt.md](../../prompts/handoff/phase7/pr-233-third-independent-audit-prompt.md)
- **CHANGELOG:** see end of this file

> **How to use this file.** Use the producer-audit tier assigned under PLAN-017 in §0 below: LOW runs lint, one internal sub-agent round with an audit prompt from this template and no external auditor (PLAN-043), and every tier compiles its embedded code on a scratch branch (PLAN-042); MEDIUM uses this template for one auditor; HIGH uses it for two independent auditors from different model families, followed by reconciliation. For MEDIUM or HIGH, copy this template to `prompts/handoff/<phase>/<bundle>-audit-prompt-v<N>.md` and fill in every `<<…>>` placeholder before dispatch. Do NOT modify this template in place when running an audit — versioning is preserved here so methodology drift is traceable. To amend the template itself, increment the template version and append a CHANGELOG entry.

---

## §0 Pre-use freshness checklist (binding before audit dispatch)

The operator (or the auditor running this template the first time on a new branch) must confirm all five checks below pass. If any fail, update the template (or the bundle) before dispatching the audit.

- [ ] §1 board fleet references match the current `CURRENT-STATE.md` Board Fleet table (no stale IPs, no removed boards, no missing additions).
- [ ] §1 doctrinal-source references resolve on the current `main` (`Docs/development-process-guide.md`, `Docs/writing-guide/methodology.md`, `Docs/llm-assisted-development-guide.md`).
- [ ] §2.B grep targets exist in the live repo at the cited paths.
- [ ] §1 input list matches the bundle's actual file set (`git diff --name-only <base>..<head>` of the bundle PR).
- [ ] Every path that the audit prompt names is listed by `git ls-tree -r --name-only <commit>` of its repository at the commit that it names.

**Risk classification (PLAN-017; determines the producer-audit gate):**

The tier is set at planning time and written in the prompt header; use the Phase 7 assignments in `Docs/development-process-guide.md` §3.1. Do not infer a different tier or auditor count from the subsystem being changed. If the tier is missing, obtain it from the producer before dispatch.

| Tier | Producer audit before dispatch | Required audit artifact |
|---|---|---|
| LOW | Lint + one internal round; compile embedded code on a scratch branch | No independent audit or reconciliation file; compile evidence if code is embedded |
| MEDIUM | Lint + internal rounds within the budget of `prompts/producer-contract.md` rule 5.4, + one independent auditor; compile embedded code on a scratch branch | One audit report; no reconciliation file; compile evidence if code is embedded |
| HIGH | Lint + internal rounds within the budget of `prompts/producer-contract.md` rule 5.4, + two independent auditors from different model families; compile embedded code on a scratch branch | Two audit reports and one reconciliation file; compile evidence if code is embedded |

These producer-audit tiers do not change the PR review pipeline of `Docs/development-process-guide.md` §2.4 (PLAN-023): two inline reviewers, Copilot and Gemini (PLAN-045); reviews A and C side by side, with C required on MEDIUM and HIGH firmware steps; review B, last: Gemini 4 Neon, effort High, in Google Antigravity's `agy` CLI on the planner LXC (PLAN-076, PLAN-081), or the fallback that the step's prompt names (the runner where the PR fits its input limit, another Gemini surface of the subscription, or Muse on a step without review C), with part B of the review file (PLAN-046, PLAN-047). The auditors: MEDIUM, GPT Astra in a ChatGPT Cowork session; HIGH, GPT Astra (Cowork) and Gemini 4 Neon at effort Extra (`xhigh`) in the `agy` CLI on the planner LXC, under a second user of its own, with the sandbox on and no rule that denies commands; the operator tests that sandbox in the LXC first (PLAN-080); GPT Astra in Codex is the fallback; Muse and Gemini 4 Carbon audit no bundle (PLAN-047). A Gemini session gets two staged files, the bundle's tar and the setup file, in a folder that holds only them, and runs `sha256sum -c` on them before it reads them; never the private planning repository (PLAN-065). Documentation-only PRs run the two inline reviewers, Copilot and Gemini, with external reviewers optional.

This bundle's classification: `<<LOW | MEDIUM | HIGH>>` — justification: `<<one-sentence rationale>>`.

---

## Audit prompt body (dispatch this section to each auditor)

You are an independent auditor. A separate producer session emitted a prompt bundle (`<<bundle name / PR number>>`) targeting `<<phase / batch>>` of the GitHub repository `GCV-Sleeper-Service/ESP32-GW-multi-sensor`. The operator intends to dispatch the implementation prompts in this bundle to a coding agent on the basis of your audit.

**Your job:** find the defects of this bundle, each with its evidence and its severity as PLAN-037 defines it. For each HIGH or CRITICAL, say whether it can affect the step's behaviour, data, acceptance evidence, deployment or rollback. The producer decides each finding under `prompts/producer-contract.md` rule 5.5.

### §1 Inputs to read (in order)

1. The bundle PR file diff at the head commit: `<<https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/NNN/files>>`. Review every file change at commit `<<sha>>`.
2. The originating issue's acceptance criteria, scoped: `<<issue #NNN — sections covered by this audit, e.g. §A and §B9 only; §C-§E are separate>>`.
3. Prior audit reports the bundle was meant to address (named explicitly):
   - `<<path/to/prior-audit-1.md>>`
   - `<<path/to/prior-audit-2.md>>`
   - `<<… or "none — first audit on this bundle">>`
4. Files this bundle modified, segregated by purpose:
   - **<<acceptance §A>>:** `<<file1>>`, `<<file2>>`, `<<file3>>`
   - **<<acceptance §B>>:** `<<file4>>`, `<<file5>>`
5. Live source-of-truth files referenced by the bundle (re-grep these; do NOT trust the bundle's quoted snippets):
   - `<<firmware/core/<header>.h>>` — for `<<symbol / signature / value>>`
   - `CURRENT-STATE.md` Board Fleet table — for `<<board IPs in scope>>`
   - `<<other canonical sources>>`
6. Doctrinal sources (cite live, not from the bundle):
   - `Docs/development-process-guide.md` — especially §2.5 (in-PR mandatory deliverables, merge gate), §3.2 (checkpoint authoring rules), §3.3 (self-containedness), §4.1 (assumption audit gate).
   - `Docs/writing-guide/methodology.md` §3.10 / §4.3 (device-testing all boards; required-reading specificity).
   - `Docs/llm-assisted-development-guide.md` §1.3 / §1.4 / §2.2 / §2.5 (truth-seeking discipline; assumption audit; source-of-truth hierarchy).
   - `prompts/producer-contract.md` — the binding rules of a bundle (PLAN-038); `prompts/handoff/phase7-batch-production-prompt-v3.md` — the lessons of Phase 7 and the live-extract table of a batch.
7. The PR review thread (all rounds + inline comments) **after** you have independently completed §2 (read prior audit reports only after independent inspection — preserves auditor independence).

### §2 Required checks

For each item, run the listed verification command (or its read-equivalent) against the head commit. Pass = ✅, Fail = ❌ with citation.

#### §2.A — Doctrinal compliance (one row per acceptance-criteria item)

| Check | Pass condition |
|---|---|
| <<A1>> | <<grep / live-file read; pass condition stated as a query, not assertion>> |
| <<A2>> | <<…>> |
| <<…>> | <<…>> |

Mechanically verifiable. Pass condition is a literal grep or a live-file read.

#### §2.B — Cross-cutting integrity checks (lint blind-spots and pan-bundle properties)

| Check | Pass condition |
|---|---|
| C1 — Rule 61 delay value | All `pdMS_TO_TICKS(N)` references in modified files that pertain to Rule 61 use `N=<<canonical>>`, matching `firmware/core/nvs-persistence.h: maybe_yield_nvs_scan_()`. Zero hits of `pdMS_TO_TICKS(<<wrong value>>)`. |
| C2 — board IPs | Zero stale-IP references (`<<list stale IPs from prior errata>>`) in any modified file. All board references match `CURRENT-STATE.md` Board Fleet. |
| C3 — YAML filenames | All board YAML references match the canonical filenames in `firmware/boards/`. |
| C4 — pipeline order | Zero instances of `assemble-sensor-history.sh --check` ordered before `--write`; zero instances of `bundle-dashboard.sh --check` before `--write`. |
| C5 — `esphome run` | Zero `esphome run` references; all flashes use `timeout 300 esphome upload <yaml> --device=<ip>`. |
| C6 — curl timeouts | All `curl -s` lines targeting board IPs in §6 device-test blocks include `--connect-timeout 5 --max-time 10`. |
| C7 — self-containedness | No cross-prompt scope references (`see v\d`, `see other prompt`, `as defined in <other-prompt>`) in any modified prompt's §3 (Scope). |
| C8 — evidence consistency (Codex §7.4) | The bundle's §6 reviewer-check section, §7 PR-body template, §8 acceptance criteria, §9 in-PR deliverables, and any inline reviewer-checklist all require the **same** evidence. Mismatches (e.g. §6 lists C3 + WROOM but PR-body template only mentions C3) are HIGH defects. |
| C9 — lint baseline | `bash scripts/lint-prompts.sh --baseline main` exits 0; no new ERROR; EXISTING count not increased over PR base. |
| C10 — `AGENTS.md` conformity | Every instruction of the prompt, the setup file and the operator page follows `AGENTS.md` as `main` writes it (Rule 40's order included). A departure that cites only a row of this bundle is at least HIGH: the agent stops on it (PLAN-096). |
| C11 — amendment consistency | After an amendment, no fixed text (supplied rows, review checks, the record's skeleton, a count of rows) still states the old order, count or name. |
| C12 — shape checks | Each check of a code shape cites the prompt sentence that prescribes the shape; its negative tests include the plausible wrong edits (an unlock only on the error path, a variable form). |
| <<C13+ — bundle-specific>> | <<…>> |

#### §2.C — Adversarial inspection (six scenario classes — non-mechanical)

This class is explicitly NOT mechanical; it is where coherence, declaration order, unverified factual claims, scope-boundary leakage, and doctrinal drift not caught by lint surface. Read each prompt end-to-end. For each of the six scenario classes below, write out what you looked for and what you found.

1. **Compliant-but-wrong** — a prompt obeys every rule but produces incorrect output. Detection: walk file declaration order for any prompt that injects new types/functions and modifies existing call sites; mentally compile. The PR #233 H-1 (`RetentionBudget` declared after its use site) was a compliant-but-wrong defect — every other rule was followed.
2. **Evidence-theater** — a prompt requires evidence that is technically collectible but does not prove what the prompt claims it proves. Detection: for each evidence requirement in §6 / §9, ask "if the agent collects exactly this evidence, does it prove the acceptance criterion?"
3. **Scope-boundary-leakage** — the scope guard is too loose (allows agent to touch unintended files) or too tight (forbids files the agent must touch to satisfy §8). Detection: cross-reference the scope-guard whitelist against the file set §6 implicitly modifies. Includes line-number anchor drift (a `:NNN` reference that rots the moment another prompt inserts text above it).
4. **Deferred-ambiguity** — two instructions individually clear combine to create ambiguity. Detection: for each pair of constraints in §3 / §6, ask "what if both are tight at the same time?"
5. **Compliant-but-redundant / non-idempotent** — procedures that work on first run but break on re-run (insert-then-remove patterns; SIZING-log insertion that lacks a guard against double insert).
6. **Doctrinal drift not caught by lint** — subtle violations of `Docs/development-process-guide.md` §2.5 (in-PR vs post-merge framing), `Docs/writing-guide/methodology.md` §3.10 (device-testing-all-boards), or `Docs/llm-assisted-development-guide.md` §2.2 (assumption audit) that no current lint rule covers.

In addition to the six scenarios, perform these specific traces if applicable to the bundle:

- **Declaration-order trace** — for any new type/function introduced, `grep -n` it in every modified file; confirm smallest line number is the declaration.
- **Searchable-anchor check** — for any `<file>:NNN` line-number reference, confirm a re-verify-with-grep follow-on accompanies it; flag any bare line number as a defect.
- **Byte-for-byte verification** — for any inlined whitelist or canonical list, quote both the bundle's version and the canonical source in your report; a single bullet difference is HIGH.
- **Response-path trace** — for each HTTP status that the code sends, follow it through the real server's status table to the client; a fake that supplies its own status proves nothing (R12 external H1).
- **Storage-concurrency trace** — for each new read or iterator of shared storage, name the lock that covers its whole life against every write and erase, a partition's erase included; for each hand-over between tasks, the late, the blocked and the timed-out side (PLAN-097).
- **Scope-of-effect trace** — for each existing function that the prompt prescribes, read it on `main`; its effect must stay within the object of the action, such as one device (PR #262, #263).
- **Erase-identity trace** — for each erase, say how the key's owner is proven: the stored identity in the owner's meta (its `device_id`, whose FNV hash equals the key's suffix, with the right magic and version), never the derived name alone; an erase by a derived name, such as a hash, without the stored identity is CRITICAL (R12 external K1; PLAN-095, PLAN-100).
- **Log-position trace** — a check of order in a log or a body takes the first copy of a line; a repeated line must not move it.

### §3 Output format

Produce a single Markdown report titled `<<bundle name>> audit — <auditor name / model> — <date>` and commit it to `prompts/handoff/<<phase>>/<<bundle-name>>-audit-report-<auditor-slug>-<date>.md`.

Under the title, a table (PLAN-047): the model, as the interface names it; the harness or environment; the context window; the reasoning effort; the tokens read, written and thinking; whether the context was compacted, and how often; whether the session stopped on a usage limit and was resumed; the commits read. Write `not shown` where the interface shows nothing.

Required sections:

1. **Verdict** — the count of findings by severity, and for each HIGH or CRITICAL whether it can affect the step's behaviour, data, acceptance evidence, deployment or rollback (contract rule 5.5).
2. **Audit lane self-attribution** (Codex §5.2) — state which of the four lanes this report primarily covers: **Doctrine** (§2.A), **Code-coherence** (§2.C declaration-order, byte-for-byte), **Device/evidence** (§2.A device-test rows + §2.B C6), **Drift/lint** (§2.B + §2.C scenario 6). A single report may cover more than one lane; the consolidated audit package must collectively prove all four are covered.
3. **Summary table** — one row per check from §2.A / §2.B / §2.C with PASS / FAIL / N/A and a one-sentence note.
4. **CRITICAL findings** — file path, line, verbatim quote, why CRITICAL (data loss / credential exposure / unrecoverable device risk), concrete fix.
5. **HIGH findings** — file path, line, verbatim quote, why HIGH (compile failure / false evidence / missing merge-gate deliverables), concrete fix.
6. **MEDIUM / LOW findings** — same structure, lower bar.
7. **Disposition recommendation per finding** — `fix-in-PR` / `track-as-followup` / `accept-as-is`.
8. **Confidence statement** — explicit numeric confidence on (a) each HIGH finding's reality, (b) probability of additional HIGH defects missed, (c) any mechanical check the auditor was unable to run.
9. **Producer self-report verification** (Codex §11) — if the bundle PR body contains a producer self-report table, walk each row and confirm the claim against the live repo. Note any discrepancy as a finding.

> For MEDIUM, this single audit report is the audit artifact; no reconciliation file is required. For HIGH, cross-audit reconciliation is **NOT** part of this report: it is a separate artifact (see §6 below), committed only after both independent audits land.

### §4 Constraints (binding)

1. **No invented file contents, function signatures, or line numbers.** If your tooling cannot retrieve a file, the related check is `unable to verify`, not `PASS`.
2. **No proposed new functionality.** The audit is whether the bundle correctly fixes the stated acceptance criteria, not whether the bundle could do more.
3. **Quote verbatim** when claiming a defect. Paraphrasing a defect is a methodology violation.
4. **If a verdict swing depends on an unverifiable check, say so** and recommend the operator manually verify that one check before merging.
5. **Read the bundle PR body before writing the report** to avoid duplicating findings the producer self-disclosed.
6. **Read prior audit reports for the same bundle (if any) only AFTER independently completing §2.** This preserves independence; copy-paste of a peer's finding without independent confirmation is a methodology violation.

### §5 Out of scope (typical — adjust per bundle)

- Acceptance §s not listed in §1.2 (separate audits).
- Operator infrastructure (status-check configuration, branch-protection bypass, etc.).
- Phase implementation correctness of the prompts themselves once executed (those are audited by the existing PR review pipeline once the agent runs).
- Lint-rule additions (note their absence as findings, but do not block on them — they are tracked under the issue's §C / lint-rule backlog).

---

## §6 Reconciliation step (operator-orchestrated, after all peer audits land)

This section applies to HIGH only. LOW requires lint, one internal round and no audit report; MEDIUM uses its single audit report without reconciliation (PLAN-017).

Reconciliation is a separate Markdown file committed at:

```
prompts/handoff/<phase>/<bundle-name>-audit-reconciliation-<date>.md
```

The reconciliation writer (one of the auditors, designated by the operator, OR a third reviewer) must:

1. **Quote each peer's verdict** verbatim.
2. **Per-finding triage** — for every finding raised by any peer, mark one of:
   - `agreement` — this report also raised it.
   - `accept` — peer raised, this report did not, on review accept.
   - `decline` — peer raised, this report did not, declined with reason.
   - `disagreement-on-severity` — raised at different severity.
3. **List unique findings per auditor.**
4. **Update the counts** — a HIGH that no single peer raised counts like any other.
5. **Attribution table** — map each finding in the reconciled output to its source auditor.
6. **Lane-coverage proof** — confirm the consolidated peer reports collectively cover all four audit lanes (Doctrine / Code-coherence / Device-evidence / Drift-lint). If a lane is uncovered, the reconciliation writer must explicitly perform that lane's checks before completing the reconciliation.

The producer decides dispatch under contract rule 5.5. No verdict calls a further auditor: the budget of contract rule 5.4 holds (PLAN-057, PLAN-058).

---

## §7 Operator pre-dispatch checklist (GPT-5.5 §11)

Before the producer's bundle PR may be dispatched to a coding agent:

For LOW, steps 4 to 8 and the audit part of step 9 are not applicable; lint, the internal round of the note under step 4, the compile of step 9 and the project's same-day pre-dispatch gate still apply. For MEDIUM and HIGH, follow the applicable audit path below.

1. Confirm all bundle files exist on the bundle PR head commit.
2. Open the bundle PR (status: draft or ready-for-review).
3. Run `bash scripts/lint-prompts.sh --baseline main` and confirm exit 0.
4. MEDIUM: launch one independent auditor using this template. HIGH: launch two independent auditors from different model families, in parallel.
   The internal rounds of contract rule 5.4 run within its budget, the first before step 4; they do not replace the audit of step 4. PLAN-037 and PLAN-041 name the auditors.
5. Collect the single MEDIUM audit report or both HIGH audit reports as separate Markdown files in `prompts/handoff/<phase>/`.
6. Assemble the action list under contract rule 5.5.
7. Apply fixes in the bundle PR; commit and push.
8. A re-audit, HIGH's in session 2 of the budget, reads the changed parts in a new session, its first turn without the earlier report (§4 constraint 6, PLAN-037).
9. Decide each finding under contract rule 5.5; the step's audit file holds the audit prompts, the reports and the dispositions (PLAN-037). Every tier: record a successful scratch-branch compile for any embedded code (PLAN-042).
10. Dispatch only after the tier's gate is satisfied: LOW lint passes and its internal round is done; MEDIUM's single audit report is committed; HIGH's two audit reports and reconciliation are committed. Every tier has compile evidence for any embedded code (PLAN-042) and also passes the same-day pre-dispatch gate in `Docs/development-process-guide.md` §2.1 item 6; the last command before hand-over is the shipped-package check (contract rule 9.8, PLAN-060).

---

## §8 Triage heuristics for time-constrained audits (Perplexity §5)

If the operator has explicitly recorded time pressure and accepted the residual risk **AND** the bundle is MEDIUM, its auditor may run a "minimum viable audit". LOW requires lint, one internal round and no external audit:

1. **Stale-fact grep suite** (fast, objective, high-precision) — `grep -rEn '192\.168\.120\.190|esp32-wroom-32d-multi-sensor\.yaml|esphome run' prompts/`
2. **§9 doctrine checklist** (fast, objective) — verify in-PR vs post-merge framing per `Docs/development-process-guide.md` §2.5.
3. **Embedded C++ inspection** (slow but highest defect yield) — read every embedded code block; mentally compile; cross-reference each cited symbol against the live header.

§2.A row-by-row mechanical checks may be skipped under minimum-viable; §2.B C7 (self-containedness) and C8 (evidence consistency) and §2.C scenarios 1, 3, 5 must always run.

For HIGH: minimum viable is NOT permitted. Full audits by both independent auditors are mandatory regardless of time pressure.

---

## CHANGELOG

| Version | Date | Change |
|---|---|---|
| v1.0 | 2026-05-10 | Initial template extracted from `prompts/handoff/phase7/pr-233-third-independent-audit-prompt.md` and structured per [Docs/archive/methodology-audits-2026-05/prompt-producing-methodology-audit-claude-opus-4.7-2026-05-10.md](../archive/methodology-audits-2026-05/prompt-producing-methodology-audit-claude-opus-4.7-2026-05-10.md) §6 (with §11 revisions: Codex four-lane coverage, Codex severity model, Codex evidence-consistency check C8, Perplexity adversarial scenario taxonomy in §2.C, Perplexity separate-file reconciliation, Perplexity freshness checklist §0, Perplexity triage heuristics §8, GPT-5.5 operator checklist §7). |
| v1.1 | 2026-11-14 | PR #234 review fix: align auditor counts, reconciliation, dispatch and triage instructions with PLAN-017's LOW / MEDIUM / HIGH producer-audit tiers. |
| v1.2 | 2026-11-18 | R5r (PLAN-023, PLAN-037): the review-pipeline line names reviews A, B and C; a note under §7 step 9 points to PLAN-037. |
| v1.3 | 2026-11-21 | R5a (PLAN-038, PLAN-040): the doctrinal sources name the producer contract and batch prompt v3.0; a note under §7 step 4 sets the internal sub-agent audit before the external audit. |
| v1.4 | 2026-11-21 | R5a.1 (PLAN-042): embedded code is compiled on a scratch branch before dispatch at every tier, not only HIGH: the note on how to use this file, the tier table, §6, §7 steps 9 and 10, §8 and §9. |
| v1.5 | 2026-11-21 | R5a.2 (PLAN-043): one internal sub-agent round at every tier, LOW included, and HIGH at most two: the note on how to use this file, the tier table, §6, §7 (the note under step 4, the LOW paragraph and step 10), §8 and §9. |
| v1.6 | 2026-11-22 | R5b (PLAN-044): MEDIUM may run a second internal round when the first finds a new HIGH or MEDIUM: the tier table, §7 (the note under step 4) and §9. |
| v1.7 | 2026-11-24 | R6 (PLAN-046): the review-pipeline line under the tier table names the places of review B: the runner, Gemini 4 Neon in AI Studio, or Muse on a step without review C. |
| v1.8 | 2026-11-25 | R6 (PLAN-047): review B in Google Antigravity, the runner its fallback; the auditors of each tier and their sessions; public data only for a Gemini session; the header table of every report (§3). |
| v1.9 | 2026-11-25 | R6 (PLAN-048): at most three internal rounds per planning session, in place of at most two per step: the tier table, §7 (the note under step 4) and §9. |
| v2.0 | 2026-12-08 | R8r (PLAN-056 to PLAN-058, PLAN-060, PLAN-065): no zero-HIGH loop, no third auditor; findings decided under contract rules 5.4 and 5.5; two staged files for Gemini; §7 steps 6, 8, 9 and 10 follow; §9 removed for the metric line of process guide §6.2. |
| v2.1 | 2026-12-11 | R15 (PLAN-080, PLAN-081): the pipeline line under the tier table names the `agy` CLI for review B, and for the Gemini audit of a HIGH bundle the effort Extra, the second user and the folder of the two staged files. |
| v2.2 | 2026-12-15 | R13 (PLAN-101): R12's lessons: §0 the paths of the audit prompt exist; §2.B C10 to C12, the bundle-specific rows from C13; §2.C five traces (response path, storage concurrency, scope of effect, erase identity, log position). |

---

_End of template._
