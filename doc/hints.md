# Compiler hints

`v32opt` only sees assembly, so it has to *guess* things the compiler knew:
which locals have their address taken, whether a function may be inlined,
which memory accesses are `volatile`, which calling convention the code
follows. A compiler can say so in `;@` comment lines. This document is the
format; `v32cc` is the first compiler to write it.

Design rules:

* **Comments only.** A hint is an ordinary assembler comment, so a file that
  carries hints assembles to exactly the same cartridge. Nothing in the
  toolchain but `v32opt` reads them.
* **Hints only ever lift a conservative assumption.** Without a hint
  `v32opt` does what it always did. A missing, unknown, or malformed hint
  is therefore always safe; a *wrong* hint is a compiler bug.
* **Forward compatible.** Unknown attributes and unknown `;@` keywords are
  ignored. The file declares a format version (`;@hints 1`); a version
  `v32opt` does not know makes it ignore the whole set (with a warning).
* **Cheap to produce.** One header line, one line per function, and a suffix
  on the few instructions that need one.

## The forms

```
;@hints 1 abi=caller-save                  once, anywhere (the top by convention)
;@fn __function_f noinline escapes=-5..-3  once per function, anywhere in the file
;@loop hot unroll=4                        before a loop's start label
        mov R0, [global_flag]   ;@v        a suffix on one instruction
        call R0  ;@stackargs               the same, on a call through a register or a function's push BP
```

`;@hints`, `;@fn` and `;@loop` start the line (leading blanks allowed). `;@v` is the
first `;` of the instruction's line.

The first three kinds of fact differ from the last two in what they are. `abi=`,
`escapes=`, `leaf`, `noreturn` and `;@v` are things the compiler *knows* about the code;
a wrong one is a compiler bug. `noinline` and the *requests* below (`inline`,
`alwaysinline`, `hot`, `cold`, and everything on `;@loop`) are things the programmer
*asked for* in the source; `v32opt` takes them as a push on its heuristics (a size
limit, how much a loop may grow), never as a reason to skip a check of whether a
transformation is correct, so they cannot make a program wrong.

### `;@hints <version> [abi=caller-save|callee-save] [lang=lua] [num=int]`

| Part | Meaning |
| --- | --- |
| `1` | the format version (the only one so far) |
| `abi=caller-save` | **The code follows v32cc's convention:** no register survives a `CALL`; a caller saves what it still needs; a callee may overwrite `R0`..`R10` without saving; the result is in `R0`. `v32opt` then promotes stack slots into free registers **without** adding a `PUSH`/`POP` to the function (the stock compiler's callee-save rule needs them, v32cc's does not). |
| `abi=callee-save` | the stock compiler's convention (also what `v32opt` assumes when there is no hint) |
| `lang=lua` | the file is v32lua output: `v32opt` runs as with `-L lua` unless `-L` is given on the command line (`-L c` wins) |
| `num=int` | (20261214-dev) the numbers of this v32lua program are 32-bit integers (`v32lua --int`): `peephole-lua-checks` folds a counted loop's limit and step as integer immediates (`MOV R2, 10`) instead of float ones (`MOV R2, 10.0`). Without it an integer `for` loop got the step 1.0 = 0x3F800000 and ended after one pass. It also selects the integer number check (`AND R0, BOXED_TESTMASK` / `IEQ R0, NAN_VALUE`: a number is at most `0x7EFFFFFF`), which the pass removes where its value ranges prove a number (see `-fint-assume-no-tag-wrap` in USAGE.md), and lets `lua-loop-var` take integer exit tests (`IGT`...). v32lua 20261214-dev writes it; an older v32lua's `--int` output has no such line, but its defines (`BOXED_TESTMASK 0xFF000000`, `NAN_VALUE 0x7F000000`) give it away: `v32opt` then warns once and treats it as integer output |

