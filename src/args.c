#include "v32opt.h"

// --- Optimization Level Presets ------------------------------------------
static void set_opt_level(OptConfig *cfg, int level) {

    // Disable all by default
    cfg -> opt_peephole_algebra          = false;
    cfg -> opt_peephole_compiler_myopia  = false;
    cfg -> opt_peephole_dead_stores      = false;
    cfg -> opt_peephole_forwarding       = false;
    cfg -> opt_peephole_immediates       = false;
    cfg -> opt_peephole_immediate_prop   = false;
    cfg -> opt_peephole_jmp_chain        = false;
    cfg -> opt_peephole_jumps            = false;
    cfg -> opt_peephole_loads            = false;
    cfg -> opt_peephole_movs             = false;
    cfg -> opt_peephole_pairs            = false;
    cfg -> opt_peephole_reduce           = false;
    cfg -> opt_peephole_shifts           = false;
    cfg -> opt_peephole_zero_test        = false;
    cfg -> opt_peephole_dead_regs        = false;
    cfg -> opt_peephole_copies           = false;
    cfg -> opt_cse                       = false;
    cfg -> opt_constant_folding          = false;
    cfg -> opt_dce                       = false;
    cfg -> opt_omit_frame_pointers       = false;
    cfg -> opt_inline                    = false;

    cfg -> opt_promote_regs              = false;
    cfg -> opt_promote_leaf              = false;
    cfg -> opt_promote_loops             = false;
    cfg -> opt_promote_loops_calls       = true;     // (a part of promote-loops: on wherever it is)
    cfg -> opt_loop_invert               = false;
    cfg -> opt_loop_unroll               = false;
    cfg -> opt_loop_index                = false;
    cfg -> opt_loop_strength             = false;
    cfg -> opt_loop_unroll_partial       = false;
    cfg -> opt_peephole_lua_checks       = false;
    cfg -> opt_lua_loop_var              = false;
    cfg -> opt_lua_loop_version          = false;
    cfg -> opt_peephole_repeat_imm       = false;
    cfg -> opt_peephole_abs              = false;
    cfg -> opt_loop_hoist                = false;

    if (level                           == 0) return; // -O0: all off

    // -O1: peephole optimizations
    cfg -> opt_peephole_algebra          = true;
    cfg -> opt_peephole_compiler_myopia  = true;
    cfg -> opt_peephole_dead_stores      = true;
    cfg -> opt_peephole_forwarding       = true;
    cfg -> opt_peephole_immediates       = true;
    cfg -> opt_peephole_immediate_prop   = true;
    cfg -> opt_peephole_jmp_chain        = true;
    cfg -> opt_peephole_jumps            = true;
    cfg -> opt_peephole_loads            = true;
    cfg -> opt_peephole_movs             = true;
    cfg -> opt_peephole_pairs            = true;
    cfg -> opt_peephole_lua_checks       = true;
    cfg -> opt_peephole_reduce           = true;
    cfg -> opt_peephole_shifts           = true;
    cfg -> opt_peephole_zero_test        = true;
    cfg -> opt_peephole_dead_regs        = true;
    cfg -> opt_peephole_copies           = true;
    cfg -> opt_peephole_abs              = true;

    if (level                           == 1) return;

    // -O2: add CSE, DCE, constant folding, omit-frame-pointers, and the
    // memory-to-register promotion passes (they analyse whole functions and
    // loops, unlike the -O1 peepholes; the copy cleanup at -O1 is what
    // makes them pay).
    cfg -> opt_cse                       = true;
    cfg -> opt_constant_folding          = true;
    cfg -> opt_dce                       = true;
    cfg -> opt_omit_frame_pointers       = true;
    cfg -> opt_promote_regs              = true;
    cfg -> opt_promote_leaf              = true;
    cfg -> opt_promote_loops             = true;
    cfg -> opt_lua_loop_var              = true;    // (-L lua only)

    if (level                           == 2) return;

    // -O3: add inlining and loop inversion (-Os keeps the inlining but
    // not loop inversion: it duplicates each loop's test)
    cfg -> opt_inline                    = true;
    cfg -> opt_loop_invert               = true;
    cfg -> opt_loop_unroll               = true;
    cfg -> opt_loop_index                = true;
    cfg -> opt_loop_strength             = true;
    cfg -> opt_loop_hoist                = true;
    cfg -> opt_loop_unroll_partial       = true;
    cfg -> opt_peephole_repeat_imm       = true;   // cleans up after loop-unroll
    cfg -> opt_lua_loop_version          = true;   // (-L lua only)

    if (level                           == 3) return;
    cfg -> opt_loop_invert               = false;
    cfg -> opt_loop_unroll               = false;
    cfg -> opt_loop_index                = false;
    cfg -> opt_loop_strength             = false;
    cfg -> opt_loop_hoist                = false;
    cfg -> opt_loop_unroll_partial       = false;
    cfg -> opt_peephole_repeat_imm       = false;
    cfg -> opt_lua_loop_version          = false;   // copies loops
    //cfg->opt_inline = false;
    //cfg->opt_peephole_immediate_prop = false;
}

