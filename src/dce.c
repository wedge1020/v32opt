#include "v32opt.h"

// ---------------------------------------------------------------
// Helper: does this trimmed label LINE (including its trailing colon,
// e.g. "__function_foo:", "__start:", "__literal_string_3:",
// "__global_scope_initialization:") mark a genuine top-level function
// or data boundary -- as opposed to an internal control-flow label
// (__if_N_start:, __for_N_start:, __start:, a function's own _return:,
// etc.) that belongs to whatever code textually surrounds it?
//
// BUG FIX: this used to special-case "__global_scope_initialization:"
// out of the boundary set, on the theory that "it's real code, not a
// boundary to stop at." That's backwards -- it *is* a boundary (the
// start of its own function), and excluding it from this check meant
// that whichever function happened to be textually defined just before
// it in the .asm (position varies per program) would never stop its own
// "find my end" scan there, silently swallowing the entire
// __global_scope_initialization body into that unrelated function.
// Concretely, in nostalgick.asm this merged __global_scope_initialization
// into __function_game_loop's range, and since __function_game_loop was
// itself never proven reachable (see the boot-vector fix below), that
// merge dragged global-scope init down with it into the sweep too.
// __global_scope_initialization is still correctly recognized and
// registered as ITS OWN function -- see the is_global_scope_init check
// below -- it just also needs to behave like every other boundary label
// when some OTHER function's body is being measured.
// ---------------------------------------------------------------
// ---------------------------------------------------------------
// Is this "__global_..." label one of the compiler's internal
// control-flow helper labels (short-circuit and/or, truthy-check,
// division guards, if/for scaffolding) rather than a real boundary?
//
// Inside a function, these helpers are named "__<FunctionName>_<suffix>"
// (e.g. "__Game_update_short_and:", "__Game_update_truthy_fail:") and are
// already correctly excluded since they don't start with "__function_",
// "__literal_", or "__global_" at all. But the SAME kind of helper,
// generated for an expression written directly at top level (outside any
// function -- i.e. as part of what becomes __global_scope_initialization),
// has no enclosing function name to borrow, so the compiler substitutes
// "global" instead: "__global_short_and_0:", "__global_truthy_fail_2:",
// etc. These are internal jump targets INSIDE __global_scope_initialization
// -- not a separate function or data label -- exactly analogous to
// __if_N_start being internal to whatever function contains it.
//
// BUG FIX: is_function_boundary_label() used to treat every "__global_"
// prefixed label as a boundary, no exceptions. That meant
// __global_scope_initialization's own "find my end" scan stopped at the
// FIRST such helper label it hit (which happens early, since these
// helpers are generated inline as part of ordinary global-scope
// expression evaluation) -- silently truncating its registered range to
// a small fraction of its real body. Everything after that point,
// including every "MOV Rn, __function_X / OR Rn, BOXED_FUNCTION / CALL
// __builtin_table_set" sequence that registers a Lua-mode callback table,
// fell outside ANY registered function -- invisible to DCE's reachability
// walk. Confirmed on nostalgick.asm: this swept away 60 of 69 functions
// (Background_*, Enemies_*, Camera_*, Player_*, ...) that are very much
// called, via those table-based registrations, from __global_scope_initialization.
// ---------------------------------------------------------------
// ---------------------------------------------------------------
// Branch-target backstop for the "__global_" helper allowlist.
//
// BUG FIX (round 2): the Lua compiler added a new top-level helper
// family, "__global_num_N:" (the skip-over target of the numeric-string
// coercion guard: "JF R0, __global_num_N / CALL __arith_coerce"). It
// wasn't in the suffix allowlist, so it was treated as a boundary and
// __global_scope_initialization's range stopped at the FIRST arithmetic
// on a possibly-string operand. Everything after that -- including the
// "JMP __<method>_skip" jumps that lead to every later method's
// registration -- belonged to no registered segment, was never scanned,
// and DCE swept 77 of 79 functions (69638 -> 4423 lines).
//
// The allowlist is inherently one compiler change behind, so it now has
// a structural backstop: a "__global_" label that some JMP/JT/JF in the
// program branches to is an intra-function jump target, i.e. internal.
// Real boundaries never qualify: __global_scope_initialization is only
// ever CALLed, and a data label is never a branch target. Labels that
// are also CALL targets are excluded, to stay conservative.
// ---------------------------------------------------------------
static char **g_branch_targets      = NULL; // sorted "__global_*" JMP/JT/JF targets
static int    g_branch_target_count = 0;
static char **g_call_targets        = NULL; // sorted "__global_*" CALL targets
static int    g_call_target_count   = 0;

static int cmp_strp(const void *a, const void *b) {
    return strcmp(*(char * const *)a, *(char * const *)b);
}

static bool in_sorted_set(char **set, int count, const char *name) {
    if (!set || count == 0) return false;
    return bsearch(&name, set, (size_t)count, sizeof(char *), cmp_strp) != NULL;
}

