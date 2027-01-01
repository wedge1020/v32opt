# v32opt changes

## 20270101-release

- **`make release-build`** makes this system's release zip in `build/dist`, from a copy of the sources, and tries it out; **`make release-upload`** puts it
  into the release on GitHub with its checksum. Scripts: `scripts/release-build.sh`, `scripts/release-upload.sh`.
- `make archive` copies this version's release zips from `build/dist` to `../` before it cleans.
- `scripts/stage_package.sh` lays out the release zip, for the workflow and for `make release-build`.
- Release workflow: the macOS zips are optional. They are made by a job of its own (`make release-build`) that the release does not wait for, and join the
  release when GitHub had a Mac; `with_macos` turns it off. When something else fails, the release is still made, as a draft whose text says what is missing.
- Release workflow: a push that changes the workflow while a release is being built no longer makes its last step fail (403).
- Release workflow: the Haiku zip is made on R1/beta6. Haiku took the packages of R1/beta5 off its servers, so nothing could be installed there any more.

## 20261227-dev

- **Docs: the manual page lacked `-g`, `-g0` / `--strip-src`, `--check-src` and `--check-vars`**, which `--help` and
  `doc/srcmarks.md` list; `man/v32opt.1`, `.es.1` and `.fr.1` have an entry for each now (after `--dot`).
- Docs: building on Windows names MSYS2's UCRT64 shell (README.md, README.es.md, README.fr.md), as the other v32 tools
  do; MSYS2 is phasing out MINGW64.
- Version 20261227-dev (`make version VERSION=20261227-dev`).

## 20261219-dev

- Better code for v32cs (and any v32cc program with run-time checks or calls through pointers): values stay in
  registers across a check that ends in a `noreturn` call, and the walk that asks whether a register is read later
  no longer gives up at a call through a register (`;@stackargs`, a new mark that v32cc `20261219-dev` writes), at a
  deep chain of calls, or at a `switch`'s jump table. See `doc/hints.md`.
- The registers each line names are worked out once while the liveness tables are built, so the longer walks cost
  no extra time.
- `testing/stackargs`: new, part of `make check`.
- **Docs: Spanish and French in line with the English.** README.es.md / README.fr.md gain the section "Compiler hints
  (`;@` comments)", the `--abi` row of the options table, the code examples and missing sentences of the loop passes
  (full and partial unrolling, index folding, loop variable reads, tuning table with 7 rows, profile-guided passes),
  the seven Memory-to-Register Promotion sections translated again in full (v32cc's `;@hints 1 abi=caller-save`, the
  current weighting), Dead Register Writes and Copy Cleanup as the English has them, and a wrong "add" for "disable" in an
  example comment. man/v32opt.es.1 / .fr.1 gain `--abi`.

## 20261218-dev

* **A macro call is unknown code** (every level). `v32opt` has no preprocessor and does not read `%include` files,
  so it cannot see what a line such as `SYS3 SYS_NUMBER, 20, 0, R1` does. It used to take such a line for a data
  directive, which says nothing about registers, and the passes stepped over it: at `-O2`, `peephole-dead-stores`
  deleted the load that set up a macro's argument (`mov R1, [SCORE]` before `SYS3 ..., R1`), and
  `peephole-compiler-myopia` the reload after a call (`mov R0, [LIVES]` after `SYS2 ...`). In Computer
  Organization's brkC that was four loads in the drawing code and one in the game loop, which is why its Makefile and grader
  ran `v32as -E -P` first. Now a line that is not an instruction, a label, a `%` line or a data directive v32as
  knows (`integer`, `float`, `string`, `zstring`, `pointer`, `datafile`, `global`, `extern`, `datasym`) is a macro
  call, and every pass treats it like a `CALL` to code it cannot see: liveness, dataflow and constant folding, CSE,
  the peepholes and register promotion take it as reading and writing every register and memory, and no pass
  changes the line. The body of a `%rep` block is the same; the body of a `%macro` defined in the file is
  preprocessor text and is left as written. `-v` counts the macro calls and names the first. Code without macros
  optimizes exactly as before: brkC expanded with `v32as -E -P`, the 167 test programs and 150 `genasm.py` programs
  give byte-identical output at `-O2` and `-O3`. On brkC as written, `-O2` now keeps every load. `testing/macro-calls`
  checks it (static checks at `-O1`..`-Os`, and the RAM image in v32sim); `testing/differential/run.py` takes
  `V32ASFLAGS=` to assemble programs that use v32as's `%macro`, searching the program's own directory for its
  `%include` files.

## 20261214-dev

* **Integer-mode number checks are removed** (`peephole-lua-checks`, `-L lua`, `-O1` and up). In `v32lua --int`
  output a value is a number when, as a signed word, it is at most `0x7EFFFFFF` (`math.maxinteger`); the tags take
  `0x7F000000`-`0x7FFFFFFF`. The pass now knows that test (`AND R0, BOXED_TESTMASK` / `IEQ R0, NAN_VALUE`) and keeps
  a value range for every register, tracked frame word and global word, with the facts it already had. A check
  goes when the range proves a number: an integer immediate below the tags, a value checked before (on the path
  past the check and after the join with its `;@cold` block), a copy, a `for` counter with `from=`/`to=`/`stepval=`,
  integer arithmetic whose result cannot reach the tags (`AND R1, 0xFF`, `IADD` of two small values, compares,
  `IMOD` by a constant, ...), and the branch of an integer compare (`ILT R1, 100` / `JT`). Integer arithmetic wraps
  like the CPU (unsigned 32 bits, `IDIV`/`IMOD` by -1, never folding a division by 0): a range that may wrap is
  unknown. Breakout (`--int`, `-O3`): 313 -> 303 number checks; 200 random programs (`testing/differential`, the
  137 that finish in integer mode): 12.1% -> 14.3% fewer cycles than unoptimized at `-O3` (float: 20.3% -> 20.8%,
  from the global words below). Float output is handled as before.
