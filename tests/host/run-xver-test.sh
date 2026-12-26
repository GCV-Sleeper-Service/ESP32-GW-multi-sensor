#!/usr/bin/env bash
# R17 (v7.7.3.3): the way back to v7.7.3.2 on one flash (host test t17_xver). It builds tests/host/t17_xver.cpp twice, with
# firmware/core of <old> (the tag v7.7.3.2) and of <repo>, on ESP-IDF's own NVS from the toolchain, and runs them in turn on
# one flash image: v7.7.3.2 writes 30 hours, v7.7.3.3 reads every point and writes 30 more, v7.7.3.2 reads every point and
# writes 2 more, v7.7.3.3 reads them; the windows wrap the key (4095 to 0). The sequence runs plain and with ASan. Then each
# version's hourly save is cut at each flash write in turn: both versions boot on the cut flash and must serve the same
# points, none with another value. ESP-IDF's blob replace can lose the older points of the window being saved: the runner
# counts those cuts, and v7.7.3.3's save may lose them at no more cuts than v7.7.3.2's. The other version saves an hour on,
# which both serve whole. Then 5 mutants of <repo> must fail: 4 stores that v7.7.3.2 does not read (window key, meta key,
# layout mark, a header version that only v7.7.3.3 reads) fail the sequence, and a save that erases the window's key before
# it writes the window (erase-first) loses older points at more cuts.
# <old> must be the tag: each file of it that the build reads has the SHA-256 of v7.7.3.2's (c4c1502), or the runner stops
# and names the file.
# Supplied file; do not change it. Usage: bash tests/host/run-xver-test.sh <repo> <old> [<folder components/nvs_flash of ESP-IDF>]
set -u
H=$(cd "$(dirname "$0")" && pwd)
fail() { echo "run-xver-test FAIL: $*"; exit 1; }
REPO=$(cd "${1:-}" 2>/dev/null && pwd) || fail "no folder ${1:-}"
OLD=$(cd "${2:-}" 2>/dev/null && pwd) || fail "no folder ${2:-} (the tag's tree: git archive v7.7.3.2 firmware/core | tar -x -C <old>)"
for e in data-model.h=6f8e37db0f68d432461d1a5a7eb522fb6a8add7c2c170380dd2e7fe5f64e2d05 \
         nvs-persistence.h=8d98e2b6c5853ead1dbbe78c745be26d7e782ff25f15c63036f783f188ad65c4 \
         deferred-management.h=bf91b06a6c56ef4152558c9713b59becb7e54cd9edc6deb2b0fdcfab3182039c \
         registration.h=0a452c80c0a2fe4d738ad300e40081f4587d94dca64dc7fa1798ebf0f78f98a8; do
  f="$OLD/firmware/core/${e%%=*}"; [ -f "$f" ] || fail "<old> is not v7.7.3.2: $f is missing"
  got=$(sha256sum < "$f" | cut -c1-64); [ "$got" = "${e#*=}" ] || fail "<old> is not v7.7.3.2: $f has the SHA-256 $got, not v7.7.3.2's ${e#*=}"
done
IDF=${3:-${PLATFORMIO_CORE_DIR:-$HOME/.platformio}/packages/framework-espidf/components/nvs_flash}
[ -f "$IDF/src/nvs_storage.cpp" ] || fail "no ESP-IDF NVS sources in $IDF (compile the firmware once, or name the folder)"
for f in t17_xver.cpp t17_boot.cpp nvs/flash.cpp; do [ -f "$H/$f" ] || fail "$f is missing"; done
W=$(mktemp -d) || fail "no temporary folder"
trap 'rm -rf "$W"' EXIT
SAN="-fsanitize=address,undefined -fsanitize-address-use-after-scope -fno-sanitize-recover=all -fno-omit-frame-pointer"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
mkdir -p "$W/idf" && cp "$IDF"/src/*.cpp "$IDF"/src/*.hpp "$IDF"/src/*.h "$IDF"/include/* "$IDF"/private_include/* "$W/idf/" || fail "the copy of ESP-IDF's NVS"
rm -f "$W"/idf/nvs_encrypted_partition.*
for mode in plain asan; do
  F=""; [ $mode = asan ] && F="$SAN"; mkdir -p "$W/obj-$mode"
  for f in "$W"/idf/*.cpp "$H/nvs/flash.cpp"; do
    d=""; [ "${f##*/}" = nvs_partition_manager.cpp ] && d="-DESP_PLATFORM=1"
    g++ -std=gnu++20 -O1 -g -w -DLINUX_TARGET=1 $F $d -I"$H/nvs" -I"$W/idf" -c "$f" -o "$W/obj-$mode/$(basename "$f" .cpp).o" &
  done
