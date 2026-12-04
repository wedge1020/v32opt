#!/usr/bin/env python3
"""check_lists.py FILE.asm: every ';@fn F clobbers=' list of v32opt's output contains every register F's code
writes and the list of every function F calls (the same check as v32cc's tests/hints.py, independent of
v32opt's src/hints.c). Prints the misses; exit status 1 if any."""
import re, sys
W1 = set(('mov lea in pop ieq ine igt ige ilt ile feq fne fgt fge flt fle and or xor shl iadd isub imul idiv imod imin '
          'imax fadd fsub fmul fdiv fmod fmin fmax atan2 pow isgn iabs fsgn fabs flr ceil round sin acos log cif cfi cib '
          'cfb not bnot cmps').split())
ALIAS = {'CR': 11, 'SR': 12, 'DR': 13}

def regset(lst):
    out = set()
    if lst == 'none':
        return out
    for p in lst.split(','):
        a, _, b = p.partition('-')
        out.update(range(int(a[1:]), int((b or a)[1:]) + 1))
    return out

def check_clobbers(asm, label):
    """Independently of src/clobbers.c: each `clobbers=` list contains every register its function's code writes,
    and the list of every function it calls; a function with a list calls none without one, nor through a register."""
    lists, bodies, cur = {}, {}, None
    for ln in asm.split('\n'):
        m = re.match(r';@fn (\S+)(.*)', ln)
        if m:
            c = re.search(r'clobbers=(\S+)', m.group(2))
            if c:
                lists[m.group(1)] = regset(c.group(1))
            cur = None
            continue
        m = re.match(r'(__\w+):\s*$', ln)
        if m and (m.group(1) in lists or m.group(1).startswith('__function_')):
            cur = m.group(1)
            bodies.setdefault(cur, [])
            continue
        if ln.startswith('; read-only data'):
            cur = None
        if cur:
            bodies[cur].append(ln.split(';')[0].strip())
    errs = []
    for f, lst in lists.items():
        need = set()
        for ln in bodies.get(f, []):
            p = ln.split(None, 1)
            if not p:
                continue
            op, ops = p[0].lower(), [x.strip() for x in (p[1].split(',') if len(p) > 1 else [])]
            if op in ('movs', 'sets', 'cmps'):
                need |= {11, 12, 13}
            if op in W1 and ops:
                r = ops[0].upper()
                if re.fullmatch(r'R\d+', r) and int(r[1:]) <= 13:
                    need.add(int(r[1:]))
                elif r in ALIAS:
                    need.add(ALIAS[r])
            if op == 'call' and ops:
                t = ops[0]
                if re.fullmatch(r'R\d+', t.upper()):
                    errs.append(f'{label}: {f} has a list but calls through {t}')
                elif t not in lists:
                    errs.append(f'{label}: {f} has a list but calls {t}, which has none')
                else:
                    need |= lists[t]
        if not need <= lst:
            errs.append(f'{label}: {f}: clobbers= misses {sorted(need - lst)}')
    return errs

if __name__ == '__main__':
    asm = open(sys.argv[1]).read()
    # v32opt indents what it rewrote and writes some mnemonics in capitals; the check reads both
    asm = '\n'.join(l.strip() if l.strip().startswith(';@fn') or re.match(r'\s*__\w+:\s*$', l) else l for l in asm.split('\n'))
    errs = check_clobbers(asm, sys.argv[1])
    for e in errs:
        print(e)
    sys.exit(1 if errs else 0)