// lbl includes its trailing colon
static bool is_global_branch_target(const char *lbl) {
    char name[256];
    safe_str_copy(name, lbl, sizeof(name));
    char *colon = strchr(name, ':');
    if (colon) *colon = '\0';
    return in_sorted_set(g_branch_targets, g_branch_target_count, name) &&
           !in_sorted_set(g_call_targets,  g_call_target_count,   name);
}

static void add_global_target(char ***set, int *count, int cap, const char *op) {
    if (!*set || *count >= cap) return;
    char buf[128];
    safe_str_copy(buf, op, sizeof(buf));
    char *t = trim(buf);
    if (strncmp(t, "__global_", 9) != 0) return;
    (*set)[(*count)++] = strdup(t);
}

static void collect_global_targets(AsmNode *head) {
    int cap = 0;
    for (AsmNode *n = head; n; n = n->next)
        if (n->type != OP_LABEL) cap++;
    g_branch_target_count = g_call_target_count = 0;
    g_branch_targets = cap ? malloc(sizeof(char *) * (size_t)cap) : NULL;
    g_call_targets   = cap ? malloc(sizeof(char *) * (size_t)cap) : NULL;
    for (AsmNode *n = head; n; n = n->next) {
        if (n->type == OP_LABEL) continue;
        bool is_branch = str_case_eq(n->mnemonic, "JMP") ||
                         str_case_eq(n->mnemonic, "JT")  ||
                         str_case_eq(n->mnemonic, "JF");
        bool is_call   = str_case_eq(n->mnemonic, "CALL");
        if (!is_branch && !is_call) continue;
        char ***set  = is_branch ? &g_branch_targets      : &g_call_targets;
        int   *count = is_branch ? &g_branch_target_count : &g_call_target_count;
        if (n->has_dst) add_global_target(set, count, cap, n->dst_op.raw);
        if (n->has_src) add_global_target(set, count, cap, n->src_op.raw);
    }
    if (g_branch_targets)
        qsort(g_branch_targets, (size_t)g_branch_target_count, sizeof(char *), cmp_strp);
    if (g_call_targets)
        qsort(g_call_targets, (size_t)g_call_target_count, sizeof(char *), cmp_strp);
}

static void free_global_targets(void) {
    for (int i = 0; i < g_branch_target_count; i++) free(g_branch_targets[i]);
    for (int i = 0; i < g_call_target_count;   i++) free(g_call_targets[i]);
    free(g_branch_targets); free(g_call_targets);
    g_branch_targets = g_call_targets = NULL;
    g_branch_target_count = g_call_target_count = 0;
}

static bool is_global_scope_internal_label(const char *lbl) {
    if (strncmp(lbl, "__global_", 9) != 0) return false;
    if (str_case_eq(lbl, "__global_scope_initialization:")) return false;

    static const char *internal_suffixes[] = {
        "short_and", "short_or", "truthy_fail",
        "div_by_zero", "div_done", "div_neg_huge",
        "else", "end_if",
        "for_start", "for_end", "for_gen_start", "for_gen_end",
        "not_end", "not_true",
        "num",
        NULL
    };
    const char *rest = lbl + 9; // text after "__global_"
    for (int i = 0; internal_suffixes[i]; i++) {
        size_t slen = strlen(internal_suffixes[i]);
        if (strncmp(rest, internal_suffixes[i], slen) == 0) {
            char c = rest[slen];
            // must end there, or continue with "_<digits>" (a disambiguating
            // counter), not just happen to be a prefix of some longer word
            if (c == ':' || c == '_') return true;
        }
    }
    // Not a known helper family: fall back to the structural test.
    return is_global_branch_target(lbl);
}

// ---------------------------------------------------------------
// Nested function definitions ("skip-around" layout)
//
// Lua-mode emits EVERY function body in place, at the point of its
// definition, wrapped so the enclosing code jumps over it:
//
//       JMP   __Regions_define__m0_skip       <- enclosing scope
//   __function_Regions_define__m0:            <- nested body
//       ...
//   __Regions_define__m0_return:
//       ...
//       RET
//   __Regions_define__m0_skip:                <- enclosing scope RESUMES
//       MOV   R2, __function_Regions_define__m0
//       OR    R2, BOXED_FUNCTION
//       ... CALL __builtin_table_set ...      <- registers the method
//
// BUG FIX: range discovery assumed a function runs from its label to the
// next boundary label, so the nested function's range swallowed the
// "_skip:" continuation -- i.e. the rest of the ENCLOSING scope (for a
// method defined at top level, the rest of __global_scope_initialization,
// including every later method's registration). The only reference to
// the nested function lives in that swallowed continuation, so the
// function could never be proven reachable, and sweeping it also swept
// the continuation, and with it every subsequent registration. On
// nostalgick.asm this removed 77 of 79 functions plus most of global init
// (61788 -> ~1000 lines, dangling references everywhere).
//
// Fix: "__<stem>_skip:" -- where "__function_<stem>:" is a function
// label in this file -- is a boundary, and the code after it is
// registered as its own segment named after the skip label. The
// enclosing scope's "JMP __<stem>_skip" is an ordinary operand
// reference, so the existing worklist scan marks the continuation
// reachable exactly when the enclosing code is reachable. This also
// composes for deeper nesting and for chained skips
// ("__init_skip: JMP __game_loop_skip").
// ---------------------------------------------------------------
static char **g_func_stems      = NULL; // sorted "<stem>" of __function_<stem>:
static int    g_func_stem_count = 0;

