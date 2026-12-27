#include "v32opt.h"
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

// Global variables
int   g_inline_call_limit          = -1;
int   g_inline_calls_so_far        = 0;
char  g_inline_exclude_name[1024]  = {0};

// ---------------------------------------------------------------------
// TRIGGER CAP (--trigger-max=N): a single global choke point, shared
// by every optimization pass, that gates whether a given pass is
// allowed to actually COMMIT a transformation it has found (delete a
// node, rewrite an operand in place, or splice in a new node) versus
// leaving the code untouched as if the candidate had never matched.
//
// g_trigger_count is a running total across the ENTIRE run: every
// pass, every fixed-point iteration of the optimizer's do-while loop,
// all sharing the same counter. g_trigger_max (-1 by default) is the
// cap set via --trigger-max=N; once g_trigger_count reaches it, every
// later call to trigger_allowed() returns false and no further
// transformation is applied anywhere, for the rest of the run.
//
// This exists so a miscompile can be bisected: re-run with increasing
// N until the output starts breaking, and the exact Nth transform
// applied (in program order across all passes) is the culprit -- the
// same technique used ad hoc via a getenv() check in an earlier
// session, now promoted to a proper, permanent, documented flag so it
// doesn't have to be reinvented the next time a pass is suspect.
// ---------------------------------------------------------------------
long  g_trigger_max                = -1;
long  g_trigger_count              = 0;

// ---------------------------------------------------------------------
// trigger_allowed(): call this immediately before COMMITTING any single
// transformation (one deleted node, one in-place rewrite, one inserted
// load/store) -- never before merely detecting a candidate. Returns
// true and consumes one slot of the budget if the transform may
// proceed; returns false (budget exhausted) if the caller must leave
// the code exactly as it found it and treat this exactly like "no
// match" -- same as if the pattern simply hadn't fired.
// ---------------------------------------------------------------------
bool trigger_allowed(void)
{
    if (g_trigger_max >= 0 && g_trigger_count >= g_trigger_max) {
        return false;
    }
    g_trigger_count++;
    return true;
}

// -------------------------------------------------------------------
// Optimization Configuration
// -------------------------------------------------------------------
OptConfig config = {
    .verbose                      = false,
    .testing                      = false,
    .debug                        = false,
    .opt_peephole_algebra         = false,
    .opt_peephole_compiler_myopia = false,
    .opt_peephole_dead_stores     = false,
    .opt_peephole_forwarding      = false,
    .opt_peephole_immediate_prop  = false,
    .opt_peephole_immediates      = false,
    .opt_peephole_jmp_chain       = false,
    .opt_peephole_loads           = false,
    .opt_peephole_jumps           = false,
    .opt_peephole_movs            = false,
    .opt_peephole_pairs           = false,
    .opt_peephole_reduce          = false,
    .opt_peephole_shifts          = false,
    .opt_peephole_zero_test       = false,
    .opt_peephole_dead_regs       = false,
    .opt_peephole_copies          = false,
    .opt_constant_folding         = false,
    .opt_cse                      = false,
    .opt_dce                      = false,
    .opt_omit_frame_pointers      = false,
    .opt_inline                   = false,
    .opt_inline_call_limit        = -1,
    .opt_inline_max_body_ins      = 8,
    .opt_resolve_defines          = true,
    .opt_promote_leaf             = false,
    .opt_promote_loops            = false,
    .opt_clobbers_hints           = true,
    .opt_promote_loops_calls      = true,
    .opt_promote_regs             = false,
    .opt_loop_invert              = false,
    .opt_loop_hoist               = false,
    .opt_peephole_abs             = false,
    .opt_loop_unroll              = false,
    .opt_loop_index               = false,
    .opt_loop_unroll_partial      = false,
    .opt_peephole_lua_checks      = false,
    .opt_peephole_repeat_imm      = false,
    .opt_loop_strength            = false,
    .opt_lua_loop_var             = false,
    .opt_lua_loop_version         = false
};

