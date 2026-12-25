#!/usr/bin/env bash
# R17 (v7.7.3.3): builds and runs the host test t17_boot, plain and with AddressSanitizer, LeakSanitizer and UBSan: the real
# register_history_handler() on ESP-IDF's own NVS, on a flash in RAM. ESP-IDF's sources come from the build toolchain; nothing
# is written in the tree.
# Then the negative tests: four broken copies of the firmware, and each one must fail at the check that is named for it:
#   no-start         the start of the history partition is missing
#   start-late       the start comes after the restore
#   old-flag         the admission still asks for the flag that only the removed migration set
#   ring-keys-stay   the delete of a device leaves its ring keys
# Usage: bash tests/host/run-boot-test.sh [<repo> [<folder components/nvs_flash of ESP-IDF>]]
set -u
H=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "${1:-$H/../..}" 2>/dev/null && pwd) || { echo "run-boot-test FAIL: no folder ${1:-}"; exit 1; }
IDF=${2:-${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/framework-espidf/components/nvs_flash}
fail() { echo "run-boot-test FAIL: $*"; exit 1; }
[ -f "$IDF/src/nvs_storage.cpp" ] || fail "no ESP-IDF NVS sources in $IDF (compile the firmware once, or name the folder)"
command -v g++ >/dev/null || fail "no g++"
command -v python3 >/dev/null || fail "no python3"
W=$(mktemp -d) || fail "no temporary folder"
trap 'rm -rf "$W"' EXIT
SAN="-fsanitize=address,undefined -fsanitize-address-use-after-scope -fno-sanitize-recover=all -fno-omit-frame-pointer"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1

# ESP-IDF's NVS, once for each mode; nvs_partition_manager.cpp has its start functions under ESP_PLATFORM
mkdir -p "$W/idf" && cp "$IDF"/src/*.cpp "$IDF"/src/*.hpp "$IDF"/src/*.h "$IDF"/include/* "$IDF"/private_include/* "$W/idf/" || fail "the copy of ESP-IDF's NVS"
rm -f "$W"/idf/nvs_encrypted_partition.*
nvs() { # $1 mode, $2 flags
  mkdir -p "$W/obj-$1"
  local f d
  for f in "$W"/idf/*.cpp "$H/nvs/flash.cpp"; do
    d=""; [ "${f##*/}" = nvs_partition_manager.cpp ] && d="-DESP_PLATFORM=1"
    # shellcheck disable=SC2086
    g++ -std=gnu++20 -O1 -g -w -DLINUX_TARGET=1 $2 $d -I"$H/nvs" -I"$W/idf" -c "$f" -o "$W/obj-$1/$(basename "$f" .cpp).o" || fail "$1: ${f##*/} of ESP-IDF's NVS does not build"
  done
}
build() { # $1 folder with firmware/core, $2 mode, $3 flags, $4 output
  python3 -I "$H/t17_boot_cut.py" "$1" "$W" > "$W/cut.log" 2>&1 || { cat "$W/cut.log"; fail "$2: cut"; }
  # shellcheck disable=SC2086
  g++ -std=gnu++20 -O0 -g -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-missing-field-initializers $3 -I"$H/nvs" -I"$W/idf" -I"$W" -I"$1" \
    -idirafter "$H/stubs" -o "$4" "$H/t17_boot.cpp" "$W/obj-$2"/*.o > "$W/build.log" 2>&1 || { grep -E 'error|undefined' "$W/build.log" | head -20; fail "$2: t17_boot does not build"; }
}
json() { # the storage-stats answers of a run: each is JSON, has the fields that stay and none of the removed ones
  python3 -I - "$1" << 'PY'
import json, sys
n = 0
for line in open(sys.argv[1], encoding="utf-8"):
    if not line.startswith("JSON ["): continue
    head, body = line[5:].split("] ", 1)
    d = json.loads(body); n += 1
    h, v3 = d["history"], d["persist_v3"]
    ok = d["ok"] is True and h["partition_size_bytes"] == 524288 and isinstance(h["namespace_initialized"], bool) and len(v3["devices"]) == 4
    ok = ok and "persist_v2" not in d and "migration" not in v3 and sorted(h) == ["namespace", "namespace_initialized", "partition_label", "partition_size_bytes"]
    if not ok: sys.exit("storage-stats of %s] is wrong: %s" % (head, body[:400]))
if n < 11: sys.exit("only %d storage-stats answers" % n)
print("run-boot-test: %d storage-stats answers are JSON with the fields that stay" % n)
PY
}

for mode in plain asan; do
  F=""; [ "$mode" = asan ] && F="$SAN"
  nvs "$mode" "$F"
  build "$REPO" "$mode" "$F" "$W/t17-$mode"
  "$W/t17-$mode" > "$W/run-$mode.log" 2>&1; rc=$?
  if [ $rc -ne 0 ] || ! grep -qx "T17_BOOT PASS: every case" "$W/run-$mode.log" || grep -qE '^FAIL|ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:' "$W/run-$mode.log"; then
    grep -E '^FAIL|ERROR: (Address|Leak)Sanitizer|runtime error:|^SUMMARY' "$W/run-$mode.log" | head -20
    fail "t17_boot $mode: exit $rc"
  fi
  json "$W/run-$mode.log" || fail "t17_boot $mode: storage-stats"
  echo "run-boot-test: t17_boot $mode PASS"
done

mutant() { # $1 name, $2 the text of the check that must fail; the edit comes on stdin as python over the text of `r` (registration.h), `d` (deferred-management.h) and `n` (nvs-persistence.h)
  local m="$W/mutant-$1"; mkdir -p "$m/firmware" && cp -r "$REPO/firmware/core" "$m/firmware/" || fail "mutant $1: copy"
  { cat << 'PY'
import sys
B = sys.argv[1] + "/firmware/core/"
def load(f): return open(B + f, encoding="utf-8").read()
def swap(s, old, new):
    if s.count(old) != 1: sys.exit("%d places for %r" % (s.count(old), old))
    return s.replace(old, new)
r, d, n = load("registration.h"), load("deferred-management.h"), load("nvs-persistence.h")
PY
    cat
    printf '%s\n' 'for f, s in (("registration.h", r), ("deferred-management.h", d), ("nvs-persistence.h", n)): open(B + f, "w", encoding="utf-8").write(s)'
  } > "$W/mutant.py"
  python3 -I "$W/mutant.py" "$m" || fail "mutant $1: the edit does not apply"
  build "$m" plain "" "$m/t17"
  "$m/t17" > "$m/run.log" 2>&1; local rc=$?
  [ $rc -ne 0 ] && grep -qx "T17_BOOT FAIL" "$m/run.log" || fail "mutant $1 passes (exit $rc)"
  grep -E '^FAIL' "$m/run.log" | grep -qF "$2" || { grep -E '^FAIL' "$m/run.log" | head -5; fail "mutant $1 fails, but not at '$2'"; }
  echo "run-boot-test: mutant $1 fails as it must ($(grep -c '^FAIL' "$m/run.log") checks), first: $(grep -E '^FAIL' "$m/run.log" | grep -F "$2" | head -1)"
}
mutant no-start "after the boot: RAM of" << 'PY'
r = swap(r, "\n  ensure_history_nvs_ready_();\n", "\n")
PY
mutant start-late "after the boot: RAM of" << 'PY'
r = swap(r, "\n  ensure_history_nvs_ready_();\n", "\n")
r = swap(r, "\n  restore_all_devices_v3();\n", "\n  restore_all_devices_v3();\n  ensure_history_nvs_ready_();\n")
PY
mutant old-flag "is admitted" << 'PY'
d = swap(d, "static uint8_t dev3_admit_(int persist_index,", "static bool g_old_flag = false;\nstatic uint8_t dev3_admit_(int persist_index,")
d = swap(d, "  if (!dev3_lock_(0)) return DEV3_ADMIT_LOCKED;\n", "  if (!dev3_lock_(0)) return DEV3_ADMIT_LOCKED;\n  if (!g_old_flag) { dev3_unlock_(); return 99; }\n")
PY
mutant ring-keys-stay "no ring key of" << 'PY'
n = swap(n, "(ring_owner == 0 || (dev3_delete_class_(", "(ring_owner >= 0 || (dev3_delete_class_(")
PY
echo "run-boot-test PASS (t17_boot plain and ASan; 4 mutants fail)"
