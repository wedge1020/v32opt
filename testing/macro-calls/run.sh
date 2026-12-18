#!/usr/bin/env bash
##
## run.sh - regression test: a macro call is unknown code (src/tools.c, parse_vircon32_asm).
## v32opt has no preprocessor and does not read %include files, so it cannot see what a line such
## as "SYS3 SYS_NUMBER, 20, 0, R1" does. It used to take such lines for data, which say nothing
## about registers, and at -O2 peephole-dead-stores deleted "mov R1, [SCORE]" before the call and
## peephole-compiler-myopia the reload "mov R0, [LIVES]" after "SYS2 ..." (brkC, Computer
## Organization). Now a macro call may read and write every register and memory, a %rep body is
## the same, and a %macro definition's body is left as written.
##   macros.asm + syscalls.inc   brkC's _draw_hud and the end of its _play, two macros that use
##                               registers they do not name, a %macro defined in the file, a %rep
## Each level must keep the loads and the definition, and (with v32as and v32sim) the program must
## leave the same RAM as the unoptimized one (STRICT=1, assembled without --standard).
## TEETH: the 20261215 optimizer deletes the loads before the calls and the reload after SYS2, the
## "mov R1, R1" in the definition, and folds the %rep loop to "MOV R1, 1"; its runs differ in v32sim.
## Usage: ./run.sh [path/to/v32opt]     (or V32OPT=path, default ../../bin/v32opt)
##
HERE="$(cd "$(dirname "$0")" && pwd)"
OPT="${1:-${V32OPT:-${HERE}/../../bin/v32opt}}"
case "${OPT}" in /*) ;; *) OPT="$(pwd)/${OPT}" ;; esac
DIFF="${HERE}/../differential"
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT
status=0
ncases=0
fail() { echo "FAIL: $1"; status=1; }
[ -x "${OPT}" ] || { echo "FAIL: ${OPT} is not an executable"; exit 1; }

A="${HERE}/macros.asm"
# code lines only, comments and spacing removed, so "mov   R1, [SCORE]" reads "mov R1, [SCORE]"
code() { sed -e 's/;.*//' -e 's/^[ \t]*//' -e 's/[ \t]*$//' -e 's/[ \t][ \t]*/ /g' -e '/^$/d' "$1"; }
has() { ncases=$((ncases + 1)); grep -qxF "$2" "$1" || fail "$3"; }
for o in -O1 -O2 -O3 -Os; do
    out="${TMP}/o${o}.asm"
    "${OPT}" "${A}" "${o}" -o "${out}" >/dev/null 2>&1 || { fail "${o}: v32opt failed"; continue; }
    code "${out}" > "${out}.code"
    for l in 'mov R1, [SCORE]' 'mov R1, [LEVEL]' 'mov R1, [LIVES]' 'mov R1, [PX]' 'mov R2, [PW]'; do
        has "${out}.code" "${l}" "${o}: '${l}' before a SYSn call was deleted"
    done
    [ "$(grep -cxF 'mov R0, [LIVES]' "${out}.code")" -eq 2 ] || fail "${o}: the reload of LIVES after SYS2 was deleted"
    ncases=$((ncases + 1))
    has "${out}.code" 'mov R1, R1' "${o}: the body of the %macro defined in the file was changed"
    has "${out}.code" 'mov R2, 77' "${o}: the R2 that LOG_R2 reads was deleted"
    has "${out}.code" 'mov [0x111], R3' "${o}: the R3 that GET_R3 sets is not stored"
    n="$(awk '/^%rep/{on=1; next} /^%endrep/{on=0} on' "${out}.code" | grep -cxF 'iadd R1, 1')"
    ncases=$((ncases + 1)); [ "${n}" -eq 1 ] || fail "${o}: the %rep body was changed"
    has "${out}.code" 'mov R1, 0' "${o}: the start value of the %rep count was folded away"
done

V32AS="${V32AS:-${HERE}/../../../v32as/bin/v32as}"
V32SIM="${V32SIM:-${HERE}/../../../v32sim/bin/v32sim}"
if [ -x "${V32AS}" ] && [ -x "${V32SIM}" ]; then
    ( cd "${DIFF}" && V32OPT="${OPT}" V32AS="${V32AS}" V32SIM="${V32SIM}" WORK="${TMP}/work" STRICT=1 V32ASFLAGS= \
        python3 run.py --flags "-O1" --flags "-O2" --flags "-O3" --flags "-Os" "${A}" ) > "${TMP}/diff.txt" 2>&1 || {
        grep -E '^(FAIL|ERROR)|differ' "${TMP}/diff.txt" | head -5; fail "the optimized program differs in v32sim"; }
    ncases=$((ncases + 1))
else
    echo "SKIP: macro-calls simulator comparison (no v32as / v32sim)"
fi
[ ${status} -eq 0 ] && echo "PASS: macro-calls (${ncases} checks)"
exit ${status}
