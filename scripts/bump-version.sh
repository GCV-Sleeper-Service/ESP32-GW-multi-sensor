#!/usr/bin/env bash
# bump-version.sh — atomic version bump for ESP32-GW-multi-sensor
#
# Usage: bash scripts/bump-version.sh <new-version>
# Example: bash scripts/bump-version.sh 7.5.2.1
#
# Updates all canonical version locations atomically and runs preflight,
# which makes the generated files (scripts/pipeline.sh) and verifies sync.
# It needs node_modules/ (npm ci).
#
# Canonical version locations updated by this script:
#   VERSION                              (source of truth)
#   scripts/render_sensor_config.py      (VERSION constant)
#   tests/fixtures/generate-fixtures.js  (VERSION constant)
#   dashboard/core/app-shell.js          (App.version in source module — moved from src/ in v7.6.5.4)
#
# Generated files in git that the pipeline updates:
#   firmware/esp32-c3-multi-sensor.yaml  (header + register_history_handler)
#   tests/fixtures/manifest.json         (version + firmware_version)
#   tests/fixtures/variants/*/           (version in all variant fixtures)

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

if [[ $# -ne 1 ]]; then
  echo "Usage: bash scripts/bump-version.sh <new-version>"
  echo "Example: bash scripts/bump-version.sh 7.5.2.1"
  exit 1
fi

NEW_VER="${1#v}"  # strip leading 'v' if provided

# Validate format: N.N.N.N
if ! echo "$NEW_VER" | grep -qE '^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$'; then
  echo "✗ Invalid version format: ${NEW_VER}"
  echo "  Expected format: N.N.N.N (e.g. 7.5.2.1)"
  exit 1
fi

OLD_VER="$(tr -d '[:space:]' < VERSION)"
echo "Bumping version: ${OLD_VER} → ${NEW_VER}"

# 1. Update canonical sources
echo "→ Updating VERSION..."
echo "$NEW_VER" > VERSION

echo "→ Updating scripts/render_sensor_config.py..."
sed -i "s/^VERSION = \"[0-9.]*\"/VERSION = \"${NEW_VER}\"/" scripts/render_sensor_config.py

echo "→ Updating tests/fixtures/generate-fixtures.js..."
sed -i "s/const VERSION = 'v[0-9.]*'/const VERSION = 'v${NEW_VER}'/" tests/fixtures/generate-fixtures.js

echo "→ Updating dashboard/core/app-shell.js..."
sed -i "s/App\.version = 'v[0-9.]*'/App.version = 'v${NEW_VER}'/" dashboard/core/app-shell.js

# Update version strings in Phase Y firmware fragment source files.
# render_sensor_config.py --write updates these same strings in the assembled
# sensor_history_multi.h; the fragment sources must stay in sync so that
# firmware_core_assembly_check (preflight) can verify SHA-256 identity.
if [[ -f "firmware/core/config.h" ]]; then
  echo "→ Updating firmware/core/config.h..."
  sed -i "s/config-v[0-9.]*\.h/config-v${NEW_VER}.h/g" firmware/core/config.h
fi
if [[ -f "firmware/core/data-model.h" ]]; then
  echo "→ Updating firmware/core/data-model.h..."
  sed -i "s|// ── SENSOR COUNT CONFIGURATION GUIDE (v[0-9.]*) ──|// ── SENSOR COUNT CONFIGURATION GUIDE (v${NEW_VER}) ──|" firmware/core/data-model.h
fi

# 2. Make the generated files and verify everything is in sync: preflight runs scripts/pipeline.sh first
echo "→ Running preflight.sh..."
bash scripts/preflight.sh

echo ""
echo "✓ Version bumped to ${NEW_VER}. All checks passed."
echo ""
echo "Next steps:"
echo "  1. Review the changes: git diff"
echo "  2. Update Docs/changelog.md with a v${NEW_VER} entry"
echo "  3. Update Docs/bugs-and-lessons-learned.md if applicable"
echo "  4. Commit all changes together"
