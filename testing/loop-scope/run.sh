#!/usr/bin/env bash
##
## run.sh - regression test: the loop passes leave a loop alone when adding or removing labels
## would split a '.local' scope (loop_scope_safe, src/loops.c). fire_* functions are rewritten,
## keep_* ones (plain start label, local exit label) are not.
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
A="${HERE}/scope.asm"
"${OPT}" "${A}" -O3 -fno-inline -o "${TMP}/o.asm" >/dev/null 2>&1 || fail "v32opt failed"
for f in mixed_up mixed_short; do
    fn "${TMP}/o.asm" $f | grep -q 'v32opt_' && fail "$f: a loop pass added a label"
    fn "${TMP}/o.asm" $f | grep -q '^_.*_loop:$' || fail "$f: the loop label is gone"
done
for f in plain local; do
    fn "${TMP}/o.asm" $f | grep -q 'v32opt_' || fail "$f: expected a loop pass to work on it"
done
V32AS="${V32AS:-${HERE}/../../../v32as/bin/v32as}"
V32SIM="${V32SIM:-${HERE}/../../../v32sim/bin/v32sim}"
if [ -x "${V32AS}" ] && [ -x "${V32SIM}" ]; then
    # '.local' labels need v32as's own syntax, so differential/run.py (--standard) cannot be used
    for flags in -O0 -O2 -O3 -floop-unroll -floop-invert; do
        "${OPT}" "${A}" "${flags}" -o "${TMP}/f.asm" >/dev/null 2>&1 &&
        "${V32AS}" "${TMP}/f.asm" -o "${TMP}/f.vbin" >/dev/null 2>&1 || { fail "${flags}: does not assemble"; continue; }
        got=$(python3 - "${DIFF}" "${TMP}" "${V32SIM}" <<'PY'
import os, struct, subprocess, sys
diff, tmp, sim = sys.argv[1:4]
# only the cartridge and BIOS-stub writers of run.py (importing it would start the harness)
text = open(diff + '/run.py').read()
WORK = tmp
exec(text[text.index('def _hdr('):text.index('_BASE = {}')])
v32_file(tmp + '/f.vbin', tmp + '/f.v32')
r = subprocess.run([sim, '-q', '-r', '-x', '--fast', '-B', bios_stub(), '-E', '0x20000000', '--fixed-clock',
                    '--seed=1', '--max-frames=100', '--dump=4@0x1000', tmp + '/f.v32'],
                   capture_output=True, text=True, stdin=subprocess.DEVNULL)
print(r.returncode, *r.stdout.split())
PY
)
        [ "${got}" = "0 2016 6 2016 2016" ] || fail "${flags}: wrong result (${got})"
    done
else
    echo "SKIP: loop-scope simulator comparison (no v32as / v32sim)"
fi
[ ${status} -eq 0 ] && echo "PASS: loop-scope"
exit ${status}