done
wait
for mode in plain asan; do
  [ "$(ls "$W/obj-$mode"/*.o | wc -l)" = "$(ls "$W"/idf/*.cpp "$H/nvs/flash.cpp" | wc -l)" ] || fail "ESP-IDF's NVS does not build ($mode)"
done
build() { # $1 folder with firmware/core, $2 program, $3 mode
  local F=""; [ "${3:-plain}" = asan ] && F="$SAN"
  g++ -std=gnu++20 -O0 -g -Wall -Wno-unused-function -Wno-unused-variable -Wno-unused-but-set-variable -Wno-missing-field-initializers $F \
    -I"$H/nvs" -I"$W/idf" -I"$1" -idirafter "$H/stubs" -o "$2" "$H/t17_xver.cpp" "$W/obj-${3:-plain}"/*.o \
    -Wl,--wrap=esp_partition_write,--wrap=esp_partition_write_raw,--wrap=esp_partition_erase_range > "$2.log" 2>&1 \
    || { grep -E 'error|undefined' "$2.log" | head -12; return 1; }
}
build "$OLD" "$W/xo" & build "$REPO" "$W/xn" & build "$OLD" "$W/xo-asan" asan & build "$REPO" "$W/xn-asan" asan & wait
for x in xo xn xo-asan xn-asan; do [ -x "$W/$x" ] || fail "t17_xver does not build ($x; xo: $OLD, xn: $REPO): $(grep -E 'error|undefined' "$W/$x.log" | head -3)"; done
LOG="$W/run.log"
step() { # $1 program (xo, xn, or a mutant's), $2 what, then the arguments; a step that does not pass ends the sequence
  "$1" "${@:3}" >> "$LOG" 2>&1 || { echo "  step failed: $2 ($(basename "$1") ${*:3})" >> "$LOG"; return 1; }
}
sequence() { # $1 the old program, $2 the new one, $3 the image: the base sequence on a new image; 0 only when every step passes
  local o=$1 n=$2 i=$3
  step "$o" "new image" new "$i" && step "$o" "v7.7.3.2 writes hours 0..29" w "$i" 0 30 && step "$o" "v7.7.3.2 reads them" c "$i" 30 \
  && step "$n" "v7.7.3.3 reads every point of v7.7.3.2" c "$i" 30 && step "$n" "v7.7.3.3 writes hours 30..59" w "$i" 30 60 \
  && step "$n" "v7.7.3.3 reads them" c "$i" 60 && step "$o" "v7.7.3.2 reads every point, old and new" c "$i" 60 \
  && step "$o" "v7.7.3.2 writes hours 60..61" w "$i" 60 62 && step "$n" "v7.7.3.3 reads them" c "$i" 62
}
: > "$LOG"
for x in "" -asan; do
  sequence "$W/xo$x" "$W/xn$x" "$W/base$x.img" || { grep -E '^FAIL|step failed|ERROR: (Address|Leak)Sanitizer|runtime error:' "$LOG" | head -8; fail "the base sequence${x:+ with ASan}"; }
  ! grep -qE 'ERROR: (Address|Leak)Sanitizer|runtime error:' "$LOG" || fail "the base sequence${x:+ with ASan}: a sanitizer error"
done
echo "run-xver-test: base sequence PASS, plain and with ASan ($(grep -c '^XVER PASS' "$LOG") steps: v7.7.3.2 writes, v7.7.3.3 reads every point and writes, v7.7.3.2 reads every point)"
digest() { grep '^XVER digest:' "$LOG" | tail -1 | cut -d' ' -f3-; }
cuts() { # $1 the writer, $2 the other version, $3 name: a cut at each flash write of the writer's save of hour 62, in turn;
  # LOSSY: the number of cuts after which older points of the window being saved are lost
  local k=1 rc c=0 lossy=0 i="$W/cut.img" a="$W/cut-a.img" b="$W/cut-b.img" d1 d2
  while :; do
    cp "$W/base.img" "$i"
    "$1" w "$i" 62 63 "$k" >> "$LOG" 2>&1; rc=$?
    [ $rc = 0 ] && break
    [ $rc = 3 ] || fail "$3: the cut save at write $k ends with $rc"
    cp "$i" "$a" && cp "$i" "$b" || fail "copy"
    { step "$1" "$3: the writer's version reads after the cut at write $k" c "$a" 63 60 63 && d1=$(digest) \
      && step "$2" "$3: the other version reads after the cut at write $k" c "$b" 63 60 63 && d2=$(digest) \
      && { [ "$d1" = "$d2" ] || { echo "  step failed: $3: after the cut at write $k the versions serve other points ($d1 / $d2)" >> "$LOG"; false; }; }; } \
      || { grep -E '^FAIL|step failed' "$LOG" | tail -4; fail "$3: cut at write $k"; }
    grep '^XVER check:' "$LOG" | tail -1 | grep -q '; 0 points of hours 60..61 lost' || lossy=$((lossy + 1))
    { step "$2" "$3: the other version saves hour 63 after the cut at write $k" w "$b" 63 64 \
      && step "$2" "$3: the other version reads hour 63 whole" c "$b" 64 60 63 && d1=$(digest) \
      && step "$1" "$3: the writer's version reads hour 63 whole" c "$b" 64 60 63 && d2=$(digest) \
      && { [ "$d1" = "$d2" ] || { echo "  step failed: $3: after the save on, the versions serve other points ($d1 / $d2)" >> "$LOG"; false; }; }; } \
      || { grep -E '^FAIL|step failed' "$LOG" | tail -4; fail "$3: cut at write $k"; }
    c=$((c + 1)); k=$((k + 1))
    [ $k -le 2000 ] || fail "$3: more than 2000 flash writes in one hourly save"
  done
  [ $c -ge 8 ] || fail "$3: only $c cuts"
  LOSSY=$lossy
  echo "run-xver-test: $3 PASS ($c cuts, one at each flash write of the save: both versions serve the same points, none wrong; $lossy cuts lose older points of the window being saved)"
}
lossy_cmp() { # v7.7.3.3's save ($lossy_new cuts that lose older points of the window) against v7.7.3.2's ($lossy_old)
  [ "$lossy_new" -le "$lossy_old" ] || fail "the v7.7.3.3 save loses older points of the window at $lossy_new cuts, v7.7.3.2's at $lossy_old"
}
cuts "$W/xn" "$W/xo" "v7.7.3.3 cut"; lossy_new=$LOSSY
cuts "$W/xo" "$W/xn" "v7.7.3.2 cut"; lossy_old=$LOSSY
lossy_cmp
echo "run-xver-test: lossy cuts PASS: the v7.7.3.3 save loses older points of the window at $lossy_new cuts, v7.7.3.2's at $lossy_old"
mutant() { # $1 name, $2 the step that must fail, or "lossy": the mutant passes the sequence, and its save loses older points of
  # the window at more cuts than v7.7.3.2's; the edit comes on stdin as python over the text of `dm` (data-model.h) and `n` (nvs-persistence.h)
  local m="$W/mutant-$1" LOG="$W/mutant-$1/run.log" out; mkdir -p "$m/firmware" && cp -r "$REPO/firmware/core" "$m/firmware/" || fail "mutant $1: copy"
  { cat << 'PY'
import sys
B = sys.argv[1] + "/firmware/core/"
def load(f): return open(B + f, encoding="utf-8").read()
def swap(s, old, new):
    if s.count(old) != 1: sys.exit("%d places for %r" % (s.count(old), old))
    return s.replace(old, new)
def drop(s, text):
    lines = s.split("\n"); kept = [l for l in lines if text not in l]
    if len(kept) == len(lines): sys.exit("no line holds %r" % text)
    return "\n".join(kept)
dm, n = load("data-model.h"), load("nvs-persistence.h")
PY
    cat
    printf '%s\n' 'for f, s in (("data-model.h", dm), ("nvs-persistence.h", n)): open(B + f, "w", encoding="utf-8").write(s)'
  } > "$m/mutant.py"
  python3 -I "$m/mutant.py" "$m" || fail "mutant $1: the edit does not apply"
  build "$m" "$m/xn" || fail "mutant $1 does not build"
  : > "$LOG"
  if [ "$2" = lossy ]; then
    sequence "$W/xo" "$m/xn" "$m/seq.img" || fail "mutant $1 fails the base sequence, not the count of the cuts: $(grep -F 'step failed:' "$LOG" | tail -1)"
    out=$(cuts "$m/xn" "$W/xo" "mutant $1 cut"; lossy_new=$LOSSY; lossy_cmp) && fail "mutant $1 passes the cuts: $(tail -n 1 <<< "$out")"
    tail -n 1 <<< "$out" | grep -qF "run-xver-test FAIL: the v7.7.3.3 save loses older points of the window at " \
      || fail "mutant $1 fails, but not at the count of the cuts: $(tail -n 1 <<< "$out")"
    echo "run-xver-test: mutant $1 fails as it must, at the count of the cuts: $(tail -n 1 <<< "$out")"; return
  fi
  sequence "$W/xo" "$m/xn" "$m/seq.img" && fail "mutant $1 passes the base sequence"
  grep -F 'step failed:' "$LOG" | tail -1 | grep -qF "step failed: $2 (" || fail "mutant $1 fails, but not at '$2': $(grep -F 'step failed:' "$LOG" | tail -1)"
  echo "run-xver-test: mutant $1 fails as it must, at '$2': $(grep -E '^FAIL' "$LOG" | head -1)"
}
mutant window-key "v7.7.3.3 reads every point of v7.7.3.2" << 'PY'
n = swap(n, "device_segment_key_(device_id, (int) (window % DEV3_KEY_WINDOWS))", "device_segment_key_(device_id, (int) ((window + 1) % DEV3_KEY_WINDOWS))")
n = drop(n, "static_assert(p7_key_is_(device3_window_key_(")
PY
mutant meta-key "v7.7.3.3 reads every point of v7.7.3.2" << 'PY'
n = swap(n, "    key.s[0] = 'm';\n    key.s[1] = '3';\n", "    key.s[0] = 'm';\n    key.s[1] = '4';\n")
n = drop(n, "static_assert(p7_key_is_(device3_meta_key_(")
PY
mutant layout-mark "v7.7.3.3 reads every point of v7.7.3.2" << 'PY'
n = swap(n, "      hash *= 16777619u;\n    }\n    hash *= 16777619u;\n  }\n  return hash == 0 ? 1 : hash;", "      hash *= 16777619u;\n    }\n  }\n  return hash == 0 ? 1 : hash;")
PY
mutant one-way "v7.7.3.2 reads every point, old and new" << 'PY'
dm = swap(dm, "static constexpr uint16_t DEV3_VERSION = 1;", "static constexpr uint16_t DEV3_VERSION = 2;")
n = swap(n, "win.header.version != DEV3_VERSION", "(win.header.version != 1 && win.header.version != DEV3_VERSION)")
n = swap(n, "loaded.version != DEV3_VERSION", "(loaded.version != 1 && loaded.version != DEV3_VERSION)")
PY
mutant erase-first lossy << 'PY'
n = swap(n, "  esp_err_t err = nvs_set_blob(work.handle, key.s, &cache.win, sizeof(DeviceWindow));", "  nvs_erase_key(work.handle, key.s);\n  esp_err_t err = nvs_set_blob(work.handle, key.s, &cache.win, sizeof(DeviceWindow));")
PY
echo "run-xver-test PASS (base sequence plain and ASan; every cut of both versions' hourly save; 5 mutants fail)"
