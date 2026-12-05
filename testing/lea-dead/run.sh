#!/usr/bin/env bash
##
## run.sh - regression test: liveness counts "LEA Rd, [Rs+k]" as a write of Rd that does not read it
## (src/liveness.c). Seen through loop-unroll-partial, which needs the loop test's register dead at
## the loop's end: fire_lea is unrolled, keep_lea (the LEA reads that register) is left alone.
## Usage: ./run.sh [path/to/v32opt]     (or V32OPT=path, default ../../bin/v32opt)
##
HERE="$(cd "$(dirname "$0")" && pwd)"
OPT="${1:-${V32OPT:-${HERE}/../../bin/v32opt}}"
case "${OPT}" in /*) ;; *) OPT="$(pwd)/${OPT}" ;; esac
DIFF="${HERE}/../differential"
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT
status=0
fail() { echo "FAIL: $1"; status=1; }
[ -x "${OPT}" ] || { echo "FAIL: ${OPT} is not an executable"; exit 1; }
# code of function $2 of file $1, comments and indentation removed
fn() {
    awk -v f="__function_$2:" '$0 == f {on=1; next} on && /^__function_/ {exit} on && !/^[ \t]*;/ {print}' "$1" |
        sed -e 's/^[ \t]*//' -e 's/[ \t]*$//' -e '/^$/d'
}
A="${HERE}/lea.asm"
"${OPT}" "${A}" -O3 -o "${TMP}/o.asm" >/dev/null 2>&1 || fail "v32opt failed"
fn "${TMP}/o.asm" fire_lea | grep -q 'v32opt_unroll' || fail "fire_lea: not partially unrolled"
fn "${TMP}/o.asm" keep_lea | grep -q 'v32opt_unroll' && fail "keep_lea: unrolled although R0 is live"
V32AS="${V32AS:-${HERE}/../../../v32as/bin/v32as}"
V32SIM="${V32SIM:-${HERE}/../../../v32sim/bin/v32sim}"
if [ -x "${V32AS}" ] && [ -x "${V32SIM}" ]; then
    ( cd "${DIFF}" && V32OPT="${OPT}" V32AS="${V32AS}" V32SIM="${V32SIM}" WORK="${TMP}/work" STRICT=1 \
        python3 run.py --flags "-O2" --flags "-O3" "${A}" ) > "${TMP}/diff.txt" 2>&1 || {
        grep -E '^(FAIL|ERROR)' "${TMP}/diff.txt" | head -5; fail "the optimized program differs in v32sim"; }
else
    echo "SKIP: lea-dead simulator comparison (no v32as / v32sim)"
fi
[ ${status} -eq 0 ] && echo "PASS: lea-dead"
exit ${status}
