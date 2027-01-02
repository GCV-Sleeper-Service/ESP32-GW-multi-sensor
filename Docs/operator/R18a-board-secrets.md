# R18a: v7.7.1.5, new board secrets

_**This page is the record of a finished step. Nobody acts on a board by it:** `AGENTS.md`, "Device Testing", counts now._

_Operator guide: one page for one step. Written 2026-12-08 by the planning session for R18a (SEC-004, PLAN-050 to PLAN-055)._

## What this step does

Until now every board on project firmware had the same native API key, which is in the public repository, and no OTA password: anyone on the LAN could upload firmware to it. The management login is also in git history. This step gives each board its own API key and its own OTA password, read from your git-ignored `firmware/secrets.yaml`, and changes the management login. Old values stay in git history, but after this step they no longer open .173, .189 and .191.

| Change | What it gives you |
|---|---|
| `firmware/esp32-c3-multi-sensor.yaml`, `scripts/render_sensor_config.py`, the two bootstrap YAMLs | `!secret` names in place of the key and the passwords |
| `scripts/device-test-v7.6.0.1.sh`, `-2.sh`, `-3.sh` | They take the login from `$ESP_USER` and `$ESP_PASS` |
| `config/aggregator-agg-s3-16m-1.json.bak` | .191 polls .189 alone; .170 leaves its list |
| `.github/workflows/ci.yml` | CI makes up two test values for the C3 build at run time |
| `secrets/secrets-example.yaml` | The names, with placeholders |
| Version files and generated files | v7.7.1.5 everywhere |
| `AGENTS.md`, decision log, plan of record, SEC-ADR-001, `CURRENT-STATE.md`, changelog, session log, record | The documents of the step and your decisions of 2026-12-05 to 2026-12-08 |

