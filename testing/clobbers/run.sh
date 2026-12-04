#!/bin/sh
# ';@fn F clobbers=' lists are kept true (doc/hints.md, "Keeping clobbers= lists true").
#   regs.asm   v32cc -S -O1 of regs.c (v32ref's chapter 12 program): sum_twice gets registers in a loop
#              that calls twice(); its list must grow, though the function contains a CALL
#   relied.asm v32cc -S -O1 of relied.c: main keeps values in registers across calls of work(), whose
#              own promotions break work's input list; v32opt must see it and rerun without that list
#   void.asm   v32cc -S -O1 of void.c (v32ref's chapter 13 program): 'returns=0' on the void functions lets
#              loop-unroll-partial take brighten's loop after inlining (R0 is not live at their RET)
# check_lists.py re-checks every output list on its own. Text only: no assembler or simulator.
OPT=${V32OPT:-../../bin/v32opt}
cd "$(dirname "$0")" || exit 2
fail=0
o=/tmp/v32opt_clob.$$.asm
chk() { # description, command that must succeed
    if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
for f in regs relied; do
    for L in -O1 -O2 -O3 -Os "-O3 -floop-unroll-partial" "-O3 -fclobbers-strict" "-O2 -fno-clobbers-hints"; do
        $OPT $f.asm $L -o $o >/dev/null 2>&1 || { echo "FAIL v32opt $f $L"; fail=1; continue; }
        chk "$f $L: every list covers what its function writes" "python3 check_lists.py $o"
        # a second run reads the widened lists and finds nothing more to fix
        $OPT $o $L -v -o $o.2 >$o.log 2>&1 || { echo "FAIL v32opt again $f $L"; fail=1; continue; }
        chk "$f $L: the second run keeps them true" "python3 check_lists.py $o.2"
    done
done

$OPT regs.asm -O2 -v -o $o >$o.log 2>&1
chk "regs -O2: sum_twice (which calls twice) grows to R0-R5" "grep -q '^;@fn __function_sum_twice escapes=none clobbers=R0-R5\$' $o"
chk "regs -O2: main, which calls it, too"                    "grep -q '^;@fn __function_main escapes=none clobbers=R0-R5\$' $o"
chk "regs -O2: no caller relied on them: no rerun"           "! grep -q 'optimizing again' $o.log"

$OPT relied.asm -O2 -v -o $o >$o.log 2>&1
chk "relied -O2: the broken list is reported"                "grep -q 'live across a call of __function_work' $o.log"
chk "relied -O2: rerun without work's list"                  "grep -q 'optimizing again with --clobbers-ignore=.*__function_work' $o.log"
chk "relied -O2: one rerun is enough"                        "[ \$(grep -c 'optimizing again' $o.log) -eq 1 ]"
$OPT relied.asm -O2 -fclobbers-strict -v -o $o >$o.log 2>&1
chk "relied -O2 -fclobbers-strict: nothing breaks"           "! grep -q 'optimizing again' $o.log"
$OPT relied.asm -O2 -fno-clobbers-hints -v -o $o >$o.log 2>&1
chk "relied -O2 -fno-clobbers-hints: no check, no rerun"     "! grep -q 'optimizing again\\|live across' $o.log"

# dce at -O3 removes the inlined end_frame, twice and bump: their ';@fn' lines go, the next function's stay
$OPT regs.asm -O3 -o $o >/dev/null 2>&1
for fn in sum sum_twice escapes main; do
    chk "regs -O3: __function_$fn keeps its ';@fn' line"     "grep -q '^;@fn __function_$fn ' $o"
done
for fn in end_frame twice bump; do
    chk "regs -O3: removed __function_$fn has none left"     "! grep -q '^;@fn __function_$fn ' $o"
done
# returns=0 (v32cc, void functions): R0 is dead at their RET, so loop-unroll-partial takes brighten's loop
$OPT void.asm -O3 -o $o >/dev/null 2>&1
chk "void -O3: brighten partially unrolled"     "awk '/^__function_brighten:/{on=1} /^__function_clear16:/{on=0} on' $o | grep -q 'v32opt_unroll_'"
sed 's/ returns=0//' void.asm > $o.in
$OPT $o.in -O3 -o $o >/dev/null 2>&1
chk "void -O3 without returns=0: brighten not"         "! awk '/^__function_brighten:/{on=1} /^__function_clear16:/{on=0} on' $o | grep -q 'v32opt_unroll_'"
$OPT void.asm -O3 -o $o >/dev/null 2>&1
chk "void -O3: lists stay true"                             "python3 check_lists.py $o"
rm -f $o $o.2 $o.log $o.in
[ $fail -eq 0 ] && echo "PASS: clobbers" || echo "FAIL: clobbers"
exit $fail
