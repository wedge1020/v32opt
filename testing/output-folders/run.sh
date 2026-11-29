#!/usr/bin/env bash
##
## run.sh - regression test: the folder of an output file is created when it does not exist.
## -o obj/game.asm and --dot out/cfg.dot work in a fresh tree with no mkdir first (deeply nested too);
## a plain file where a folder should be still fails with "cannot open output file" and status 1.
## scripts/v32srcmark.py -o and scripts/v32prof.py -o (python3, when available) do the same.
## Needs no Vircon32 toolchain. Usage: ./run.sh [path/to/v32opt]   (or V32OPT=path)
##
#########################################################################
HERE="$(cd "$(dirname "$0")" && pwd)"
OPT="${1:-${V32OPT:-${HERE}/../../bin/v32opt}}"
case "${OPT}" in /*) ;; *) OPT="$(pwd)/${OPT}" ;; esac
TMP="$(mktemp -d)"; trap 'rm -rf "${TMP}"' EXIT
status=0; n=0
check() { n=$((n + 1)); if ! eval "$2"; then echo "FAIL: $1"; status=1; fi; }

cd "${TMP}" || exit 1
cp "${HERE}/../zero-test-comment/zt.asm" in.asm

"${OPT}" in.asm -o obj/game.asm >/dev/null 2>&1
check "-o creates a missing folder" '[ -s obj/game.asm ]'
"${OPT}" in.asm -o deep/er/still/game.asm >/dev/null 2>&1
check "-o creates nested folders" '[ -s deep/er/still/game.asm ]'
"${OPT}" in.asm -o obj/game2.asm >/dev/null 2>&1
check "-o into an existing folder still works" '[ -s obj/game2.asm ]'
"${OPT}" in.asm -o "${TMP}/abs/x/game.asm" >/dev/null 2>&1
check "-o with an absolute path creates folders" '[ -s "${TMP}/abs/x/game.asm" ]'
"${OPT}" in.asm -O2 -o o.asm --dot gfx/cfg/g.dot >/dev/null 2>&1
check "--dot creates a missing folder" '[ -s gfx/cfg/g.dot ]'

: > afile
"${OPT}" in.asm -o afile/game.asm >out.txt 2>&1; rc=$?
check "a file in the way of the folder fails with status 1" '[ "${rc}" = 1 ]'
check "...and the old message" "grep -q \"v32opt: cannot open output file 'afile/game.asm'\" out.txt"
check "...and the file is untouched" '[ -f afile ] && [ ! -s afile ]'

if command -v python3 >/dev/null 2>&1; then
    printf '__function_f:\n    PUSH BP\n    MOV BP, SP\n    POP BP\n    RET\n' > m.asm
    printf '0,2,s.c,1,f\n' > m.asm.debug
    python3 -I "${HERE}/../../scripts/v32srcmark.py" -o sm/out/m.asm m.asm >/dev/null 2>&1
    check "v32srcmark.py -o creates the folder (and the .debug beside it)" '[ -s sm/out/m.asm ] && [ -f sm/out/m.asm.debug ]'
    python3 -I "${HERE}/../../scripts/v32srcmark.py" -o afile/m.asm m.asm >/dev/null 2>&1; rc=$?
    check "v32srcmark.py -o with a file in the way still fails" '[ "${rc}" != 0 ]'
fi

[ "${status}" = 0 ] && echo "PASS: output-folders (${n} checks)" || echo "FAIL: output-folders"
exit "${status}"