The step is LOW. The PR gets the inline round (Copilot and Gemini; Codex's automatic review may post too), reviews A and C, then review B in Google Antigravity with Gemini 4 Neon. Every review runs outside the build host. It closes issue #250.

Your decisions (PLAN-050 to PLAN-055, SEC-004):
- .170 stays on v7.7.1.3 on the LAN, with no reflash. No step flashes, tests or polls it.
- A board without the resources for the plan retires on its last working firmware.
- No standing 24-hour wait. Nothing in this step needs a soak.
- R17's WROOM export at 60 % NVS fill is a recorded coverage gap.
- R18a gives new secrets to .173, .189 and .191. The test boards .180 and .184 get them when they next get project firmware.
- The build host's `gh` uses a fine-grained token for this repository only.
- 2026-12-08: .191's build has one satellite slot. Adding a satellite from the dashboard then answers "Satellite list full" until a later build has more slots.
- 2026-12-08: review C runs on this step.

## Words on this page

| Word | Meaning |
|---|---|
| You | The operator |
| The agent | The coding agent on the LXC, with the harness and the model that the gate record names |
| The planning session | The session that wrote and checks the prompt |
| The setup file | `/root/Planning-Workflow/steps/R18a/r18a-setup.txt`: the file that starts the agent |
| The dispatch paragraph | The text that the planning session gives you in chat: the path of the setup file and its SHA-256 |
| The gate record | `/root/Planning-Workflow/steps/R18a/r18a-gate-record.md`: your first comment on the PR |
| The secrets file | `/root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml`, git-ignored |
| The old login | The management user and password that the boards have today |
| The new login | The user and password that you put in the secrets file in step 4 below |

## Before you start

All of this is on the build host, in one sitting, before the dispatch. No step prints a secret. Never paste a value into a chat, a PR or a command.

1. Pull the planning repository:

```bash
git -C /root/Planning-Workflow pull --ff-only
```

2. Keep a copy of today's secrets file, readable only by root. It holds the old values, which the recovery below needs:

```bash
install -m 600 /root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml /root/secrets-before-R18a.yaml
```

3. Save the old login for the agent's checks:

```bash
grep -E '^gateway_mgmt_(username|password):' /root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml > /root/esp-old-login.yaml && chmod 600 /root/esp-old-login.yaml
```

4. Set the new login. Open the secrets file in an editor and give `gateway_mgmt_password` a new value of 12 to 64 characters, in quotes, made only of letters, digits and the four characters `. _ ~ -`; you may change `gateway_mgmt_username` too, with the same characters and at most 32 of them. The firmware puts the login into C++ text, where a quote, a backslash, `$` or `{` would break the build or change the password; the block `secrets` refuses them. Store the new login in your password manager: the dashboards ask for it.

```bash
nano /root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml
```

5. Add the per-board API keys and OTA passwords of .173, .189 and .191. The tool makes random values, writes them into the secrets file, and prints only their names. It never replaces a name that is already there:

```bash
python3 -I /root/Planning-Workflow/steps/R18a/new-secrets.py /root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml
```

It prints `added api_encryption_key_esp32_c3_multi`, `added ota_password_esp32_c3_multi` and the same for `sat_s3_4m_173` and `agg_s3_16m_1`, then `secrets file: 6 names added, mode 600`.

Keep a copy of the new file, readable only by root. After the first upload of R18a, every later upload to .173, .189 and .191 needs its OTA passwords; without them a board needs a USB flash:

```bash
install -m 600 /root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml /root/secrets-after-R18a.yaml
```

Also keep a copy off the build host, in your password manager: a copy on the same disk does not survive the loss of the disk.

6. Install the login loader of this step. It loads the new login from the secrets file into `$ESP_USER` and `$ESP_PASS`, and the old one from `/root/esp-old-login.yaml` into `$ESP_OLD_USER` and `$ESP_OLD_PASS`, every time a shell starts:

```bash
install -m 644 /root/Planning-Workflow/steps/R18a/esp-login.sh /root/esp-login.sh
```

7. Start a new agent session (Codex in VS Code), and ask it to run this one line and show the whole output:

```bash
bash /root/Planning-Workflow/steps/R18a/agent-check.sh
```

The lines must read: 1 `c96d16b…`; 2 `gh is logged in`; 3 to 6 `is set`; 7 `the new and the old password differ; the new one has 12 to 64 allowed characters`; 8 and 9 `writable`; 10 `Version: 2026.4.1`; 11 `parent codex`; 12 `BASH_ENV is /root/esp-login.sh; /root/esp-login.sh readable`; 13 `3 API keys, 3 OTA passwords`; 14, 15 and 16 `old login HTTP 200, version v7.7.1.4; new login HTTP 401`; 17 `yaml works`. Any other line: send the output to the planning session.

8. The CI runs on `main`: ESP32 Gateway CI run 1150 and Browser Tests run 587 ran on `c96d16b` on 2026-12-05 and count until 2026-12-12 (PLAN-034). After that day, start both from the Actions tab on `main` first.

## Steps

1. Paste the dispatch paragraph into the agent session.
2. When the draft PR exists, post the gate record as your first comment:

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R18a/r18a-gate-record.md
```

3. Stay at the build host while the agent flashes .173, then .189, then .191 (Task Group 5, about 40 minutes). Between the upload of .189 and the upload of .191, .191 cannot read .189 for a few minutes: that is expected.
4. When the agent ends its turn with `Waiting: ... Resume with: <line>`, paste that line when the wait is over: about 10 minutes for the inline reviewers, or when every check on the PR is green.
5. After the inline round: start reviews A and C, each in its own session outside the build host, with the common part and its part of `prompts/phase7/v7.7.1.5-review.md`. Save each answer, post it, and paste the review line (below) to the agent.
6. Review B: run `bash /root/v7715/v7.7.1.5-checks.sh reviewb <PR#>` on the build host. Give its one line to Gemini 4 Neon in Google Antigravity on another machine. Save the answer as `/root/v7715/reviewb-<PR#>/answer.md`, run `bash /root/v7715/v7.7.1.5-checks.sh reviewb <PR#> answer`, post `/root/v7715/reviewb-<PR#>/comment.md` with `gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/v7715/reviewb-<PR#>/comment.md`, and paste the review line to the agent. Nobody posts on the PR between the two blocks.

Steps 2 and 6 need the build host, the PR and your login; the planning session checked them against the GitHub CLI manual and the check file.

## The review line

```text
Please analyze the code reviews and comments for the PR. Assess if they are warranted, if yes, implement necessary fixes. Post a comment summarizing your assessment.
```

## Before you merge

- The agent's last comment is `body final PASS at <commit>`, and that commit is the head of the PR.
- Every check on the PR is green.
- The PR body shows, for .173, .189 and .191: `dev <IP> after` with `new login 200, old login 401`, and `ota PASS: <IP> asks for a password and accepts ota_password_<name>`; and `reboot PASS` for .191.

## After the merge

1. Tag and update the checkout:

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

Tag `v7.7.1.5` on the merge commit, as for earlier steps, and check that #250 closed.

2. Remove the old login from the build host:

```bash
rm /root/esp-old-login.yaml
```

3. Keep `/root/secrets-before-R18a.yaml` until R9 merges, then delete it. Keep `/root/secrets-after-R18a.yaml` and the copy in your password manager for as long as the boards run these values.
4. Every later upload to .173, .189 and .191 needs the OTA password that the secrets file holds now. Never change those six values: ESPHome uses the password of the secrets file for the upload, and a board with another password refuses it (ESPHome's OTA page: "the configured password is used for both compiling and uploading").

## If a board does not start

If a board does not answer 300 s after its upload, or starts again and again, the agent stops. Flash v7.7.1.4 over USB with the old secrets, as `Docs/operator/R8-restore-budget.md`, "If a board does not start", shows for v7.7.1.3, with two changes: `v7.7.1.4` in place of `v7.7.1.3` (also for .191), and `/root/secrets-before-R18a.yaml` in place of the checkout's secrets file in the second line. These lines need the build host, the board and its port. The board then runs v7.7.1.4 with the old login. Paste the boot log or the agent's comment into the planning session; do not merge.

## If something goes wrong

| What you see | What you do |
|---|---|
| `⛔ CHECKPOINT FAILED` | Paste the agent's comment into the planning session. |
| `secrets` or `§2` stops on the secrets | Fix the secrets file or the login loader as its line says (steps 3 to 6 above), then paste `Run the block secrets again.` in the same agent session: its shells load the files again through `BASH_ENV` at each command. Start a new agent session only if you changed the `BASH_ENV` setting itself. Never paste a value. |
| `dev <IP> before` says the board answers 200 to the new login | The new login equals the old one. Repeat step 4 above. |
| `dev <IP> after` says 401 to the new login | The board did not take the new login. The agent stops. Paste its comment into the planning session. |
| `ota` says the board asks for no OTA password | The build has no password. The agent stops. Paste its comment into the planning session. |
| `ota` says the board refused `ota_password_<name>` | The board holds another OTA password than the secrets file. The agent stops. Do not change the secrets file; paste its comment into the planning session. |
| `sats` or `reboot` stops | Paste the agent's comment into the planning session. |
| An upload stops with "Authentication invalid" or "ESP requests password" | The board already has an OTA password that the secrets file does not hold. Do not change the secrets file again; paste the agent's comment into the planning session. |
| `reviewb` prints `refused` | Run no review B on this data. Paste the line into the planning session; it names the place, never the value. |
| `body` says a text holds a secret value | Delete or edit that comment or the body on GitHub at once, then tell the planning session; the value must change. |
| A check on GitHub is red | Open the run, copy the last lines of the failed step, and paste them into the planning session. |
| The agent asks for a login | Do not type it into the agent. The login reaches the agent through `BASH_ENV` from the secrets file. |

```mermaid
flowchart TD
    A["You: back up the secrets file, save the old login, set the new one, add the board keys, install the login loader"] --> B["You: agent check in a new agent session; pull; paste the dispatch paragraph"]
    B --> C["Agent: draft PR. You: post the gate record"]
    C --> D["Agent: edits, checks, C3 compile; .173 first, then .189, then .191: upload, dev after, ota; .191: sats, reboot"]
    D --> E{"Did the agent stop?"}
    E -- "yes" --> F["You: send its comment to the planning session"]
    F --> D
    E -- "no" --> G["Agent: inline round; it may end its turn to wait. You: paste its resume line"]
    G --> H["You: reviews A and C outside the build host; the review line"]
    H --> I["You: block reviewb; review B in Antigravity on another machine; check and post its answer; the review line"]
    I --> J["Agent: last round, body final"]
    J --> K["You: merge, tag, update the checkout, remove the old login"]
```
