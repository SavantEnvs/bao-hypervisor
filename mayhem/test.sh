#!/usr/bin/env bash
#
# mayhem/test.sh — RUN this repo's OWN functional test suite (already built by mayhem/build.sh).
# exit 0 = pass. EDIT per repo. PATCH-grade oracle: after an agent patches the source, the grader
# rebuilds (build.sh) then runs this. DELETE this file if the repo has no meaningful tests.
#
# IMPORTANT:
#  * Must assert BEHAVIOR/OUTPUT, not just exit status. The oracle has to check asserted values /
#    golden-output diffs / known-answer results — so a PATCH that "fixes" a bug by making the program
#    exit(0) (or any no-op) FAILS here. Running inputs and checking only "exit 0 / didn't crash" is
#    NOT a functional test (it's trivially reward-hackable) — use the project's real assertion suite.
#  * Do NOT build here — mayhem/build.sh already compiled the test suite (with the project's normal
#    flags). This script only RUNS the pre-built tests and reports counts. If the test runner is
#    missing, that's a build.sh bug — fail loudly rather than silently rebuilding.
#  * REQUIRED OUTPUT — a CTRF (https://ctrf.io) summary so Mayhem/the PATCH grader reads the counts:
#      - writes a CTRF JSON report to ${CTRF_REPORT:-$SRC/ctrf-report.json}, and
#      - prints a one-line `CTRF {...}` marker to stdout (same JSON, compact).
#    Only `results.summary` (with tests/passed/failed/pending/skipped/other) is required.
#    Use the emit_ctrf helper below; it computes tests = passed+failed+skipped and sets the exit
#    code (0 iff failed==0). Map your framework's output to passed/failed/skipped.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${MAYHEM_JOBS:=$(nproc)}"   # build parallelism; env-overridable, falls back to nproc (use -j"$MAYHEM_JOBS")
cd "$SRC"

# emit_ctrf <tool> <passed> <failed> [skipped] [pending] [other]
# Writes a CTRF report (file + stdout `CTRF {...}` marker) and returns non-zero iff failed>0.
emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

# Bao has no upstream test suite. build.sh builds known-answer self-tests of the guest-facing
# interrupt-controller emulation (mayhem/harnesses/selftest_*.c, normal flags): each drives the
# emulated vAPLIC / vPLIC through guest MMIO loads/stores and asserts the register values the
# RISC-V AIA / PLIC specs require, printing "selftest <name>: passed=P failed=F".
passed=0; failed=0
for t in vaplic vplic hypercall vgicv3; do
  bin="$SRC/build/fuzz/test/selftest_$t"
  if [ ! -x "$bin" ]; then
    echo "missing $bin (mayhem/build.sh did not build it)" >&2
    failed=$((failed + 1)); continue
  fi
  out=$("$bin" 2>&1); rc=$?
  echo "$out"
  line=$(printf '%s\n' "$out" | grep -E "^selftest $t: passed=[0-9]+ failed=[0-9]+$" | tail -1)
  if [ -z "$line" ]; then
    echo "selftest_$t produced no summary (rc=$rc)" >&2
    failed=$((failed + 1)); continue
  fi
  p=$(sed -E 's/.*passed=([0-9]+).*/\1/' <<<"$line"); f=$(sed -E 's/.*failed=([0-9]+).*/\1/' <<<"$line")
  # the self-tests have a fixed number of checks: fewer means the test was cut short
  case "$t" in vaplic) want=22 ;; vplic) want=15 ;; hypercall) want=23 ;; vgicv3) want=11 ;; esac
  if [ "$rc" -ne 0 ] || [ $((p + f)) -ne "$want" ]; then
    echo "selftest_$t: rc=$rc, $((p + f)) checks (want $want)" >&2
    f=$((f + 1))
  fi
  passed=$((passed + p)); failed=$((failed + f))
done
emit_ctrf "bao-emul-selftest" "$passed" "$failed" 0