// Helper macro for aligned optimization output
#define PRINT_OPT_LINE(name, count) \
    printf("  - %s:%-*s%d\n", (name), 24 - (int)strlen(name), "", (count))

// -------------------------------------------------------------------
// The same command again, with `opt` added (clobbers_verify). A new process: every pass keeps state of its own,
// so starting over is the only clean way to change how the lists are used.
static int rerun_with(const char *opt, int argc, char **argv) {
    char **av = malloc(sizeof(char *) * (size_t)(argc + 2));
    if (!av) return 1;
    for (int i = 1; i < argc; i++)
        if (strcmp(argv[i], opt) == 0) {            // a run with it already broke a list: a bug in v32opt
            fprintf(stderr, "v32opt: internal error: a ';@fn clobbers=' list was broken even with %s\n", opt);
            free(av);
            return 1;
        }
    for (int i = 0; i < argc; i++) av[i] = argv[i];
    av[argc] = (char *)opt;                         // last: an -O level after it would set it back
    av[argc + 1] = NULL;
#ifdef _WIN32
    intptr_t rc = _spawnv(_P_WAIT, argv[0], (const char *const *)av);
    free(av);
    return rc < 0 ? 1 : (int)rc;
#else
    execv("/proc/self/exe", av);        // Linux; elsewhere (or no /proc) the PATH lookup of argv[0]
    execvp(argv[0], av);
    perror("v32opt: cannot run itself again");
    free(av);
    return 1;
#endif
}