* **New `-fint-assume-no-tag-wrap`** (off at every `-O` level; `-L lua`, `--int` output): assume integer arithmetic
  on numbers never leaves `math.mininteger`..`math.maxinteger`, as a Lua program that does not count on wrap-around
  never does; their results then stay numbers. With it Breakout has 289 number checks (and 6 fewer
  `__arith_coerce` calls) and the random programs run 15.6% fewer cycles. A program that overflows on purpose
  (hashes, random generators) may then skip the number check of a value that wrapped into the tags.
* **A value already coerced is not checked again.** `__arith_coerce` returns a number or the value unchanged, so a
  check whose `;@cold` block only coerces the same value again (`MOV R0, Rx / CALL __arith_coerce / MOV Rx, R0`) is
  removed, in both modes.
* **Global words keep their facts** (`[var_x]`, both modes) across calls that cannot change one: the program's
  call targets are walked once, and a routine that stores to a named word, calls or jumps through a register, or
  calls one that does, ends them (a table call can run a metamethod). A global whose address is taken (`MOV R1,
  var_x`, a data word, its address as a number elsewhere, as in the `_ENV` name table) is never tracked. Breakout
  (float, `-O3`): 262 -> 240 number checks.
* **`lua-loop-var` takes integer loops** (`IGT`/`ILT`/`IGE`/`ILE` exit tests) in `num=int` output.
* **New pass `lua-loop-version`** (`-O3`, `-L lua`, `-flua-loop-version`; off at `-Os`): a loop that checks a global
  table on every pass (`t[i]` with `t` global) is copied. In front of it each such word is checked once to hold a
  table and, in `--int` output, a counted loop's index range (start and limit from the `;@loop` line, index = counter
  minus a constant) is tested once against the array part; the copy runs without those checks, the original loop
  otherwise. Where the loop may change a word the copy continues in the original loop; a loop where that could
  happen on its common path before a check is saved is left alone. Dead code left in the copy is removed, so the
  other passes see its facts. ARCAVITA (`--int`, `-O3`, 4400 frames): 22.76% -> 21.75% CPU (-4.4% cycles), big
  colony 34.12% -> 31.94%; Breakout -3.6% cycles (`--int`), -3.8% (float); 2-3% more code. Same game state.
  `testing/lua-loop-version` checks it.
* **`loop-invert` turns the copies of `lua-loop-version`** too: for them the exit need not follow the back edge
  (a `JMP` to it is added).
* **Calls keep global facts when they only store to runtime words.** Every Lua function stores the return count
  (`[RET_COUNT]`, a `%define`), which counted as a store that may reach any global, so no user function kept them.
  A store through a `%define` name at no global's address now keeps them; one at a global's address (an alias)
  drops the globals whose address appears as a number, as does a store through a register. Two `var_` names at one
  address are treated as address-taken.
* **Fix: a float `for` loop in integer-mode output (`for x = 0.0, 1.0, 0.25`) ran once.** Its limit was folded as
  the integer `1`. The pass now tells the counter's kind from the store of its step (`IADD`/`ISUB`: integer) and
  folds and ranges only integer loops. `testing/lua-checks` (`intfloop.asm`) and v32lua's `intmode/03_int_floats`
  through v32opt check it.
* **Older `--int` output without `num=int`** is detected by its defines (`BOXED_TESTMASK 0xFF000000`,
  `NAN_VALUE 0x7F000000`) and treated as integer mode, with one warning on stderr. In integer mode the define
  rule (`-L lua`) also leaves `0x7F000000`-`0x7FFFFFFF` alone (the tags), so a tag is never taken for a constant.
* Tests: `testing/lua-checks` has 8 new cases (22 in all, sources in `testing/lua-checks/src`) and is part of
  `make tests`. `testing/differential/run_lua.py` reads `V32LUA_FLAGS` (`V32LUA_FLAGS=--int`).
* **Fix: integer-mode v32lua programs (`--int`) were broken at `-O1` and up.** `peephole-lua-checks` replaced the
  `limit` / `step` loads of a counted loop (`;@loop kind=for ... stepval=K to=B`) with *float* immediates
  (`MOV R1, 1.0`), right for float v32lua but, in integer mode, a step of 0x3F800000: every integer `for` loop it
  touched ran once (text drawing loops printed one character, games froze). v32lua 20261214-dev marks integer
  output with `num=int` in its header (`;@hints 1 abi=caller-save lang=lua num=int`); v32opt reads it
  (`hints_header_int()`, `src/hints.c`) and folds integers (`set_imm_load`, `src/peephole/lua_checks.c`). Float
  output is unchanged. The other Lua pass, `lua-loop-var`, only matches float loop tests (`FGT`/`FLT`), so it
  already left integer loops alone. Integer-mode type guards (`AND R0, BOXED_TESTMASK`): see the entries above. Test: `testing/lua-checks/run.sh` case 3 (`intloop.asm`, both headers).
  Docs: `doc/hints.md`.

## 20261208-dev

* **`make check` fails when a test fails.** The loop in `testing/Makefile` went on after a failing directory and the
  recipes there printed `FAIL` and succeeded, so the run ended with status 0. Both now stop with an error. `primes`
  needs `v32lua` to compile its source; without it in the `PATH` it is reported as skipped (it used to print `FAIL`).
  The optimizer itself is unchanged.

## 20261205-dev

Found while writing chapters 14 and 15 of the v32opt tutorial series of v32ref.

* **`--trigger-max` reaches every loop pass.** `loop-invert`, `loop-unroll` and `loop-unroll-partial` did not count
  their changes: with `--trigger-max=0` they still rewrote loops, so a bisection at `-O3` could not get back to the
  input. Each now takes one slot per rewritten loop. `testing/trigger-max` checks that with the cap at 0 every
  fixture comes out as at `-O0`.