// --- Handle -f<name> / -fno-<name> ----------------------------------------
static bool handle_f_arg(const char *arg, OptConfig *cfg, int *max_passes) {
    if (strncmp(arg, "no-", 3) == 0) {
        // Disable
        const char *name = arg + 3;
        if (strcmp(name, "peephole-pairs") == 0) cfg->opt_peephole_pairs = false;
        else if (strcmp(name, "peephole-lua-checks") == 0) cfg->opt_peephole_lua_checks = false;
        else if (strcmp(name, "lua-loop-var") == 0) cfg->opt_lua_loop_var = false;
        else if (strcmp(name, "lua-loop-version") == 0) cfg->opt_lua_loop_version = false;
        else if (strcmp(name, "int-assume-no-tag-wrap") == 0) cfg->opt_int_assume_no_tag_wrap = false;
        else if (strcmp(name, "peephole-algebra") == 0) cfg->opt_peephole_algebra = false;
        else if (strcmp(name, "peephole-compiler-myopia") == 0) cfg->opt_peephole_compiler_myopia = false;
        else if (strcmp(name, "peephole-forwarding") == 0) cfg->opt_peephole_forwarding = false;
        else if (strcmp(name, "peephole-jumps") == 0) cfg->opt_peephole_jumps = false;
        else if (strcmp(name, "peephole-movs") == 0) cfg->opt_peephole_movs = false;
        else if (strcmp(name, "peephole-immediates") == 0) cfg->opt_peephole_immediates = false;
        else if (strcmp(name, "peephole-reduce") == 0) cfg->opt_peephole_reduce = false;
        else if (strcmp(name, "peephole-shifts") == 0) cfg->opt_peephole_shifts = false;
        else if (strcmp(name, "peephole-dead-stores") == 0) cfg->opt_peephole_dead_stores = false;
        else if (strcmp(name, "peephole-loads") == 0) cfg->opt_peephole_loads = false;
        else if (strcmp(name, "peephole-immediate-prop") == 0) cfg->opt_peephole_immediate_prop = false;
        else if (strcmp(name, "peephole-jmp-chain") == 0) cfg->opt_peephole_jmp_chain = false;
        else if (strcmp(name, "peephole-zero-test") == 0) cfg->opt_peephole_zero_test = false;
        else if (strcmp(name, "peephole-dead-regs") == 0) cfg->opt_peephole_dead_regs = false;
        else if (strcmp(name, "peephole-copies") == 0) cfg->opt_peephole_copies = false;
        else if (strcmp(name, "peephole-repeat-imm") == 0) cfg->opt_peephole_repeat_imm = false;
        else if (strcmp(name, "peephole-abs") == 0) cfg->opt_peephole_abs = false;
        else if (strcmp(name, "loop-hoist") == 0) cfg->opt_loop_hoist = false;
        else if (strcmp(name, "cse") == 0) cfg->opt_cse = false;
        else if (strcmp(name, "dce") == 0) cfg->opt_dce = false;
        else if (strcmp(name, "constant-folding") == 0) cfg->opt_constant_folding = false;
        else if (strcmp(name, "omit-frame-pointers") == 0) cfg->opt_omit_frame_pointers = false;
        else if (strcmp(name, "inline") == 0) cfg->opt_inline = false;
        else if (strcmp(name, "promote-regs") == 0) cfg->opt_promote_regs = false;
        else if (strcmp(name, "promote-leaf") == 0) cfg->opt_promote_leaf = false;
        else if (strcmp(name, "promote-loops") == 0) cfg->opt_promote_loops = false;
        else if (strcmp(name, "promote-loops-calls") == 0) cfg->opt_promote_loops_calls = false;
        else if (strcmp(name, "clobbers-hints") == 0) cfg->opt_clobbers_hints = false;
        else if (strcmp(name, "clobbers-strict") == 0) cfg->opt_clobbers_strict = false;
        else if (strcmp(name, "loop-invert") == 0) cfg->opt_loop_invert = false;
        else if (strcmp(name, "loop-unroll") == 0) cfg->opt_loop_unroll = false;
        else if (strcmp(name, "loop-index") == 0) cfg->opt_loop_index = false;
        else if (strcmp(name, "loop-strength") == 0) cfg->opt_loop_strength = false;
        else if (strcmp(name, "loop-unroll-partial") == 0) cfg->opt_loop_unroll_partial = false;
        else if (strcmp(name, "resolve-defines") == 0) cfg->opt_resolve_defines = false;
        else return false;
        return true;
    }

    // Parameterized options
    // BUG FIX: -finline-max is clamped to 0..MAX_BODY_INS. The value feeds
    // "core_count < config.opt_inline_max_body_ins" in inline.c, whose
    // core_nodes[] arrays are sized MAX_BODY_INS -- an unclamped value
    // (e.g. -finline-max=64) overflowed them straight off the stack.
    if (loop_tuning_arg(arg) || profile_arg(arg)) return true;

    if (strncmp(arg, "inline-max=", 11) == 0) {
        int v = atoi(arg + 11);
        if (v < 0) v = 0;
        if (v > MAX_BODY_INS) v = MAX_BODY_INS;
        cfg->opt_inline_max_body_ins = v;
        return true;
    }
    if (strncmp(arg, "inline-call-limit=", 17) == 0) { cfg->opt_inline_call_limit = atoi(arg + 17); g_inline_call_limit = cfg->opt_inline_call_limit; return true; }
    if (strncmp(arg, "inline-exclude=", 15) == 0) { safe_str_copy(g_inline_exclude_name, arg + 15, sizeof(g_inline_exclude_name)); return true; }
    if (strcmp(arg, "resolve-defines") == 0) { cfg->opt_resolve_defines = true; return true; }
    if (strncmp(arg, "max-passes=", 11) == 0) { *max_passes = atoi(arg + 11); return true; }

    // Enable
    if (strcmp(arg, "peephole-pairs") == 0) cfg->opt_peephole_pairs = true;
    else if (strcmp(arg, "peephole-lua-checks") == 0) cfg->opt_peephole_lua_checks = true;
    else if (strcmp(arg, "lua-loop-var") == 0) cfg->opt_lua_loop_var = true;
    else if (strcmp(arg, "lua-loop-version") == 0) cfg->opt_lua_loop_version = true;
    else if (strcmp(arg, "int-assume-no-tag-wrap") == 0) cfg->opt_int_assume_no_tag_wrap = true;
    else if (strcmp(arg, "peephole-algebra") == 0) cfg->opt_peephole_algebra = true;
    else if (strcmp(arg, "peephole-compiler-myopia") == 0) cfg->opt_peephole_compiler_myopia = true;
    else if (strcmp(arg, "peephole-forwarding") == 0) cfg->opt_peephole_forwarding = true;
    else if (strcmp(arg, "peephole-jumps") == 0) cfg->opt_peephole_jumps = true;
    else if (strcmp(arg, "peephole-movs") == 0) cfg->opt_peephole_movs = true;
    else if (strcmp(arg, "peephole-immediates") == 0) cfg->opt_peephole_immediates = true;
    else if (strcmp(arg, "peephole-reduce") == 0) cfg->opt_peephole_reduce = true;
    else if (strcmp(arg, "peephole-shifts") == 0) cfg->opt_peephole_shifts = true;
    else if (strcmp(arg, "peephole-dead-stores") == 0) cfg->opt_peephole_dead_stores = true;
    else if (strcmp(arg, "peephole-loads") == 0) cfg->opt_peephole_loads = true;
    else if (strcmp(arg, "peephole-immediate-prop") == 0) cfg->opt_peephole_immediate_prop = true;
    else if (strcmp(arg, "peephole-jmp-chain") == 0) cfg->opt_peephole_jmp_chain = true;
    else if (strcmp(arg, "peephole-zero-test") == 0) cfg->opt_peephole_zero_test = true;
    else if (strcmp(arg, "peephole-dead-regs") == 0) cfg->opt_peephole_dead_regs = true;
    else if (strcmp(arg, "peephole-copies") == 0) cfg->opt_peephole_copies = true;
    else if (strcmp(arg, "peephole-repeat-imm") == 0) cfg->opt_peephole_repeat_imm = true;
    else if (strcmp(arg, "peephole-abs") == 0) cfg->opt_peephole_abs = true;
    else if (strcmp(arg, "loop-hoist") == 0) cfg->opt_loop_hoist = true;
    else if (strcmp(arg, "cse") == 0) cfg->opt_cse = true;
    else if (strcmp(arg, "dce") == 0) cfg->opt_dce = true;
    else if (strcmp(arg, "constant-folding") == 0) cfg->opt_constant_folding = true;
    else if (strcmp(arg, "omit-frame-pointers") == 0) cfg->opt_omit_frame_pointers = true;
    else if (strcmp(arg, "inline") == 0) cfg->opt_inline = true;
    else if (strcmp(arg, "promote-regs") == 0) cfg->opt_promote_regs = true;
    else if (strcmp(arg, "promote-leaf") == 0) cfg->opt_promote_leaf = true;
    else if (strcmp(arg, "promote-loops") == 0) cfg->opt_promote_loops = true;
    else if (strcmp(arg, "promote-loops-calls") == 0) cfg->opt_promote_loops_calls = true;
    else if (strcmp(arg, "clobbers-hints") == 0) cfg->opt_clobbers_hints = true;
    else if (strcmp(arg, "clobbers-strict") == 0) cfg->opt_clobbers_strict = true;
    else if (strcmp(arg, "loop-invert") == 0) cfg->opt_loop_invert = true;
    else if (strcmp(arg, "loop-unroll") == 0) cfg->opt_loop_unroll = true;
    else if (strcmp(arg, "loop-index") == 0) cfg->opt_loop_index = true;
    else if (strcmp(arg, "loop-strength") == 0) cfg->opt_loop_strength = true;
    else if (strcmp(arg, "loop-unroll-partial") == 0) cfg->opt_loop_unroll_partial = true;
    else return false;

    return true;
}

