#!/usr/bin/env bash
##
## run.sh - regression test: stores at other constant addresses (peephole-forwarding) and FSUB 0.0 (peephole-algebra)
## fire_* are rewritten; keep_* are not: the same address under another name, a store through a
## register, FADD 0.0 and FSUB -0.0 (both turn -0.0 into +0.0).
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
A="${HERE}/constant.asm"
"${OPT}" "${A}" -fpeephole-forwarding -fpeephole-algebra -o "${TMP}/o.asm" >/dev/null 2>&1 || fail "v32opt failed"
changed() { [ "$(fn "${A}" "$1")" != "$(fn "${TMP}/o.asm" "$1")" ] || fail "$1: expected a rewrite"; }
kept()    { [ -n "$(fn "${A}" "$1")" ] && [ "$(fn "${A}" "$1")" = "$(fn "${TMP}/o.asm" "$1")" ] || fail "$1 was changed"; }
for f in fire_numbers fire_define fire_fsub; do changed $f; done
for f in keep_same keep_regbase keep_fzero; do kept $f; done
fn "${TMP}/o.asm" fire_numbers | grep -qiE 'mov R3, R1' || fail "fire_numbers: not forwarded"
fn "${TMP}/o.asm" fire_fsub | grep -qi fsub && fail "fire_fsub: FSUB 0.0 still there"
V32AS="${V32AS:-${HERE}/../../../v32as/bin/v32as}"
V32SIM="${V32SIM:-${HERE}/../../../v32sim/bin/v32sim}"
if [ -x "${V32AS}" ] && [ -x "${V32SIM}" ]; then
    ( cd "${DIFF}" && V32OPT="${OPT}" V32AS="${V32AS}" V32SIM="${V32SIM}" WORK="${TMP}/work" STRICT=1 \
        python3 run.py --flags "-fpeephole-forwarding -fpeephole-algebra" --flags "-O1" --flags "-O3" "${A}" ) > "${TMP}/diff.txt" 2>&1 || {
        grep -E '^(FAIL|ERROR)' "${TMP}/diff.txt" | head -5; fail "the optimized program differs in v32sim"; }
else
    echo "SKIP: constant-address simulator comparison (no v32as / v32sim)"
fi
[ ${status} -eq 0 ] && echo "PASS: constant-address"
exit ${status}
