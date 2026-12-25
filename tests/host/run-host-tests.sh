#!/usr/bin/env bash
# R16 (v7.7.3.2), R17 (v7.7.3.3): builds and runs the host tests of tests/host/ twice, plain and with AddressSanitizer, LeakSanitizer and
# UBSan. The tests, their cuts and the stubs come from the folder that holds this file; the code under test is cut from
# the checkout <repo> (default: the repository that holds this file). Each build happens in a temporary folder; nothing is
# written in the tree. t17_boot has a runner of its own, run-boot-test.sh, which also does both modes; it needs a toolchain
# that has compiled the firmware once. The tests run side by side, one for each core; every failing test is named, and a
# missing test, cut or runner is a failure. Supplied file; do not change it.
# Usage: bash tests/host/run-host-tests.sh [<repo> [<test> ...]]   (default: every test)
set -u
H=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "${1:-$H/../..}" 2>/dev/null && pwd) || { echo "run-host-tests FAIL: no folder ${1:-}"; exit 1; }
[ $# -gt 0 ] && shift
ALL="t16_import_guard t16_import_grammar t16_http t16_ping t16_ble_guard t16_event_stream t17_reader t17_census t17_import t17_boot"
TESTS=${*:-$ALL}
fail() { echo "run-host-tests FAIL: $*"; exit 1; }
for t in $TESTS; do case " $ALL " in *" $t "*) ;; *) fail "unknown test $t (known: $ALL)";; esac; done
command -v g++ >/dev/null || fail "no g++"
command -v python3 >/dev/null || fail "no python3"
W=$(mktemp -d) || fail "no temporary folder"
trap 'rm -rf "$W"' EXIT
SAN="-fsanitize=address,undefined -fsanitize-address-use-after-scope -fno-sanitize-recover=all -fno-omit-frame-pointer"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1
printf '#include <cstdlib>\nint main(){ void *p = malloc(8); free(p); return 0; }\n' > "$W/asan.cpp"
{ g++ $SAN "$W/asan.cpp" -o "$W/asan" && "$W/asan"; } > /dev/null 2>&1 \
  || fail "g++ has no AddressSanitizer/UBSan runtime (libasan, libubsan)"
BASE="-std=gnu++20 -O0 -g -pthread -Wall -Wno-unused-function -Wno-unused-variable -Wno-missing-field-initializers -DUSE_ESP32"
for t in $TESTS; do
  if [ "$t" = t17_boot ]; then need="t17_boot.cpp t17_boot_cut.py run-boot-test.sh"; else need="$t.cpp ${t}_cut.py"; fi
  for f in $need; do [ -f "$H/$f" ] || fail "$f is missing"; done
done
run() { # $1 test: both modes; the exit code of the subshell is the result
  local t=$1 up mode o F rc
  if [ "$t" = t17_boot ]; then
    bash "$H/run-boot-test.sh" "$REPO" > "$W/boot.log" 2>&1; rc=$?
    { [ $rc -eq 0 ] && grep -q '^run-boot-test PASS' "$W/boot.log"; } || { grep FAIL "$W/boot.log" | head -12; fail "$t: exit $rc"; }
    echo "run-host-tests: $t plain PASS"; echo "run-host-tests: $t asan PASS"
    return 0
  fi
  up=$(echo "$t" | tr 'a-z' 'A-Z')
  for mode in plain asan; do
    o="$W/$t-$mode"; mkdir -p "$o"
    python3 -I "$H/${t}_cut.py" "$REPO" "$o" > "$o/cut.log" 2>&1 || { cat "$o/cut.log"; fail "$t $mode: cut"; }
    F="$BASE"; [ "$mode" = asan ] && F="$BASE $SAN"
    g++ $F -I"$H/stubs" -I"$o" -I"$REPO/firmware/local_components/web_server_idf" -o "$o/$t" "$H/$t.cpp" > "$o/build.log" 2>&1 \
      || { tail -20 "$o/build.log"; fail "$t $mode: build"; }
    { (cd "$o" && "./$t") > "$o/run.log" 2>&1; } 2>/dev/null   # a crash shows as its exit code, 139 for SIGSEGV
    rc=$?
    if [ $rc -ne 0 ] || ! grep -qx "$up PASS: every case" "$o/run.log" \
       || grep -qE 'ERROR: AddressSanitizer|ERROR: LeakSanitizer|runtime error:' "$o/run.log"; then
      grep -E '^FAIL|FAIL \(|ERROR: (Address|Leak)Sanitizer|runtime error:|^SUMMARY' "$o/run.log" | head -12
      fail "$t $mode: exit $rc"
    fi
    echo "run-host-tests: $t $mode PASS"
  done
}
JOBS=$(nproc 2>/dev/null || echo 2)
for t in $TESTS; do
  while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do wait -n; done
  (trap - EXIT; run "$t" > "$W/$t.out" 2>&1; echo $? > "$W/$t.rc") &   # fail() ends run()'s subshell before the rc is written
done
wait
bad=""; n=0
for t in $TESTS; do
  cat "$W/$t.out"
  if [ "$(cat "$W/$t.rc" 2>/dev/null)" = 0 ] && [ "$(grep -c "^run-host-tests: $t [a-z]* PASS$" "$W/$t.out")" = 2 ]; then n=$((n + 2)); else bad="$bad $t"; fi
done
[ -z "$bad" ] || fail "not every test passed:$bad"
echo "run-host-tests PASS ($n runs: $(echo $TESTS | wc -w) tests, plain and ASan)"