static int cmp_stem(const void *a, const void *b) {
    return strcmp(*(char * const *)a, *(char * const *)b);
}

static bool is_nested_skip_label(const char *lbl) {
    if (!g_func_stems || strncmp(lbl, "__", 2) != 0) return false;
    size_t len = strlen(lbl);
    if (len < 2 + 1 + 6 || !str_case_eq(lbl + len - 6, "_skip:")) return false;
    char stem[256];
    size_t stem_len = len - 2 - 6;
    if (stem_len == 0 || stem_len >= sizeof(stem)) return false;
    memcpy(stem, lbl + 2, stem_len);
    stem[stem_len] = '\0';
    const char *key = stem;
    return bsearch(&key, g_func_stems, (size_t)g_func_stem_count,
                   sizeof(char *), cmp_stem) != NULL;
}

static void collect_func_stems(AsmNode *head) {
    int cap = 0;
    for (AsmNode *n = head; n; n = n->next)
        if (n->type == OP_LABEL) cap++;
    g_func_stem_count = 0;
    g_func_stems = cap ? malloc(sizeof(char *) * (size_t)cap) : NULL;
    if (!g_func_stems) return;
    for (AsmNode *n = head; n; n = n->next) {
        if (n->type != OP_LABEL) continue;
        char line_copy[512];
        safe_str_copy(line_copy, n->raw, sizeof(line_copy));
        char *lbl = trim(line_copy);
        size_t len = strlen(lbl);
        if (strncmp(lbl, "__function_", 11) != 0 || len < 13 || lbl[len - 1] != ':') continue;
        if (is_fn_return_label(n)) continue;
        lbl[len - 1] = '\0';
        g_func_stems[g_func_stem_count++] = strdup(lbl + 11);
    }
    qsort(g_func_stems, (size_t)g_func_stem_count, sizeof(char *), cmp_stem);
}

static void free_func_stems(void) {
    for (int i = 0; i < g_func_stem_count; i++) free(g_func_stems[i]);
    free(g_func_stems);
    g_func_stems = NULL;
    g_func_stem_count = 0;
}

static bool is_function_boundary_label(const AsmNode *n, const char *lbl) {
    bool is_return_label = is_fn_return_label(n);
    return (strncmp(lbl, "__function_", 11) == 0 && !is_return_label) ||
           strncmp(lbl, "__literal_", 10) == 0 ||
           (strncmp(lbl, "__global_", 9) == 0 && !is_global_scope_internal_label(lbl)) ||
           is_nested_skip_label(lbl);
}

// ---------------------------------------------------------------
// Does this LABEL node name a data block (its next emitting node is a
// data directive: integer/float/string/pointer/datafile)?
//
// BUG FIX (latent): function ranges ran from a function label to the
// next *named* boundary, so a data table that a compiler/runtime placed
// directly after a function under an ordinary label (e.g. celeste.asm's
// "__pico8_palette:" after the __ipairs_iter runtime code) was swept
// together with that function whenever it was unreachable -- even if
// live code still referenced the table, leaving an undefined label.
// A data label now ends the preceding range; the data itself belongs
// to no function and is never swept. (remove_node() also refuses to
// delete the directives themselves, but the LABEL is an ordinary node.)
// ---------------------------------------------------------------
static bool is_data_label_node(AsmNode *label) {
    if (!label || label->type != OP_LABEL) return false;
    AsmNode *n = label->next;
    while (n && (n->type == OP_LABEL ||
                 (n->type == OP_OTHER && !is_data_directive_node(n))))
        n = n->next;
    return n && is_data_directive_node(n);
}

// -------------------------------------------------------------------
// OPTIMIZATION: Dead Code Elimination
// Removes functions that are never called (unreachable) from the program.
// -------------------------------------------------------------------
// ===================================================================
// DEAD CODE ELIMINATION
//
// Identifies and removes unreachable functions using a reachability analysis:
//   1. Captures the boot vector (unlabeled preamble) as a special entry point
//   2. Discovers function boundaries by finding labels with the compiler's
//      function prefix (__function_) or special entry points
//   3. Seeds the worklist with known entry points (main, _start, ISRs, etc.)
//   4. Propagates reachability through CALL instructions and pointer directives
//   5. Sweeps away any function not marked as reachable
//
// FIXES APPLIED:
//   - Only treats __function_ prefixed labels as real function boundaries
//     (internal labels like __if_N_start, __for_N_start, _return: are NOT functions)
//   - Explicitly handles __global_scope_initialization (called by program-start)
//   - Excludes __literal_string_N and __global_NAME data labels from function set
//   - Properly handles _return labels (internal to functions, not separate entries)
//
// Note: On Vircon32, all instructions are 1 cycle, so this optimization
// only reduces code size, not execution time.
// ===================================================================

