# R17: v7.7.3.3, Phase 7 closure

_**This page is the record of a finished step. Nobody acts on a board by it:** `AGENTS.md`, "Device Testing", counts now._

_Operator page: one page for one step. Written 2026-12-22 by planning session 49 (PLAN-124 to PLAN-131). The lines for the dispatch and for the reviews stand in the operator's sheet, `/root/Planning-Workflow/steps/R17/r17-operator-sheet.md`, and only there. All times are UTC._

## What this step does

The history engine that ran before v7.7.2.2 leaves the firmware, and v7.7.3.3 goes onto four boards in one run. The history itself stays where it is: v7.7.3.2 and v7.7.3.3 read and write the same store.

| Change | What it gives you |
|---|---|
| The old engine is out: the oldest store with its migration, the rings' writer, the rings' restore at the boot, and the rings' reader (#222, #258) | One history store and less code. The Storage panel has no row "Migration" any more |
| Census, `GET /api/storage-stats?census=1`, with the login | The board counts all its history keys by kind and by owner. It only reads |
| #302 | An export that was cut can no longer look complete |
| #303 | A late import request from before a restart no longer fits a new import |
| #259, the reader's part | A read goes from the oldest to the newest stored window, also when the board's clock was wrong once. The clock rule itself comes after v1.0 |
| #325 | `scripts/history_backup.py import` fails when points were sent and none was written or kept |
| #324 | The manifest check refuses more than eight satellites, the number that the firmware polls |
| #322 | A sensor name or a description that breaks the generated files is refused |
| #311, #320, #316, #271 | "Export All" names a device whose request failed; the Import panel shows why it dropped every point of a file; one wording and some dead helpers go |

**The old rings: import only** (your word of 2026-12-22). On v7.7.3.2, before a board's upload, the agent takes two exports, imports the file and counts. Nothing is deleted there. The ring keys stay in flash, unread, until you delete their device one day. Until the partition step of v1.1 they cost about 4 days of history on .184 and 3 on .189 once the store is full (calculated).

**One delete, on .173 only,** after its upload: the device `first_floor` is deleted and imported back.

```mermaid
flowchart TD
  D(["You: before you start, then the sheet: dispatch"]) --> T["Agent: code, tests, four images"]
  T --> A[".184 on the old firmware: two exports, import, count"]
  A --> A2[".184: upload, checks, first hourly save"]
  A2 --> B[".173 on the old firmware: two exports, import, count"]
  B --> B2[".173: upload, checks"]
  B2 --> B3[".173: first_floor deleted and imported back, first hourly save"]
  B3 --> G1{{"Both test boards passed everything?"}}
  G1 -- yes --> C[".191 on the old firmware: two exports, import, count"]
  C --> C2[".191: upload, checks, first hourly save"]
  C2 --> L(["You: two minutes on .191's dashboard, then your line"])
  L --> E[".189 on the old firmware: two exports, import, count"]
  E --> E2[".189: upload, checks, first hourly save"]
  E2 --> R(["You: reviews A and C, then B, from the sheet"])
  R --> X["Agent: the one Codex request, last fixes"]
  X --> M(["You: check and merge, tag"])
  G1 -- no --> S(["You: read 'If the run stops'"])
  classDef you fill:#fde68a,stroke:#b45309,color:#000
  class D,L,R,M,S you
```

Rounded yellow boxes are yours. Every check that fails leads to "If the run stops", not only the one drawn.

**How to read the commands.** **You:** marks a line that needs something the planning session does not have: the build host, a board, your login (`ESP_USER` and `ESP_PASS` in that shell), a USB cable. The planning session ran those lines against a staged checkout or a fake board where the page says so, and checked the others against `AGENTS.md`, "Device Testing". It ran every other line itself, as written. Replace `<IP>`, `<TTY>` and `<PR#>` by hand. No line prints a secret.

## Before you start

