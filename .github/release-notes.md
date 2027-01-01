**v32opt** is a multi-pass assembly optimizer for [Vircon32](https://www.vircon32.com). It reads the assembly that your compiler writes (or that you write by hand), makes it smaller and faster, and writes assembly back out for the official assembler to pack into a cartridge.

## Highlights

- **Works on what you already build.** C from the stock compiler or v32cc, C++ through `v32c++`, C# through `v32csharp`, Lua through `v32lua`, and hand-written assembly. `-L lua` makes the value-tracking passes aware of v32lua's boxed values, in its float and its integer mode.
- **Three tiers, so you choose the risk.** `-O1` runs 17 local peephole passes (18 with `-L lua`). `-O2` adds common-subexpression elimination, dead-function elimination, global constant folding, frame-pointer elimination and memory-to-register promotion (`promote-regs`, `promote-leaf`, `promote-loops`). `-O3` adds function inlining and the loop passes (inversion, full and partial unrolling, index folding, pointer strength reduction, moving constant work out of loops, and with `-L lua` checking a global table once in front of a loop); `-Os` is `-O3` without the loop passes. Every pass can also be switched on or off with `-f<name>` / `-fno-<name>`.
- **Listens to the compiler.** `;@` comment lines written by v32cc and v32lua (calling convention, integer mode, escaping frame words, `inline`, `#pragma unroll`, volatile accesses) let the passes do more, safely; a file without them is optimized as before.
- **Source-level debugging survives.** `;@src` line markers and `;@var` records are moved with the code, so v32sim can still step an optimized build by source line (`--check-src`, `--check-vars` verify them).
- **Profile-guided loops.** `--profile` takes a line profile (`scripts/v32prof.py`, made with v32sim) so that only the hot loops grow.
- **Made for bisecting.** `-d` marks every transformation in the output as a `; [DEBUG <pass>]` comment, `--trigger-max=N` stops after the Nth transformation, and `-finline-call-limit` / `-finline-exclude` narrow down inlining, so a miscompile can be traced to the one change that caused it.
- **Careful with your data.** Directives and data lines are never deleted or altered, input lines can be any length, folded constants that would not fit a 32-bit literal are left alone, and float literals are never mistaken for integers. A call of an assembler macro is treated as code v32opt cannot see: it may use every register, and it is left as written.
- **Checked against the simulator.** The optimizer's passes are exercised by a differential harness (unoptimized against optimized output at `-O1` to `-Os`, run in v32sim); see `CHANGES.md` for what each release fixed.
- **See the control flow.** `--dot` exports the control flow graph for Graphviz.
- **Documented.** A manual page and the README, in English, Spanish and French, and `USAGE.md`, a plain-language guide to choosing a level, checking the result, tuning and benchmarking.

## What's new since 20261207-release

**New**

- **v32lua's integer mode** (`--int`): number checks that the value's range makes needless are removed, and `lua-loop-var` takes integer loops. `-fint-assume-no-tag-wrap` (off by default) goes further for programs that never overflow on purpose.
- **`lua-loop-version`** (`-O3`, `-L lua`): a loop that checks a global table on every pass gets a copy that checks it once. About 4 % fewer cycles in the two games measured, for 2 to 3 % more code.
- **More values stay in registers** in code with run-time checks, calls through pointers and `switch` tables, as v32csharp and v32cc write it (with the hints of v32cc `20261219` and later).

**Fixed**

- **Assembly that uses macros was optimized wrongly**: a macro call was taken for data, so the load that set up its argument could be deleted. Such a file no longer has to be expanded with `v32as -E -P` first, though the passes can do more if it is.
- **v32lua programs built with `--int` broke at `-O1` and up**: counted loops ended after one pass.
- `make check` succeeded even when a test failed.

Also: the manual page describes `-g`, `-g0`, `--check-src` and `--check-vars` now. See [CHANGES.md](https://github.com/wedge1020/v32opt/blob/main/CHANGES.md) for the full history.

## Downloads

Pick the zip for your system: `v32opt-@VERSION@-<os>-<arch>.zip`.

| System | Architectures |
| --- | --- |
| Windows | x86_64, arm64 |
| macOS | x86_64 (Intel), arm64 (Apple silicon), once they are built: GitHub does not always have a Mac free |
| Linux | x86_64, arm64, armv7 and armv8 (Raspberry Pi) |
| OpenBSD 7.9, Haiku R1/beta6 | included when their (optional) builds succeeded |

Each zip unpacks straight into your `v32tools` folder (`/usr/local/Vircon32/v32tools`, or `C:\Program Files\Vircon32\v32tools` on Windows), beside v32lua and v32c++: `v32opt` at the top, `LICENSE`, and under `docs/v32opt/` the README in each language, `USAGE.md`, the technical notes (`doc/`) and the manual pages (`v32opt.1`, `v32opt.es.1`, `v32opt.fr.1`). Keep that folder on your `PATH`. Check a download against `SHA256SUMS.txt`.

## Quick start

```sh
v32opt game.asm -O1 -o gameOpt.asm     # local peephole passes only: the safest tier
v32opt game.asm -O2 -o gameOpt.asm -v  # add the global passes, and report what changed
```

Then assemble `gameOpt.asm` as usual and compare it with the original; the optimized assembly should be smaller. `-O3` is aggressive, so test the cartridge it produces before you ship it.

See the [README](https://github.com/wedge1020/v32opt#readme) for every pass and option, and the `ISSUES` file for the known limitations. Bug reports and feature requests are welcome in the issues.
