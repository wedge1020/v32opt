#!/usr/bin/env bash
##
## run.sh - regression test: loop-hoist (-O3, src/peephole/loop_hoist.c)
## fire_* loops have a chain moved in front of them; keep_* are left alone (a store, a division
## that could fault in a loop that never runs, a register read after a zero-trip loop, a CALL).
## Structural checks need only v32opt; the simulator comparison (RAM image, STRICT=1) also needs
## v32as and v32sim (V32AS, V32SIM) and is skipped without them.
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
A="${HERE}/hoist.asm"
"${OPT}" "${A}" -floop-hoist -o "${TMP}/o.asm" >/dev/null 2>&1 || fail "v32opt failed"
changed() { [ "$(fn "${A}" "$1")" != "$(fn "${TMP}/o.asm" "$1")" ] || fail "$1: expected a rewrite"; }
kept()    { [ -n "$(fn "${A}" "$1")" ] && [ "$(fn "${A}" "$1")" = "$(fn "${TMP}/o.asm" "$1")" ] || fail "$1 was changed"; }
for f in fire_move fire_fold fire_copy; do changed $f; done
for f in keep_store keep_div keep_zero keep_call; do kept $f; done
fn "${TMP}/o.asm" fire_move | sed -n '/^_a_loop:/,/^_a_end:/p' | grep -q 'imul' && fail "fire_move: imul still in the loop"
fn "${TMP}/o.asm" fire_fold | sed -n '/^_b_loop:/,/^_b_end:/p' | grep -qF '[BP+2]' && fail "fire_fold: the parameter is still loaded in the loop"
"${OPT}" "${A}" -Os -t -o "${TMP}/s.asm" | grep -q loop-hoist && fail "-Os runs loop-hoist"
V32AS="${V32AS:-${HERE}/../../../v32as/bin/v32as}"
V32SIM="${V32SIM:-${HERE}/../../../v32sim/bin/v32sim}"
if [ -x "${V32AS}" ] && [ -x "${V32SIM}" ]; then
    ( cd "${DIFF}" && V32OPT="${OPT}" V32AS="${V32AS}" V32SIM="${V32SIM}" WORK="${TMP}/work" STRICT=1 \
        python3 run.py --flags "-floop-hoist" --flags "-O3" "${A}" ) > "${TMP}/diff.txt" 2>&1 || {
        grep -E '^(FAIL|ERROR)' "${TMP}/diff.txt" | head -5; fail "the optimized program differs in v32sim"; }
else
    echo "SKIP: loop-hoist simulator comparison (no v32as / v32sim)"
fi
[ ${status} -eq 0 ] && echo "PASS: loop-hoist"
exit ${status}