// ---------------------------------------------------------------------
// Name-sorted lookup index for FunctionDef.name, used by opt_dce() to
// turn "is this operand text the name of one of our known functions"
// from an O(func_count) linear scan into an O(log func_count) binary
// search. See the "1C. BUILD A NAME-SORTED LOOKUP INDEX" comment in
// opt_dce() for why this matters.
// ---------------------------------------------------------------------
typedef struct {
    const char *name;
    int         idx;
} FuncNameIdx;

static int cmp_func_name_idx(const void *a, const void *b) {
    const FuncNameIdx *fa = (const FuncNameIdx *)a;
    const FuncNameIdx *fb = (const FuncNameIdx *)b;
    return strcmp(fa->name, fb->name);
}

// Returns the funcs[] index whose name matches 'name' (case-insensitive),
// or -1 if none match. 'name_idx' must be sorted with cmp_func_name_idx.
static int find_func_by_name(FuncNameIdx *name_idx, int func_count, const char *name) {
    if (!name_idx || !name || name[0] == '\0') return -1;
    int lo = 0, hi = func_count - 1;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        int cmp = strcmp(name_idx[mid].name, name);
        if (cmp == 0) return name_idx[mid].idx;
        else if (cmp < 0) lo = mid + 1;
        else hi = mid - 1;
    }
    return -1;
}
typedef struct { AsmNode *start; AsmNode *end; } DceSpan;
static int cmp_span(const void *a, const void *b) {
    const DceSpan *x = a, *y = b;
    return (x->start > y->start) - (x->start < y->start);
}