// Main Entry Point
// -------------------------------------------------------------------
int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    // --- Initialize defaults ---
    // Path buffers sized for real-world paths (were 256, which silently
    // truncated a long path and then opened/wrote the WRONG file).
    char     inFile[4096]                        = {0};
    char     outFile[4096]                       = {0};
    char     dotFile[4096]                       = {0};
    int      max_passes                          = 1000;
    // Per-pass hit counts (indexed by OptType; the counts themselves are
    // plain ints -- they were declared OptType, which only worked because
    // an enum is an int underneath).
    int      tally[MAX_OPTIMIZATION_ALGORITHMS]  = { 0 };

    // --- Process command-line arguments ---
    process_args(argc, argv, &config,
                 inFile, sizeof(inFile),
                 outFile, sizeof(outFile),
                 dotFile, sizeof(dotFile), &max_passes);

    // --- Tally up and display enabled optimizations (verbose mode) ---
    if (config.verbose) {
        fprintf(stdout, "--- Configuration: Enabled Optimizations ---\n");
        if (g_trigger_max >= 0) {
            fprintf(stdout, "Trigger cap active: --trigger-max=%ld\n", g_trigger_max);
        }
        int opt_count = 0;

        // Map OptType -> config field for this loop
        bool opt_states[MAX_OPTIMIZATION_ALGORITHMS] = {
            [OPT_PEEPHOLE_PAIRS]           = config.opt_peephole_pairs,
            [OPT_PEEPHOLE_LUA_CHECKS]      = config.opt_peephole_lua_checks,
            [OPT_PEEPHOLE_ALGEBRA]         = config.opt_peephole_algebra,
            [OPT_PEEPHOLE_COMPILER_MYOPIA] = config.opt_peephole_compiler_myopia,
            [OPT_PEEPHOLE_FORWARDING]      = config.opt_peephole_forwarding,
            [OPT_PEEPHOLE_JUMPS]           = config.opt_peephole_jumps,
            [OPT_PEEPHOLE_MOVS]            = config.opt_peephole_movs,
            [OPT_PEEPHOLE_IMMEDIATES]      = config.opt_peephole_immediates,
            [OPT_PEEPHOLE_REDUCE]          = config.opt_peephole_reduce,
            [OPT_PEEPHOLE_SHIFTS]          = config.opt_peephole_shifts,
            [OPT_PEEPHOLE_ZERO_TEST]       = config.opt_peephole_zero_test,
            [OPT_PEEPHOLE_DEAD_REGS]       = config.opt_peephole_dead_regs,
            [OPT_PEEPHOLE_COPIES]          = config.opt_peephole_copies,
            [OPT_PEEPHOLE_DEAD_STORES]     = config.opt_peephole_dead_stores,
            [OPT_PEEPHOLE_LOADS]           = config.opt_peephole_loads,
            [OPT_PEEPHOLE_IMMEDIATE_PROP]  = config.opt_peephole_immediate_prop,
            [OPT_PEEPHOLE_JMP_CHAIN]       = config.opt_peephole_jmp_chain,
            [OPT_CONSTANT_FOLDING]         = config.opt_constant_folding,
            [OPT_CSE]                      = config.opt_cse,
            [OPT_DCE]                      = config.opt_dce,
            [OPT_OMIT_FRAME_POINTERS]      = config.opt_omit_frame_pointers,
            [OPT_INLINE]                   = config.opt_inline,
            [OPT_PROMOTE_REGS]             = config.opt_promote_regs,
            [OPT_PROMOTE_LEAF]             = config.opt_promote_leaf,
            [OPT_PROMOTE_LOOPS]            = config.opt_promote_loops,
            [OPT_LOOP_INVERT]              = config.opt_loop_invert,
            [OPT_LOOP_UNROLL]              = config.opt_loop_unroll,
            [OPT_LOOP_INDEX]               = config.opt_loop_index,
            [OPT_LOOP_UNROLL_PARTIAL]      = config.opt_loop_unroll_partial,
            [OPT_PEEPHOLE_REPEAT_IMM]      = config.opt_peephole_repeat_imm,
            [OPT_LOOP_STRENGTH]            = config.opt_loop_strength,
            [OPT_PEEPHOLE_ABS]             = config.opt_peephole_abs,
            [OPT_LOOP_HOIST]               = config.opt_loop_hoist,
            [OPT_LUA_LOOP_VAR]             = config.opt_lua_loop_var,
            [OPT_LUA_LOOP_VERSION]         = config.opt_lua_loop_version
        };

        // The Lua passes are switched on by the level whatever the mode, but
        // only run in Lua mode (-L lua, or a v32lua hints header, which is
        // read later): list them as such instead of counting them for C.
        for (OptType t = 0; t < MAX_OPTIMIZATION_ALGORITHMS; t++) {
            if (opt_states[t]) {
                bool lua_only = (t == OPT_PEEPHOLE_LUA_CHECKS || t == OPT_LUA_LOOP_VAR || t == OPT_LUA_LOOP_VERSION);
                if (lua_only && config.lang_mode != LANG_LUA) {
                    fprintf(stdout, "  - %s (only for Lua: -L lua)\n", opt_type_names[t]);
                    continue;
                }
                fprintf(stdout, "  - %s\n", opt_type_names[t]);
                opt_count++;
            }
        }
        fprintf(stdout, "    (%d total enabled)\n", opt_count);
    }

    // --- Set Output File ---
    if (strlen(outFile) == 0) {
        safe_str_copy(outFile, inFile, sizeof(outFile));
        char *ext = strrchr(outFile, '.');
        if (ext && strcmp(ext, ".asm") == 0) {
            *ext = '\0';
        }
        size_t remaining = sizeof(outFile) - strlen(outFile) - 1;
        if (remaining > 0) {
            strncat(outFile, "Opt.asm", remaining);
        }
    }

    // --- Parse Input Assembly File ---
    AsmNode *program_ast = parse_vircon32_asm(inFile);
    assign_source_lines(program_ast);
    // Compiler hints (';@' comments): optional facts that lift conservative assumptions
    bool have_hints = hints_parse(program_ast);
    clobbers_snapshot(program_ast);    // what each function with a clobbers= list writes, before the passes (clobbers_verify)
    // v32lua says so in its header (";@hints 1 abi=caller-save lang=lua"): that is -L lua, unless -L was given
    if (have_hints && hints_header_lua() && !config.lang_explicit && config.lang_mode != LANG_LUA) {
        config.lang_mode = LANG_LUA;
        if (config.verbose) printf("Language mode: lua (from the hints header).\n");
    }
    if (config.verbose && have_hints)
        printf("Compiler hints found (calling convention: %s).\n", abi_caller_save() ? "caller-save" : "callee-save");
    if (g_profile_file) {
        if (profile_load(program_ast, g_profile_file) == 0 && config.verbose)
            printf("Profile: %lld instructions executed (hot >= %.2f%%, cold < %.2f%% of them).\n",
                   g_profile_total, g_profile_hot_pct, g_profile_cold_pct);
    }
    // Source markers (';@src'): taken out of the list, carried on the instructions
    bool have_src = srcmarks_attach(program_ast);
    layout_snapshot(program_ast);      // v32lua's __v32lua_code_end .. end of file, compared before writing
    varloc_snapshot(program_ast);      // which slots each function uses, before the passes touch them (varloc_finish, --check-vars)
    if (config.verbose && have_src)
        printf("Source markers found%s.\n", config.strip_src ? " (will be removed: --strip-src)" : "");
    // %define table. Directive nodes are never deleted (remove_node()
    // refuses), so one build stays valid for the whole run.
    defines_build(program_ast);
    // Give every "%define NAME <int>" operand its real value, so the
    // numeric-immediate peepholes and constant folding can see through
    // the symbol (see defines.c). -fno-resolve-defines turns this off.
    if (config.opt_resolve_defines) {
        int resolved = defines_resolve_operands(program_ast);
        if (config.verbose)
            printf("Resolved %d operand(s) to numeric %%define values.\n", resolved);
    }
    // Macro calls (and %rep bodies): code v32opt cannot see into, so the
    // passes treat each as reading and writing every register and memory.
    if (config.verbose) {
        char first[64];
        int calls = count_macro_calls(program_ast, first, sizeof first);
        if (calls > 0)
            printf("%d macro call line(s) treated as unknown code (first: \"%s\"); "
                   "expanding them first (v32as -E -P) lets v32opt optimize around them.\n", calls, first);
    }

    int passes = 0;
    int total_opts = 0;
    int opts_in_pass = 0;

    if (config.verbose) {
        printf("--- Starting Optimization Phase 1: Local Passes ---\n");
    }

    // ===================================================================
    // PHASE 1: Iterative Local & AST Optimizations
    // ===================================================================
    int pass_count = 0;
    do {
        opts_in_pass = 0;
        int opts[MAX_OPTIMIZATION_ALGORITHMS] = {0};
        pass_count++;

        // 1. Interprocedural & Structural
        if (config.opt_inline) {
            opts[OPT_INLINE] = inline_trivial_functions(program_ast);
        }

        // 1b. Lua type checks the code proves (and ;@loop kind=for facts). Before promotion: the facts name frame
        //     slots, which promotion turns into registers.
        if (config.opt_peephole_lua_checks) {
            opts[OPT_PEEPHOLE_LUA_CHECKS] = peephole_lua_checks(program_ast);
        }
        // 1c. Lua loop variable read from the counter slot (';@loop ... var='). Also before promotion: it matches the
        //     slot form of the loop header, which promote-loops rewrites into registers.
        if (config.opt_lua_loop_var) {
            opts[OPT_LUA_LOOP_VAR] = lua_loop_var(program_ast);
        }
        // 1d. Loops whose table checks their entry decides get a copy without them (after lua-loop-var, which
        //     then has had its turn at the original; peephole-lua-checks drops the copy's checks next round).
        if (config.opt_lua_loop_version) {
            opts[OPT_LUA_LOOP_VERSION] = lua_loop_version(program_ast);
        }

        // 2. Memory-to-Register Promotion
        if (config.opt_promote_regs) {
            opts[OPT_PROMOTE_REGS] = pass_promote_regs(program_ast);
        }
        if (config.opt_promote_leaf) {
            opts[OPT_PROMOTE_LEAF] = pass_promote_stack_slots(program_ast);
        }
        if (config.opt_promote_loops) {
            opts[OPT_PROMOTE_LOOPS] = pass_promote_loop_registers(program_ast);
        }

        // compiler myopia
        if (config.opt_peephole_compiler_myopia) {
            opts[OPT_PEEPHOLE_COMPILER_MYOPIA] = peephole_compiler_myopia(program_ast);
        }
        // 3. Data-Flow Forwarding & Immediate Folding
        if (config.opt_peephole_forwarding) {
            opts[OPT_PEEPHOLE_FORWARDING] = peephole_forwarding(program_ast);
        }
        if (config.opt_peephole_immediates) {
            opts[OPT_PEEPHOLE_IMMEDIATES] = peephole_immediates(program_ast);
        }
        if (config.opt_peephole_reduce) {
            opts[OPT_PEEPHOLE_REDUCE] = peephole_reduce(program_ast);
        }

        // 4. Algebraic & Local Instruction Cleanup
        if (config.opt_peephole_algebra) {
            opts[OPT_PEEPHOLE_ALGEBRA] = peephole_algebra(program_ast);
        }
        if (config.opt_peephole_pairs) {
            opts[OPT_PEEPHOLE_PAIRS] = peephole_pairs(program_ast);
        }
        if (config.opt_peephole_movs) {
            opts[OPT_PEEPHOLE_MOVS] = peephole_movs(program_ast);
        }

        // 5. Additional Peephole Optimizations
        if (config.opt_peephole_dead_stores) {
            opts[OPT_PEEPHOLE_DEAD_STORES] = peephole_dead_stores(program_ast);
        }
        if (config.opt_peephole_loads) {
            opts[OPT_PEEPHOLE_LOADS] = peephole_loads(program_ast);
        }
        if (config.opt_peephole_immediate_prop) {
            opts[OPT_PEEPHOLE_IMMEDIATE_PROP] = peephole_immediate_prop(program_ast);
        }
        if (config.opt_peephole_repeat_imm) {
            opts[OPT_PEEPHOLE_REPEAT_IMM] = peephole_repeat_imm(program_ast);
        }
        if (config.opt_peephole_jmp_chain) {
            opts[OPT_PEEPHOLE_JMP_CHAIN] = peephole_jmp_chain(program_ast);
        }
        if (config.opt_peephole_shifts) {
            opts[OPT_PEEPHOLE_SHIFTS] = peephole_shifts(program_ast);
        }
        if (config.opt_peephole_zero_test) {
            opts[OPT_PEEPHOLE_ZERO_TEST] = peephole_zero_test(program_ast);
        }
        if (config.opt_peephole_copies) {
            opts[OPT_PEEPHOLE_COPIES] = peephole_copies(program_ast);
        }
        if (config.opt_peephole_dead_regs) {
            opts[OPT_PEEPHOLE_DEAD_REGS] = peephole_dead_regs(program_ast);
        }

        if (config.opt_peephole_abs) {
            opts[OPT_PEEPHOLE_ABS] = peephole_abs(program_ast);
        }

        // 6. Control Flow & Dead Code Cleanup
        if (config.opt_peephole_jumps) {
            opts[OPT_PEEPHOLE_JUMPS] = peephole_jumps(program_ast);
        }
        if (config.opt_cse) {
            opts[OPT_CSE] = opt_cse(program_ast);
        }
        if (config.opt_dce) {
            opts[OPT_DCE] = opt_dce(program_ast);
        }
        if (config.opt_omit_frame_pointers) {
            opts[OPT_OMIT_FRAME_POINTERS] = omit_frame_pointers(program_ast);
        }

        // Calculate totals
        for (int index = 0; index < MAX_OPTIMIZATION_ALGORITHMS; index++) {
            opts_in_pass += opts[index];
            tally[index] += opts[index];
        }
        total_opts += opts_in_pass;
        passes++;

        // Verbose output for this pass
        if (config.verbose && opts_in_pass > 0) {
            printf("Pass %d applied %d optimizations:\n", passes, opts_in_pass);
            for (int index = 0; index < MAX_OPTIMIZATION_ALGORITHMS; index++) {
                if (opts[index] > 0) {
                    PRINT_OPT_LINE(opt_type_names[index], opts[index]);
                }
            }
        }
    } while (opts_in_pass > 0 && pass_count < max_passes);

    // ===================================================================
    // PHASE 2: Global Data-Flow & CFG Optimizations
    // ===================================================================
    int global_folds = 0;
    ControlFlowGraph *cfg = NULL;

    if (config.opt_constant_folding) {
        if (config.verbose) {
            printf("--- Starting Optimization Phase 2: Global Data-Flow ---\n");
        }
        cfg = build_cfg(program_ast);
        propagate_constants_cfg(cfg);
        global_folds = fold_constants_cfg(cfg);
        total_opts += global_folds;
        tally[OPT_CONSTANT_FOLDING] += global_folds;

        if (config.verbose && global_folds > 0) {
            printf("  - Global constant folds: %d\n", global_folds);
        }
    }

    // ===================================================================
    // Full unrolling of counted loops with a constant trip count (after constant folding, which
    // turns the loop's init into a plain MOV Ri, <imm>)
    // ===================================================================
    if (config.opt_loop_unroll) {
        int unrolled = peephole_loop_unroll(program_ast);
        total_opts += unrolled;
        tally[OPT_LOOP_UNROLL] += unrolled;
        if (config.verbose && unrolled > 0) {
            printf("  - Loops unrolled: %d\n", unrolled);
        }
    }

    // ===================================================================
    // Index folding: "base + i" addresses become the counter itself
    // ===================================================================
    if (config.opt_loop_index) {
        int folded = peephole_loop_index(program_ast);
        total_opts += folded;
        tally[OPT_LOOP_INDEX] += folded;
        if (config.verbose && folded > 0) {
            printf("  - Loop indexes folded: %d\n", folded);
        }
    }

    // ===================================================================
    // Pointer strength reduction: "base + K*i" addresses become a pointer
    // stepped with the counter (after loop-index, before the passes below)
    // ===================================================================
    if (config.opt_loop_strength) {
        int reduced = peephole_loop_strength(program_ast);
        total_opts += reduced;
        tally[OPT_LOOP_STRENGTH] += reduced;
        if (config.verbose && reduced > 0) {
            printf("  - Loop pointers strength-reduced: %d\n", reduced);
        }
    }

    // ===================================================================
    // Partial unrolling with a remainder loop (unknown trip counts)
    // ===================================================================
    if (config.opt_loop_unroll_partial) {
        int partial = peephole_loop_unroll_partial(program_ast);
        total_opts += partial;
        tally[OPT_LOOP_UNROLL_PARTIAL] += partial;
        if (config.verbose && partial > 0) {
            printf("  - Loops partially unrolled: %d\n", partial);
        }
    }

    // ===================================================================
    // Loop-invariant code motion (after loop-strength, which gets the first
    // pick of free registers, and partial unrolling, whose guard it can
    // shorten; before loop inversion copies the tests)
    // ===================================================================
    if (config.opt_loop_hoist) {
        int hoisted = peephole_loop_hoist(program_ast);
        total_opts += hoisted;
        tally[OPT_LOOP_HOIST] += hoisted;
        if (config.verbose && hoisted > 0) {
            printf("  - Loop-invariant chains hoisted: %d\n", hoisted);
        }
    }

    // ===================================================================
    // Loop inversion (once: after the promote passes, which recognise a
    // loop by its back edge, and before the cleanup that follows)
    // ===================================================================
    if (config.opt_loop_invert) {
        int inverted = peephole_loop_invert(program_ast);
        total_opts += inverted;
        tally[OPT_LOOP_INVERT] += inverted;
        if (config.verbose && inverted > 0) {
            printf("  - Loops inverted: %d\n", inverted);
        }
    }

    // ===================================================================
    // PHASE 3: Lightweight Post-CFG Cleanup
    // ===================================================================
    int cleanup_opts;
    do {
        cleanup_opts = 0;
        int opts[MAX_OPTIMIZATION_ALGORITHMS] = {0};

        // compiler myopia
        if (config.opt_peephole_compiler_myopia) {
            opts[OPT_PEEPHOLE_COMPILER_MYOPIA] = peephole_compiler_myopia(program_ast);
        }
        if (config.opt_peephole_immediates) {
            opts[OPT_PEEPHOLE_IMMEDIATES] = peephole_immediates(program_ast);
        }
        if (config.opt_peephole_reduce) {
            opts[OPT_PEEPHOLE_REDUCE] = peephole_reduce(program_ast);
        }
        if (config.opt_peephole_algebra) {
            opts[OPT_PEEPHOLE_ALGEBRA] = peephole_algebra(program_ast);
        }
        if (config.opt_peephole_pairs) {
            opts[OPT_PEEPHOLE_PAIRS] = peephole_pairs(program_ast);
        }
        if (config.opt_peephole_movs) {
            opts[OPT_PEEPHOLE_MOVS] = peephole_movs(program_ast);
        }
        if (config.opt_peephole_jumps) {
            opts[OPT_PEEPHOLE_JUMPS] = peephole_jumps(program_ast);
        }
        if (config.opt_peephole_dead_stores) {
            opts[OPT_PEEPHOLE_DEAD_STORES] = peephole_dead_stores(program_ast);
        }
        if (config.opt_peephole_loads) {
            opts[OPT_PEEPHOLE_LOADS] = peephole_loads(program_ast);
        }
        if (config.opt_peephole_immediate_prop) {
            opts[OPT_PEEPHOLE_IMMEDIATE_PROP] = peephole_immediate_prop(program_ast);
        }
        if (config.opt_peephole_repeat_imm) {
            opts[OPT_PEEPHOLE_REPEAT_IMM] = peephole_repeat_imm(program_ast);
        }
        if (config.opt_peephole_jmp_chain) {
            opts[OPT_PEEPHOLE_JMP_CHAIN] = peephole_jmp_chain(program_ast);
        }
        if (config.opt_peephole_shifts) {
            opts[OPT_PEEPHOLE_SHIFTS] = peephole_shifts(program_ast);
        }
        if (config.opt_peephole_zero_test) {
            opts[OPT_PEEPHOLE_ZERO_TEST] = peephole_zero_test(program_ast);
        }
        if (config.opt_peephole_copies) {
            opts[OPT_PEEPHOLE_COPIES] = peephole_copies(program_ast);
        }
        if (config.opt_peephole_dead_regs) {
            opts[OPT_PEEPHOLE_DEAD_REGS] = peephole_dead_regs(program_ast);
        }
        if (config.opt_peephole_abs) {
            opts[OPT_PEEPHOLE_ABS] = peephole_abs(program_ast);
        }
        if (config.opt_omit_frame_pointers) {
            opts[OPT_OMIT_FRAME_POINTERS] = omit_frame_pointers(program_ast);
        }

        for (int index = 0; index < MAX_OPTIMIZATION_ALGORITHMS; index++) {
            cleanup_opts += opts[index];
            tally[index] += opts[index];
        }
        total_opts += cleanup_opts;

        if (config.verbose && cleanup_opts > 0) {
            printf("Cleanup Pass applied %d follow-up optimizations:\n", cleanup_opts);
            for (int index = 0; index < MAX_OPTIMIZATION_ALGORITHMS; index++) {
                if (opts[index] > 0) {
                    PRINT_OPT_LINE(opt_type_names[index], opts[index]);
                }
            }
        }
    } while (cleanup_opts > 0);

    // --- Export CFG if requested ---
    if (strlen(dotFile) > 0) {
        // BUG FIX: if constant-folding already built a CFG, it is STALE by
        // now -- the Phase 3 cleanup loop above removed nodes that the
        // blocks' first_ins/last_ins still point at, so exporting it walked
        // freed memory (it only ever "worked" because the allocator hadn't
        // reused those chunks yet). Discard it and build a fresh CFG from
        // the FINAL instruction list.
        if (cfg) {
            free_cfg(cfg);
        }
        cfg = build_cfg(program_ast);
        export_cfg_to_dot(dotFile, cfg);
        if (config.verbose) {
            printf("CFG exported to '%s'.\n", dotFile);
        }
    }

    // A caller that kept a value in a register across a call which may now change it (hints.c, clobbers_verify):
    // do the whole run again without the lists that were broken (--clobbers-ignore), the others still used; after
    // four such rounds, or when a strict run broke one, without any list. Slower code, never a wrong cartridge.
    // Before the statistics: a run that is done again reports nothing of its own (-t, -v's totals), so the
    // counts printed are those of the output that is written.
    if (clobbers_verify(program_ast)) {
        int rounds = 0;
        for (int i = 1; i < argc; i++) if (strncmp(argv[i], "--clobbers-ignore=", 18) == 0) rounds++;
        char opt[4200];
        if (clobbers_strict() || rounds >= 4 || !clobbers_broken()[0])
            snprintf(opt, sizeof(opt), "-fno-clobbers-hints");
        else
            snprintf(opt, sizeof(opt), "--clobbers-ignore=%s", clobbers_broken());
        if (config.verbose)
            printf("v32opt: a ';@fn clobbers=' list a caller relied on was broken; optimizing again with %s\n", opt);
        fflush(stdout);
        return rerun_with(opt, argc, argv);
    }
    // --- Final Statistics ---
    if (config.verbose) {
        printf("\nOptimization complete: %d total optimizations applied.\n", total_opts);
        if (g_trigger_max >= 0) {
            printf("Trigger cap: %ld of %ld transform slot(s) used (--trigger-max=%ld)%s\n",
                   g_trigger_count, g_trigger_max, g_trigger_max,
                   g_trigger_count >= g_trigger_max
                       ? " -- cap reached, later transforms were skipped"
                       : " -- cap not reached, every candidate was applied");
        } else if (g_trigger_count > 0) {
            printf("Trigger count: %ld transform(s) applied (no --trigger-max cap set).\n",
                   g_trigger_count);
        }
    }

    // --- Testing Results ---
    if (config.testing) {
        for (int index = 0; index < MAX_OPTIMIZATION_ALGORITHMS; index++) {
            if (tally[index] > 0) {
                printf("%s:%d\n", opt_type_names[index], tally[index]);
            }
        }
        printf("total:%d\n", total_opts);
    }

    // --- Write Output File ---
    clobbers_rewrite(program_ast);
    hints_verify(program_ast);
    varloc_finish(program_ast);        // before --check-vars, which then sees the final records
    int src_problems = config.check_src ? srcmarks_check(program_ast) : 0;
    int var_problems = config.check_vars ? varloc_check(program_ast) : 0;
    srcmarks_emit(program_ast);
    if (layout_verify(program_ast)) return 4;   // a cart whose boot-time layout check would be wrong: no output
    write_vircon32_asm(outFile, program_ast);

    // --- Cleanup ---
    if (cfg) free_cfg(cfg);
    srcmarks_free();
    defines_free();
    // Free the ENTIRE instruction list, not just the dummy head (the old
    // "free(program_ast)" leaked every parsed node; harmless for output
    // correctness, but a whole-program leak on every run).
    while (program_ast) {
        AsmNode *next = program_ast->next;
        free(program_ast->raw);            // each node owns its text (node_set_raw)
        free(program_ast);
        program_ast = next;
    }
    if (src_problems) {
        fprintf(stderr, "v32opt: --check-src: %d problem(s) with the source markers\n", src_problems);
        return 3;
    }
    if (var_problems) {
        fprintf(stderr, "v32opt: --check-vars: %d problem(s) with the variable records\n", var_problems);
        return 3;
    }
    return 0;
}
