#!/usr/bin/env bash
# scripts/build-board.sh
# Makes the configuration of one board from files in git and compiles its firmware (tasks/ci.md). It uploads nothing.
# Before the compile scripts/pipeline.sh makes the generated files for that board, so none that lay in the tree reaches
# an image (tasks/generated.md). It needs node_modules/: run npm ci.
#
# Usage:
#   bash scripts/build-board.sh <board>
#
#   c3        the default, the C3 satellite
#   c6        the C6 satellite sat-c6-4m-184
#   s3        the S3 satellite sat-s3-4m-173
#   agg       the S3 aggregator agg-s3-16m-1
#   agg-test  the test aggregator agg-s3-16m-192
#
# Exit 0 only when `esphome compile` passed and the default configuration is back. It comes back after a failure or an
# interrupt too. The YAML and the image stay for an upload; agg and agg-test write the same YAML.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

GATEWAY="config/gateway.json"
AGGREGATOR="config/aggregator.json"
MINIFIER="node_modules/.bin/html-minifier-terser"

refuse() { echo "build-board: REFUSED: $1" >&2; exit 2; }

[[ $# -eq 1 ]] || refuse "usage: bash scripts/build-board.sh c3|c6|s3|agg|agg-test"
BOARD="$1"
GATEWAY_BAK="" AGGREGATOR_BAK=""
CONFIGURE=(bash scripts/pipeline.sh)
case "$BOARD" in
  c3) YAML="firmware/esp32-c3-multi-sensor.yaml" ;;
  c6) YAML="firmware/esp32-c6-supermini-4m-gw.yaml"; GATEWAY_BAK="config/gateway-sat-c6-4m-184.json.bak" ;;
  s3) YAML="firmware/esp32-s3-supermini-4m-gw.yaml"; GATEWAY_BAK="config/gateway-sat-s3-4m-173.json.bak" ;;
  agg)
    YAML="firmware/esp32-s3-devkitc1-n16r8-gw.yaml"
    CONFIGURE=(bash scripts/provision.sh aggregator)   # it runs the pipeline too
    ;;
  agg-test)
    YAML="firmware/esp32-s3-devkitc1-n16r8-gw.yaml"
    GATEWAY_BAK="config/gateway-agg-s3-16m-192.json.bak"
    AGGREGATOR_BAK="config/aggregator-agg-s3-16m-192.json.bak"
    ;;
  *) refuse "unknown board '$BOARD': c3, c6, s3, agg or agg-test" ;;
esac
# Every process of this build holds the lock, so it ends with the last one.
exec 9< scripts/build-board.sh; flock -n 9 || refuse "another build runs in this tree"
for f in "$GATEWAY" "$AGGREGATOR"; do
  [[ ! -e "$f" && ! -L "$f" ]] || refuse "$f is there: this tree holds the configuration of a board"
done
[[ -x "$MINIFIER" ]] || refuse "$MINIFIER is missing: run npm ci"

LOG="$(mktemp)"

restore() {
  local rc=$?
  trap - EXIT
  trap '' INT TERM HUP PIPE   # a second interrupt does not stop the way back
  set +e                      # nor does a message that nobody reads any more
  # Into a file: an interrupt may have ended the reader of this script's output, and a write to it would end pipeline.sh.
  # In a session of its own, which Ctrl-C does not reach: node would take an interrupt that this script ignores.
  if rm -f "$GATEWAY" "$AGGREGATOR" && setsid --wait bash scripts/pipeline.sh > "$LOG" 2>&1; then
    rm -f "$LOG"
  else
    rc=1
    cat "$LOG" >&2
    echo "build-board: FAIL: the default configuration is not back: run bash scripts/provision.sh satellite" >&2
  fi
  if [[ "$rc" -eq 0 ]]; then
    echo "build-board: PASS: $BOARD: $YAML compiled, the default configuration is back"
  else
    echo "build-board: FAIL: $BOARD: exit $rc" >&2
  fi
  exit "$rc"
}
# A signal to this script alone waits until the compile ends: no file changes under it.
trap restore EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 141' PIPE
trap 'exit 143' TERM

if [[ -n "$GATEWAY_BAK" ]]; then cp "$GATEWAY_BAK" "$GATEWAY"; fi
if [[ -n "$AGGREGATOR_BAK" ]]; then cp "$AGGREGATOR_BAK" "$AGGREGATOR"; fi
"${CONFIGURE[@]}"
esphome compile "$YAML"