1. **You:** build host, board. Run `fleet`. Expected: .184, .173, .191 and .189 on v7.7.3.2. Otherwise do not dispatch: paste the output into the planning session.
2. **You:** build host. Copy `/root/v7722`, `/root/v7731`, `/root/r14b` and `/root/v7732` to another machine, if you have not yet. The first compare after each upload reads files of these folders.
3. **You:** build host. Count those files; the line changes nothing:

```bash
ls /root/v7722/dev-192.168.120.{184,189}/after-v2-*.csv /root/v7731/trip-192.168.120.173-2026-12-16/after.csv /root/r14b/192.168.120.191-2026-12-17-after.csv /root/v7732/192.168.120.{184,173,191,189}-2026-12-20-saved.csv | wc -l
```

   Expected: `22` and no `cannot access`. Otherwise do not dispatch: tell the planning session which file is missing.

4. **You:** build host. Update the checkout and check it (run here on a staged checkout):

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

```bash
cd /root/config/ESP32-GW-multi-sensor && git status --short && git rev-parse --abbrev-ref HEAD && git rev-parse --short=7 HEAD && git rev-parse --short=7 origin/main
pgrep -af 'playwright|mock-server|unittest' || echo "no test process is running"
(exec 3<>/dev/tcp/127.0.0.1/3737) 2>/dev/null && echo "port 3737 is IN USE" || echo "port 3737 is free"
test -r firmware/secrets.yaml && echo "secrets file readable" || echo "secrets file MISSING"
test -e /root/v7733 && echo "/root/v7733 EXISTS" || echo "/root/v7733 is new"
```

   Expected: no file is listed; `main`; `4f7384f` twice; `no test process is running`; `port 3737 is free`; `secrets file readable`; `/root/v7733 is new`. If `main` is another commit, do not dispatch: the planning session renders the package again. For any other difference, paste the output into the planning session.

5. CI on `main`. ESP32 Gateway CI and Browser Tests each need a green run at most 7 days old on the day of dispatch (PLAN-034). If one is older, start it from the Actions tab on `main` first:

```bash
gh run list --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --branch main --limit 6
```

6. **You:** build host. The key for review B's link, in the shell in which you will run the sheet's review lines:

```bash
eval "$(ssh-agent -s)" && ssh-add /root/.ssh/id_review_ed25519
```

7. Keep the USB cables of .184 and .173 at hand: they get the new firmware first.
8. Note your plan usage now: the record's metrics ask for it.

Then go to the sheet, "Before the dispatch, on the build host". When the agent has opened the draft PR, post the gate record as its first comment. **You:** build host, GitHub login. The planning session did not run this line, because it writes on GitHub; it checked the line against `gh pr comment --help`:

```bash
gh pr comment <PR#> --repo GCV-Sleeper-Service/ESP32-GW-multi-sensor --body-file /root/Planning-Workflow/steps/R17/r17-gate-record.md
```

## The boards, in order

