#!/usr/bin/env bash
##
## run.sh - regression test: lua-loop-version (-L lua, -O3; src/peephole/lua_checks.c). A loop that checks a
## global table on every pass (t[i] with t global) is copied: before it, the words are checked once to hold
## tables (and, in --int code, for counted loops, the index range against the array part once); the copy then
## runs without those checks, the original loop runs otherwise. Programs (Lua source and v32lua's output next to
## it, so no compiler is needed; the first line of each .asm says how it was made):
##   directed.lua  nine functions p01..p09, all copied (see the comments at its top)
##   directed_int.asm  (v32lua --int): eight bounds tests made once (p02 two of them; p09 none: its index is
##                 not the counter); directed_float.asm: the same nine copies, no bounds tests (float code)
## Checked: the count (-t prints "lua-loop-version:9"), the debug comments (-d) per loop, that p01's copy has
## neither a table check nor a bounds test and its exit test at the bottom (loop-invert runs on copies) while
## p09's copy keeps its bounds test, the results r_* agree with the unoptimized program at -O3, -O3
## -fno-lua-loop-version and -Os, the pass is off at -O2, -Os, with -fno-lua-loop-version and --trigger-max=0,
## and --check-src is clean. Hand-made variants of directed_int.asm (one or two lines added):
##   a1  a store to [G_ALIAS], a %define at g's address, at the top of p01's loop: p01 is not copied (13)
##   a2  a store to [RET_COUNT] (a %define at no global's address) there: p01 is still copied
##   a3  a store through a register there: still copied (g's address is never in a register)
##   a4  a3, plus g's address as a number elsewhere (g is then "weak"): p01 is not copied
## Needs v32as and v32sim built next to this project for the result checks.
## Usage: ./run.sh [path/to/v32opt]     (or V32OPT=path, default ../../bin/v32opt)
##
#########################################################################
HERE="$(cd "$(dirname "$0")" && pwd)"
OPT="${1:-${V32OPT:-${HERE}/../../bin/v32opt}}"
case "${OPT}" in /*) ;; *) OPT="$(pwd)/${OPT}" ;; esac
RUN="${HERE}/../lua-asm-run/asmrun.py"
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT
status=0
ncases=0
fail() { echo "FAIL: $1"; status=1; }
check() { ncases=$((ncases + 1)); eval "$1" || fail "$2"; }

[ -x "${OPT}" ] || { echo "FAIL: ${OPT} is not an executable"; exit 1; }

count() {   # count FILE FLAGS... : the number lua-loop-version reports (-t)
    local f="$1"; shift
    "${OPT}" "${f}" -L lua "$@" -t -o "${TMP}/t.asm" 2>/dev/null | sed -n 's/^lua-loop-version:\([0-9]*\)$/\1/p' | head -1
}
agree() {   # agree FILE FLAGS... : the results of the optimized run are those of the unoptimized one
    local f="$1" want got; shift
    ncases=$((ncases + 1))
    want="$(python3 "${RUN}" "${f}")"
    got="$(python3 "${RUN}" --opt "${OPT}" "${f}" -- "$@")"
    [ -n "${want}" ] && [ "${want}" = "${got}" ] || fail "$(basename "${f}") $*: unoptimized '${want}', optimized '${got}'"
}
copied() {  # copied OUT FN : the number of "copied" comments for FN's loop
    grep -c "loop __$2_for_start_0 copied" "$1"
}
copy_of() { # copy_of OUT FN : the copy of FN's loop (from its label to the original loop's label)
    sed -n "/^__v32opt_tv[0-9]*___$2_for_start_0:/,/^__$2_for_start_0:/p" "$1" | grep -v '^;'
}
add_line() { # add_line FILE REGEX-START REGEX TEXT OUT : TEXT after the first line matching REGEX past REGEX-START
    awk -v st="$2" -v re="$3" -v ins="$4" '{print} $0 ~ st {f=1} f && !d && $0 ~ re {print ins; d=1}' "$1" > "$5"
}

I="${HERE}/directed_int.asm"; F="${HERE}/directed_float.asm"

# ---- the copies
check '[ "$(count "${I}" -O3)" = 9 ]' "directed_int.asm -O3: expected lua-loop-version:9, got '$(count "${I}" -O3)'"
check '[ "$(count "${F}" -O3)" = 9 ]' "directed_float.asm -O3: expected lua-loop-version:9"
for fl in -O1 -O2 -Os "-O3 -fno-lua-loop-version" "-O3 --trigger-max=0"; do
    check '[ "$(count "${I}" ${fl})" = "" ]' "directed_int.asm ${fl}: the pass ran"
done
"${OPT}" "${I}" -L lua -O3 -d -o "${TMP}/i.asm" >/dev/null 2>&1 || fail "directed_int.asm -O3 -d: v32opt failed"
"${OPT}" "${F}" -L lua -O3 -d -o "${TMP}/f.asm" >/dev/null 2>&1 || fail "directed_float.asm -O3 -d: v32opt failed"
for p in p01 p02 p03 p04 p05 p06 p07 p08 p09; do
    want=2; [ "${p}" = p09 ] && want=1
    check '[ "$(copied "${TMP}/i.asm" ${p})" = ${want} ]' "int ${p}: expected ${want} 'copied' comment(s), got $(copied "${TMP}/i.asm" ${p})"
    check '[ "$(copied "${TMP}/f.asm" ${p})" = 1 ]' "float ${p}: the loop was not copied (or got a bounds test)"
done
check 'grep -q "loop __p02_for_start_0 copied: 2 bounds tests" "${TMP}/i.asm"' "int p02: expected 2 bounds tests made once"
copy_of "${TMP}/i.asm" p01 > "${TMP}/c1.asm"
check '[ -s "${TMP}/c1.asm" ] && ! grep -q "BOXED_DATA" "${TMP}/c1.asm"' "int p01: its copy still checks for a table"
check '[ -s "${TMP}/c1.asm" ] && ! grep -q "TABLE_ARRAYSIZE" "${TMP}/c1.asm"' "int p01: its copy still has a bounds test"
check 'grep -qE "^ *JF +R[0-9]+, __v32opt_loop_" "${TMP}/c1.asm"' "int p01: its copy was not inverted (exit test at the top)"
check 'copy_of "${TMP}/i.asm" p09 | grep -q "TABLE_ARRAYSIZE"' "int p09: the bounds test of a non-counter index left the copy"
check '[ -n "$(copy_of "${TMP}/f.asm" p01)" ]' "float p01: no copy"
check '! copy_of "${TMP}/f.asm" p01 | grep -q "BOXED_DATA"' "float p01: its copy still checks for a table"
check '"${OPT}" "${I}" -L lua -O3 --check-src -o "${TMP}/cs.asm" >/dev/null 2>&1' "directed_int.asm -O3 --check-src: not clean"

# ---- the results
for v in "${I}" "${F}"; do
    agree "${v}" -O3
    agree "${v}" -O3 -fno-lua-loop-version
    agree "${v}" -Os
done

# ---- hand-made variants
add_line "${I}" '^%define  var_h ' '' '%define  G_ALIAS                  0x00000084' "${TMP}/a0.asm"
add_line "${TMP}/a0.asm" '^__p01_for_start_0:' "; load 's'$" $'    MOV   R6, [var_g]\n    MOV   [G_ALIAS], R6' "${TMP}/a1.asm"
add_line "${I}" '^__p01_for_start_0:' "; load 's'$" $'    MOV   R6, 1\n    MOV   [RET_COUNT], R6' "${TMP}/a2.asm"
add_line "${I}" '^__p01_for_start_0:' "; load 's'$" $'    MOV   R6, MV_BUF\n    MOV   [R6], R1' "${TMP}/a3.asm"
add_line "${TMP}/a3.asm" '^__function_p09:' '' '    MOV   R6, 0x00000084' "${TMP}/a4.asm"
var() {     # var NAME EXPECTED-COPIES-OF-P01 WHAT
    "${OPT}" "${TMP}/$1.asm" -L lua -O3 -d -o "${TMP}/$1.o.asm" >/dev/null 2>&1
    local got; got="$(copied "${TMP}/$1.o.asm" p01)"
    ncases=$((ncases + 1))
    [ "${got}" = "$2" ] || fail "$1: $3 (p01 'copied' comments: ${got}, expected $2)"
    agree "${TMP}/$1.asm" -O3
}
var a1 0 "a store through a %define at g's address must keep p01 from being copied"
check 'V32OPT_LOOPVERSION_DEBUG=1 "${OPT}" "${TMP}/a1.asm" -L lua -O3 -o /dev/null 2>&1 | grep -q "__p01_for_start_0 .* refused (13)"' "a1: not refused for its reason (13)"
var a2 2 "a store to [RET_COUNT] must not keep p01 from being copied"
var a3 2 "a store through a register must not keep p01 from being copied while g's address is never a number"
var a4 0 "a store through a register must keep p01 from being copied once g's address is a number in the code"

if [ "${status}" = 0 ]; then
    echo "PASS: lua-loop-version (${ncases} checks)"
else
    echo "FAIL: lua-loop-version (see above)"
fi
exit "${status}"
