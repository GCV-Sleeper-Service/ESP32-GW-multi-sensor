#!/usr/bin/env bash
# scripts/pipeline.sh
# Makes the five generated files, which git does not hold, for the active configuration, each time anew
# (tasks/generated.md). In the default configuration no other file changes, unless one in git is stale.
#
# Usage:
#   bash scripts/pipeline.sh             make them; it needs node_modules/ (npm ci)
#   bash scripts/pipeline.sh --dry-run   print the steps, change nothing
#
# When a step fails it exits non-zero and leaves no dashboard/dashboard.h, so no firmware compiles.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

GENERATED=(
  dashboard/sensor_history_multi.h
  dashboard/dashboard.js
  dashboard/dashboard.html
  dashboard/dashboard.h
  src/gateway_manifest.h
)
MINIFIER="node_modules/.bin/html-minifier-terser"

# The order matters: the renderer reads the assembled header and the bundle before it writes them.
STEPS=(
  "bash scripts/assemble-sensor-history.sh --write"   # the firmware fragments -> sensor_history_multi.h
  "bash scripts/bundle-dashboard.sh --write"          # the dashboard modules -> dashboard.js
  "python3 scripts/render_sensor_config.py --write"   # the sensors -> both, gateway_manifest.h, the YAML
  "node tests/fixtures/generate-fixtures.js"          # the test fixtures
  "python3 scripts/render_sensor_config.py --write"   # again, over the fixtures
  "bash scripts/build-dashboard.sh --write"           # the template and dashboard.js -> dashboard.html
  "bash scripts/minify-dashboard.sh"                  # dashboard.html -> dashboard.min.html
  "bash scripts/generate-header.sh"                   # dashboard.min.html -> dashboard.h
  "python3 scripts/render_sensor_config.py --check"
)

case "$#:${1:-}" in
  0:) ;;
  1:--dry-run) printf '  [DRY-RUN] %s\n' "${STEPS[@]}"; exit 0 ;;
  *) echo "Usage: bash scripts/pipeline.sh [--dry-run]" >&2; exit 2 ;;
esac

trap 'rm -f dashboard/dashboard.h' EXIT

# Without it npx would fetch the newest minifier.
if [[ ! -x "$MINIFIER" ]]; then
  echo "pipeline: FAIL: $MINIFIER is missing: run npm ci" >&2
  exit 1
fi

# A minified page of an earlier run would reach dashboard.h in place of a new one.
rm -f "${GENERATED[@]}" dashboard/dashboard.min.html
for step in "${STEPS[@]}"; do
  echo "pipeline: $step"
  if ! $step; then
    echo "pipeline: FAIL: $step" >&2
    exit 1
  fi
done
trap - EXIT
echo "pipeline: PASS: ${#GENERATED[@]} generated files"
