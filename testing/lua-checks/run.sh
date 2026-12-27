#!/bin/bash
# lua-checks: -fpeephole-lua-checks (-L lua): spills around calls with ';@fn clobbers=', loop facts, check removal
HERE=$(cd "$(dirname "$0")" && pwd); B=${V32OPT:-$HERE/../../bin/v32opt}; COLD=$HERE/../lua-cold
fail=0; W=$(mktemp -d); trap 'rm -rf $W' EXIT
ok() { echo "ok   $1"; }; bad() { echo "FAIL $1"; fail=1; }

# 1. a PUSH ... CALL ... POP that is a call ARGUMENT must stay (regression: __mv_to_table)
$B $HERE/spill.asm -O1 -L lua -o $W/s.out 2>/dev/null
[ "$(grep -c 'PUSH R5' $W/s.out)" = 2 ] && ok "push/pop around calls kept" || bad "push/pop around calls removed"

# 2. the benchmark: same result, fewer instructions, guards only go with the loop facts
for v in dirty clean; do
  python3 $COLD/mkbench.py $v $W/$v.asm
  ref=$(bash $COLD/runcart.sh $W/$v.asm | sed -n 2p)
  for L in -O1 -O2 -O3; do
    $B $W/$v.asm $L -L lua -o $W/$v$L.asm 2>/dev/null
    $B $W/$v.asm $L -L lua -fno-peephole-lua-checks -o $W/$v$L.off.asm 2>/dev/null
    r=$(bash $COLD/runcart.sh $W/$v$L.asm); r0=$(bash $COLD/runcart.sh $W/$v$L.off.asm)
    [ "$(echo "$r" | sed -n 2p)" = "$ref" ] || { bad "$v $L result"; continue; }
    n=$(echo "$r" | sed -n 1p | tr -dc 0-9); n0=$(echo "$r0" | sed -n 1p | tr -dc 0-9)
    [ "$n" -lt "$n0" ] && ok "$v $L: $n insns (checks off: $n0)" || bad "$v $L: $n not below $n0"
  done
  # without the ;@loop facts the key checks stay (the P3 guard after arithmetic is provable without them)
  grep -v '^ *;@loop' $W/$v.asm > $W/$v.nof.asm
  $B $W/$v.nof.asm -O1 -L lua -o $W/n1.asm 2>/dev/null; $B $W/$v.nof.asm -O1 -L lua -fno-peephole-lua-checks -o $W/n0.asm 2>/dev/null
  [ "$(grep -c 'ILT R0, 1' $W/n1.asm)" = "$(grep -c 'ILT R0, 1' $W/n0.asm)" ] && ok "$v: no loop facts -> the key (>= 1) check stays" || bad "$v: key checks removed without facts"
done

# 3. v32lua --int output (';@hints ... num=int'): folded loop constants are integers, not floats
#    (1.0 = 0x3F800000 as a step ended an integer loop after one pass). intloop.asm: for i = 1, 10
$B $HERE/intloop.asm -O1 -L lua -o $W/i.out 2>/dev/null
grep -qE '^ *MOV R[0-9]+, 10$' $W/i.out && ok "num=int: the limit folds to the integer 10" || bad "num=int: no integer limit"
grep -qE '^ *MOV R[0-9]+, [0-9]+\.0$' $W/i.out && bad "num=int: a float immediate was folded in" || ok "num=int: no float immediates"
# older --int output without 'num=int': its boxing defines (BOXED_TESTMASK 0xFF000000) say it is integer code
sed 's/ num=int$//' $HERE/intloop.asm > $W/o.asm
$B $W/o.asm -O1 -L lua -o $W/o.out 2>$W/o.err
grep -qE '^ *MOV R[0-9]+, 10$' $W/o.out && ok "no num=int, --int defines: the limit folds to the integer 10" || bad "no num=int: int mode not detected"
grep -q "without 'num=int'" $W/o.err && ok "no num=int, --int defines: warned" || bad "no num=int: no warning"
# float output (float defines, no num=int): the limit folds to 10.0
sed -e 's/ num=int$//' -e '/BOXED_TESTMASK  /d' -e 's/^%define  NAN_VALUE                0x7F000000.*/%define  NAN_VALUE                0x7F800000/' \
    $HERE/intloop.asm > $W/f.asm
$B $W/f.asm -O1 -L lua -o $W/f.out 2>/dev/null
grep -qE '^ *MOV R[0-9]+, 10\.0$' $W/f.out && ok "float header: the limit still folds to 10.0" || bad "float header: folding changed"

# 4. v32lua --int number checks (G_INUM: AND BOXED_TESTMASK / IEQ NAN_VALUE). Sources in src/ (v32lua --int);
#    coerced.asm is coerced.lua's output with the second load of 'a' taken out, so the check sees the coerced value.
fg() { sed -n "/^__function_$2:/,/^__$2_skip/p" "$1" | grep -c "$3"; }
$B $HERE/intguards.asm -O1 -L lua -o $W/g.out 2>/dev/null
$B $HERE/intguards.asm -O1 -L lua -fint-assume-no-tag-wrap -o $W/gw.out 2>/dev/null
$B $HERE/intguards.asm -O1 -L lua -fno-peephole-lua-checks -o $W/g0.out 2>/dev/null
[ "$(fg $W/g0.out upto10 'AND   R0, BOXED_TESTMASK')" = 1 ] && [ "$(fg $W/g.out upto10 'AND   R0, BOXED_TESTMASK')" = 0 ] \
  && ok "num=int: global i+1 in 'for i = 1, 10': its check goes" || bad "num=int: bounded check not removed"
[ "$(fg $W/g.out upto 'AND   R0, BOXED_TESTMASK')" = "$(fg $W/g0.out upto 'AND   R0, BOXED_TESTMASK')" ] \
  && ok "num=int: global i+1 in 'for i = 1, n': its check stays (i+1 may reach the tags)" || bad "num=int: unbounded check removed"
[ "$(fg $W/gw.out upto 'AND   R0, BOXED_TESTMASK')" -lt "$(fg $W/g0.out upto 'AND   R0, BOXED_TESTMASK')" ] \
  && ok "-fint-assume-no-tag-wrap: that check goes" || bad "-fint-assume-no-tag-wrap: check kept"
$B $HERE/envglobal.asm -O1 -L lua -o $W/e.out 2>/dev/null
[ "$(fg $W/e.out upto10 'AND   R0, BOXED_TESTMASK')" = 1 ] && ok "num=int: a global _ENV may write keeps its check" || bad "num=int: _ENV global check removed"
$B $HERE/coerced.asm -O1 -L lua -o $W/c.out 2>/dev/null
[ "$(fg $W/c.out twice 'CALL  __arith_coerce')" = 1 ] && ok "a value already coerced is not checked again" || bad "coerced value checked twice"
for L in -O1 -O2 -O3; do
  $B $HERE/intfloop.asm $L -L lua -o $W/fl.out 2>/dev/null
  [ "$(fg $W/fl.out floop '^ *MOV R[0-9]*, 1$')" = 0 ] && [ "$(fg $W/fl.out floop 0x3F800000)" = 1 ] \
    && ok "num=int: 'for x = 0.0, 1.0, 0.25' $L keeps its float limit" || bad "num=int: float loop limit folded to an integer ($L)"
done
exit $fail