Plan one sitting of about 4 to 5 hours, most of it waiting (the planner's estimate; R16 took 3 h 52 min for three boards). You act once, before .189. The rest is the agent's work.

**The clock decides the waits.** Every board saves once an hour, at minute 10. So:
- The ring work and the key counts run in minutes 12 to 40.
- An upload starts in minutes 12 to 50, at most 30 minutes after the exports.
- `saved` can pass from minute 12 on, after the first hourly save.
- After an upload later than minute 40, the count waits for minute 12 of the next hour.

| Board | On v7.7.3.2, before the upload | On v7.7.3.3 | Expected wait |
|---|---|---|---|
| 1. .184 (C6, test) | `dev before`, `count`, `ring` | `dev after`, `live`, `count`, `stress`, `saved` | Until the next hour, minute 12 |
| 2. .173 (S3, test) | The same. It has no ring, so its ring keys are 0 | The same, with `trip` before `saved` | One to two hours: when `trip` ends after the first hourly save, `saved` waits for the next one |
| 3. .191 (aggregator) | The same. Its migration reads `none` | The same, with `proxy` right before `stress` | Until the next hour, minute 12 |
| You | | Two minutes on .191's dashboard | As long as you need |
| 4. .189 (production satellite) | The same | As .184 | Until the next hour, minute 12 |

An example, calculated from these rules: .184 in hour 1, .173 in hours 2 and 3, .191 in hour 4, .189 in hour 5; the end comes soon after minute 12 of the hour after.

**What `ring` does** (minutes 12 to 40, no delete): two exports, which must be equal, cover the windows that the key count shows, and hold every point of R16's file; then the import of the first export, cut below each device's oldest window, where every point counts as kept, written or cut: the cut points are counted, and they stay in the export files and in the unread ring keys; then the ring keys are counted again, with the same number as before.

**What `trip` does on .173:** it needs at least 1,500 free entries and two equal exports. Then it deletes `first_floor` in the same quarter hour, counts its keys at once, imports the first export and checks that every point is back. From the delete to `trip PASS`, only the two files on the build host hold this device's history. Do not touch .173 then.

**What you do:**
- **During .191's upload** its dashboard is down for a few minutes. .189 keeps recording.
- **After `saved PASS: 192.168.120.191`,** when the agent asks: open `http://192.168.120.191/dashboard`, wait until it has loaded, and watch it for two minutes. The live values must change, and the page must not stay at `reconnecting...`. Then paste one line to the agent, exactly in this form: `live view .191: ok, <YYYY-MM-DD HH:MM> UTC`. If you saw a fault, write `not ok` in place of `ok`: that stops the run.
- **Then close every dashboard tab of .189 and of .191,** until the agent posts `ring PASS: 192.168.120.189`. .189 has the least free memory of the four.
- **After .189,** the reviews: review A in Claude Code on your second Claude account and review C in Muse Spark, side by side, then review B in `agy`. Every line for them, review A's included, is in the sheet, "Reviews A, C and B" (one sheet, PLAN-131).
- **When the agent ends its turn** with `Waiting: <what>. Resume with: <line>`, paste that line at the time that it names.

## What to expect

The last line of each block. A line that is kept for the PR adds the firmware's id at its end.

| Block | Line |
|---|---|
| `image` | `image <which> PASS: <size> B of the OTA slot of <slot> B (<share> %), …` |
| `dev` | `dev PASS: <IP> before`, later `dev PASS: <IP> after` |
| `count` | `count PASS: <IP>: <id> d3 <n> ds <n> dm <n> m3 <n>; ...` with every device. `ds` and `dm` are the ring keys: the same numbers before and after the upload |
| `ring` | `ring PASS: <IP>: <n> points in two equal exports, <n> windows for <n> d3 keys, older file held, import sent <n> written <n> kept <n> cut <n>, ring keys ds <n> dm <n> unchanged` |
| `window` | `window PASS: <IP>: ...; the upload starts now` |
| `live` | `live PASS: <IP>: ...` |
| `proxy` | `proxy PASS` (.191 only) |
| `stress` | `stress PASS: <IP>: minimum <n> B, limit <n> B`. The limit is 8,192 B on .191 and 10,000 B on the others |
| `trip` | `trip PASS: 192.168.120.173: first_floor, free <n>, erased <n> of <n>, failed 0, left 0, session <n>, <n> points back` |
| `saved` | `saved PASS: <IP>: first hourly save ok on every device, compare PASS <n> points, <n> evicted` |

A count may also print keys without an owner. They are reported, and they stop nothing.

A line with `WAIT` is no fault: the block sent nothing that changes the board, and the agent runs it again at the time that it names.

## If the run stops

A block that fails prints one line that begins `⛔ CHECKPOINT FAILED - <block>: `. The agent posts it and does nothing more, and no later board is touched. The run goes on only with your word. Find the line here and do the one next step.

**The look** is the next step of several rows. **You:** build host, board. It only reads (run here against a fake board on both versions):

```bash
curl -s --max-time 30 http://<IP>/api/storage-stats | python3 -c 'import json,sys; d=json.load(sys.stdin); v=d["persist_v3"]; print("free entries", d["nvs_stats"]["free_entries"], "| last delete", v["delete"]["state"]); [print(x["id"], x["result"], "oldest", x["oldest"], "newest", x["newest"], "evicted", x["evicted"]) for x in v["devices"]]'
```

| What stopped | What it means | The one next step |
|---|---|---|
| `esphome version` is not 2026.4.1: the sheet's line before the dispatch, or `sec2` after it | The build host would build another image than the one tested. At `sec2` the draft PR exists, and the agent has edited nothing | Before the dispatch: do not dispatch. Either way, paste the version into the planning session |
| `image` | An image is too large, or it holds a text of the old engine. No board was touched | Paste the line into the planning session |
| `dev <IP> before`: a line of an earlier board or your `.191` line is missing | The order of the boards is kept. Nothing was sent | Paste your line `live view .191: ok, ...` to the agent if that is what is missing; else paste the stop into the planning session |
| `count` before the upload: the entries and the keys do not add up | There are keys on the board that nobody expected. Nothing was changed | The look, then paste both into the planning session |
| `ring`: `the store is nearly full: run ring again after the next hourly save` | Points that the board had not saved yet were refused. Nothing is lost | After minute 12 of the next hour, paste to the agent: `Run the block ring <IP> again.` It imports the same file again |
| `ring`, any other line | The two exports differ, a window or an older point is missing, or the import refused a point. The board's history was not erased. A `ring WAIT` line is no stop: the agent runs ring again by itself, also after `ring WAIT: <IP>: the quarter hour of <hh:mm> UTC began between the two exports, which differ. No import was sent; run this block again` | The look, then paste both into the planning session. No upload to this board |
| `window`, a line with `CHECKPOINT FAILED` | The board or its exports are not ready for the upload. Nothing was sent. A `window WAIT` line is no stop: the agent goes on by itself, also after `window WAIT: <IP>: the hourly save of <hh>:10 did not write <device> (result <r>): run ring <IP> after the next hourly save, then window again` | The look, then paste both into the planning session |
| The upload ends with an error, and the board answers | The old firmware still runs | Paste to the agent: `Run the block window <IP> again, then the upload line.` A second error: the planning session |
| `dev <IP> after` gives up because the board does not answer, or the board restarts again and again | The new firmware does not run on it | "The way back to v7.7.3.2", over USB |
| `dev <IP> after`, any other line, or `live` | A point, a device or the live view is not as before the upload. The export from before the upload is safe on the build host | The look, then paste both into the planning session |
| `count` after the upload | The census failed or the ring keys changed | The look, then paste both into the planning session |
| `proxy` | .191 does not serve .189's history | The look at .191, then paste both into the planning session |
| `stress` | Too little free stack in the web server. The board runs on | The look, then paste both. On the planning session's word: "The way back", over the network |
| `trip`, and the line says that no delete was sent | A gate before the delete stopped it. .173 is whole | The look at 192.168.120.173, then paste both into the planning session |
| `trip`, any line after the delete | .173 holds a part of `first_floor` or nothing of it | **Never run `trip` again.** "The repair of .173", on the planning session's word |
| `saved` | An hourly save did not write, or a point is missing afterwards | The look, then paste both into the planning session |
| `live view .191: not ok` | You saw a fault | The look at 192.168.120.191, then paste both into the planning session |

Power lost on a board during its run: when the board answers again, use the look and paste the output. For .173 between the delete and `trip PASS`, the repair below applies.

On .184, .191 or .189, power lost between ring's exports and `ring PASS`: when the board answers again, paste to the agent: `Run the blocks dev <IP> before, count <IP> and ring <IP>.` If ring stops with `the marker ... holds no checked answer`, paste its output into the planning session. If ring stops with `compare /root/v7733/ring-<IP>/a.csv ...: compare: FAIL <n> missing`, then on the planning session's word import the newest `<stamp>-import.csv` of the board's ring folder, as "The repair of .173" imports, and paste the same line to the agent again. **You:** build host, board:

```bash
F="$(ls -t /root/v7733/ring-<IP>/*-import.csv 2> /dev/null | head -n 1)"; echo "${F:-no import file in ring-<IP>: paste this line into the planning session}"
test -n "$F" && env -u http_proxy -u HTTP_PROXY -u https_proxy -u HTTPS_PROXY -u all_proxy -u ALL_PROXY python3 /root/config/ESP32-GW-multi-sensor/scripts/history_backup.py import --host <IP> --file "$F"
```

   Expected: a last line `import: PASS <n> session(s) done`, and no line with `WARNING`. Otherwise paste the output into the planning session.

## The repair of .173

Only after a delete that did not reach `trip PASS`, and only when the planning session says so. The import erases nothing and writes only what the board does not hold. Leave the checkout as the agent left it. **You:** build host, board, login (each line run here against a fake board after a cut delete).

1. Import the same file. The first line prints the folder of the delete; it must be the one that the stop line names:

```bash
D="$(ls -dt /root/v7733/trip-192.168.120.173-* | head -n 1)"; echo "$D"; ls "$D"
env -u http_proxy -u HTTP_PROXY -u https_proxy -u HTTPS_PROXY -u all_proxy -u ALL_PROXY python3 /root/config/ESP32-GW-multi-sensor/scripts/history_backup.py import --host 192.168.120.173 --device first_floor --file "$D/a.csv"
```

   Expected: a last line `import: PASS <n> session(s) done`, and no line with `WARNING`. If it does not end so, run the same two lines once more after a minute; points that are there already count as kept.

2. Export to a new file and compare, in the same shell:

```bash
env -u http_proxy -u HTTP_PROXY -u https_proxy -u HTTPS_PROXY -u all_proxy -u ALL_PROXY python3 /root/config/ESP32-GW-multi-sensor/scripts/history_backup.py export --host 192.168.120.173 --out "$D/repair.csv"
python3 /root/config/ESP32-GW-multi-sensor/scripts/history_backup.py compare --device first_floor "$D/a.csv" "$D/repair.csv"
```

   Expected: a last line that begins `compare: PASS`.

3. Count the device's keys:

```bash
curl -s --max-time 30 -u "$ESP_USER:$ESP_PASS" "http://192.168.120.173/api/storage-stats?keys=first_floor"; sleep 5; curl -s --max-time 30 http://192.168.120.173/api/storage-stats | python3 -c 'import json,sys; print(json.load(sys.stdin)["persist_v3"]["keys"])'
```

   Expected: `'state': 'done'`, `'d3'` above 0, `'m3': 1`, `'ds': 0`, `'dm': 0`.

Paste the output of all three into the planning session. It decides what follows. Never run `trip` again: the block stops on any folder of a delete that did not pass. Keep the folder.

## The way back to v7.7.3.2

v7.7.3.2 reads the same store, so the history stays, and so do the points that v7.7.3.3 saved. **Never run `erase-flash`:** it erases the history. Go back only when a row above says so, build in `/root/recovery` and never in the agent's checkout. That worktree is new, so it holds no earlier build, and its removal at the end deletes its build. So no stale build can reach a board, which is what `esphome clean` before the compile and after the upload guards against (process guide §2.3), and the image stays for the USB line until the end. **You:** build host; the last line of each board needs the board. The planning session ran the lines up to the compile for all four boards; it could not flash a board.

1. For every board:

```bash
cd /root/config/ESP32-GW-multi-sensor && git fetch --tags origin && git worktree add /root/recovery v7.7.3.2
cd /root/recovery && cp /root/config/ESP32-GW-multi-sensor/firmware/secrets.yaml firmware/secrets.yaml && ln -s /root/config/ESP32-GW-multi-sensor/node_modules node_modules
```

2. **.184 has its own lines.** Do not take those of `Docs/operator/R10-engine-switchover.md`: they erase the board first.

```bash
cd /root/recovery && cp config/gateway-sat-c6-4m-184.json.bak config/gateway.json && python3 scripts/render_sensor_config.py --write && esphome compile firmware/esp32-c6-supermini-4m-gw.yaml
```

   If .184 still answers, over the network:

```bash
cd /root/recovery && timeout 300 esphome upload firmware/esp32-c6-supermini-4m-gw.yaml --device=192.168.120.184
```

   If it does not answer, over USB:

```bash
cd /root/recovery && esptool --chip esp32c6 --port <TTY> --before usb-reset write-flash 0x0 firmware/.esphome/build/sat-c6-4m-184/.pioenvs/sat-c6-4m-184/firmware.factory.bin
```

3. The other boards: the build line, then one of the two flash lines, all in `/root/recovery`.

| Board | Build | The board still answers | It does not answer (USB) |
|---|---|---|---|
| .173 | `cd /root/recovery && cp config/gateway-sat-s3-4m-173.json.bak config/gateway.json && python3 scripts/render_sensor_config.py --write && esphome compile firmware/esp32-s3-supermini-4m-gw.yaml` | `timeout 300 esphome upload firmware/esp32-s3-supermini-4m-gw.yaml --device=192.168.120.173` | `esptool --chip esp32s3 --port <TTY> --before usb-reset write-flash 0x0 firmware/.esphome/build/sat-s3-4m-173/.pioenvs/sat-s3-4m-173/firmware.factory.bin` |
| .191 | `cd /root/recovery && bash scripts/provision.sh aggregator && esphome compile firmware/esp32-s3-devkitc1-n16r8-gw.yaml` | `timeout 300 esphome upload firmware/esp32-s3-devkitc1-n16r8-gw.yaml --device=192.168.120.191` | `esptool --chip esp32s3 --port <TTY> write-flash 0x0 firmware/.esphome/build/agg-s3-16m-1/.pioenvs/agg-s3-16m-1/firmware.factory.bin` |
| .189 | `cd /root/recovery && bash scripts/provision.sh satellite && esphome compile firmware/esp32-c3-multi-sensor.yaml` | `timeout 300 esphome upload firmware/esp32-c3-multi-sensor.yaml --device=192.168.120.189` | `esptool --chip esp32c3 --port <TTY> --before usb-reset write-flash 0x0 firmware/.esphome/build/esp32-c3-multi/.pioenvs/esp32-c3-multi/firmware.factory.bin` |

4. After it, for every board: a minute later, `version` must be v7.7.3.2:

```bash
curl -s --max-time 30 -u "$ESP_USER:$ESP_PASS" http://<IP>/api/status/full | python3 -m json.tool | grep '"version"'
```

```bash
cd /root && git -C /root/config/ESP32-GW-multi-sensor worktree remove --force /root/recovery
```

- The USB image also resets the board's system settings, not its history. On .191 it clears the list of satellites: .189 comes back by itself, any other satellite you add again on the dashboard. The upload over the network should keep the list (an inference: it writes the app only).
- After a way back, do not merge and do not upload v7.7.3.3 again yourself. Paste the boot log and what you did into the planning session.

## Before you merge

- The agent's comment `body final PASS at <commit>` names the PR's head; after it come only its retrospective, a comment that begins `## Retrospective of the coding agent`, and no commit.
- Every check on the PR is green, and reviews A, C and B, the inline round and the one Codex review are answered.
- The PR body holds, for each of the four boards, the lines `ring PASS`, `dev PASS: <IP> after`, `live PASS`, `stress PASS` and `saved PASS`, and two lines `count PASS`; for .191 `proxy PASS`; for .173 `trip PASS`. The PR's session log `Docs/session-log-<DAY>-v7.7.3.3.md` holds your line `live view .191: ok, ...` in its section `## The operator's lines`.
- No comment and no file of the PR holds a login.
- **You:** build host. `fleet` shows the four boards on v7.7.3.3.

Then merge. Note your plan usage again.

## After the merge

1. **You:** build host, GitHub login. Tag the merge commit (run here on a staged checkout):

```bash
git -C /root/config/ESP32-GW-multi-sensor fetch origin && git -C /root/config/ESP32-GW-multi-sensor checkout main && git -C /root/config/ESP32-GW-multi-sensor pull --ff-only
```

```bash
git -C /root/config/ESP32-GW-multi-sensor tag v7.7.3.3 "$(gh api 'repos/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pulls?state=closed&head=GCV-Sleeper-Service:feature/v7.7.3.3-phase7-closure' --jq '[.[] | select(.merged_at)][0].merge_commit_sha')" && git -C /root/config/ESP32-GW-multi-sensor push origin v7.7.3.3
```

2. The issues left in milestone "Phase 7" must be #208, #210, #228, #266, #269, #318, #326 and #327, and no other. The line only reads:

```bash
gh api 'repos/GCV-Sleeper-Service/ESP32-GW-multi-sensor/issues?milestone=5&state=open&per_page=100' --jq '[.[] | select(.pull_request | not) | .number] | sort | map("#\(.)") | join(" ")'
```

   Then the planning session gives each issue of a part that left this step its place.

3. **You:** board, login. For a day, read .191 and .189 a few times, with a dashboard tab open as usual:

```bash
curl -s --max-time 30 -u "$ESP_USER:$ESP_PASS" http://192.168.120.189/api/status/full | python3 -c 'import json,sys; d=json.load(sys.stdin); print(d["version"], "uptime", d["uptime_seconds"], "s, min_free_heap", d["min_free_heap"], "B")'
```

```bash
curl -s --max-time 30 -u "$ESP_USER:$ESP_PASS" http://192.168.120.191/api/status/full | python3 -c 'import json,sys; d=json.load(sys.stdin); print(d["version"], "uptime", d["uptime_seconds"], "s, min_free_heap", d["min_free_heap"], "B")'
```

   Expected: `v7.7.3.3`, an uptime that only grows, and on .189 a `min_free_heap` well above 1,024 B (it read 6,660 B on 2026-12-22, before the step). A smaller uptime or a value near 1,024 B: paste the line into the planning session.

4. **You:** build host. Copy `/root/v7733` to another machine: it holds the exports of all four boards.
5. **Never flash .180 with v7.7.3.3 or later before it ran v7.7.3.2 with its migration `done`.** It may still hold the oldest store, and no later firmware can read that store.
6. Tell the planning session that the PR is merged, with the time and your plan usage. The Phase 7 closure review comes next (PLAN-124).

From about 2027-01-08 a full board erases its oldest windows for room. That is the design, not a loss of this step (calculated).

## If something else goes wrong

| What you see | What you do |
|---|---|
| A review block prints `refused` | Run no review on this data. Paste the line into the planning session; it names the place, never the value |
| The transport script prints `TRANSPORT STOP` | Do what its line says. Nothing was posted |
| `agy` asks to run a command or to write a second file | Answer N. A review only reads, and writes its one answer |
| Review A cannot run because the second account's allocation is spent | It waits until the allocation is back (PLAN-102). Tell the agent so in one line |
| Codex has not reviewed 30 minutes after the request | Paste the agent's last `codex WAIT` line into the planning session. Nobody posts the request again |
| A check on GitHub is red | Paste the last lines of its failed step into the planning session |
| The agent asks for a login | Do not type it. The check file reads it from the environment |
| A bot pushes a commit to the branch | Tell the agent to stop, and paste the commit into the planning session |
| Anything else | Stop the agent, keep `/root/v7733`, and paste the last block line into the planning session |
