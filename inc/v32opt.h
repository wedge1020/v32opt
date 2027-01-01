#ifndef __V32OPT_H
#define __V32OPT_H

// ===========================================================================
// v32opt -- a modular, multi-pass assembly optimizer for the Vircon32
//           fantasy console.  https://github.com/wedge1020/v32opt
// ===========================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>    // strcasecmp/strncasecmp (POSIX; also in MinGW)
#include <stdbool.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <getopt.h>

// ---------------------------------------------------------------------------
// Project metadata
// ---------------------------------------------------------------------------
// VERSION follows the sibling projects' (v32lua, v32c++) YYYYMMDD +
// "-status" scheme, typically "-dev" or "-release".
//
// This #define is the SINGLE SOURCE of the version. `v32opt --version`
// reads it directly; the CMake build reads it at configure time (for its
// package metadata); the man page's .TH header is stamped from it by
// `make version` in the base Makefile, which parses the line below with
// sed -- so keep it on one line, in this exact `#define VERSION "YYYYMMDD-dev"`
// shape. To release: edit the string and run `make version`, or run
// `make version VERSION=YYYYMMDD-release` to have make edit it for you.
// ---------------------------------------------------------------------------
#define  VERSION                      "20270101-release"
#define  AUTHOR                       "Matthew Haas"
#define  URL                          "https://github.com/wedge1020/v32opt"

#define  MAX_OPTIMIZATION_ALGORITHMS  35

// ---------------------------------------------------------------------------
// Optimization pass registry -- indices into opt_type_names[] and the
// per-pass tallies in main.c. NOTE: this OptType (pass id) is distinct
// from asm.h's OpType (instruction opcode).
// ---------------------------------------------------------------------------
typedef enum
{
    OPT_PEEPHOLE_ALGEBRA,
    OPT_PEEPHOLE_COMPILER_MYOPIA,
    OPT_PEEPHOLE_DEAD_STORES,
    OPT_PEEPHOLE_FORWARDING,
    OPT_PEEPHOLE_IMMEDIATE_PROP,
    OPT_PEEPHOLE_IMMEDIATES,
    OPT_PEEPHOLE_JMP_CHAIN,
    OPT_PEEPHOLE_JUMPS,
    OPT_PEEPHOLE_LOADS,
    OPT_PEEPHOLE_MOVS,
    OPT_PEEPHOLE_PAIRS,
    OPT_PEEPHOLE_REDUCE,
    OPT_PEEPHOLE_SHIFTS,
    OPT_PEEPHOLE_ZERO_TEST,
    OPT_PEEPHOLE_DEAD_REGS,
    OPT_PEEPHOLE_COPIES,
    OPT_CONSTANT_FOLDING,
    OPT_CSE,
    OPT_DCE,
    OPT_OMIT_FRAME_POINTERS,
    OPT_INLINE,
    OPT_PROMOTE_LEAF,
    OPT_PROMOTE_LOOPS,
    OPT_PROMOTE_REGS,
    OPT_LOOP_INVERT,
    OPT_LOOP_UNROLL,
    OPT_LOOP_INDEX,
    OPT_LOOP_UNROLL_PARTIAL,
    OPT_PEEPHOLE_LUA_CHECKS,
    OPT_PEEPHOLE_REPEAT_IMM,
    OPT_LOOP_STRENGTH,
    OPT_LUA_LOOP_VAR,
    OPT_LUA_LOOP_VERSION,
    OPT_PEEPHOLE_ABS,
    OPT_LOOP_HOIST
} OptType;

// ---------------------------------------------------------------------------
// Section headers (project headers live in inc/, peers of src/)
// ---------------------------------------------------------------------------
#include "asm.h"        // instruction/operand model, parser & writer
#include "hints.h"      // compiler hints (';@' comments)
#include "srcmarks.h"   // source locations (';@src' comments, see doc/srcmarks.md)
#include "peephole.h"   // local window passes (src/peephole/)
#include "dataflow.h"   // CFG, constant folding, CSE, DCE
#include "inline.h"     // trivial leaf-function inlining
#include "stack.h"      // frame-pointer elimination
#include "loops.h"      // helpers shared by the loop passes
#include "promote.h"    // experimental stack-slot promotion

// ---------------------------------------------------------------------------
// Language mode -- C (default) or Lua. Lua mode makes the value-tracking
// passes aware of v32lua's NaN-boxed type system (BOXED_* immediates).
// Cross-cutting: set from the command line, consulted by several passes.
// ---------------------------------------------------------------------------
typedef enum {
    LANG_C,      // Default: plain Vircon32 assembly semantics
    LANG_LUA,    // Lua mode: aware of boxed type system
    LANG_MAX
} LangMode;

bool  is_lua_mode          (void);
bool  is_boxed_type_operand(const Operand *);
bool  is_boxed_tagging     (AsmNode *);