static void print_version(const char *prog_name)
{
    fprintf(stdout, "%s %s\n", prog_name, VERSION);
    fprintf(stdout, "Assembly Optimizer targeting Vircon32 (v32opt) by %s\n", AUTHOR);
    fprintf(stdout, "  github: %s\n", URL);
}

void print_usage(const char *prog_name)
{
    fprintf(stdout, "Assembly Optimizer for Vircon32 (%s)\n", prog_name);
    fprintf(stdout, "Usage: %s <input.asm> [-o output.asm] [options]\n\n", prog_name);
    fprintf(stdout, "Options:\n");
    fprintf(stdout, "  -h, --help               Display this information\n");
    fprintf(stdout, "  -V, --version            Display optimizer version\n");
    fprintf(stdout, "  -v, --verbose            Verbose output (show pass statistics)\n");
    fprintf(stdout, "  -d                       In-code debugging (mark the hits)\n");
    fprintf(stdout, "  -t                       Testing mode: just display opt:hits\n");
    fprintf(stdout, "  -L, --langmode <mode>    Language mode: 'c' (default) or 'lua'\n");
    fprintf(stdout, "                           (C, C++ via v32c++, and hand-written assembly\n");
    fprintf(stdout, "                           use 'c'; 'lua' adds NaN-boxed-type awareness\n");
    fprintf(stdout, "                           for v32lua output)\n");
    fprintf(stdout, "      --abi <abi>          Calling convention: 'auto' (default: what the input's\n");
    fprintf(stdout, "                           ';@hints' header says, else 'stock'), 'stock' (callee-save,\n");
    fprintf(stdout, "                           the stock compiler) or 'caller-save' (v32cc, v32lua)\n");
    fprintf(stdout, "  -o <file>                Output assembly file (default: <input>Opt.asm)\n");
    fprintf(stdout, "  -g                       Keep the compiler's ';@src FILE:LINE' source markers, moved along\n");
    fprintf(stdout, "                           with the code they describe (the default when the input has any)\n");
    fprintf(stdout, "  -g0, --strip-src         Remove the source markers from the output\n");
    fprintf(stdout, "      --check-src          Verify the markers afterwards (no instruction without one, none in\n");
    fprintf(stdout, "                           a function it does not belong to); exit status 3 on a problem\n");
    fprintf(stdout, "      --check-vars         Verify the ';@var' records afterwards (a variable still pointing at a\n");
    fprintf(stdout, "                           frame slot the code no longer uses, unbalanced ';@scope'); exit status 3\n");
    fprintf(stdout, "  --dot <cfg.dot>          Export Control Flow Graph to DOT format\n");
    fprintf(stdout, "  --profile <file>         Line profile of the program (scripts/v32prof.py): hot loops\n");
    fprintf(stdout, "                           get more unrolling, cold ones none (-fprofile-hot=PCT, -fprofile-cold=PCT)\n\n");
    fprintf(stdout, "Optimization Levels:\n");
    fprintf(stdout, "  -O0                      Disable all optimizations [default]\n");
    fprintf(stdout, "  -O1                      Local peephole passes\n");
    fprintf(stdout, "  -O2                      -O1 + cse, dce, constant-folding,\n");
    fprintf(stdout, "                           omit-frame-pointers, promote-regs,\n");
    fprintf(stdout, "                           promote-leaf, promote-loops, lua-loop-var (-L lua)\n");
    fprintf(stdout, "  -O3                      -O2 + inline, loop-invert, loop-unroll, loop-index,\n                           loop-strength, loop-hoist, loop-unroll-partial,\n                           peephole-repeat-imm, lua-loop-version (-L lua) (aggressive; could break)\n");
    fprintf(stdout, "  -Os                      -O3 without the loop passes, lua-loop-version and peephole-repeat-imm\n\n");
    fprintf(stdout, "Individual Optimization Toggles:\n");
    fprintf(stdout, "  -f<name>                 Enable specific pass (e.g., -fpeephole-algebra)\n");
    fprintf(stdout, "  -fno-<name>              Disable specific pass (e.g., -fno-inline)\n\n");
    fprintf(stdout, "Available optimization names:\n");
    fprintf(stdout, "  peephole-lua-checks (-L lua), peephole-pairs, peephole-algebra, peephole-forwarding,\n");
    fprintf(stdout, "  peephole-jumps, peephole-movs, peephole-immediates,\n");
    fprintf(stdout, "  peephole-reduce, peephole-shifts, peephole-dead-stores,\n");
    fprintf(stdout, "  peephole-loads, peephole-immediate-prop, peephole-jmp-chain,\n");
    fprintf(stdout, "  inline, cse, dce, constant-folding, promote-regs, promote-leaf,\n");
    fprintf(stdout, "  promote-loops, omit-frame-pointers, peephole-compiler-myopia,\n");
    fprintf(stdout, "  peephole-zero-test, peephole-dead-regs, peephole-copies,\n  peephole-repeat-imm, peephole-abs,\n");
    fprintf(stdout, "  loop-invert, loop-unroll, loop-index, loop-strength,\n  loop-hoist, loop-unroll-partial, lua-loop-var (-L lua), lua-loop-version (-L lua)\n");
    fprintf(stdout, "  promote-loops-calls      (part of promote-loops, on with it) loops whose CALLs keep\n                           a register (';@fn F clobbers='); -fno-promote-loops-calls: CALL-free loops only\n");
    fprintf(stdout, "  int-assume-no-tag-wrap   (off at every -O level; -L lua, v32lua --int output) assume integer arithmetic\n                           on numbers never leaves math.mininteger..math.maxinteger, so its results stay\n                           numbers: peephole-lua-checks may then drop more number checks\n");
    fprintf(stdout, "  clobbers-hints           (on) read ';@fn F clobbers=' lists; -fno-clobbers-hints ignores them\n");
    fprintf(stdout, "  clobbers-strict          (off; on under -L lua) a function's own list also limits the registers its\n                           promotions may use. Off: any register; when that breaks a list a caller relied on,\n                           v32opt reruns itself without the lists that broke (--clobbers-ignore=F,G), after four\n                           rounds (or a strict run that broke one) with -fno-clobbers-hints\n\n");
    fprintf(stdout, "Loop tuning (-f<name>=N):\n");
    fprintf(stdout, "  loop-unroll-max-trips=N          Most iterations unrolled completely (16)\n");
    fprintf(stdout, "  loop-unroll-max-size=N           Most instructions in a fully unrolled loop (96)\n");
    fprintf(stdout, "  loop-unroll-partial-factor=N     Copies per round, 2..8 (0 = 4, or 2 for big bodies)\n");
    fprintf(stdout, "  loop-unroll-partial-max-body=N   Biggest loop body partially unrolled (24)\n");
    fprintf(stdout, "  loop-unroll-partial-big-body=N   Bodies above this get factor 2 when automatic (12)\n");
    fprintf(stdout, "  loop-unroll-partial-min-body=N   Smallest loop body partially unrolled (1)\n");
    fprintf(stdout, "  loop-invert-max-test=N           Longest loop test duplicated (8)\n\n");
    fprintf(stdout, "Diagnostic Flags:\n");
    fprintf(stdout, "  -finline-max=N           Cap inlinable function body size, in body\n");
    fprintf(stdout, "                           instructions (clamped to 0..%d; default 8)\n", MAX_BODY_INS);
    fprintf(stdout, "  -finline-call-limit=N    Cap the number of inlined CALL sites to N\n");
    fprintf(stdout, "                           (evaluated in file order; -1 = no limit)\n");
    fprintf(stdout, "  -finline-exclude=NAMES   Comma-separated function labels never inlined\n");
    fprintf(stdout, "  -fmax-passes=N           Cap the iterative optimization passes to N\n");
    fprintf(stdout, "                           (default 1000)\n");
    fprintf(stdout, "  -fno-resolve-defines     Treat %%define symbols as opaque (default: operands\n");
    fprintf(stdout, "                           naming an integer %%define are seen by their value)\n");
    fprintf(stdout, "  --trigger-max=N          Global cap: allow at most N total transformations\n");
    fprintf(stdout, "                           to commit across EVERY enabled pass and EVERY\n");
    fprintf(stdout, "                           fixed-point iteration, combined. Once N is reached,\n");
    fprintf(stdout, "                           every later candidate is left untouched, as if it\n");
    fprintf(stdout, "                           had never matched. Omit (or pass a negative N) for\n");
    fprintf(stdout, "                           the default, unlimited behavior.\n");
    fprintf(stdout, "                           Meant for bisecting a miscompile: re-run with\n");
    fprintf(stdout, "                           increasing N until the output breaks -- the Nth\n");
    fprintf(stdout, "                           transform applied (counted in the order they are\n");
    fprintf(stdout, "                           made: pass after pass, round after round) is the\n");
    fprintf(stdout, "                           one to inspect. Combine with -d to\n");
    fprintf(stdout, "                           see exactly which transform that was.\n\n");
    fprintf(stdout, "NOTE: promote-regs, promote-leaf and promote-loops keep stack locals in\n");
    fprintf(stdout, "registers; they are part of -O2 and up (-fno-promote-... to leave one out).\n\n");
}