`--abi=auto|stock|caller-save` on the command line overrides the header (`-L lua`
is always caller-save). *The compiler promises that every function in the
file, including hand-written assembly it links in, follows the convention.*

The header also tells the liveness analysis how to read a function that can be entered from
an unknown place (reached through `CALL Rn` / `JMP Rn`, no direct `CALL`): when every unknown
way in is a `__function_` entry, only the convention's registers are taken as live at its `RET`
instead of all of `R0`..`R10` (`-L lua` input gets the same rule without a header). On
hand-written code whose functions do not follow the convention, for example a second result
in `R1` returned to a caller that uses `CALL Rn`, the header makes the optimizer delete that
write: leave the header out of such a file.

### `;@fn <label> [attribute ...]`

`<label>` is the function's label exactly as written in the assembly
(`__function_f`, without the colon). Attributes, in any order:

A `;@fn` line also settles one naming question: `__function_X_return:` is taken as the internal
return label of function `X` (and not a function of its own) unless a `;@fn __function_X_return`
line names it, or no `__function_X:` precedes it. A real function called `X_return` therefore
needs no line unless a function `X` also exists.

| Attribute | Meaning for `v32opt` | The compiler promises |
| --- | --- | --- |
| `noinline` | never inlines this function (`-finline` skips it) | the source said `noinline`, or the function must stay a real call (its address is compared, it is a `used` entry point, it must show up in a profile ...) |
| `escapes=none` | no word of the frame has its address taken | nothing in the function forms a pointer into its frame (no `LEA R, [BP±n]`, no `MOV R, BP`) |
| `escapes=<list>` | only the listed words can be reached through a pointer; every other local is promoted as if the function had no pointers at all | see below |
| `escapes=all` | any word may be reached through a pointer (the default behaviour; useful to say "I checked") | |
| `returns=N` | every function of the class a `RET` belongs to returns at most N values. Under `-L lua`, with N <= 1 R2 and R3 are not live there, so a write to them before the `RET` is dead. In C mode (a `;@hints` header), with N = 0 R0 is not live there, so a void function's loops can be partially unrolled (`loop-unroll-partial` needs R0 dead at the loop's end) | v32lua: no `return` of the function produces more than N values, none forwards the values of a call or of `...`, and the body has no inline assembly. A caller reads R2/R3 only after checking `[RET_COUNT]`. Written for every such function, not for one that forwards values. v32cc: `returns=0` on a function returning `void`, unless it has inline asm, is `naked`, or is a `main` given `argc`/`argv` |
| `inline` | `-finline` allows a body of up to twice `-finline-max` instructions (at most `MAX_BODY_INS`, 32) | the source said `inline` (a soft request) |
| `alwaysinline` | `-finline` takes the body whatever its length (up to 32), even with `-finline-max=0`, even if the function is also `cold` | the source said `always_inline` |
| `hot` | like `inline` for the inliner; every loop in the function counts as hot (below) | the source said `hot` |
| `cold` | never inlined (unless `alwaysinline`); every loop in the function counts as cold (below) | the source said `cold` |
| `nonzero` | (`-L lua`) R0 is never 0 when a call to the function returns: `peephole-lua-checks` drops a zero test of the result (`IEQ Rn, 0` / `JT Rn, ...`, `JF Rn, ...` on R0 or a copy of it) | v32lua: `__malloc` and `__malloc_owned`, which go to `__oom_handler` themselves instead of returning 0 |
| `noreturn` | no register is read after a call of it, and the call adds nothing to what its caller may change: loops promote across it | it never returns; its caller's `clobbers=` list leaves out what it changes |
| `leaf`, `naked` | recorded, not used yet | |

`noinline` beats `inline`, `alwaysinline` and `hot`. A function that is both `hot` and
`cold` is `cold` (v32cc writes only `cold`). The inliner still declines a body it
cannot copy (a frame, a jump, a call), whatever is asked.

Without an `escapes=` attribute `v32opt` keeps every local of a function that
contains *any* `LEA R, [BP-n]` in memory.

