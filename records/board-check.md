# Board history check record

Standard-tier task `tasks/board-check.md`. The second read covered `80b19bb`, and `c93f806` strengthened the incomplete-import test. [Pull request #344](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/344)

## What changed

- The first commit preserved the operator-supplied board check, model tests, and response-field fixture. The check makes a GET-only CSV export with a JSON sidecar, verifies the hourly save and census, and compares stored history with earlier qualifying exports. Its comparison distinguishes counted eviction, unseen eviction before a restart, and missing history after a delete.
- A restart during the check or an unavailable free-entry count invalidates the run. An unproven save yields exit 2 even when the check also prints a loss.
- Manual history exports now create their output exclusively after the last board read. The sensor-count tool recommends a dated backup filename and preserves the guidance that other devices keep their history by device ID.

## Operator decisions and known limit

- The operator kept the supplied `.3` value-change test. A three-tenths-degree change is stricter to detect than a half-degree change.
- A run longer than 14 minutes can cross the next hourly save if census polling takes long enough. Its CSV can reflect the previous save while its sidecar reports counters after the new save. The worst effect identified in review is a false loss alarm on the next run. The operator accepted this limit. [Second-read disposition](https://github.com/GCV-Sleeper-Service/ESP32-GW-multi-sensor/pull/344#issuecomment-8304747586)

## Stops and verification

- Initial provisioning stopped because the checkout lacked `node_modules`. Linking the existing host minifier into the checkout resolved it without installing packages.
- The manual-export and sensor-count changes stayed local until the operator confirmed that the additional task paths could be pushed.
- The day-16 incomplete-import regression returned exit 0 with the old eviction calculation and passed with exit 1 on `c93f806`. The later test date makes the earlier export old enough for the unseen-eviction allowance to matter.
- The local generation pipeline, task acceptance checks, preflight, and scope gate passed on the test repair. Playwright and ESPHome were unavailable locally. All board checks in this step used the model on the same computer.

## What a later step must know

- Keep one folder per comparison series so losses stay visible across runs. An export qualifies as a comparison baseline only when the save and census checks pass. A folder without a qualifying export has no earlier history to compare.
- Use a fresh name for each manual export. An existing file is preserved, and a failed write can leave a file at the new path.
