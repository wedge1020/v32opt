#!/usr/bin/env python3
# genloop.py SEED OUT.asm -- random hand-written-style loops for loop-hoist, peephole-abs and
# store-to-load forwarding between constant addresses: invariant chains, [BP+n] parameters,
# zero-trip loops, early exits, nested loops, stores that may change what a loop loads, absolute
# values written as branches (on registers and on frame words), FSUB 0.0. main() gives every
# register a value, calls the functions and stores every register and the work area to RAM, so
# run it like asm/*.asm: STRICT=1 run.py. Programs always terminate.
import random
import sys

R = random.Random(int(sys.argv[1]))
labels = [0]


def label(tag):
    labels[0] += 1
    return f"_{tag}_{labels[0]}"


def function(name):
    out = [f"{name}:", "  push BP", "  mov BP, SP", "  isub SP, 4"]
    # R9 and R10 count the loops (outer, inner); the body leaves them alone
    data = R.sample(range(0, 9), R.randint(3, 9))
    for i in range(1, 5):
        out.append(f"  mov R{data[i % len(data)]}, {R.randint(-9, 9)}")
        out.append(f"  mov [BP-{i}], R{data[i % len(data)]}")
    reg = lambda: f"R{R.choice(data)}"
    stores = R.random() < 0.5           # a loop without stores can have its [BP+n] loads moved

    def source():
        k = R.random()
        if k < 0.45:
            return str(R.randint(-20, 20))
        return reg()

    def statement(depth, end):
        k = R.random()
        d = reg()
        if k < 0.22:                    # a chain
            first = R.choice([source(), f"[BP+{R.randint(2, 3)}]", f"[BP-{R.randint(1, 4)}]"])
            lines = [f"  mov {d}, {first}"]
            for _ in range(R.randint(0, 3)):
                op = R.choice(["iadd", "isub", "imul", "and", "or", "xor", "imin", "imax"])
                lines.append(f"  {op} {d}, {source()}")
            if R.random() < 0.6:        # and something that consumes it
                e = reg()
                lines.append(f"  {R.choice(['iadd', 'isub', 'xor', 'mov'])} {e}, {d}")
                if R.random() < 0.5:
                    lines.append(f"  mov {d}, {source()}")
            return lines
        if k < 0.34:
            return [f"  {R.choice(['iadd', 'isub', 'xor', 'imul'])} {d}, {source()}"]
        if k < 0.46:                    # abs, register form
            x = reg()
            if x == d:
                return [f"  iadd {d}, 1"]
            skip = label("abs")
            cmp, br = R.choice([("ilt", "jf"), ("ile", "jf"), ("ige", "jt"), ("igt", "jt")])
            copy = f"  mov {d}, {x}" if R.random() < 0.5 else f"  mov {x}, {d}"
            neg = R.choice([f"  isgn {x}", f"  imul {x}, -1"])
            lines = [copy, f"  {cmp} {d}, 0", f"  {br} {d}, {skip}", neg, f"{skip}:"]
            if R.random() < 0.7:
                lines.append(f"  mov {d}, {source()}")
            return lines
        if k < 0.54:                    # abs, frame word form
            x = reg()
            slot = f"[BP-{R.randint(1, 4)}]"
            skip = label("abs")
            lines = [f"  mov {d}, {slot}", f"  ilt {d}, 0", f"  jf {d}, {skip}",
                     f"  mov {x}, {slot}", f"  isgn {x}", f"  mov {slot}, {x}", f"{skip}:"]
            lines.append(f"  mov {x}, {source()}")
            if R.random() < 0.7:
                lines.append(f"  mov {d}, {source()}")
            return lines
        if k < 0.64 and stores:         # constant addresses: store, other stores, load back
            a, b = R.randint(0, 5), R.randint(0, 5)
            s, t, u = reg(), reg(), reg()
            return [f"  mov [{0x2000 + a}], {s}", f"  mov [{0x2000 + b}], {t}", f"  mov {u}, [{0x2000 + a}]"]
        if k < 0.68 and stores:
            return [f"  mov [BP-{R.randint(1, 4)}], {d}"]
        if k < 0.72:
            return [f"  mov {d}, [BP-{R.randint(1, 4)}]"]
        if k < 0.76:
            return [f"  cif {d}", f"  fsub {d}, {R.choice(['0.0', '0.000000', '1.5'])}", f"  cfi {d}"]
        if k < 0.80 and end:            # early exit
            return [f"  mov {d}, {reg()}", f"  ilt {d}, {R.randint(-30, 5)}", f"  jt {d}, {end}"]
        if k < 0.87:                    # forward if
            skip = label("if")
            c = reg()
            inner = []
            for _ in range(R.randint(1, 3)):
                inner += statement(depth, end)
            return [f"  mov {c}, {reg()}", f"  igt {c}, {R.randint(-5, 5)}", f"  jf {c}, {skip}"] + inner + [f"{skip}:"]
        if depth < 2:                   # loop
            counter = f"R{9 + depth}"
            start, stop = label("loop"), label("end")
            trips = R.choice([0, 1, 2, 3, 5, 7])
            body = []
            for _ in range(R.randint(1, 6)):
                body += statement(depth + 1, stop)
            t = reg()
            return ([f"  mov {counter}, 0", f"{start}:", f"  mov {t}, {counter}", f"  ilt {t}, {trips}",
                     f"  jf {t}, {stop}"] + body +
                    [f"  iadd {counter}, 1", f"  jmp {start}", f"{stop}:"])
        return [f"  iadd {d}, {source()}"]

    for _ in range(R.randint(3, 10)):
        out += statement(0, None)
    # what is stored here is observed; a register not stored is dead
    for r in R.sample(data, R.randint(1, len(data))):
        out.append(f"  mov [{0x2010 + r + 16 * int(name[-1])}], R{r}")
    for i in range(1, 5):
        out.append(f"  mov R0, [BP-{i}]")
        out.append(f"  mov [{0x2100 + i + 16 * int(name[-1])}], R0")
    out += ["  mov SP, BP", "  pop BP", "  ret", ""]
    return [l for l in out if l]


main = ["  call __function_main", "  hlt", "", "__function_main:", "  push BP", "  mov BP, SP", "  isub SP, 2"]
funcs = []
for i in range(R.randint(1, 3)):
    for r in range(0, 11):
        main.append(f"  mov R{r}, {R.randint(-40, 40)}")
    main += [f"  mov R0, {R.randint(-9, 9)}", "  mov [SP], R0", f"  mov R0, {R.randint(-9, 9)}", "  mov [SP+1], R0",
             f"  call __function_f{i}"]
    funcs += function(f"__function_f{i}")
main += ["  mov SP, BP", "  pop BP", "  ret", ""]
open(sys.argv[2], "w").write("\n".join(main + funcs))