int opt_dce (AsmNode *head)
{
    // --- STEP 1: COLLECT ALL FUNCTION DEFINITIONS ---
    //
    // BUG FIX: funcs[] and worklist[] used to be fixed-size stack arrays
    // capped at MAX_FUNCTIONS (4096). On a real program with more
    // functions than that (a genuine C-mode program was seen with 8784),
    // registration silently stopped at the 4096th function -- no error,
    // no warning -- and every function after that point was invisible to
    // this pass for the rest of the run. That's not just "those specific
    // functions never get DCE'd" (which would be merely a missed
    // optimization) -- it's actively unsound: an invisible function's own
    // CALL instructions are never scanned in step 4 (WORKLIST TRAVERSAL),
    // so if some registered, otherwise-genuinely-reachable function X is
    // only ever called BY one of the invisible functions, that edge is
    // never discovered and X gets swept as "unreachable" even though it's
    // very much still called somewhere in the program. Confirmed exactly
    // this on the 8784-function program: registration hit the 4096 cap,
    // and afterward real, called function definitions (e.g.
    // __function_rupComposeMapByte, called twice) were removed while
    // their CALL sites were left behind -- dangling references into
    // deleted code.
    //
    // Fix: size funcs[] and worklist[] to the program's actual label
    // count (a cheap single pass, and a safe upper bound since every
    // function boundary is a label, though not every label is a
    // function), heap-allocated instead of a fixed stack array. No more
    // arbitrary cap.
    int label_count = 1; // +1 for the synthetic "__boot_vector" entry
    for (AsmNode *n = head; n != NULL; n = n->next) {
        if (n->type == OP_LABEL) label_count++;
    }

    FunctionDef *funcs = malloc(sizeof(FunctionDef) * (size_t)(2 * label_count + 2));
    int func_count = 0;
    int funcs_cap  = 2 * label_count + 2;   // label_count segments at most, plus the runs of code between them
    if (!funcs) return 0; // allocation failure: bail out safely, no changes made

    collect_func_stems(head);     // enables is_nested_skip_label(); freed on every exit
    collect_global_targets(head); // enables is_global_branch_target(); freed on every exit

    AsmNode *curr = head ? head->next : NULL;

    // ----------------------------------------------------------------
    // 1A. Capture Unlabeled Preamble (Boot Vector)
    // ----------------------------------------------------------------
    // The program may start with a sequence of instructions before
    // any label (e.g., CALLs to initialization routines). Treat this
    // as a special "__boot_vector" entry point.
    AsmNode *preamble_start = curr;
    while (preamble_start && preamble_start->type == OP_OTHER &&
          (preamble_start->raw[0] == '\0' || preamble_start->raw[0] == ';')) {
        preamble_start = preamble_start->next;
    }

    if (preamble_start && preamble_start->type != OP_LABEL) {
        AsmNode *preamble_end = preamble_start;

        // BUG FIX: this used to stop at the FIRST label, full stop --
        // but real "entry vector" preambles routinely contain their own
        // internal loop-back label (e.g. nostalgick.asm's
        // "__start:  CALL __function_game_loop / WAIT / JMP __start"),
        // which is not a callable function, just a jump target inside
        // the same entry-vector code. Stopping there cut the CALL to
        // __function_game_loop out of __boot_vector's tracked range
        // entirely -- it was never a member of ANY FunctionDef, so the
        // reachability scan below (step 4) never saw that CALL, so
        // __function_game_loop (and everything only reachable through
        // it -- in practice, nearly the whole program) was wrongly swept
        // as "unreachable." Now we keep extending through any label that
        // ISN'T a genuine function/data boundary, so the whole entry
        // vector -- labels, loop-back jumps, and all -- stays inside
        // __boot_vector where its CALLs are actually scanned.
        while (preamble_end->next) {
            AsmNode *look = preamble_end->next;
            if (look->type == OP_LABEL) {
                char line_copy[8192];
                safe_str_copy(line_copy, look->raw, sizeof(line_copy));
                char *lbl = trim(line_copy);
                if (is_function_boundary_label(look, lbl) || is_data_label_node(look)) break;
            }
            preamble_end = look;
        }

        if (func_count < funcs_cap) {
            safe_str_copy(funcs[func_count].name, "__boot_vector", sizeof(funcs[func_count].name));
            funcs[func_count].start_node = preamble_start;
            funcs[func_count].end_node = preamble_end;
            funcs[func_count].reachable = false;
            func_count++;
        }
    }

    // ----------------------------------------------------------------
    // 1B. Discover Standard Function Boundaries
    // ----------------------------------------------------------------
    while (curr) {
        if (curr->type == OP_LABEL) {
            char line_copy[8192];
            safe_str_copy(line_copy, curr->raw, sizeof(line_copy));
            char *lbl = trim(line_copy);

            // FIX: Only __function_ prefixed labels are real functions.
            // Internal compiler labels (__if_N_start, __for_N_start, etc.)
            // and _return labels are NOT separate functions.
            bool is_return_label = is_fn_return_label(curr);
            bool is_global_scope_init = str_case_eq(lbl, "__global_scope_initialization:");
            // A nested function's "_skip:" continuation is a segment of the
            // enclosing scope, reached via its "JMP __<stem>_skip".
            bool is_skip_continuation = is_nested_skip_label(lbl);
            // A data block (and anything after it up to the next boundary)
            // is registered as its own always-reachable segment: the data
            // is never swept, and any code trailing it is still scanned
            // for references (see is_data_label_node()).
            bool is_data_segment = is_data_label_node(curr);

            // Skip non-function labels (internal control flow, data labels)
            if ((strncmp(lbl, "__function_", 11) != 0 && !is_global_scope_init &&
                 !is_skip_continuation && !is_data_segment) || is_return_label) {
                curr = curr->next;
                continue;
            }

            // Extract function name (remove trailing colon)
            char func_name[128] = {0};
            safe_str_copy(func_name, lbl, sizeof(func_name));
            char *colon = strchr(func_name, ':');
            if (colon) *colon = '\0';
            trim(func_name);

            // Find the end of this function (next function label or data label)
            AsmNode *scan = curr->next;
            AsmNode *end_of_func = curr;

            while (scan) {
                if (scan->type == OP_LABEL) {
                    char next_copy[8192];
                    safe_str_copy(next_copy, scan->raw, sizeof(next_copy));
                    char *next_lbl = trim(next_copy);

                    // FIX: use the shared, corrected boundary predicate --
                    // __global_scope_initialization: now stops this scan
                    // like any other real boundary (see the comment on
                    // is_function_boundary_label() above).
                    if (is_function_boundary_label(scan, next_lbl) || is_data_label_node(scan)) {
                        break;
                    }
                }
                end_of_func = scan;
                scan = scan->next;
            }

            // Register this function
            if (func_count < funcs_cap) {
                safe_str_copy(funcs[func_count].name, func_name, sizeof(funcs[func_count].name));
                funcs[func_count].start_node = curr;
                funcs[func_count].end_node = end_of_func;
                funcs[func_count].reachable = false;
                func_count++;

                curr = scan; // Skip to next function
                continue;
            }
        }
        curr = curr->next;
    }

    if (func_count == 0) { free(funcs); free_func_stems(); free_global_targets(); return 0; }

    // ----------------------------------------------------------------
    // 1B2. CODE OUTSIDE EVERY SEGMENT IS ALWAYS LIVE (AND A ROOT)
    // ----------------------------------------------------------------
    // BUG FIX: only "__function_" routines, data blocks and the unlabelled preamble are segments; any other code
    // -- hand-written "_start:" / "_main:" / "_loop:" labels, or a preamble that begins with a label -- belongs to
    // no segment, so it is never swept (correct) but was never SCANNED either: its CALLs, jumps, "mov R, label"
    // and pointers named nothing reachable, and every "__function_" routine only that code used was deleted
    // ("_start: call _main" ... "_main: call __function_fill": dce:6, and the optimized cart calls code that is
    // gone). Reachability now starts from the program as it is written, not from names: every maximal run of
    // nodes outside the segments that holds a label or an instruction becomes a root segment ("__root_N"),
    // scanned like the others, falling through into the segment that follows it.
    {
        DceSpan *spans = malloc(sizeof(DceSpan) * (size_t)func_count);
        if (!spans) { free(funcs); free_func_stems(); free_global_targets(); return 0; }
        for (int i = 0; i < func_count; i++) { spans[i].start = funcs[i].start_node; spans[i].end = funcs[i].end_node; }
        qsort(spans, (size_t)func_count, sizeof(DceSpan), cmp_span);   // lookup by start pointer
        int nspans = func_count, nroots = 0;
        AsmNode *n = head ? head->next : NULL;
        while (n) {
            DceSpan key = { n, NULL };
            DceSpan *hit = bsearch(&key, spans, (size_t)nspans, sizeof(DceSpan), cmp_span);
            if (hit) { n = hit->end ? hit->end->next : NULL; continue; }   // skip the whole segment
            AsmNode *run_start = n, *run_end = n;
            bool real = false;
            while (n) {
                DceSpan k2 = { n, NULL };
                if (bsearch(&k2, spans, (size_t)nspans, sizeof(DceSpan), cmp_span)) break;
                if (n->type != OP_OTHER || is_data_directive_node(n)) real = true;   // label, instruction, data
                run_end = n;
                n = n->next;
            }
            if (real && func_count < funcs_cap) {
                snprintf(funcs[func_count].name, sizeof(funcs[func_count].name), "__root_%d", nroots++);
                funcs[func_count].start_node = run_start;
                funcs[func_count].end_node = run_end;
                funcs[func_count].reachable = false;
                func_count++;
            }
        }
        free(spans);
    }

    // ----------------------------------------------------------------
    // 1C. BUILD A NAME-SORTED LOOKUP INDEX
    // ----------------------------------------------------------------
    // PERF FIX: steps 3 and 4 below used to do a full O(func_count)
    // linear scan, per operand, per instruction, to test "does this
    // operand's text name one of our known functions". On a real
    // program with thousands of functions and a function body that is
    // itself hundreds of thousands of instructions long (a large
    // sequential data/struct initializer is a completely normal thing
    // for a compiler to emit as one giant branch-free block), that's
    // O(node_count * func_count) -- with node_count and func_count in
    // the hundreds of thousands and thousands respectively, that is
    // billions of string compares for a single function, which in
    // practice never finishes ("hangs after first pass, never writes
    // output"). Sort a small (name, index) index once and binary-search
    // it instead: O(func_count log func_count) to build, O(log
    // func_count) per lookup. This does not change what DCE decides is
    // reachable -- it is the exact same name-equality test, just no
    // longer paying for it func_count times per instruction.
    FuncNameIdx *name_idx = malloc(sizeof(FuncNameIdx) * func_count);
    if (name_idx) {
        for (int i = 0; i < func_count; i++) {
            name_idx[i].name = funcs[i].name;
            name_idx[i].idx  = i;
        }
        qsort(name_idx, func_count, sizeof(FuncNameIdx), cmp_func_name_idx);
    }

    // ----------------------------------------------------------------
    // 2. SEED REACHABILITY WORKLIST
    // ----------------------------------------------------------------
    // Known entry points that are always reachable
    // Same fix as funcs[] above: size to the actual (now known) function
    // count instead of a fixed MAX_FUNCTIONS cap.
    char (*worklist)[128] = malloc(sizeof(char[128]) * (size_t)(func_count + 1));
    int worklist_cap = func_count + 1;
    if (!worklist) { free(funcs); free(name_idx); free_func_stems(); free_global_targets(); return 0; }
    int worklist_size = 0;

    for (int i = 0; i < func_count; i++) {
        if (str_case_eq(funcs[i].name, "__boot_vector") ||
            strncmp(funcs[i].name, "__root_", 7) == 0 ||
            str_case_eq(funcs[i].name, "__function_main") ||
            str_case_eq(funcs[i].name, "main") ||
            str_case_eq(funcs[i].name, "_start") ||
            str_case_eq(funcs[i].name, "start") ||
            str_case_eq(funcs[i].name, "__start") ||
            str_case_eq(funcs[i].name, "__init_globals") ||
            str_case_eq(funcs[i].name, "__function_init") ||
            str_case_eq(funcs[i].name, "__global_scope_initialization") ||
            strstr(funcs[i].name, "global_scope") != NULL ||
            strstr(funcs[i].name, "ISR") != NULL ||
            strstr(funcs[i].name, "interrupt") != NULL ||
            is_data_label_node(funcs[i].start_node))
        {
            funcs[i].reachable = true;
            if (worklist_size < worklist_cap) {
                safe_str_copy(worklist[worklist_size++], funcs[i].name, sizeof(worklist[0]));
            }
        }
    }

    // Fallback: if no known entries found, mark first function as reachable
    if (worklist_size == 0 && func_count > 0) {
        funcs[0].reachable = true;
        safe_str_copy(worklist[worklist_size++], funcs[0].name, sizeof(worklist[0]));
    }

    // ----------------------------------------------------------------
    // 3. SCAN FOR `pointer` DIRECTIVES
    // ----------------------------------------------------------------
    // The compiler emits `pointer func1, func2, ...` directives for
    // function pointers. Any function listed here is reachable.
    for (AsmNode *node = head; node != NULL; node = node->next) {
        if (str_case_eq(node->mnemonic, "pointer")) {
            // A pointer table can be as long as the program has functions
            // in it: scan a copy of the whole line, never a truncated one.
            char *args_copy = strdup(node->raw);
            if (!args_copy) { fprintf(stderr, "v32opt: out of memory\n"); exit(EXIT_FAILURE); }

            char *token = strtok(args_copy, " ,\t\n\r");
            if (token && str_case_eq(token, "pointer")) {
                token = strtok(NULL, " ,\t\n\r");
                while (token != NULL) {
                    int f = find_func_by_name(name_idx, func_count, token);
                    if (f >= 0 && !funcs[f].reachable) {
                        funcs[f].reachable = true;
                        if (worklist_size < worklist_cap) {
                            safe_str_copy(worklist[worklist_size++], funcs[f].name, sizeof(worklist[0]));
                        }
                    }
                    token = strtok(NULL, " ,\t\n\r");
                }
            }
            free(args_copy);
        }
    }

    // ----------------------------------------------------------------
    // 3B. EVERY LABEL OF EVERY SEGMENT
    // ----------------------------------------------------------------
    // BUG FIX: reachability used to follow references to a segment's NAME only (its entry label), so a
    // segment entered any other way was swept while code still went there, leaving an undefined label:
    //   - a jump into another function's inner label (function a ending in "JT R0, __b_tail", a shared
    //     epilogue inside function b, which nothing calls);
    //   - a function that is only fallen into ("__function_a: ... / __function_b: ... RET" with only
    //     "CALL __function_a").
    // Now any operand that names a label of a segment -- entry or inner, by a jump, a CALL or any other
    // instruction -- makes that segment reachable, and so does falling off the end of a reachable
    // segment into the next one.
    int nseglabels = 0;
    for (int i = 0; i < func_count; i++)
        for (AsmNode *n = funcs[i].start_node; n; n = n->next) {
            if (n->type == OP_LABEL) nseglabels++;
            if (n == funcs[i].end_node) break;
        }
    FuncNameIdx *lbl_idx = malloc(sizeof(FuncNameIdx) * (size_t)(nseglabels + 1));
    char (*lbl_names)[128] = malloc(sizeof(char[128]) * (size_t)(nseglabels + 1));
    int nlbl = 0;
    if (lbl_idx && lbl_names) {
        for (int i = 0; i < func_count; i++)
            for (AsmNode *n = funcs[i].start_node; n; n = n->next) {
                if (n->type == OP_LABEL) {
                    get_label_name(n, lbl_names[nlbl], sizeof(lbl_names[0]));
                    lbl_idx[nlbl].name = lbl_names[nlbl];
                    lbl_idx[nlbl].idx  = i;
                    nlbl++;
                }
                if (n == funcs[i].end_node) break;
            }
        qsort(lbl_idx, (size_t)nlbl, sizeof(FuncNameIdx), cmp_func_name_idx);
    } else {
        free(lbl_idx); free(lbl_names); lbl_idx = NULL; lbl_names = NULL;
    }

    // ----------------------------------------------------------------
    // 3C. `global` LINES
    // ----------------------------------------------------------------
    // A `global` name is for another object to call, so it is a root wherever the line stands. A line
    // written next to its function (not at the top of the file) fell inside the segment before it, was
    // never scanned when that one was dead, and the exported function was swept: "global" without a label.
    for (AsmNode *node = head; node != NULL; node = node->next) {
        if (!str_case_eq(node->mnemonic, "global")) continue;
        char *args_copy = strdup(node->raw);
        if (!args_copy) { fprintf(stderr, "v32opt: out of memory\n"); exit(EXIT_FAILURE); }
        char *comment = strchr(args_copy, ';');
        if (comment) *comment = '\0';
        char *token = strtok(args_copy, " ,\t\n\r");
        if (token) token = strtok(NULL, " ,\t\n\r");
        for (; token != NULL; token = strtok(NULL, " ,\t\n\r")) {
            int f = find_func_by_name(name_idx, func_count, token);
            if (f < 0 && lbl_idx) f = find_func_by_name(lbl_idx, nlbl, token);
            if (f >= 0 && !funcs[f].reachable) {
                funcs[f].reachable = true;
                if (worklist_size < worklist_cap) {
                    safe_str_copy(worklist[worklist_size++], funcs[f].name, sizeof(worklist[0]));
                }
            }
        }
        free(args_copy);
    }

    // ----------------------------------------------------------------
    // 4. WORKLIST TRAVERSAL
    // ----------------------------------------------------------------
    // Propagate reachability: if a reachable function calls another,
    // the callee becomes reachable.
    while (worklist_size > 0) {
        char current_label[128];
        safe_str_copy(current_label, worklist[--worklist_size], sizeof(current_label));

        FunctionDef *fn = NULL;
        int fn_idx = find_func_by_name(name_idx, func_count, current_label);
        if (fn_idx >= 0) fn = &funcs[fn_idx];
        if (!fn) continue;

        // Scan the function body for calls to other functions
        for (AsmNode *node = fn->start_node; node != NULL; node = node->next) {
            if (node->type == OP_LABEL || (node->type == OP_OTHER && node->raw[0] == ';')) {
                if (node == fn->end_node) break;
                continue;
            }

            char *op_dst = trim(node->dst_op.raw);
            char *op_src = trim(node->src_op.raw);

            // Check if this instruction references another function.
            // (Was an O(func_count) linear scan per operand per node --
            // see the "1C." comment above for why that's fatal on a
            // large program. Same name-equality test, O(log func_count).)
            int f_dst = (op_dst[0] != '\0') ? find_func_by_name(name_idx, func_count, op_dst) : -1;
            if (f_dst < 0 && op_dst[0] != '\0' && lbl_idx) f_dst = find_func_by_name(lbl_idx, nlbl, op_dst);
            if (f_dst >= 0 && !funcs[f_dst].reachable) {
                funcs[f_dst].reachable = true;
                if (worklist_size < worklist_cap) {
                    safe_str_copy(worklist[worklist_size++], funcs[f_dst].name, sizeof(worklist[0]));
                }
            }
            int f_src = (op_src[0] != '\0') ? find_func_by_name(name_idx, func_count, op_src) : -1;
            if (f_src < 0 && op_src[0] != '\0' && lbl_idx) f_src = find_func_by_name(lbl_idx, nlbl, op_src);
            if (f_src >= 0 && !funcs[f_src].reachable) {
                funcs[f_src].reachable = true;
                if (worklist_size < worklist_cap) {
                    safe_str_copy(worklist[worklist_size++], funcs[f_src].name, sizeof(worklist[0]));
                }
            }

            if (node == fn->end_node) break;
        }

        // Falling off the end: the segment that starts right after this one runs next.
        AsmNode *lastins = NULL;
        for (AsmNode *node = fn->start_node; node; node = node->next) {
            if (node->type != OP_LABEL && !(node->type == OP_OTHER && !is_data_directive_node(node))) lastins = node;
            if (node == fn->end_node) break;
        }
        bool falls = !lastins || !(lastins->type == OP_JMP || lastins->type == OP_RET || lastins->type == OP_HLT ||
                                   is_data_directive_node(lastins));
        if (falls && fn->end_node) {
            AsmNode *nx = fn->end_node->next;
            for (int k = 0; nx && k < func_count; k++) {
                if (funcs[k].start_node != nx) continue;
                if (!funcs[k].reachable) {
                    funcs[k].reachable = true;
                    if (worklist_size < worklist_cap)
                        safe_str_copy(worklist[worklist_size++], funcs[k].name, sizeof(worklist[0]));
                }
                break;
            }
        }
    }
    free(lbl_idx);
    free(lbl_names);

    // ----------------------------------------------------------------
    // 5. SWEEP UNREACHABLE FUNCTIONS
    // ----------------------------------------------------------------
    int eliminated_funcs = 0;
    for (int i = 0; i < func_count; i++) {
        if (!funcs[i].reachable && trigger_allowed()) {
            // Remove all nodes in this function's range
            AsmNode *sweep_curr = funcs[i].start_node;
            AsmNode *sweep_end = funcs[i].end_node;
            // BUG FIX: a function's ';@fn' line stands before its label, so it is at the END of the range
            // of the function before it. The sweep removed the next function's line (keeping that
            // function without its clobbers=/escapes=/lines= hints) and left the removed function's.
            // Keep the trailing ';@fn' lines (and whatever follows them) for the next function, and
            // remove this function's own one before its label.
            for (AsmNode *t = sweep_end; t && t != sweep_curr && t->type == OP_OTHER; t = t->prev) {
                const char *r = t->raw;
                while (*r == ' ' || *r == '\t') r++;
                if (*r && *r != ';') break;
                if (strncmp(r, ";@fn ", 5) == 0) sweep_end = t->prev;
            }
            if (sweep_curr && sweep_curr->type == OP_LABEL) {
                char own[256];
                get_label_name(sweep_curr, own, sizeof(own));
                size_t L = strlen(own);
                for (AsmNode *t = sweep_curr->prev, *pv; t && t->type == OP_OTHER; t = pv) {
                    pv = t->prev;
                    const char *r = t->raw;
                    while (*r == ' ' || *r == '\t') r++;
                    if (*r && *r != ';') break;
                    if (L && strncmp(r, ";@fn ", 5) == 0 && strncmp(r + 5, own, L) == 0 &&
                        (r[5 + L] == 0 || r[5 + L] == ' ' || r[5 + L] == '\t'))
                        remove_node(t);
                }
            }

            while (sweep_curr) {
                AsmNode *next = sweep_curr->next;
                bool is_last = (sweep_curr == sweep_end);
                remove_node(sweep_curr);
                if (is_last) break;
                sweep_curr = next;
            }
            eliminated_funcs++;
        }
    }

    free(name_idx);
    free(worklist);
    free(funcs);
    free_func_stems(); free_global_targets();

    return eliminated_funcs;
}