* **Data after a function no longer blocks it.** A table under an ordinary label after a function (as hand-written
  assembly lays them out) was counted as part of that function. When the function's code named the label
  (`mov R0, _table`), it looked like a second way into the code, so none of its frame words were promoted and, in some
  functions, the frame stayed. A function now ends at a data label that no instruction follows before the next
  function. Data with code after it stays in the range. Compiled output is not affected: compilers put their data
  under `__literal_` labels, which already ended a function. `testing/data-trailing` checks both cases.
* **`--trigger-max` is described as it counts.** `--help`, the READMEs, the Spanish and French manual pages and USAGE
  said or suggested the changes are numbered in program order across all passes. They are numbered in the order
  v32opt makes them: pass after pass, round after round, in program order only within one pass.
* **Stores at other constant addresses.** `peephole-forwarding` stopped at any store through a different base. Two
  constant addresses (numbers or numeric `%define`s) that differ cannot overlap, so it now goes on past them.
* **`FSUB r, 0.0` is removed** by `peephole-algebra`. `FADD r, 0.0` and `FSUB r, -0.0` stay (they change `-0.0`).
* **New pass `peephole-abs`** (`-O1` and up): an integer absolute value written as compare, branch and negation
  becomes `IABS`, on a register or on a frame word. An `if`/`else` form is not recognized.
* **New pass `loop-hoist`** (`-O3`, not `-Os`; runs after partial unrolling): loop-invariant code motion for register chains and, in loops that
  write no memory, `[BP+n]` words.