// v32lua's layout labels (__v32lua_code_end / __v32lua_rom_end) stay put: layout.c
void  layout_snapshot      (AsmNode *);
int   layout_verify        (AsmNode *);

// ---------------------------------------------------------------------------
// Optimization configuration (set by process_args, read by main.c and
// the individual passes)
// ---------------------------------------------------------------------------
typedef struct {
    bool     verbose;
    bool     testing;
    bool     debug;
    bool     opt_peephole_algebra;
    bool     opt_peephole_compiler_myopia;
    bool     opt_peephole_dead_stores;
    bool     opt_peephole_forwarding;
    bool     opt_peephole_immediate_prop;
    bool     opt_peephole_immediates;
    bool     opt_peephole_jmp_chain;
    bool     opt_peephole_jumps;
    bool     opt_peephole_loads;
    bool     opt_peephole_movs;
    bool     opt_peephole_pairs;
    bool     opt_peephole_reduce;
    bool     opt_peephole_shifts;
    bool     opt_peephole_zero_test;
    bool     opt_peephole_dead_regs;
    bool     opt_peephole_copies;
    bool     opt_constant_folding;
    bool     opt_cse;
    bool     opt_dce;
    bool     opt_omit_frame_pointers;
    bool     opt_inline;
    int      opt_inline_call_limit;
    int      opt_inline_max_body_ins;
    bool     opt_promote_leaf;
    bool     opt_promote_loops;
    bool     opt_clobbers_strict;       // a function's own clobbers= list also binds its own promotions (-fclobbers-strict; always under -L lua)
    char     clobbers_ignore[4096];     // --clobbers-ignore=F,G: these functions' lists are not used (the rerun of clobbers_verify)
    bool     opt_clobbers_hints;        // read ';@fn F clobbers=' (-fno-clobbers-hints: ignore them; also the retry of a run that broke one)
    bool     opt_promote_loops_calls;   // promote-loops: also loops with hot direct CALLs to ';@fn clobbers=' callees (-fno-promote-loops-calls)
    bool     opt_promote_regs;
    bool     opt_loop_invert;
    bool     opt_loop_unroll;
    bool     opt_loop_index;
    bool     opt_loop_unroll_partial;
    bool     opt_loop_strength;         // pointer strength reduction (loop_strength.c)
    bool     opt_loop_hoist;            // loop-invariant code motion (loop_hoist.c)
    bool     opt_peephole_abs;          // abs written as a branch -> IABS (abs.c)
    bool     opt_lua_loop_var;          // -L lua: loop variable read from the counter slot (lua_checks.c)
    bool     opt_lua_loop_version;      // -L lua: a copy of a loop whose table checks are made at its entry (lua_checks.c)
    bool     opt_peephole_lua_checks;   // -L lua: drop type checks the code proves (lua_checks.c)
    bool     opt_int_assume_no_tag_wrap;// -L lua, v32lua --int: integer arithmetic on numbers never leaves
                                        // [math.mininteger, math.maxinteger] (lua_checks.c; -fint-assume-no-tag-wrap)
    bool     opt_peephole_repeat_imm;   // MOV Rd, imm when Rd already holds imm (repeat_imm.c)
    bool     opt_resolve_defines;   // let passes see numeric %define values
    LangMode lang_mode;
    bool     lang_explicit; // -L was given: the ';@hints' header's lang= does not change the mode
    AbiMode  abi;           // calling convention: auto (from hints), stock callee-save, caller-save
    bool     strip_src;     // --strip-src / -g0: drop the ';@src' source markers from the output
    bool     check_src;     // --check-src: verify the markers after optimization (srcmarks.c)
    bool     check_vars;    // --check-vars: verify the ';@var' records after optimization (srcmarks.c)
} OptConfig;

extern OptConfig  config;

// ---------------------------------------------------------------------------
// Pass-name table (defined in tools.c, used for -v/-t reporting and for
// -d debug comments)
// ---------------------------------------------------------------------------
extern const char *opt_type_names[];

// ---------------------------------------------------------------------------
// Trigger cap (--trigger-max=N): a single global choke point gating whether
// any pass may COMMIT a transformation (deleted node, in-place rewrite, or
// spliced load/store). Exists so a miscompile can be bisected: re-run with
// increasing N until the output breaks; the Nth transform applied, in
// program order across all passes, is the culprit.
// ---------------------------------------------------------------------------
extern long  g_trigger_max;
extern long  g_trigger_count;

bool  trigger_allowed    (void);
void  insert_debug_comment (AsmNode *, OptType, const char *);
bool  remove_with_debug  (AsmNode **, AsmNode *nodes[], int, OptType);

// ---------------------------------------------------------------------------
// Command-line processing (args.c)
// ---------------------------------------------------------------------------
void  print_usage  (const char *);
void  process_args (int,         char **,
                    OptConfig *, char  *,
                    size_t,      char  *,
                    size_t,      char  *,
                    size_t,      int   *);

#endif