**`escapes=<list>`** is a comma-separated list of BP-relative word offsets,
each `N` or `A..B` (inclusive), written as in the assembly: `-3`, `-5..-3,-1`,
`+2` (a parameter whose address is taken; `v32opt` never promotes parameters, so
this is informational). The rule for the compiler: **a frame word is listed if
anything the function does could read or write it through a pointer** — it is the
operand of an `LEA`, a member of an object (array, struct, union) of which any
part is, or the whole object is passed or copied by address. An object of
several words lists all of its words. Words not listed are only ever named by
`[BP±n]` operands.

`v32opt` checks what it can: a `LEA` of a word that is not listed, a copy of
`BP` or `SP` into another register, or anything else that can form a frame
address makes it ignore the attribute for that function and behave as if it
were absent.

### `;@loop [attribute ...]`

Before a loop's **start label** (the label the back edge jumps to). It applies to the
next label line, comments and blank lines between do not matter, and is dropped if
something else follows. The loop passes find the loops by their shape; this line only
says what the programmer wants done with the one that has it.

| Attribute | Meaning |
|---|---|
| `hot` | the loop counts as hot, as if a profile had said so: `loop-unroll` and `loop-unroll-partial` allow twice the growth, partial unrolling uses 8 copies unless told otherwise |
| `cold` | the loop counts as cold: `loop-unroll`, `loop-unroll-partial` and `loop-invert` leave it alone |
| `unroll=N` | (N >= 2) `loop-unroll` unrolls a constant-count loop **completely** when it runs at most N times, within `LOOP_UNROLL_HINT_MAX_SIZE` (1024) instructions, whatever `-floop-unroll-max-trips` and `-floop-unroll-max-size` say; `loop-unroll-partial` makes N copies per round (N at most 16, halved while the main loop would exceed 256 instructions) and accepts a body four times the usual size |
| `unroll=full` | complete unrolling up to 256 iterations (1024 instructions); a loop whose count is not constant gets 8 copies |
| `nounroll` | neither pass touches the loop (`unroll=1` means the same) |