* **Mixed label scopes.** In hand-written code where a loop starts at an ordinary label and ends at a `.local`
  one, `loop-invert` and the unrolling passes added an ordinary label of their own (or removed the loop's), and
  the output no longer assembled (`undefined label`). Such loops are now left alone. Compiled output is not
  affected. `testing/loop-scope` checks it.
* **`global` next to its function.** `dce` counted a `global` line as a use only where it stood: written after
  another function that was itself dead, it was never read, and the exported function was removed although another
  object calls it. Every `global` line now keeps what it names. Compilers write these lines at the top of the file,
  so compiled output is not affected. `testing/dce-reach` checks it.
* **`LEA` is a write.** Register liveness took `LEA R, [S+k]` (another register `S`) for a use of `R`. A loop
  whose test register was next written by a `LEA` was therefore not partially unrolled, and other passes that
  need a free register could hold back in the same place. `testing/lea-dead` checks both directions.
* **`bench.py` and `v32prof.py` work with the current `v32sim` again.** Both wrapped the program in a cartridge
  and a BIOS without the `V32-CART` and `V32-BIOS` signatures, which `v32sim` now rejects. `bench.py` also counted
  one frame (250,000 cycles) that the program never ran, and let `v32opt` assume the stock calling convention for
  `v32cc --standard` output, which carries no `;@hints` header (it now passes `--abi=caller-save`). The sample
  run in `testing/bench/README.md` is new. `v32prof.py`'s usage line no longer names an `--args`
  option it never had.
* **A variable record after `loop-index`.** The pass folds an array's address into the loop counter's register,
  but the counter's `;@var` record went on naming that register, so a debugger showed an address as the variable's
  value. The record now ends there (`;@home Rn optimized-out`).
* **`--check-src` and a removed callee.** An inlined body keeps its callee's source lines; when the callee was then
  removed, `--check-src` reported them as misplaced (exit status 3). `testing/vars/index.asm` checks both.
* **`v32srcmark.py` output passes `--check-src`.** The startup code in front of the first statement is now marked
  `;@src -`.
* **Tests**: `testing/constant-address`, `testing/peephole-abs`, `testing/loop-hoist`, and a random generator for
  these shapes, `testing/differential/genloop.py`.
* **Version**: `20261205-dev`.

## 20261204-dev

Found while writing the v32opt tutorial series of v32ref.

* **`-t` and `-v`'s totals count the run that is written.** When a broken `clobbers=` list makes `v32opt` optimize
  again, the first run printed its own `-t` table and `Trigger count:` line too, so `-t` gave two tables and scripts
  that read the count (v32ref's `findstep.sh`) got two numbers. The check now comes before the statistics.
* **`returns=0` in C mode.** With a `;@hints` header, R0 is not live at a `RET` whose functions all carry
  `;@fn F returns=0` (v32cc writes it on void functions). Before, R0 counted as returned at every `RET`, so
  `loop-unroll-partial` (whose guard needs R0 dead at the loop's end) refused every loop of a void function. v32ref's
  chapter 13 `brighten` at `-O3`: 655 to 514 cycles per call. `testing/clobbers` checks it with and without the hint.
* **`clobbers=` lists are kept true.** v32cc now writes `;@fn F clobbers=` (it did not, so its programs never got
  promote-loops-calls), and a list can stop being true once the promote passes give `F` registers of its own. Under
  `-L lua` that was prevented by not promoting into registers outside a function's list (now `-fclobbers-strict`, on
  for every input with that option). For the rest (free mode, the default) any register may be used, and at the end
  `v32opt` compares what each function and its callees write in the output with the input; if a caller keeps a live
  value in a register a callee now changes, it runs itself again with `--clobbers-ignore=F,...` (at most 4 times,
  then `-fno-clobbers-hints`). The output's `;@fn` lines carry the widened lists. doc/hints.md, "Keeping `clobbers=`
  lists true". Output changes only for inputs with lists: v32lua's output is the same; v32cc's gets faster (C Pong
  `-O3`: 1735 to 1724 mean cycles per frame, Scroller `-O2`: 11757 to 10817, the same frames).
  New options: `-f[no-]clobbers-hints`, `-f[no-]clobbers-strict`, `--clobbers-ignore=`.
  `testing/clobbers` checks it (a function with a call whose list must grow, a caller that relied on a list, every
  output list re-checked by an independent script).
* **dce kept the wrong `;@fn` line.** A function's `;@fn` line stands just before its label, so it ends the range of
  the function before it. When dce removed a function (at `-O3`, one the inliner had pasted everywhere), it removed
  the next function's line and kept its own: the function that stayed lost its `clobbers=`, `escapes=` and `lines=`
  in the output (the cartridge was the same; a second v32opt run, or the debugger's view of the function, was not).
  dce now removes the removed function's line and keeps the next one's.

Nothing else changes the optimized code.

* **`make tests` no longer stops on a machine without v32as and v32sim.** Fifteen of its runners (the ones that
  assemble and run programs through `testing/differential/run.py` or `testing/lua-asm-run/asmrun.py`) failed one by
  one, and the first failure ended the run before the text-only tests after it. They are now `SIM_TESTS` in the
  Makefile, run when v32as and v32sim are found (`V32AS` / `V32SIM`, else the sibling projects, else the `PATH`,
  which the harness did not look at by itself) and otherwise skipped with one note, as the DevTools tests are.
* **The helper scripts are installed.** `make install`, `make sysinstall`, the CMake install and the release zips
  put `v32prof.py` and `v32srcmark.py` beside `v32opt` (USAGE.md section 7 tells you to run `v32prof.py`, which a
  release-zip user did not have); the uninstall targets remove them. README (en/es/fr) and USAGE say so.
* **`make test` and `make check`** run `make tests`. The v32tools meta project's `make test` looks for a `test` or
  `check` target, found neither, and skipped v32opt with "(no test target)".
* **`-v` no longer counts the Lua passes for C.** `peephole-lua-checks` and `lua-loop-var` are switched on by the
  level in every mode but only run with `-L lua`; the configuration list now marks them `(only for Lua: -L lua)`
  outside Lua mode, and the "total enabled" count leaves them out (`-O2` on C: 23, not 25).
* **`--help`:** the explanation of the `-L` modes was printed under `--abi`; it is back under `-L`. `-Os` says that
  it also leaves out `peephole-repeat-imm`.
* **Release notes** (`.github/release-notes.md`) brought up to date: `-O1` has 16 passes (17 with `-L lua`), register
  promotion is part of `-O2` (it was described as experimental and outside every level), `-O3` adds the loop passes,
  and the hints, source markers and `--profile` are mentioned.
* `testing/differential/README.md` no longer says that v32cc's `.local` labels defeat the liveness analysis (they
  are scoped when the file is read; the harness keeps `--standard` for comparability).
* USAGE.md section 9 (the build-script example) reads `V32OPT`, `V32OPT_FLAGS` and `NO_OPT`, the variables of the
  scripts that v32as, v32cc and v32lua generate, instead of its own `OPT_FLAGS` and `SKIP_V32OPT`.
* **Version**: `20261204-dev`.

## 20261203-dev

* **`--check-vars` no longer reports a scope around a closure.** v32lua emits a closure's code between the `;@scope {` and `}` of
  the block that defines it (`tests/audit/c4_funcs.lua` of v32lua), and the check balanced scopes per function. Scopes are now
  balanced over the whole file (`varloc_check`, `src/srcmarks.c`); an unclosed `{` is reported at the end, a `}` with no `{` where it is.
* **A variable whose slot the optimizer emptied is marked `optimized-out`.** When the input used `[BP+n]` for a `;@var` and the
  output no longer does (peephole-lua-checks together with compiler-myopia or forwarding removed every access; audit programs
  `index` at -O1 and `ts` at -O1 to -O3) and no `;@home BPn` says where the value went, `varloc_finish` rewrites the record to
  `optimized-out`, as it already did for registers. The input's slots are now always collected (`varloc_snapshot`), not only with `--check-vars`.
* **The leak at exit is gone.** The final teardown freed every node but not its text (`raw`): about 9 KB and 475 allocations on a
  small cartridge, reported by LeakSanitizer. Clean under AddressSanitizer, LeakSanitizer and UBSan at -O1, -O2 and -O3 on C and Lua input.
* Tests: `testing/vars/run.sh` gained the scope-around-a-nested-function case (now 25 runs). `make tests` passes.

## 20261128-dev

* **Missing output folders are created.** `-o obj/game.asm` used to fail with "cannot open output file 'obj/game.asm': No
  such file or directory" in a tree without `obj/`. The optimized assembly (`-o`, or the default `<input>Opt.asm`) and the
  `--dot` CFG file now get their missing parent folders created first (`mkdir` on POSIX, `_mkdir` on Windows), through the
  new `v32opt_fopen_out()` in `src/tools.c` (declared in `inc/asm.h`), which retries the open only after ENOENT. A plain
  file in the way of a folder still fails with the same message and status 1; input files, profiles included, never create
  anything. The helper scripts do the same: `scripts/v32srcmark.py -o` (the assembly and its `.debug`) and
  `scripts/v32prof.py -o` (the profile). The READMEs (en/es/fr) and the three man pages say so.
* Tests: `testing/output-folders/run.sh` (new: `-o` into a fresh nested folder, relative and absolute, an existing folder,
  `--dot` into a new folder, a file in the way of the folder is still status 1 with the old message, `v32srcmark.py -o`),
  run by `make tests` and by ctest (`output-folders`).
* **Fix: dead-code elimination deleted routines called from hand-written entry code.** Only `__function_` routines,
  data blocks and an *unlabelled* preamble were segments; any other code (a labelled `_start:` / `_main:` / `_loop:`, or a
  program whose first line is a label) belonged to no segment. It was never removed, but it was never *scanned* either,
  so its `call`s, jumps, `mov R, label` and `pointer` uses reached nothing, and every `__function_` routine only that
  code used was swept: chapter 16's `trap.asm` (`_start: call _main`, `_main: call __function_fill ...`) reported
  `dce:6` and the optimized cart called code that was gone. Reachability now starts from the program as written: each
  run of code outside every segment becomes a root segment (`__root_N`, always live, scanned like the others, falling
  through into the next segment). No entry *name* is needed any more (the old name seeds stay, harmlessly).
* Tests: `testing/dce-reach/` gained `root_names.asm` (the trap, small), `root_ptr.asm` (a routine only in a `pointer`
  table, called through a register) and `root_movcall.asm` (`mov R0, __function_cb` + `call R0`), each with a dead
  control; run with `-fdce`, `-O2` and `-O3` and compared with the plain run in v32sim (41 checks).
* **Version**: `20261128-dev`.

## 20261126-dev

Release prep; no change to the optimizer's output.

* New top-level `.gitignore` (build outputs, `*.zip`, `*.patch`); the committed `testing/` fixtures (`*.asm`, `*.xml`, `*.debug`) are not ignored.
* `make archive` now writes `../v32opt-project-<YYYYMMDD>.zip`, the date being the first 8 characters of `VERSION`, and includes `.gitignore` and `.github`; `make clean` removes `*.zip`, `*.patch` and any older `../v32opt-project*.zip`.
* `make install` creates `~/bin` when it does not exist, instead of skipping silently.
* `make version VERSION=20261126-dev` re-stamped `inc/v32opt.h` and the three man pages; `.github/release-notes.md` mentions this round's liveness fixes.
* Fix (CMake): configuring failed with "add_test given test NAME \"O3-c-known_peephole_movs\" which already exists", because two `testing/` subdirectories hold a `known_peephole_movs.asm`; the ctest names (and their output files) now include the subdirectory, e.g. `O3-c-string-ops-known_peephole_movs`.
* Release packages use the v32lua / v32c++ layout: `v32opt` and `LICENSE` at the top, the READMEs, `USAGE.md`, `doc/*.md` and the manual pages under `docs/v32opt/`, so a zip unpacks straight into the `v32tools` folder.

## 20261125-dev

Found from a corrupted title screen in an optimized build of witchem_up (a TIC-80 cart through v32lua): one
liveness bug, then four more of the same family, each with a probe in `testing/differential/asm/` that fails on
20261124-dev and passes now (harness `STRICT=1` at `-O1`, `-O2`, `-O3`, `-Os`).

* **Fix (liveness): a pushed register whose stack word is read is not a save.** `is_register_save()` took
  `PUSH Rn ... POP Rn` as a save without looking at the code in between, so the register was not an input. v32lua's
  `__tic80_circ_run` does `PUSH R1` and later reads that word as data (`MOV R7, [BP-1]`): its R1 argument. Then
  peephole-dead-regs deleted the caller's `MOV R1, [BP-14]` in `_tic80_circ_last`, and TIC-80 `circ()` drew at
  garbage X (witchem_up's title screen). The pair is no longer a save when the span touches `[BP-depth]`, copies BP,
  or makes a pointer from BP (`LEA`). The same check runs on code that a jump in the span leaves for outside it,
  up to its next JMP/RET/HLT (a body moved out of line). Panic and error tails don't touch the word, so they are
  unaffected. Probes: `live_saveread_bp`, `live_saveread_jump`, `live_saveread_lea`.
* **Fix (peephole-pairs): a PUSH/POP pair is kept when the code between reads the pushed word through BP.**
  This is the same shape as above: `[BP-k]` below the frame's locals, a BP copy, or an `LEA` from BP.
* **Fix (cse): an indirect operand whose base register changes is another word.** `MOV R1, [SP+1] / IADD R1, R6 /
  IADD SP, 1 / MOV R3, [SP+1] / IADD R3, R6` had its second load replaced by `MOV R3, R1`. The check
  covered memory writes only, not a change of SP, R2 or any other base. Probes: `cse_base_sp`, `cse_base_sp_copy`,
  `cse_base_reg`.
* **Fix (promote): the words the prologue's saves were pushed into are not locals.** In `PUSH R1 / MOV [BP-1], R0
  ... POP R1` the slot was promoted to a register. The store was dropped and the POP gave the caller the old R1.
  `[BP-k]` inside the save area is no longer a candidate. Probe: `promote_save_word`.
* **Fix (promote, non-caller-save ABI): no new save PUSH when something is addressed below the saves.** The added
  `PUSH Rn` goes right after the existing saves. A local from an `ISUB SP, N` that comes after the saves (or a word
  the body pushes and reads as `[BP-k]`) then sat on the new save's word. This doesn't apply to v32lua or v32cc
  output: their caller-save ABI never adds saves, and their layout is `ISUB` first. Probe:
  `promote_save_below_locals`.
* `promote_loops_saveword_hint` checks the out-of-line case through promote-loops: a callee whose `clobbers=` hint
  is right only if the save is real. It passes now because liveness no longer takes that save as one. A wrong
  `clobbers=` list is still trusted as given.
* Verified:
  * witchem_up at `-L lua -O3`: the GPU log over 400 frames, and over 3000 frames with scripted random input, is
    identical to the unoptimized cart.
  * v32lua's `testing/` suite through `-O3` (default heap) and `-O2` (`--gc arena --gc-check`) gives the same
    results as unoptimized.
  * The differential corpus (`asm/*.asm`, 4 flag sets): 0 problems.
  * `make tests`: everything passes.

## 20261124-dev

Two code-generation fixes, found by running v32lua 20261124-dev's `testing/` suite on v32sim's oracle (both bugs were
older than the `--gc` work; v32lua output from before it failed the same way):

* **Fix (liveness): a register a callee saves around a call and reads afterwards is an input.** In a callee, a save
  `PUSH Rn ... POP Rn` made the walk stop at the POP, so `PUSH R1 / CALL f / POP R1 / PUSH R1` (R1 passed on after
  the save) was not seen as reading the caller's R1, and the caller's `MOV R1, ...` was deleted as dead
  (peephole-dead-regs, and everything else that asks `reg_dead_from()`). v32lua's `__table_index_miss` has this
  shape: a metatable's `__index` was looked up with a garbage key (`special/13_metatables`,
  `tables/19_index_computed_key`, `tables/20_index_known_number_key` failed at `-O1` and up, `gc/03_arena_check_clean`
  too). The walk now goes on after the POP, with the register holding the caller's value again; it reaches the RET
  untouched only if it really does.
* **Fix (promote-loops / promote): a POP into a register is a write of it unless it gives back what its PUSH saved.**
  The region scan skipped every PUSH and POP as save/restore bookkeeping, but peephole-copies turns
  `MOV R2, R0 / PUSH R2 ... POP R2` into `PUSH R0 ... POP R2`, and that POP overwrites R2. A loop counter was kept in
  R2 across such a body (`special/26_pico8_stat` at `-O2` and up; it passed with `-fno-peephole-lua-checks` only
  because that left another use of R2 in the loop). The scan now follows the region's own stack: a POP that does not
  match its PUSH's register, or pops a word pushed before the region, or comes after an SP change it can't follow,
  marks the register used. On the whole suite this refuses exactly that one promotion (17 -> 16 at `-O3`).
* Not a v32opt bug: `MOV R1, __const_str_err_for_initial / JMP __for_number` losing its MOV. `__runtime_error_for`
  (v32lua `src/runtime/exec.s`) reads R1 as the message after a `CALL __builtin_print`, which overwrites R1 (the X
  coordinate) and does not restore it, so the MOV is dead and the panic screen shows the wrong text with or without
  v32opt (on the oracle, unoptimized: R1 = 0x20002AFB after the MOV, 0x7FC0008C at the print). Fixed in v32lua
  20261124-dev (the message is kept in the frame beside the value). The three tests that passed with
  `-fno-peephole-dead-regs` were the liveness bug above.
* With both fixes the whole suite gives the same result at `-O1`, `-O2`, `-O3` and `-Os` as without v32opt, test for
  test, in the default heap mode and with `--gc arena --gc-check` (146 of 162 files pass; the other 16 fail the same
  way unoptimized).
* New `;@fn` attribute **`nonzero`**: R0 is never 0 when the call returns (v32lua 20261124-dev puts it on `__malloc` and
  `__malloc_owned`). peephole-lua-checks then drops any zero test of the result, whatever it jumps to. A file without
  the hint keeps the rule below (tests that go to `__oom_handler`, after `__malloc` / `__malloc_owned`, in a file that
  defines `__malloc_owned`).
* New test `testing/lua-regs` (both fixes; 6 cases, all failing on 20261119-dev), part of `make tests`.
  `testing/lua-alloc` gains the `nonzero` cases (18 now) and its fixtures are v32lua 20261124-dev output.

What v32lua's `--gc` work (20261120-dev onwards) changed in its output, and what v32opt does about it:

* `peephole-lua-checks` (`-L lua`, `-O1` and up) deletes the dead out-of-memory test after an allocation. `__malloc`
  never returns 0 any more (it jumps to `__oom_handler` and halts), so `CALL __malloc` / `CALL __malloc_owned` ...
  `MOV Rn, R0 / IEQ Rn, 0 / JT Rn, __oom_handler` becomes `... MOV Rn, 0` with the jump gone (the copy and the `MOV`
  are then dead and peephole-dead-regs takes them), and the `JF R0, __oom_handler` that peephole-zero-test makes of
  the same test is deleted. The result is followed through stack adjusts, PUSH/POP of other registers, copies and
  writes to other registers, up to the first label, branch, CALL or directive. Applied only to a file that defines
  `__malloc_owned` (added in the same v32lua release): an older v32lua's `__malloc` returned 0. `__malloc`'s own
  heap/stack test stays. All 11 tests in the runtime go: 17 instructions per program, 1-3 per allocation at run time.
* New layout guard (`src/layout.c`). Every v32lua cart now checks `__v32lua_code_end` (after all code) and
  `__v32lua_rom_end` (after the string pool, last in the file) at boot. No pass moved code past them or appended
  anything, and now that is checked: the labels, instructions and directives from `__v32lua_code_end` to the end of
  the file are recorded before the passes and compared before the output is written. A difference is an internal
  error: v32opt says what changed, writes no output, and exits with status **4**. Not checked: files without the
  label, and input that already has instructions after it (v32lua never writes that). `V32OPT_LAYOUT_SELFTEST=1`
  appends a `RET` to the end of the program before the comparison, so the test can show the check works.
* Checked, no change needed: the `MOV R0, owner` before `CALL __malloc_owned` in arena mode stays, because liveness
  reads `__malloc_owned`'s body and sees R0 used. The `PUSH Rv / CALL __arena_check_global|store / IADD SP,1` sequences
  stay, with `clobbers=none` honoured. The `;#if` blocks never reach v32opt. `__arena_release` had no `clobbers=` hint
  (v32lua's `tools/check_clobbers.py` only found call targets written as a literal `CALL __name` in the compiler's C,
  and it is called through `emit_runtime_call_intrinsic`), so it was treated as clobbering everything; v32lua
  20261124-dev gives it `clobbers=R0-R2`, which v32opt reads with no change.
* The man pages now list exit status 3 (`--check-src` / `--check-vars` found a problem; it was missing) and 4.
* New test `testing/lua-alloc` (v32lua output in both GC modes plus a hand-written unit; with teeth: 8 of its first
  16 cases fail on 20261119-dev), part of `make tests`.

## 20261119-dev

* BUG FIX (`peephole-copies`, immediate propagation): a LABEL was pasted into integer ALU operands --
  `MOV R2, __tic80_palette / IADD R1, R2` became `IADD R1, __tic80_palette`, which v32as and the stock assembler
  reject ("IADD second operand must be a register or an integer"; nostalgick's blastic). A label is an operand of
  `MOV` and of a memory address (`[label]`) only; a `%define` with an integer value is still propagated anywhere.
  New test `testing/peephole-copies-label` (with teeth; assembles the output when `assemble` is in PATH).

## 20261113-dev

* `;@fn F returns=N` (written by v32lua, `-L lua`): when every function a `RET` can belong to has `returns=0` or
  `returns=1`, R2 and R3 are no longer live at that `RET` (v32lua's callers read them only after checking `[RET_COUNT]`),
  so the dead copies of a loop's control value into R3 and the like can go. A function whose class has an entry
  without the hint (a runtime routine, a function that forwards `f()` or `...`) keeps R2/R3 live as before. New test
  `testing/lua-returns` (unit shape with teeth, and a v32lua program with one-, two- and three-value functions,
  forwarding and `...`).
* The `;@hints` header's `lang=lua` (v32lua output) now selects `-L lua` when `-L` is not given. The `Make.sh`/`Make.bat` v32lua
  writes run plain `v32opt -O3`, which was C mode on Lua output: no `peephole-lua-checks`, `lua-loop-var` or the R2/R3
  live-out rule, and more instructions left (nostalgick: 51,033 against 50,528). An explicit `-L c` still wins.
  Test: `testing/lua-returns`.
* Three unit fixtures that had gone stale after the liveness and frame-cleanup work now test what they meant to: `omit-frame-pointers`
  (the `ISUB SP,16` of `sp_modified` is used, so it is not an orphan frame), `peephole-copies` (`pointer_base` has a caller, so R2 is
  dead after it) and `peephole-dead-regs` (the register a callee saves and restores is read after the call). The optimizer's output
  was right in all three.
* `peephole-zero-test` keeps the trailing source comment of the jump it rewrites (test `testing/zero-test-comment`).
* `make -C testing` skips with one line when the stock `assemble` and `packrom` are not in PATH, instead of failing in
  every sub-directory.
* Post-unroll cleanup: `omit-frame-pointers` now first shrinks the frame of a function whose locals are in registers
  (or gone after full unrolling): a `PUSH Rn` / `POP Rn` save that nothing uses any more is removed (not when `Rn`
  is mentioned, when the function has a `CALL`, or when an `[SP+k]` or `[BP-k]` operand reaches the saved word), and
  so is an `ISUB SP,N` with no `[BP-k]` left (not while a call's arguments are staged into it with `MOV [SP+k], x`);
  after that the frame itself goes when nothing else uses `BP`. It also sees through labels nothing references (the copies'
  labels of an unrolled loop) and keeps the frame of a body that jumps out of the function. One `--trigger-max` slot
  per removed save and per removed `ISUB`. New test `testing/frame-cleanup`.
* New pass `peephole-repeat-imm` (`-O3`, `-fpeephole-repeat-imm`): a `MOV Rd, imm` is deleted when `Rd` provably
  holds `imm` already, across labels nothing references. Facts die at a write, a `CALL`, `MOVS`/`SETS`/`CMPS`, a
  referenced label, a directive and a volatile instruction. New test `testing/peephole-repeat-imm`.
* `peephole-copies` propagates an immediate: `MOV Rt, imm` followed by one or two uses of `Rt` (`OP Rd, Rt`,
  `MOV Rd, [Rt]`, `MOV [Rt], Rs`) becomes `OP Rd, imm` / `MOV Rd, [imm]` / `MOV [imm], Rs` when `Rt` dies there.
  Integer literals and plain symbols only, not across a label, jump or `CALL`. New test `testing/peephole-copies-imm`.
* `constant-folding`: a block entered by a `CALL`, through an address that is taken (`MOV R0, L`, `pointer L`, any
  mention other than as a jump target), as the first block of the program, or with no predecessor starts with every
  register unknown. A constant set before `f1:` used to be folded into `f1` although `f1` is also called with other
  register values. New test `testing/constant-folding-entries`.
* `promote-regs`, `promote-leaf` and `promote-loops` no longer add a register save where an `[SP+k]` operand can reach
  the saved word. v32cc's single `ISUB SP,N` for locals and outgoing arguments, read as callee-save, made the fresh
  `PUSH` take the slot of an argument stored with `MOV [SP+k], x`, and the `POP` handed the argument to the caller.
  The stock compiler's separate `ISUB` for the argument area is not affected. New test `testing/promote-save`.
* New pass `loop-strength` (`-O3`, `-floop-strength`): pointer strength reduction. The address `base + K*i` recomputed
  in every iteration of a counted loop (`MOV Rt, base / IADD Rt, Ri`, the scaled form with `IMUL`/`SHL`, `LEA Rt,
  [BP+off]`, `arr[i + c]`) becomes a pointer register set before the loop and stepped with the counter. It runs after
  `loop-index` and before `loop-unroll-partial` and `loop-invert`, which still see the loop. Registers are chosen as
  in `promote-loops`. Design in `doc/pointer-strength-reduction.md`. New test `testing/loop-strength`.
* `loop-index` honours `--trigger-max` (one slot per loop) and marks each rewrite with a `-d` comment.
* Liveness soundness (`src/liveness.c`, audit in `doc/liveness-audit.md`): `reg_dead_from()` answered "dead" for
  registers that were live in functions reached by a tail jump or a shared epilogue, called only indirectly, that
  read a caller's register between a `PUSH` and its `POP`, or that return a result in a register other than the ABI's.
  Tests: `testing/peephole-dead-regs`, `testing/differential/asm/live_*.asm`, the `GEN_LIVE`/`GENLUA_LIVE`/
  `GENREG_LIVE` generators and `testing/differential/fuzz.sh`.
* Function boundaries on v32lua output (`src/promote.c`): a function now ends at the next entry (the scope
  initializer included), a `__literal_` label, its own `__<stem>_skip` label or a `CALL` target, and a range cut short
  while its frame goes on is left alone by promotion, `peephole-lua-checks`, frame cleanup and `loop-strength`. Two
  numeric `for` loops of `main()` and the top-level code used the same `[BP-n]` slots and were taken for one function:
  `peephole-lua-checks` deleted the top-level loop's step and counter stores and the loop never ended. New test
  `testing/lua-function-bounds`.
* `promote-*` no longer count the save and reload of a promoted register around a cold `CALL` as a use of the slot:
  every pass found something new to do and `v32opt` never terminated on some Lua loops at `-O2 -L lua`
  (`testing/lua-function-bounds`).
* Frame changes are refused for a function whose inner labels are reached from elsewhere (another function jumping
  into its epilogue): `omit-frame-pointers` frame cleanup no longer removes the orphan save of a shared tail, no
  fresh `promote-*` save is added (its `POP` would pop a word the jumper never pushed), and a `_return` label jumped
  to from another function keeps the frame. Tests `testing/frame-cleanup` (`shared_tail.asm`, `frame_holes.asm`).
* `peephole-copies`: the immediate propagation takes float literals into `FADD FSUB FMUL FDIV FMIN FMAX FEQ FNE FGT
  FGE FLT FLE` (`MOV R1, 1.5 / FADD R0, R1` becomes `FADD R0, 1.5`). A hex word is respelled as the decimal float that
  reads back to the same bits; an integer literal that has no such spelling (`MOV R1, 5`), a NaN, an infinity, a
  denormal and a symbol are refused ("L1" of `doc/lua-loops.md`). Test `testing/peephole-copies-imm`.
* `peephole-jumps`: `JMP L` is also deleted when only labels, comments and blank lines lie between it and `L` (any
  number of labels; a directive ends the run); `JT`/`JF` keep the one-label form ("L2"). Its unreachable-code removal
  no longer deletes the compiler's `;@scope }`, `;@var`, `;@home`, `;@loop`, `;@fn` and `;@cold` lines in the range
  (`--check-vars` reported an unclosed scope). Test `testing/peephole-jumps-labels`.
* Liveness: the tables of a session are reused by the next pass when the program is unchanged (an edit counter,
  guarded by a fingerprint of the program), and the registers outside the compiler's ABI are free at the `RET` of a
  function that is entered from an unknown place when a compiler vouches for the convention (`-L lua`, or a
  `;@hints` header) and every unknown way in is a `__function_` entry. In v32lua output every function is reached
  through `__builtin_exec`, so before this no register was ever free for the promote passes. A `;@hints` header on
  hand-written code that does not follow the convention makes the optimizer wrong. Test `testing/liveness-trust`.
* `dce` keeps a function that is reached by a jump to an inner label (a shared epilogue) or only fallen into from the
  function above it. Test `testing/dce-reach`.
* `MOVS`, `SETS` and `CMPS` read and write `CR`/`SR`/`DR` (`R11`-`R13`), and `CR`/`SR`/`DR` are those registers:
  `peephole-movs` no longer deletes the repeated `MOV R12, 300` after a `MOVS`, `peephole-dead-stores` keeps the
  `MOV R12, 7` before a `SETS`, and constant folding forgets `R11`-`R13` at a string instruction. Test
  `testing/string-ops`.
* `;@v` on an instruction without a memory operand is reported once at parse time (the hint marks loads and stores
  only) and no longer produces a false "a volatile access was optimized away" report. Test `testing/hints`.
* New pass `lua-loop-var` (`-O2`, `-L lua`, `-flua-loop-var`): with `var=` on the `;@loop kind=for` line (written by
  v32lua) the reads of the loop variable's word read the counter instead and the per-iteration copy is deleted
  ("L3"). Refused unless the header shape, the step, every use of the word, the ways into the loop and the ways out all
  check ([doc/hints.md](doc/hints.md)). Test `testing/lua-loop-var`.
* `promote-loops` keeps a register across the hot `CALL`s of a loop when every callee has a `;@fn F clobbers=` list
  ("L4"; v32lua writes them); `-fno-promote-loops-calls` turns the extension off (on wherever `promote-loops` is).
  Calls through `__builtin_exec`, through a register, or to a routine without a list still end the loop.
  Test `testing/promote-loops-calls`.
* Measured on 40 random Lua programs at `-O2`: 33,247,006 cycles with the original optimizer, 32,668,581 with the
  float immediates, the jump over labels and the compiler-ABI rule, 32,473,596 with `lua-loop-var` as well and
  32,312,320 with `promote-loops` across calls (patched v32lua).
* Not done: shrinking an `ISUB SP,N` by part; removing the counter that a strength-reduced pointer makes redundant;
  a pointer register across a `CALL`. See `ISSUES`.

* Dead variables: a `;@var loc=Rn` whose register is never written in the final region of the function becomes
  `optimized-out` (so v32sim shows `<optimized out>` instead of a stale register). New test `testing/vars/dead`.

## 20261105-dev

* Variable locations after register promotion (V32DBG): `;@var loc=BP+n` is rewritten to the register in
  the range it is promoted for (leaf, register and loop promotion), and the move is recorded with the new
  `;@home FROM TO` marker (understood by `v32as` 20261105-dev).
* Inlining no longer copies the callee's `;@var` / `;@scope` lines into the caller.
* `--check-vars`: verify the records afterwards (exit status 3).
* `testing/vars/` with `run.sh`; `testing/srcmarks/run.sh` skips it.
* Not done: marking variables with only dead stores `optimized-out`.
* `make version VERSION=20261105-dev` stamped; `install` and `sysinstall` unchanged (both present).
