#!/usr/bin/env bash
##
## run.sh - regression test: with --trigger-max=0 no pass changes anything. Every fixture in
## testing/*/ is optimized at -O1, -O2, -O3 and -Os with the cap at 0; the output must be the
## -O0 output, byte for byte. (loop-invert, loop-unroll and loop-unroll-partial did not count.)
## Needs no Vircon32 toolchain.   Usage: ./run.sh [path/to/v32opt]
##
#########################################################################
OPT="${1:-../../bin/v32opt}"
HERE="$(cd "$(dirname "$0")" && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT
[ -x "${OPT}" ] || { echo "FAIL: ${OPT} is not an executable"; exit 1; }
status=0
n=0
ROOT="$(dirname "${HERE}")"
for f in "${ROOT}"/*/*.asm "${ROOT}"/differential/asm/*.asm; do
    case "${f}" in *Opt.asm) continue;; esac
    lang=c
    case "${f}" in */lua*) lang=lua;; esac
    "${OPT}" "${f}" -L "${lang}" -O0 -o "${TMP}/a.asm" >/dev/null 2>&1 || continue
    for lv in -O1 -O2 -O3 -Os; do
        "${OPT}" "${f}" -L "${lang}" "${lv}" --trigger-max=0 -o "${TMP}/b.asm" >/dev/null 2>&1 ||
            { echo "FAIL: v32opt ${lv} ${f}"; status=1; continue; }
        cmp -s "${TMP}/a.asm" "${TMP}/b.asm" || { echo "FAIL: ${lv} --trigger-max=0 changed ${f}"; status=1; }
        n=$((n + 1))
    done
done
[ "${n}" -gt 0 ] || { echo "FAIL: no fixtures found"; status=1; }
[ "${status}" = 0 ] && echo "PASS: trigger-max (${n} runs)"
exit "${status}"