// --- Main Argument Processor ----------------------------------------------
void process_args(int argc, char **argv, OptConfig *cfg,
                 char *in_file, size_t in_size,
                 char *out_file, size_t out_size,
                 char *dot_file, size_t dot_size,
                 int *max_passes)
{
    optind          = 1; // Reset getopt state
    opterr          = 0; // Suppress default errors

    cfg->lang_mode  = LANG_C;  // Default to C mode
    cfg->abi        = ABI_AUTO; // calling convention: from the input's ';@hints' header, else stock

    // Long options
    static struct option long_opts[] = {
        {"dot",          required_argument, NULL, 'D'},
        {"verbose",      no_argument,       NULL, 'v'},
        {"langmode",     required_argument, NULL, 'L'},
        {"abi",          required_argument, NULL, 'A'},
        {"version",      no_argument,       NULL, 'V'},
        {"help",         no_argument,       NULL, 'h'},
        {"trigger-max",  required_argument, NULL, 'T'},
        {"profile",      required_argument, NULL, 'P'},
        {"strip-src",    no_argument,       NULL, 'S'},
        {"check-src",    no_argument,       NULL, 'C'},
        {"check-vars",   no_argument,       NULL, 1003},
        {"clobbers-ignore", required_argument, NULL, 1004},
        {NULL, 0, NULL, 0}
    };

    int opt;
    // The ':' (after the leading '-') -- getopt reports a missing option argument as ':' and an
    // unknown option as '?', without printing anything itself (opterr = 0
    // above); both are reported below.
    //
    // The input file may appear anywhere among the options. The leading
    // '-' in the option string makes getopt_long hand back each non-option
    // argument, in order, as opt == 1 (optarg = the argument) -- supported
    // by glibc, musl, the BSDs/macOS, and MinGW -- so "v32opt game.asm -O2"
    // and "v32opt -O2 game.asm" behave identically without relying on
    // argv permutation (which POSIXLY_CORRECT turns off). Anything after a
    // literal "--" is collected after the loop.
    const char *input_arg = NULL;   // the input file
    const char *extra_arg = NULL;   // a second positional (an error)
    while ((opt = getopt_long(argc, argv, "-:hVvdtg::o:O:f:L:", long_opts, NULL)) != -1) {
        switch (opt) {
            case 1:
                if      (!input_arg) input_arg = optarg;
                else if (!extra_arg) extra_arg = optarg;
                break;
            case 'h': print_usage(argv[0]); exit(0);
            case 'v': cfg->verbose = true; break;
            case 'd': cfg->debug = true; break;
            case 't': cfg->testing = true; break;
            case 'o': safe_str_copy(out_file, optarg, out_size); break;
            case 'O':
                // exactly one level character: -O2, not -O20 or -Ofast
                if (optarg[0] != '\0' && optarg[1] != '\0') {
                    fprintf (stderr, "ERROR: unrecognized optimization level '%s'\n", optarg);
                    exit (1);
                }
                switch (optarg[0])
                {
                    case '0':
                        set_opt_level (cfg, 0);
                        break;

                    case '1':
                        set_opt_level (cfg, 1);
                        break;

                    case '2':
                        set_opt_level (cfg, 2);
                        break;

                    case '3':
                        set_opt_level (cfg, 3);
                        break;

                    case 's':
                        set_opt_level (cfg, 4);
                        break;

                    default:
                        fprintf (stderr, "ERROR: unrecognized optimization level '%s'\n", optarg);
                        exit (1);
                        break;
                }
                break;

            case 'D': safe_str_copy(dot_file, optarg, dot_size); break;

            case 'g':
                // -g keeps the ';@src' markers (the default when the input has any); -g0 drops them
                cfg->strip_src = (optarg && strcmp(optarg, "0") == 0);
                break;
            case 'S': cfg->strip_src = true; break;
            case 'C': cfg->check_src = true; break;
            case 1003: cfg->check_vars = true; break;
            case 1004: {                // --clobbers-ignore=F,G (several add up)
                size_t L = strlen(cfg->clobbers_ignore);
                snprintf(cfg->clobbers_ignore + L, sizeof(cfg->clobbers_ignore) - L, ",%s,", optarg);
                break;
            }

            case 'P':
                g_profile_file = optarg;
                break;
            case 'T': {
                char *endptr = NULL;
                long val = strtol(optarg, &endptr, 10);
                if (endptr == optarg || *endptr != '\0') {
                    fprintf(stderr, "ERROR: --trigger-max requires an integer, got '%s'\n", optarg);
                    exit(1);
                }
                // Negative means "unlimited" (same as omitting the flag,
                // since g_trigger_max already defaults to -1) -- accepted
                // rather than rejected so scripts that compute N don't need
                // a special case for "no cap this run".
                g_trigger_max = val;
                break;
            }
            case 'V': print_version(argv[0]); exit(0);
            case 'f':
                if (!handle_f_arg(optarg, cfg, max_passes)) {
                    fprintf(stderr, "ERROR: unrecognized optimization '%s'\n", optarg);
                    exit(1);
                }
                break;

            case 'A':
                if      (str_case_eq(optarg, "auto"))        cfg->abi = ABI_AUTO;
                else if (str_case_eq(optarg, "stock") ||
                         str_case_eq(optarg, "callee-save")) cfg->abi = ABI_CALLEE_SAVE;
                else if (str_case_eq(optarg, "caller-save")) cfg->abi = ABI_CALLER_SAVE;
                else {
                    fprintf(stderr, "ERROR: Unknown ABI '%s'. Use 'auto', 'stock' (callee-save) or 'caller-save'.\n", optarg);
                    exit(1);
                }
                break;

            case 'L':
                cfg->lang_explicit = true;
                if (str_case_eq(optarg, "c")) {
                    cfg->lang_mode = LANG_C;
                } else if (str_case_eq(optarg, "lua")) {
                    cfg->lang_mode = LANG_LUA;
                } else {
                    fprintf(stderr, "ERROR: Unknown language mode '%s'. Use 'c' or 'lua'.\n", optarg);
                    exit(1);
                }
                break;

            case ':':
                // name the option as typed: a long one by its own text
                // (optopt holds its internal code letter, e.g. 'D' for --dot)
                if (strncmp(argv[optind - 1], "--", 2) == 0)
                    fprintf(stderr, "ERROR: option '%s' requires an argument\n", argv[optind - 1]);
                else
                    fprintf(stderr, "ERROR: option '-%c' requires an argument\n", optopt);
                fprintf(stderr, "Try '%s --help' for more information.\n", argv[0]);
                exit(1);
            case '?':
                // optopt is 0 for an unknown long option
                if (optopt) fprintf(stderr, "ERROR: unrecognized option '-%c'\n", optopt);
                else        fprintf(stderr, "ERROR: unrecognized option '%s'\n", argv[optind - 1]);
                fprintf(stderr, "Try '%s --help' for more information.\n", argv[0]);
                exit(1);
            default: fprintf(stderr, "ERROR: unknown option '-%c'\n", opt); exit(1);
        }
    }

    for (; optind < argc; optind++) {     // after "--"
        if      (!input_arg) input_arg = argv[optind];
        else if (!extra_arg) extra_arg = argv[optind];
    }

    // Exactly one input file. A second one (e.g. "v32opt game.asm
    // gameOpt.asm") used to be silently ignored; the output name goes
    // with -o.
    if (extra_arg) {
        fprintf(stderr, "ERROR: unexpected extra argument '%s' (only one input file; "
                        "use -o to name the output)\n", extra_arg);
        exit(1);
    }
    if (input_arg) {
        safe_str_copy(in_file, input_arg, in_size);
    } else {
        fprintf(stderr, "ERROR: No input assembly file specified.\n");
        exit(1);
    }
}
