#!/usr/bin/env bash
##
## run.sh - regression test: data after a function (function_last() in src/promote.c).
## A table under an ordinary label after the last function used to be counted as part of it, and
## because the function's own code names the label, none of its frame words were promoted.
##   trailing.asm   data trails the code: the loop's variables are promoted, the data is kept
##   middle.asm     data with code of the same function after it: stays in the range, so the
##                  frame word read after the data is not moved into a register
## Usage: ./run.sh [path/to/v32opt]     (or V32OPT=path, default ../../bin/v32opt)
##
HERE="$(cd "$(dirname "$0")" && pwd)"
OPT="${1:-${V32OPT:-${HERE}/../../bin/v32opt}}"
case "${OPT}" in /*) ;; *) OPT="$(pwd)/${OPT}" ;; esac
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT
status=0
fail() { echo "FAIL: $1"; status=1; }
[ -x "${OPT}" ] || { echo "FAIL: ${OPT} is not an executable"; exit 1; }
for level in -O2 -O3; do
    "${OPT}" "${HERE}/trailing.asm" ${level} -o "${TMP}/t.asm" >/dev/null || fail "trailing ${level}: v32opt failed"
    sed -n '/^__function_sum:/,/^_table:/p' "${TMP}/t.asm" | grep -qF '[BP-' && fail "trailing ${level}: a frame word is still in memory"
    [ "$(grep -c '^ *integer' "${TMP}/t.asm")" -eq 2 ] || fail "trailing ${level}: the data changed"
    "${OPT}" "${HERE}/middle.asm" ${level} -o "${TMP}/m.asm" >/dev/null || fail "middle ${level}: v32opt failed"
    sed -n '/^_case:/,$p' "${TMP}/m.asm" | grep -qF '[BP-1]' || fail "middle ${level}: the read after the data was changed"
    grep -qiE '^ *mov \[BP-1\], R0' "${TMP}/m.asm" || fail "middle ${level}: the store before the data was changed"
done
[ ${status} -eq 0 ] && echo "PASS: data-trailing"
exit ${status}