Facts (v32lua's numeric `for`; all optional, all promises of the compiler):

```
;@loop kind=for counter=-9 limit=-7 step=-8 stepval=1 from=1 to=200
```

| Attribute | Meaning |
|---|---|
| `kind=for` | a counted loop made by the compiler's numeric `for` |
| `counter=N` `limit=N` `step=N` | BP-relative frame words (`-9` is `[BP-9]`): the counter is written only by the loop's increment; limit and step only before the loop; none has its address taken |
| `stepval=K` | the step is the integer constant K |
| `from=A` `to=B` | the start and the limit are the integer constants A and B |
| `var=N` | the frame word of the visible loop variable (written after `step=` and before `stepval=`): between the start and the end label the word holds a copy of the counter, stored at the top of each iteration, and nothing else writes it. v32lua writes it only when the body has no assignment to a variable of that name (a nested block, a shadowing `local` and a nested loop on the same name all count), no closure captured the variable, the body has no inline assembly and the function is not variadic. Nothing is promised after the end label (the word is free for the next local) |

`v32opt` still checks what it cheaply can before it believes them (the counter written once between the
start label and the back edge, limit and step never, no jump into the body from outside, no escaping frame
address in the function); a loop that visibly breaks them is treated as if it had no facts. With `-L lua`
(`peephole-lua-checks`, `-O1`): loads of `limit` / `step` become immediates when `to=` / `stepval=` are given
(and their initializing stores go when nothing else reads them), and the counter is known to be a number
(and, with `from>=1`, `stepval>=1`, a whole number >= 1 for the table-index checks). With `var=` (`lua-loop-var`,
`-O2`): the loop's reads of the variable's word read the counter instead and the per-iteration copy goes; the
pass checks the header shape, the step's place, every use of the word, the ways into the loop and that the word
is written before it is read on every way out (`src/peephole/lua_checks.c`), then drops `var=` from the line
and points the variable's `;@var` record at the counter.
The checks of `lua-loop-var` before it believes `var=` (`src/peephole/lua_checks.c`): the facts pass the loop
validation above and carry `var=`; the header is exactly `MOV Ra, [BP+c]` / copy to `Rk` / limit test / exit `JT`
followed by `MOV [BP+v], Rk`; the counter slot is written once in the loop, by the `MOV` right before the back-edge
`JMP`; everything else naming the variable's word is a plain load; no label of the loop but the start is jumped to
from outside, no address is taken, the function has no computed jump (v32lua's closure return excepted), nothing in
the loop is volatile; and on every way out of the loop the word is written before it is read, up to a `RET` or
`HLT`. A loop that fails any of these keeps its copy. An older v32lua that writes no `var=` is simply not touched.
`lua-loop-version` (`-O3`) uses `counter=`, `limit=` and `stepval=` (positive) of a `num=int` loop to make its
bounds test once, in front of the loop copy: the counter's start must be at least the index offset and the limit
below the array capacity plus that offset; the limit slot must not be stored to in the loop. It drops `var=` from
the copied loop's line (`lua-loop-var` runs first and has used it by then), and both the copy and the original keep
the other facts.

A measured profile (`--profile`) that covers the loop outranks `hot` and `cold` on the
loop and on its function; where the profile has nothing to say, the hints decide. An
explicit `unroll` beats `cold` (of the loop or of the function). The soundness
conditions of the passes (no call in the body, the counter written only by the step,
labels used only inside, ...) are still checked: a loop that cannot be unrolled stays as
it is.

### `;@cold` before a label

```
    ;@cold
  __main_idx_slow_3:
    PUSH R3 ...   CALL __builtin_table_get ...   JMP __main_idx_done_3
```

The block that starts at the next label and runs to its first `JMP` / `RET` / `HLT` is rarely executed. It
is a frequency hint and may be wrong. The effect: `promote-regs`, `promote-leaf` and `promote-loops` no
longer treat a `CALL` inside such a block as a barrier. A promoted register that the callee could change
is **stored to its home slot before the call and reloaded after it** (only on the cold path), unless
liveness shows it dead after the call, or `;@fn F clobbers=` says the callee keeps it. A promotion is
only chosen when its saved loads and stores outweigh that cost (cold calls count 1/16 as much as hot ones).
Nothing here depends on the hint being right: the callee cannot reach the slot (the escape checks of the
promote passes still apply), and the register is one liveness proves free over the region.

The same hint also has a **region form** for code the hot path falls into and out of without a label:

```
    JF   R0, __main_num_4
    ;@cold {
    MOV  R0, R2
    CALL __arith_coerce
    MOV  R2, R0
    ;@cold }
__main_num_4:
```

The instructions between the two lines are cold. A label or a jump inside the region ends it (the hint is
then ignored from there on).

### `;@v` on an instruction

Marks an instruction as a **volatile access**. Put it on the `MOV` (or the
read-modify-write instruction) that performs the load or the store of a
`volatile` object, and on nothing else. `v32opt` then

* never deletes it, merges it with another access, or forwards a value across
  it (it is a barrier for every windowed pass);
* never keeps a volatile **stack** slot in a register (a `volatile` local
  stays in memory even in a loop);
* copies it with the instruction when a pass copies code (loop unrolling,
  inlining), and rewrites it in place only to change addresses and registers,
  never to turn it into something that is not an access.

A volatile access survives into the output carrying its `;@v` again, and
before writing the output `v32opt` warns on stderr if a marked instruction
stopped being a memory access (that would be a `v32opt` bug).

`;@v` on an instruction that has no memory operand (`mov R1, 5 ;@v`) is a misplaced hint: it marks
nothing that is a volatile access. `v32opt` says so once, when it reads the file (a warning on
stderr that the hint marks loads and stores only, with the input line), the instruction is still
treated as a barrier, and the end-of-run check does not report it as an access that was removed.
The exit status is not changed.

### `;@stackargs` on an instruction

A promise about registers at a call, for `abi=caller-save` files (it is ignored otherwise):

* on a `call Rn`: the function called gets its arguments on the stack and reads no register but the one that
  holds its address;
* on the `push BP` that a function starts with: the function reads no register that its caller set.

Without it the walk that asks "may this register be read later?" (`src/liveness.c`) has to assume that code it
cannot follow reads every register, and one such call anywhere below (a system call gate, a delegate, a virtual
method) was enough to keep the loops of all its callers in memory. With it, a call ends the life of every
register the callee may change (its `clobbers=` list, or all of them when it has none). v32cc writes the mark on
its own prologues and calls, not on a `naked` function or on a `call` in an `asm` block, which may pass
anything. `testing/stackargs/run.sh` covers it.

Two things need no mark. A `noreturn` function ends the walk (nothing is read after it), so a check that ends in
such a call costs the loop around it nothing; its own arguments must be on the stack. And the dispatch of a
`switch` (`mov Rn, TABLE` / `iadd Rn, Rx` / `mov Rn, [Rn]` / `jmp Rn` with `TABLE:` a run of `pointer LABEL` lines) is
followed into every entry of its table, in files that have a `;@hints` header.

### More attributes on `;@fn`

| Attribute | Meaning |
|---|---|
| `clobbers=R0,R2-R4` (or `none`) | the registers a call to the function (and everything it calls) may write. The promote passes keep values in the other registers across the call, and the type-check dataflow of `-L lua` keeps what the call does not list. Spill removal around calls is not done: v32lua's `PUSH Rn ... CALL f ... POP Rn` is often an argument, not a spill. A wrong list is a compiler bug |
| `lines=A..B` | the function's source range, informational (kept for debuggers; see `srcmarks.md`) |

## What `v32opt` does with them

| Hint | Effect |
| --- | --- |
| `abi=caller-save` | `promote-leaf/-regs/-loops` no longer add a `PUSH`/`POP` pair to the function for each register they use, and the registers `R2`..`R10` all count as free when liveness shows they are. Saves 2 instructions per call per register, and lets small slots be promoted that were not worth the pair. |
| `noinline` | the inliner leaves the function and its call sites alone. |
| `escapes=` | the promote passes work per slot instead of per function. |
| `;@v` | see above. |
| `inline`, `alwaysinline`, `hot`, `cold` on `;@fn` | the inliner's size limit for that function (`inline.c`); `hot` / `cold` also reach the function's loops through `loop_heat()` |
| `;@cold` | the promote passes work across cold `CALL`s (see above) |
| `;@loop kind=for ...` | `-L lua`: constant limit/step, and the number / whole / >= 1 facts that remove the index checks |
| `clobbers=` | the promote passes and the `-L lua` check dataflow |
| `;@loop` | `loop-unroll`, `loop-unroll-partial` (`unroll=`, `nounroll`, `hot`, `cold`), `loop-invert` (`cold`) |

`-v` prints `Compiler hints found (calling convention: ...)` when a file has hints.

### Keeping `clobbers=` lists true

A list describes the input. The promote passes can make a function write registers it did not write before, and a
caller that kept a value in such a register across the call would then read a wrong value. `v32opt` handles this in
one of two ways:

* **Free** (the default, except with `-L lua`): every function may use any register for its own promotions. After the
  passes, `v32opt` cuts the code into regions (function labels, labels with a `;@fn` line, every label a `CALL`
  names), compares what each one writes in the output with what it wrote in the input, and closes the growth over the
  calls: `est(F)` = the list of `F` plus every register `F` or anything it calls newly writes. A list is broken only if
  some caller has a value live in such a new register after its `CALL F`. If one is, `v32opt` runs itself again
  with `--clobbers-ignore=F,...`, adding the broken functions to that option: their lists are still read but not used. Up to 4
  such reruns; after that, or if a rerun would repeat itself, it runs once more with `-fno-clobbers-hints`. `-v`
  prints each growth (`clobbers: F may now also change R6`) and each live register that caused it. The `;@fn` lines
  of the output carry `est(F)`, so a second `v32opt` run reads true lists.
* **Strict** (`-fclobbers-strict`, always with `-L lua`): a function's own promotions use only registers its list
  already names, so the lists stay true as written. If the check still finds growth, `v32opt` reruns with
  `-fno-clobbers-hints`. Strict mode costs speed where the list is tight: the chapter 12 program of the v32cc1
  tutorial took 1042 cycles for `sum` in strict mode and 656 in free mode.

| Option | |
|---|---|
| `-fclobbers-hints` / `-fno-clobbers-hints` | use the lists (default) / read them but ignore them, as for a program without |
| `-fclobbers-strict` / `-fno-clobbers-strict` | strict mode for every input / only under `-L lua` (default) |
| `--clobbers-ignore=F,G` | do not use the lists of these functions (what the rerun adds; accumulates) |

A `CALL` counts as what its callee's region writes, not as every register. The check reads the regions flow-insensitively: a register a function saves and restores around its use counts as
written. No pass removes a `PUSH`/`POP` pair while keeping the write between them, so that is enough.

## Reserved for later

These are *not* read yet; compilers may write them and old `v32opt`s ignore them.

* (`;@var NAME loc=...` / `;@scope` / `;@home` are now carried and rewritten; see [srcmarks.md](srcmarks.md).)
* `noreturn` / `pure` to let calls to such functions be treated as barriers or
  as removable.

## Testing

* `testing/vars/run.sh` — `;@var` / `;@home` after register promotion (see srcmarks.md).
* `testing/hints/run.sh` — volatile accesses survive every optimization level; a misplaced `;@v` gives one warning.
* `testing/lua-loop-var/run.sh` — `var=`: the loops that are rewritten, the refusals, an input without `var=`.
* `testing/lua-loop-version/run.sh` — loop copies over global tables: the checks and bounds tests made once, the
  cases that run the original loop, the stores that keep a loop from being copied.
* `testing/hints/run_requests.sh` — the requests: which functions `-finline` inlines under
  `inline` / `alwaysinline` / `hot` / `cold` (and with `-finline-max=0`), how many copies of
  a loop body each `;@loop` leaves (`requests_inline.c` and `requests_loops.c` made the `.asm`
  files with v32cc), that the hints are inert without `-finline`, and that a profile outranks
  them. No assembler or simulator needed.
* v32cc's `make optexec` runs a corpus of self-checking programs compiled with hints through
  `v32opt` at several levels, assembled with the stock assembler and executed in `vrun`
  (`tests/c/t_hints_opt.c` is made for it).
* `testing/differential/` with `HINTS=1` — the same random programs as always,
  but `testing/differential/hinter.py` first adds the hints v32cc would write
  (the calling convention, and a conservative `escapes=` computed from the
  assembly), so the hint-driven passes are compared with the unoptimized program
  in the simulator.

## Liveness and the runtime routines (`liveness.c`)

The register-free proofs the promote passes need ("this register is never read again") look into the routines a
`CALL` reaches. Two things make that work for v32lua's runtime, whose routines save registers with `PUSH`/`POP`
and call each other recursively:

* `PUSH Rn ... POP Rn` that gives the register back (the stack balanced, also across `MOV SP, BP` / `ISUB SP, k`
  epilogues) is a **save**, not a read of the caller's value;
* a fixed point over all routines computes which registers each may read before writing them, so recursion and deep
  call chains no longer make every register look live. The walk of a callee still decides when it can; the fixed
  point only turns an unprovable "live" into "passes through" when the routine can never read the register.
