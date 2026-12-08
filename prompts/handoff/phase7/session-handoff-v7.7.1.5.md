# Session handoff - v7.7.1.5 (R18a)

_Written 2026-12-08 by the planning session for R18a (SEC-004, PLAN-050 to PLAN-055), from the template of HowTo v2.3.1 `templates/session-handoff.template.md`. Amend it inside any later PR that changes these assumptions._

## State snapshot this step was written against

| Item | Value | Source |
| --- | --- | --- |
| Version on main | 7.7.1.4 | `VERSION` |
| Commit on main (SHA) | `c96d16b` at production; the pre-dispatch gate records it again on the day of dispatch | `git rev-parse --short origin/main` |
| Last verified | 2026-12-05: .189's later writer check PASS on v7.7.1.4; .173 and .191 on v7.7.1.4 (operator fleet 2026-12-05) | `CURRENT-STATE.md`, line 3 and "Board Fleet" |
| Deployment targets (name → address → deployed version) | `sat-s3-4m-173` → 192.168.120.173 → v7.7.1.4; `esp32-c3-multi` → 192.168.120.189 → v7.7.1.4; `agg-s3-16m-1` → 192.168.120.191 → v7.7.1.4. Not a target: `sat-esp32-4m-170` (v7.7.1.3, retired, PLAN-050); `sat-c5-8m-180` and `sat-c6-4m-184` (v7.6.10.1, PLAN-054) | `CURRENT-STATE.md`, "Board Fleet"; the operator's `fleet` output on the day of dispatch |
| Measurements this step depends on | Compiled by the planning session on 2026-12-08 with ESPHome 2026.4.1, placeholder secrets: `main` C3 RAM 60,676 B, flash 1,442,952 B; with the reference change of this step C3 RAM 60,708 B, flash 1,444,158 B; S3 (.173) RAM 67,020 B, flash 1,316,239 B; aggregator (.191) RAM 98,408 B, flash 944,407 B. R8's aggregator build had RAM 111,072 B with two satellite slots | the gate record of R18a; `steps/R8` of the planning repository |

## What this step does

- Gives each board its own native API key and OTA password as `!secret` entries of the git-ignored `firmware/secrets.yaml`: `api_encryption_key_<name>` and `ota_password_<name>`, `<name>` being the esphome name with `-` written as `_`; the two bootstrap YAMLs also take `fallback_ap_password_<name>`.
- Changes the management login of .173, .189 and .191 in one sitting; the aggregator sends its own login to its satellite, so all three get the same new login.
- Adds an OTA password to boards that had none (RV-09).
- Makes the three device-test scripts take the login from `$ESP_USER` and `$ESP_PASS`.
- Takes .170 out of .191's compile-time list; .191's build then has one satellite slot, and at its first boot it replaces its saved list of two satellites by the list of .189 alone.
- Lets CI build the C3 with two values that it makes up at run time.
- Writes the decision rows PLAN-050 to PLAN-055 and SEC-004, the amendment 2026-12 of SEC-ADR-001, and the plan of record without .170.

## What this step does NOT do

- No firmware fragment changes; no partition change (PLAN-015).
- No step touches .170, .180 or .184.
- No OTA encryption: ESPHome 2026.4.1 offers only the password (PLAN-016); encryption needs ESPHome 2026.9.0 or newer, and the upgrade spike U1 looks at it.
- No 24-hour reading (PLAN-052).

## Risk tier and why

LOW (plan of record, row 12): configuration and scripts, no code path of the firmware changes. The risks are operational: a secret that leaks into a text of the PR, and a board that an OTA password locks out of later uploads. The prompt is intent style; the names of the secrets, the six lines of the test scripts and the line of CI are fixed.

## Critical rules that apply

- SEC-003 and SEC-004: no login, key or password in any file, command or PR text; the blocks read them in one process.
- PLAN-050 and PLAN-054: .173 first, then .189, then .191; never .170.
- `AGENTS.md`: `esphome upload --device=<IP>` only, `esphome clean` before and after, `curl -d 'a=1'` on POST.
- Rule 2, Rule 4, Rule 5 and 58, Rule 63, Rule 64 of `prompts/prompt-index-and-workflow.md`.

## Risks and mitigations

| Risk | Mitigation |
| --- | --- |
| A new secret reaches a commit, the PR body or a comment | The block `screen` checks the added lines before each push and each text before it is posted; the PRE-PR gate screens every added line for a literal and for each value of the secrets file and the login variables; the block `body` screens the PR body, the comments and the reviews |
| The OTA password of a board changes after its first upload, and later uploads fail | The operator's tool never replaces a name that is there; the operator page says never to change those values and to keep a copy; the block `secrets` checks the six entries before each compile; the block `ota` proves that each board accepts the password of the secrets file |
| The new login does not reach a board, or .191 cannot read .189 | `dev <IP> after` reads 200 with the new login and 401 with the old one; `sats` needs .189's version through .191, which only the new login gives |
| A board does not start after its upload | .173 first; the operator stands by with a USB cable; the v7.7.1.4 build with the old secrets (`/root/secrets-before-R18a.yaml`) |
| .191 keeps .170 from NVS | The build has one slot; `sats` and `reboot` check the list before and after a restart |

## Context that carries forward to the next step

- Every upload to .173, .189 and .191 now needs the OTA password of its board from `firmware/secrets.yaml`; a step that builds another board adds that board's two names first.
- The test boards .180 and .184 still run v7.6.10.1; the step that next gives them project firmware adds their names to the secrets file (PLAN-054).
- .191's build has one satellite slot. A step that adds a satellite widens `config/aggregator-agg-s3-16m-1.json.bak` and rebuilds .191.
- R9 reads issue #248 at its restart check, as before.
- The operator's process decisions of 2026-12-08 reach the repository through one documentation PR after this step and before R9.
- R9's documentation PR removes the old login from the one command of `Docs/board-measurement-protocol-v7.6.10.md` that holds it, and the WROOM (.170) column of `prompts/phase7/consolidated-audit-template-phase7.md` (audit round 1 of R18a, L13).
- Re-publish gate, item 1 of `Docs/plan-of-record.md` section 8: the operator decides how it applies to boards outside the plan before any Internet route.

## Open questions for the operator (answer before dispatch)

None. The operator decided on 2026-12-08: .191 gets one satellite slot, review C runs, the test boards .180 and .184 stay out.
