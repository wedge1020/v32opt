#!/usr/bin/env bash
##
## run.sh - regression test: peephole-abs (-O1, src/peephole/abs.c)
## fire_* become IABS (register and frame-word forms, INT_MIN included); keep_* stay (the compare's
## result read later, the float form, a scratch register that lives on, a compare of another value).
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
A="${HERE}/abs.asm"
"${OPT}" "${A}" -fpeephole-abs -o "${TMP}/o.asm" >/dev/null 2>&1 || fail "v32opt failed"
changed() { [ "$(fn "${A}" "$1")" != "$(fn "${TMP}/o.asm" "$1")" ] || fail "$1: expected a rewrite"; }
kept()    { [ -n "$(fn "${A}" "$1")" ] && [ "$(fn "${A}" "$1")" = "$(fn "${TMP}/o.asm" "$1")" ] || fail "$1 was changed"; }
for f in fire_ilt fire_jt fire_min fire_frame; do changed $f; fn "${TMP}/o.asm" $f | grep -qi iabs || fail "$f: no IABS"; done
for f in keep_bool keep_float keep_frame_live keep_other; do kept $f; done
V32AS="${V32AS:-${HERE}/../../../v32as/bin/v32as}"
V32SIM="${V32SIM:-${HERE}/../../../v32sim/bin/v32sim}"
if [ -x "${V32AS}" ] && [ -x "${V32SIM}" ]; then
    ( cd "${DIFF}" && V32OPT="${OPT}" V32AS="${V32AS}" V32SIM="${V32SIM}" WORK="${TMP}/work" STRICT=1 \
        python3 run.py --flags "-fpeephole-abs" --flags "-O1" --flags "-O3" "${A}" ) > "${TMP}/diff.txt" 2>&1 || {
        grep -E '^(FAIL|ERROR)' "${TMP}/diff.txt" | head -5; fail "the optimized program differs in v32sim"; }
else
    echo "SKIP: peephole-abs simulator comparison (no v32as / v32sim)"
fi
[ ${status} -eq 0 ] && echo "PASS: peephole-abs"
exit ${status}
