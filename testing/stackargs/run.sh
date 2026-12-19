#!/usr/bin/env bash
##
## run.sh - regression test: ';@stackargs', 'noreturn' and a switch's jump table in the liveness walk (doc/hints.md).
## stackargs.asm is v32cc's output for stackargs.c. With the hints the variables of sort() and sum() live in
## registers across their checks, without them they do not, and the program computes the same at every level.
## Structural checks need only v32opt; the rest also v32as and v32sim (V32AS, V32SIM).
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
A="${HERE}/stackargs.asm"
# how many lines of function $2 of file $1 name R3..R10
regs() {
    awk -v f="__function_$2:" '$0 == f {on=1; next} on && /^__function_/ {exit} on {sub(/;.*/, ""); print}' "$1" |
        grep -cE '\bR([3-9]|10)\b'
}
"${OPT}" "${A}" -O2 -o "${TMP}/o.asm" >/dev/null 2>&1 || fail "v32opt failed"
for f in sort sum; do
    [ "$(regs "${TMP}/o.asm" $f)" -ge 10 ] || fail "$f: its variables are not in registers"
done
grep -q 'call R[0-9]*  ;@stackargs' "${TMP}/o.asm" || fail "the marks are not in the output"
sed -e 's/  ;@stackargs//' -e 's/^\(;@fn .*\) noreturn/\1/' "${A}" > "${TMP}/plain.asm"
"${OPT}" "${TMP}/plain.asm" -O2 -o "${TMP}/p.asm" >/dev/null 2>&1 || fail "v32opt failed without the hints"
[ "$(regs "${TMP}/p.asm" sort)" -eq 0 ] || fail "sort: in registers with nothing to say that fail() does not return"
V32AS="${V32AS:-${HERE}/../../../v32as/bin/v32as}"
V32SIM="${V32SIM:-${HERE}/../../../v32sim/bin/v32sim}"
if [ -x "${V32AS}" ] && [ -x "${V32SIM}" ]; then
    for flags in -O0 -O1 -O2 -O3 -Os "-O2 -fno-clobbers-hints" "-O3 -fclobbers-strict" twice; do
        if [ "${flags}" = twice ]; then
            "${OPT}" "${A}" -O2 -o "${TMP}/g.asm" >/dev/null 2>&1 &&
            "${OPT}" "${TMP}/g.asm" -O3 -o "${TMP}/f.asm" >/dev/null 2>&1
        else
            "${OPT}" "${A}" ${flags} -o "${TMP}/f.asm" >/dev/null 2>&1
        fi && "${V32AS}" "${TMP}/f.asm" -o "${TMP}/f.vbin" >/dev/null 2>&1 ||
            { fail "${flags}: does not assemble"; continue; }
        got=$(python3 - "${DIFF}" "${TMP}" "${V32SIM}" <<'PY'
import os, struct, subprocess, sys
diff, tmp, sim = sys.argv[1:4]
# only the cartridge and BIOS-stub writers of run.py (importing it would start the harness)
text = open(diff + '/run.py').read()
WORK = tmp
exec(text[text.index('def _hdr('):text.index('_BASE = {}')])
v32_file(tmp + '/f.vbin', tmp + '/f.v32')
r = subprocess.run([sim, '-q', '-r', '-x', '--fast', '-B', bios_stub(), '-E', '0x20000000', '--fixed-clock',
                    '--seed=1', '--max-frames=100', '--dump=16@0x1000', tmp + '/f.v32'],
                   capture_output=True, text=True, stdin=subprocess.DEVNULL)
print(r.returncode, *r.stdout.split())
PY
)
        [ "${got}" = "0 1 2 3 4 5 6 7 8 9 10 11 12 3899 12 0 99" ] || fail "${flags}: wrong result (${got})"
    done
else
    echo "SKIP: stackargs simulator comparison (no v32as / v32sim)"
fi
[ ${status} -eq 0 ] && echo "PASS: stackargs"
exit ${status}
