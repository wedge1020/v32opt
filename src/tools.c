#include <stdarg.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define v32opt_mkdir1(d)  _mkdir (d)
#else
#include <sys/types.h>
#define v32opt_mkdir1(d)  mkdir ((d), 0777)
#endif
#include "v32opt.h"

// ===================================================================
// OUTPUT FILES
// fopen() for a file the user named (-o, --dot): when the folder it goes in
// does not exist, create it (and its parents) and try again, so that
// "-o obj/game.asm" works in a fresh tree without a mkdir first. Only ENOENT
// triggers this, so a plain file in the way of a folder still fails with the
// usual error (ENOTDIR). Input files never come through here.
// ===================================================================
FILE *v32opt_fopen_out(const char *path, const char *mode) {
    FILE *fp = fopen(path, mode);
    if (fp || errno != ENOENT || !path) return fp;

    size_t n = strlen(path);
    while (n > 0 && path[n - 1] != '/' && path[n - 1] != '\\') n--;
    char *dir = (n > 1) ? malloc(n + 1) : NULL;
    if (!dir) { errno = ENOENT; return NULL; }
    memcpy(dir, path, n);
    dir[n] = '\0';

    // each prefix that ends at a separator, left to right (an existing one fails with EEXIST, which is fine)
    for (size_t i = 1; i < n; i++) {
        if ((dir[i] == '/' || dir[i] == '\\') && dir[i - 1] != ':' && dir[i - 1] != '/' && dir[i - 1] != '\\') {
            dir[i] = '\0';
            (void)v32opt_mkdir1(dir);
            dir[i] = path[i];
        }
    }
    free(dir);
    return fopen(path, mode);
}

// Map OptType enum to human-readable names
const char *opt_type_names[]       = {
    [OPT_PEEPHOLE_ALGEBRA]         = "peephole-algebra",
    [OPT_PEEPHOLE_COMPILER_MYOPIA] = "peephole-compiler-myopia",
    [OPT_PEEPHOLE_DEAD_STORES]     = "peephole-dead-stores",
    [OPT_PEEPHOLE_FORWARDING]      = "peephole-forwarding",
    [OPT_PEEPHOLE_IMMEDIATE_PROP]  = "peephole-immediate-prop",
    [OPT_PEEPHOLE_IMMEDIATES]      = "peephole-immediates",
    [OPT_PEEPHOLE_JMP_CHAIN]       = "peephole-jmp-chain",
    [OPT_PEEPHOLE_JUMPS]           = "peephole-jumps",
    [OPT_PEEPHOLE_LOADS]           = "peephole-loads",
    [OPT_PEEPHOLE_MOVS]            = "peephole-movs",
    [OPT_PEEPHOLE_PAIRS]           = "peephole-pairs",
    [OPT_PEEPHOLE_REDUCE]          = "peephole-reduce",
    [OPT_PEEPHOLE_SHIFTS]          = "peephole-shifts",
    [OPT_PEEPHOLE_ZERO_TEST]       = "peephole-zero-test",
    [OPT_PEEPHOLE_DEAD_REGS]       = "peephole-dead-regs",
    [OPT_PEEPHOLE_COPIES]          = "peephole-copies",
    [OPT_CONSTANT_FOLDING]         = "constant-folding",
    [OPT_CSE]                      = "cse",
    [OPT_DCE]                      = "dce",
    [OPT_OMIT_FRAME_POINTERS]      = "omit-frame-pointers",
    [OPT_INLINE]                   = "inline",
    [OPT_PROMOTE_LEAF]             = "promote-leaf",
    [OPT_PROMOTE_LOOPS]            = "promote-loops",
    [OPT_PROMOTE_REGS]             = "promote-regs",
    [OPT_LOOP_INVERT]              = "loop-invert",
    [OPT_LOOP_UNROLL]              = "loop-unroll",
    [OPT_LOOP_INDEX]               = "loop-index",
    [OPT_LOOP_UNROLL_PARTIAL]      = "loop-unroll-partial",
    [OPT_PEEPHOLE_LUA_CHECKS]      = "peephole-lua-checks",
    [OPT_PEEPHOLE_REPEAT_IMM]      = "peephole-repeat-imm",
    [OPT_LOOP_STRENGTH]            = "loop-strength",
    [OPT_LUA_LOOP_VAR]             = "lua-loop-var",
    [OPT_LUA_LOOP_VERSION]         = "lua-loop-version",
    [OPT_PEEPHOLE_ABS]             = "peephole-abs",
    [OPT_LOOP_HOIST]               = "loop-hoist"
};

bool is_lua_mode(void) {
    extern OptConfig config;
    return config.lang_mode == LANG_LUA;
}

bool is_boxed_type_operand(const Operand *op) {
    if (!op || op->mode != MODE_IMMEDIATE) return false;
    const char *raw = op->raw;
    return (strstr(raw, "BOXED_") != NULL) ||
           (strstr(raw, "0x7F") == raw) ||  // BOXED_FUNCTION
           (strstr(raw, "0xFF") == raw);    // BOXED_NIL, BOXED_TABLE, etc.
}

bool is_boxed_tagging(AsmNode *node) {
    if (!node) return false;
    // Any instruction that manipulates a value's NaN-boxing tag bits via a
    // BOXED_* immediate operand. OR boxes a table/function/string pointer
    // ("OR Rd, BOXED_FUNCTION"); AND strips the tag bits back out
    // (unboxing, e.g. "AND Rd, BOXED_PAYLOAD"); IADD boxes a Lua boolean
    // ("IADD Rd, BOXED_BOOLEAN"). This used to only recognize OR, which let
    // the AND/IADD boxing idioms slip past CSE's and constant-folding's
    // Lua-mode guards elsewhere (see fold_constants_cfg() in cfg.c and
    // is_computable_expression() in cse.c).
    //
    // NOTE: "XOR Rd, 3" (flip BOXED_FALSE<->BOXED_TRUE) is a *deliberate*
    // blind spot here -- it has no BOXED_* operand to key off of, so it
    // can't be recognized by this name-based check. It's safe today only
    // because nothing currently treats XOR as constant-foldable or
    // CSE-computable in a way that would corrupt it; if that ever changes,
    // this function will need a smarter check (e.g. tracking that Rd's
    // value came from a boxed-boolean producer) rather than another string
    // match.
    if (node->type != OP_OR && node->type != OP_AND && node->type != OP_IADD)
        return false;
    return is_boxed_type_operand(&node->src_op);
}

// Helper: remove nodes and insert debug comments
//
// CONTRACT: curr_ptr must point to a private/local bookkeeping variable
// owned by the caller (e.g. &curr, &dummy) -- NEVER to a live linked-list
// struct field (e.g. &scan->prev->next, &curr->next). When config.debug is
// on, the insert_debug_comment() loop above splices new comment nodes into
// the list, which mutates exactly the kind of field a "&node->next"-style
// argument would alias; the unconditional "*curr_ptr = next_after" below
// then blindly overwrites that field, orphaning the just-inserted comments
// from the real list structure and desynchronizing forward/backward
// reachability. Writing into a local variable is always safe, since the
// list's own links are already correctly threaded by insert_debug_comment()
// and remove_node() regardless of what any caller's bookkeeping variable
// holds. If a caller genuinely needs the post-removal position written
// back into a real list field (peephole/jumps.c's dead-code-elimination
// site does -- see its patch), do that explicitly at the call site, AFTER
// this function returns, fixing up BOTH directions of the link -- not by
// passing the field's address in here.
//
// TRIGGER CAP: this is the single shared commit point for every
// deletion-based pass in the project, so it's also where --trigger-max
// is enforced for all of them at once. If the budget is exhausted,
// nothing is removed and false is returned; *curr_ptr is still
// advanced past nodes[0] so callers that loop on the cursor this
// function writes keep making forward progress instead of spinning on
// the same (now permanently skipped) candidate. Callers must only
// count/log the optimization -- e.g. "optimizations++" -- when this
// returns true.
bool remove_with_debug(AsmNode **curr_ptr, AsmNode *nodes[], int count, OptType opt_type)
{
    // A volatile access (compiler hint ';@v') is never deleted: it must happen as often as written.
    for (int i = 0; i < count; i++) {
        if (node_is_volatile(nodes[i])) {
            if (curr_ptr) *curr_ptr = nodes[0]->next;
            return false;
        }
    }
    if (!trigger_allowed()) {
        if (curr_ptr) *curr_ptr = nodes[0]->next;
        return false;
    }

    if (config.debug) {
        for (int i = 0; i < count; i++) {
            if (is_directive_node(nodes[i])) continue; // kept by remove_node()
            insert_debug_comment(nodes[i]->prev, opt_type, nodes[i]->raw);
        }
    }
    AsmNode *last = nodes[count - 1];
    AsmNode *next_after = last->next;
    for (int i = 0; i < count; i++) {
        remove_node(nodes[i]);
    }
    *curr_ptr = next_after;
    return true;
}

// Helper: strip comments from line
void strip_comment_from_line(char *dest, const char *src, size_t dest_size) {
    safe_str_copy(dest, src, dest_size);
    char *semicolon = strchr(dest, ';');
    if (semicolon) *semicolon = '\0';
}

// Helper: normalize whitespace (trim leading/trailing, collapse internal)
void normalize_whitespace(char *dest, const char *src, size_t dest_size) {
    const char *p = src;
    char *q = dest;
    char *end = dest + dest_size - 1;

    // Skip leading whitespace
    while (*p && isspace((unsigned char)*p)) p++;

    // Copy and collapse internal whitespace
    while (*p && q < end) {
        if (isspace((unsigned char)*p)) {
            while (isspace((unsigned char)*p)) p++;
            if (q > dest) *q++ = ' ';  // Single space separator
        } else {
            *q++ = *p++;
        }
    }
    *q = '\0';

    // Remove trailing space
    if (q > dest && *(q-1) == ' ') *(q-1) = '\0';
}

void insert_debug_comment(AsmNode *after, OptType opt_type, const char *original_instr) {
    if (!config.debug || !after) return;   // nowhere to link it: don't leak it

    // Validate opt_type is in bounds
    const char *pass_name = "unknown";
    if (opt_type >= 0 && opt_type < MAX_OPTIMIZATION_ALGORITHMS) {
        pass_name = opt_type_names[opt_type];
    }

    // Ensure pass_name doesn't contain % (defensive)
    char safe_pass_name[128];
    size_t i = 0, j = 0;
    while (pass_name[i] && j < sizeof(safe_pass_name) - 1) {
        if (pass_name[i] == '%') {
            if (j + 1 < sizeof(safe_pass_name)) {
                safe_pass_name[j++] = '%';
                safe_pass_name[j++] = '%';
            }
            i++;
        } else {
            safe_pass_name[j++] = pass_name[i++];
        }
    }
    safe_pass_name[j] = '\0';

    char stripped[8192];
    strip_comment_from_line(stripped, original_instr, sizeof(stripped));

    char normalized[8192];
    normalize_whitespace(normalized, stripped, sizeof(normalized));

    AsmNode *comment = calloc(1, sizeof(AsmNode));
    node_set_raw(comment, "");
    comment->type = OP_OTHER;
    comment->debug_note = true;

    char debug_prefix[128];
    snprintf(debug_prefix, sizeof(debug_prefix), "; [DEBUG %s] ", safe_pass_name);
    node_set_rawf(comment, "%s%s", debug_prefix, normalized);

    if (after) {
        comment->prev = after;
        comment->next = after->next;
        if (after->next) after->next->prev = comment;
        after->next = comment;
    }
}

// -------------------------------------------------------------------
// String Parsing & AST Utilities
// -------------------------------------------------------------------

// ===================================================================
// SAFE STRING COPY
// Safely copies a string to a destination buffer with guaranteed
// null-termination. Uses memcpy to avoid strncpy truncation warnings.
//   - dest: Destination buffer
//   - src: Source string
//   - dest_size: Size of destination buffer (including space for '\0')
// ===================================================================
void safe_str_copy(char *dest, const char *src, size_t dest_size) {
    if (dest != NULL && src != NULL && dest_size > 0) {
        size_t src_len = strlen(src);
        // Calculate how many bytes to copy (leave room for null terminator)
        size_t copy_len = (src_len < dest_size - 1) ? src_len : (dest_size - 1);
        memcpy(dest, src, copy_len);
        dest[copy_len] = '\0';  // Guarantee null-termination
    }
}

// ===================================================================
// STRING TRIMMING
// Removes leading and trailing whitespace from a string.
//   - str: String to trim (modified in-place)
// Returns: Pointer to the first non-whitespace character
// ===================================================================
char *trim(char *str) {
    // Skip leading whitespace
    while (isspace((unsigned char)*str)) str++;
    if (*str == 0) return str;  // Empty string

    // Find end of string and trim trailing whitespace
    char *end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;
    end[1] = '\0';  // Null-terminate after last non-whitespace char

    return str;
}

// ===================================================================
// CASE-INSENSITIVE STRING COMPARISON
// Compares two strings case-insensitively.
//   - s1: First string
//   - s2: Second string
// Returns: true if strings are equal (case-insensitive), false otherwise
// ===================================================================
// (ASCII folding inline: the C locale's toupper() is exactly this, and this runs billions of times on
// a large input -- every modifies_register()/get_reg_index() call goes through it.)
static inline int fold_upper(unsigned char c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }

bool str_case_eq(const char *s1, const char *s2) {
    // Compare character by character (case-insensitive)
    while (*s1 && *s2) {
        if (fold_upper((unsigned char)*s1) != fold_upper((unsigned char)*s2))
            return false;
        s1++; s2++;
    }
    // Both strings must reach end simultaneously
    return *s1 == *s2;
}

// ===================================================================
// REGISTER INDEX LOOKUP
// Returns the numeric index for a register name (e.g., "R3" → 3).
// Handles special aliases: SP/R15 → 15, BP/R14 → 14.
//   - reg_str: Register name (e.g., "R0", "SP", "r15")
// Returns: Register index (0-15) or -1 if invalid
// ===================================================================
// ===================================================================
// NAME COMPARISON for operands, symbols and labels
// Register names are case-insensitive ("r1" is "R1"), but labels, symbols and %define
// names are NOT: a C program may have both `foo` and `Foo`, `_exit` and `_Exit`, and treating
// them as one miscompiles (inlining the wrong body, deleting the wrong function, merging loads
// of two different globals). Case-insensitive only when both names are registers.
// ===================================================================
bool name_eq(const char *a, const char *b) {
    if (get_reg_index(a) >= 0 && get_reg_index(b) >= 0) return str_case_eq(a, b);
    return strcmp(a, b) == 0;
}

int get_reg_index(const char *reg_str) {
    if (!reg_str || reg_str[0] == '\0') return -1;
    // Fast rejection: every register name starts with R, S or B (any case). Same answers, without
    // the four string comparisons below for every label and symbol it is asked about.
    {
        int c0 = fold_upper((unsigned char)reg_str[0]);
        if (c0 != 'R' && c0 != 'S' && c0 != 'B') return -1;
    }

    // Handle special aliases
    if (str_case_eq(reg_str, "SP") || str_case_eq(reg_str, "R15")) return 15;
    if (str_case_eq(reg_str, "BP") || str_case_eq(reg_str, "R14")) return 14;

    // Handle R0-R15 format
    // (digits only: "Rate" or "R_x" are symbols, not R0)
    if (toupper((unsigned char)reg_str[0]) == 'R' && isdigit((unsigned char)reg_str[1])) {
        char *end = NULL;
        long idx = strtol(reg_str + 1, &end, 10);
        if (*end == '\0' && idx >= 0 && idx < 16) return (int)idx;
    }
    return -1;  // Invalid register
}

// ===================================================================
// OPERAND PARSING
// Parses an operand string into an Operand struct.
// Handles three addressing modes:
//   - Register: "R0", "SP", "BP"
//   - Immediate: "42", "-10", "0x20"
//   - Indirect: "[R1]", "[BP+4]", "[BP-8]"
// Also detects floating-point literals (e.g., "0.500000") and flags them
// to prevent incorrect integer parsing.
//   - str: Operand string to parse
// Returns: Parsed Operand struct
// ===================================================================
Operand parse_operand(const char *str) {
    Operand op;
    memset(&op, 0, sizeof(Operand));
    if (!str || strlen(str) == 0) return op;

    // Store raw string for later output
    safe_str_copy(op.raw, str, sizeof(op.raw));

    // --- Indirect Addressing: [reg] or [reg+offset] or [reg-offset] ---
    if (str[0] == '[' && str[strlen(str) - 1] == ']') {
        op.mode = MODE_INDIRECT;
        char inner[128] = {0};
        // Extract content between brackets
        snprintf(inner, sizeof(inner), "%.*s", (int)(strlen(str) - 2), str + 1);

        char *plus_ptr  = strchr(inner, '+');
        char *minus_ptr = strrchr(inner, '-');

        // Handle [reg+offset] format
        if (plus_ptr) {
            *plus_ptr = '\0';
            safe_str_copy(op.reg, trim(inner), sizeof(op.reg));
            op.offset = (int)strtoul(trim(plus_ptr + 1), NULL, 0);
        }
        // Handle [reg-offset] format
        else if (minus_ptr && minus_ptr != inner) {
            *minus_ptr = '\0';
            safe_str_copy(op.reg, trim(inner), sizeof(op.reg));
            op.offset = -(int)strtoul(trim(minus_ptr + 1), NULL, 0);
        }
        // Handle [reg] format (no offset)
        else {
            safe_str_copy(op.reg, trim(inner), sizeof(op.reg));
            op.offset = 0;
        }
    }
    // --- Immediate Value: "42", "-10", "0x20" ---
    else if (isdigit((unsigned char)str[0]) || (str[0] == '-' && isdigit((unsigned char)str[1]))) {
        op.mode = MODE_IMMEDIATE;

        // Detect floating-point literals (e.g., "0.500000")
        // strtoul would incorrectly parse "0.5" as 0, causing silent data
        // corruption in later passes. Flag floats so downstream code
        // treats them as unknown to integer arithmetic.
        op.is_float   = (strchr(str, '.') != NULL);

        // THE FIX (one line): actually parse the float's value.
        // Previously float_value was never assigned here, so it stayed at
        // its memset()-zeroed 0.0f for every float immediate, making
        // operands_equal() treat all float immediates as mutually equal.
        op.float_value = op.is_float ? strtof(str, NULL) : 0.0f;

        op.immediate  = op.is_float ? 0 : (int)strtoul(str, NULL, 0);
    }
    // --- Register: ONLY R0-R15, SP, BP ---
    else if (get_reg_index (str) >= 0)
    {
        op.mode = MODE_REG;
        safe_str_copy(op.reg, str, sizeof(op.reg));
    }
    // --- Labels/Symbols: Everything else (e.g., __literal_string_11455) ---
    else
    {
        op.mode = MODE_IMMEDIATE;  // Treat as address (resolved by assembler)
        op.immediate = 0;
        op.is_float = false;
        // A symbol naming an integer %define carries its real value
        // (empty table while the input is first being parsed; main()
        // resolves those nodes right after defines_build()).
        int dv;
        if (define_int_value(str, &dv)) op.immediate = dv;
    }

    return op;
}

// ===================================================================
// NODE TEXT
// A node's text (raw) is allocated to fit, so a line can be any length: a
// long string literal or pointer table is held whole instead of being
// refused (it used to be a fixed 1023-character array).
//   - node_set_raw:  replace the text with a copy of `text`
//   - node_set_rawf: replace it with printf-style formatted text
// ===================================================================
// Bumped by every change to the instruction list that goes through the shared helpers (a new or
// rewritten line: node_set_raw*, create_node, clone_node; a removed one: remove_node). main.c uses it to
// skip a pass that found nothing on an unchanged program.
unsigned long g_program_edits = 0;

void node_set_raw(AsmNode *node, const char *text) {
    g_program_edits++;
    size_t n = strlen(text);
    char *copy = (char*)malloc(n + 1);
    if (!copy) {
        fprintf(stderr, "v32opt: out of memory\n");
        exit(EXIT_FAILURE);
    }
    memcpy(copy, text, n + 1);
    free(node->raw);
    node->raw = copy;
}

void node_set_rawf(AsmNode *node, const char *fmt, ...) {
    g_program_edits++;
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) n = 0;
    char *copy = (char*)malloc((size_t)n + 1);
    if (!copy) {
        fprintf(stderr, "v32opt: out of memory\n");
        exit(EXIT_FAILURE);
    }
    vsnprintf(copy, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    free(node->raw);
    node->raw = copy;
}

// ===================================================================
// ASM NODE CREATION
// Allocates and initializes a new AsmNode with the given properties.
//   - raw: Raw assembly text (e.g., "    MOV R1, R2")
//   - type: Operation type (OP_MOV, OP_IADD, etc.)
//   - mnem: Mnemonic (e.g., "MOV", "IADD")
//   - dst: Destination operand string
//   - src: Source operand string
// Returns: Newly allocated AsmNode (caller must free)
// ===================================================================
AsmNode* create_node(const char* raw, OpType type, const char* mnem, const char* dst, const char* src) {
    AsmNode *node = (AsmNode*)calloc(1, sizeof(AsmNode));
    node_set_raw(node, raw ? raw : "");
    node->type = type;
    if (mnem) safe_str_copy(node->mnemonic, mnem, sizeof(node->mnemonic));

    // Parse destination operand if provided
    if (dst && strlen(dst) > 0) {
        node->dst_op = parse_operand(dst);
        node->has_dst = true;
    }
    // Parse source operand if provided
    if (src && strlen(src) > 0) {
        node->src_op = parse_operand(src);
        node->has_src = true;
    }
    return node;
}

// ===================================================================
// ASM NODE REMOVAL
// Removes a node from its linked list and frees its memory.
//   - node: Node to remove and free
// ===================================================================
// ===================================================================
// ASSEMBLER DIRECTIVES
//
// A directive is any OP_OTHER node whose text is not blank and not a
// comment: preprocessor lines ("%define", "%include") and data lines
// ("integer", "float", "string", "pointer", "datafile"). They are not
// executed, so control-flow and data-flow reasoning says nothing about
// them -- and deleting one silently breaks the program (undefined
// symbol, shifted data). See remove_node() below.
// ===================================================================
static const char *directive_text(const AsmNode *node) {
    if (!node || node->type != OP_OTHER) return NULL;
    const char *p = node->raw;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0' || *p == ';') return NULL;
    return p;
}

bool is_directive_node(const AsmNode *node) {
    return directive_text(node) != NULL;
}

// Preprocessor-only ("%define", "%include", ...): emits nothing into the
// binary, so it is transparent to instruction adjacency. So are the lines of
// a %macro definition (PPK_MACRO_DEF): text for the preprocessor, not code.
bool is_preprocessor_node(const AsmNode *node) {
    const char *p = directive_text(node);
    return p && (*p == '%' || node->pp_kind == PPK_MACRO_DEF);
}

// Emits words into the binary (integer/float/string/pointer/datafile):
// NOT transparent -- code on either side of it is not adjacent. A macro call
// (PPK_UNKNOWN_CODE) is one of these too: it emits the macro's instructions,
// which v32opt cannot see, so every adjacency pattern declines around it.
bool is_data_directive_node(const AsmNode *node) {
    const char *p = directive_text(node);
    return p && *p != '%' && node->pp_kind != PPK_MACRO_DEF;
}

// ===================================================================
// MACRO CALLS (and other code v32opt cannot see)
//
// A line such as "SYS3 SYS_TEXT, 270, 120, R2" invokes a macro whose body
// is usually in an %include'd file v32opt never reads. It used to parse as a
// data directive, which says nothing about registers or memory: a forward
// scan stepped over it, so peephole-dead-stores deleted "MOV R2, [MSG]" just
// before it (R2 was rewritten later) and peephole-compiler-myopia deleted a
// reload of a word the macro's own CALL had changed. Now such a line counts
// as unknown code: it may read and write every register and every memory
// word and call anything. is_control_flow_boundary() stops every forward
// scan at it, modifies_register() and is_register_read() answer true for
// every register, liveness answers LIVE there, and promote-* treat it as a
// CALL. (A %rep block's body and a line with an unknown mnemonic are
// treated the same way.) Running "v32as -E -P" first still optimizes more:
// v32opt then sees the macro's instructions themselves.
// ===================================================================
bool is_macro_call_node(const AsmNode *node) {
    return node && node->type == OP_OTHER && node->pp_kind == PPK_UNKNOWN_CODE;
}

bool range_has_macro_call(const AsmNode *from, const AsmNode *to) {
    for (const AsmNode *n = from; n; n = n->next) {
        if (is_macro_call_node(n)) return true;
        if (n == to) break;
    }
    return false;
}

// How many macro-call lines the program has; the first one's text (trimmed)
// goes to first[] when first_sz > 0.
int count_macro_calls(const AsmNode *head, char *first, size_t first_sz) {
    int n = 0;
    if (first && first_sz) first[0] = '\0';
    for (const AsmNode *p = head; p; p = p->next) {
        if (!is_macro_call_node(p)) continue;
        if (n++ == 0 && first && first_sz) {
            const char *t = p->raw;
            while (*t == ' ' || *t == '\t') t++;
            size_t l = strcspn(t, ";");
            while (l > 0 && (t[l - 1] == ' ' || t[l - 1] == '\t')) l--;
            if (l >= first_sz) l = first_sz - 1;
            memcpy(first, t, l);
            first[l] = '\0';
        }
    }
    return n;
}

// BUG FIX (safety net): remove_node() is the single choke point every
// deleting pass goes through (directly, or via remove_with_debug()), so
// it refuses to delete assembler directives. No optimization has a
// legitimate reason to delete one; a pass whose dead-range logic swept
// one up (peephole-jumps pattern 3 deleting celeste.asm's PICO8_*
// %defines; dce sweeping a range containing them) now leaves it in
// place, unlinked from nothing. Returns without freeing.
void remove_node(AsmNode *node) {
    if (is_directive_node(node)) return;
    g_program_edits++;
    // Unlink from previous node
    if (node->prev) node->prev->next = node->next;
    // Unlink from next node
    if (node->next) node->next->prev = node->prev;
    free(node->raw);
    free(node);
}

// ===================================================================
// ASM NODE CLONING (STATIC - FILE LOCAL)
// Creates a deep copy of an AsmNode. Used internally by other functions.
//   - src: Node to clone
// Returns: Newly allocated copy (caller must free)
// ===================================================================
AsmNode* clone_node(AsmNode *src) {
    AsmNode *dst = (AsmNode*)calloc(1, sizeof(AsmNode));
    memcpy(dst, src, sizeof(AsmNode));
    dst->raw = NULL;                     // memcpy shared the text: give the copy its own
    node_set_raw(dst, src->raw);
    // Clear pointers to avoid dangling references
    dst->prev = NULL;
    dst->next = NULL;
    return dst;
}

// -------------------------------------------------------------------
// Assembly File Parser & Writer
// -------------------------------------------------------------------

// ===================================================================
// VIRCON32 ASSEMBLY PARSER
// Parses a Vircon32 assembly file into a linked list of AsmNode structs.
// Handles:
//   - Instructions (MOV, IADD, ISUB, etc.)
//   - Labels (e.g., "my_label:")
//   - Comments (lines starting with ';' or after ';')
//   - Blank lines
//   - Operands in various formats
//   - filename: Path to the input .asm file
// Returns: Dummy head node (first real node is head->next)
// ===================================================================
// Read one line of any length into *buf (grown as needed; *cap is its
// size). Returns the line's length, line ending included, or -1 at the end
// of the file.
static long read_line_dyn(FILE *fp, char **buf, size_t *cap) {
    size_t len = 0;
    if (*cap == 0) {
        *cap = 1024;
        *buf = (char*)malloc(*cap);
        if (!*buf) { fprintf(stderr, "v32opt: out of memory\n"); exit(EXIT_FAILURE); }
    }
    (*buf)[0] = '\0';
    for (;;) {
        if (!fgets(*buf + len, (int)(*cap - len), fp)) {
            if (len == 0) return -1;
            break;
        }
        len += strlen(*buf + len);
        if (len > 0 && (*buf)[len - 1] == '\n') break;
        if (len + 1 < *cap) break;                 // no newline, no more input
        *cap *= 2;
        char *grown = (char*)realloc(*buf, *cap);
        if (!grown) { fprintf(stderr, "v32opt: out of memory\n"); exit(EXIT_FAILURE); }
        *buf = grown;
    }
    return (long)len;
}


// ===================================================================
// FUNCTION-SCOPED ".local" LABELS
// v32cc (default syntax) writes labels with a leading dot (".return:",
// ".for_3_start:"), and v32as reads ".x" as "<last global label>__x": the
// same name repeats in every function and means a different label in
// each. The optimizer looks labels up by name, so it would see them as
// duplicates and give up on everything that crosses one (liveness,
// promote-*, the loop passes, ...). To keep every pass unchanged the file is
// rewritten as it is read: a local label gets its scope in its name,
//     .return   ->   .__sc17__return        (17: which global label it follows)
// in its definition and in every operand that names it, and the writer
// strips the scope again. A name a pass invents from a scoped one keeps the
// scope, so it comes back out as a valid local label of the same function.
// A file that already contains ".__sc" is left alone.
// ===================================================================
static bool scope_ident(char c) {
    return isalnum((unsigned char)c) || c == '_' || c == '.' || c == '~' || c == '$';
}

// Append the scoped form of one line to *out (grown as needed).
static void scope_line(const char *ln, int *scope, char **out, size_t *cap) {
    size_t need = strlen(ln) * 2 + 64;
    if (*cap < need) { *cap = need; *out = (char*)realloc(*out, *cap); if (!*out) { fprintf(stderr, "v32opt: out of memory\n"); exit(EXIT_FAILURE); } }
    char *o = *out;
    const char *p = ln;
    while (*p == ' ' || *p == '\t') *o++ = *p++;
    if (*p == '%') { strcpy(o, p); return; }          // preprocessor line: untouched
    // a global label definition starts a new scope
    if (*p && !strchr(".;", *p) && (isalpha((unsigned char)*p) || *p == '_' || *p == '~' || *p == '$')) {
        const char *q = p;
        while (scope_ident(*q)) q++;
        if (*q == ':') (*scope)++;
    }
    bool in_str = false;
    char prev = ' ';
    while (*p) {
        if (in_str) {
            if (*p == '\\' && p[1]) { *o++ = *p++; }
            else if (*p == '"') in_str = false;
            prev = *p; *o++ = *p++;
            continue;
        }
        if (*p == ';') { strcpy(o, p); return; }
        if (*p == '"') { in_str = true; prev = *p; *o++ = *p++; continue; }
        if (*p == '.' && !scope_ident(prev) && (isalpha((unsigned char)p[1]) || p[1] == '_')) {
            o += sprintf(o, ".__sc%d__", *scope);
            prev = '_'; p++;
            continue;
        }
        prev = *p; *o++ = *p++;
    }
    *o = '\0';
}

// Open 'filename' for parsing with its local labels scoped (see above).
static FILE *open_scoped(const char *filename) {
    FILE *fp = fopen(filename, "r");
    if (!fp) return NULL;
    // read it all
    size_t cap = 1 << 16, len = 0;
    char *buf = (char*)malloc(cap);
    if (!buf) { fprintf(stderr, "v32opt: out of memory\n"); exit(EXIT_FAILURE); }
    size_t n;
    while ((n = fread(buf + len, 1, cap - len - 1, fp)) > 0) {
        len += n;
        if (cap - len < 2) { cap *= 2; buf = (char*)realloc(buf, cap); if (!buf) { fprintf(stderr, "v32opt: out of memory\n"); exit(EXIT_FAILURE); } }
    }
    buf[len] = '\0';
    fclose(fp);
    FILE *tmp = tmpfile();
    if (!tmp || strstr(buf, ".__sc") || strlen(buf) != len) {
        // cannot scope: parse the file as it is
        if (tmp) fclose(tmp);
        free(buf);
        return fopen(filename, "r");
    }
    char *out = NULL; size_t ocap = 0, linecap = 0;
    char *line = NULL;
    int scope = 0;
    for (char *p = buf; *p; ) {
        char *e = strchr(p, '\n');
        size_t ll = e ? (size_t)(e - p) : strlen(p);
        if (ll + 1 > linecap) { linecap = ll + 1; line = (char*)realloc(line, linecap); }
        memcpy(line, p, ll); line[ll] = '\0';
        scope_line(line, &scope, &out, &ocap);
        fputs(out, tmp);
        if (e) fputc('\n', tmp);
        p = e ? e + 1 : p + ll;
    }
    free(buf); free(line); free(out);
    rewind(tmp);
    return tmp;
}

// Remove the scope from a line on its way out: ".__sc17__x" -> ".x"
static void write_unscoped(FILE *fp, const char *text) {
    const char *p = text;
    while (*p) {
        if (p[0] == '.' && p[1] == '_' && p[2] == '_' && p[3] == 's' && p[4] == 'c' && isdigit((unsigned char)p[5])) {
            const char *q = p + 5;
            while (isdigit((unsigned char)*q)) q++;
            if (q[0] == '_' && q[1] == '_') { fputc('.', fp); p = q + 2; continue; }
        }
        fputc(*p++, fp);
    }
}

// v32as's directives that are not instructions (src/tables.c there): data
// lines and symbol declarations. Any other unknown word heading a line is a
// macro's name.
static bool is_v32as_directive(const char *w) {
    static const char *const kw[] = { "integer", "float", "string", "zstring", "pointer",
                                      "datafile", "global", "extern", "datasym" };
    for (size_t i = 0; i < sizeof(kw) / sizeof(kw[0]); i++)
        if (str_case_eq(w, kw[i])) return true;
    return false;
}

// Which block-structure directive a (trimmed) line is: %macro / %imacro,
// %endmacro, %rep, %endrep (v32as spells them in any case), or none.
enum { PPB_NONE = 0, PPB_MACRO, PPB_ENDMACRO, PPB_REP, PPB_ENDREP };
#define PP_MAX_DEPTH 64
static int pp_block_directive(const char *t) {
    if (t[0] != '%') return PPB_NONE;
    t++;
    while (*t == ' ' || *t == '\t') t++;
    char w[16];
    size_t l = 0;
    while (l < sizeof(w) - 1 && isalpha((unsigned char)t[l])) { w[l] = t[l]; l++; }
    w[l] = '\0';
    if (isalnum((unsigned char)t[l]) || t[l] == '_') return PPB_NONE;   // a longer word ("%macros")
    if (str_case_eq(w, "macro") || str_case_eq(w, "imacro")) return PPB_MACRO;
    if (str_case_eq(w, "endmacro")) return PPB_ENDMACRO;
    if (str_case_eq(w, "rep"))      return PPB_REP;
    if (str_case_eq(w, "endrep"))   return PPB_ENDREP;
    return PPB_NONE;
}

AsmNode* parse_vircon32_asm(const char *filename) {
    FILE *fp = open_scoped(filename);
    if (!fp) {
        fprintf(stderr, "v32opt: cannot open input file '%s': %s\n",
                filename, strerror(errno));
        exit(EXIT_FAILURE);
    }

    // Create dummy head for easier list management
    AsmNode *dummy_head = create_node(NULL, OP_OTHER, NULL, NULL, NULL);
    AsmNode *tail = dummy_head;
    int pp_stack[PP_MAX_DEPTH], pp_depth = 0;            // open %macro / %rep blocks

    // Lines are read whole, whatever their length (a long string literal or
    // pointer table is one line); `raw` is the same text without its line
    // ending, which is what a node keeps.
    char *line = NULL, *raw = NULL;
    size_t line_cap = 0, raw_cap = 0;
    long line_no = 0, line_len;
    while ((line_len = read_line_dyn(fp, &line, &line_cap)) >= 0) {
        line_no++;

        if ((size_t)line_len + 1 > raw_cap) {
            raw_cap = (size_t)line_len + 1;
            raw = (char*)realloc(raw, raw_cap);
            if (!raw) { fprintf(stderr, "v32opt: out of memory\n"); exit(EXIT_FAILURE); }
        }
        memcpy(raw, line, (size_t)line_len + 1);
        // Remove line endings
        raw[strcspn(raw, "\r\n")] = '\0';

        char *trimmed = trim(line);

        // --- %macro definitions and %rep blocks (see PpKind in asm.h) ---
        // Every line from "%macro" to its "%endmacro" is text for the
        // preprocessor; every instruction line between "%rep" and "%endrep"
        // runs a number of times v32opt does not model: unknown code.
        {
            int dk = pp_block_directive(trimmed);
            if (dk == PPB_MACRO || dk == PPB_REP) {
                if (pp_depth < PP_MAX_DEPTH) pp_stack[pp_depth] = dk;
                pp_depth++;
            }
            bool in_def = false, in_rep = false;
            for (int k = 0; k < pp_depth && k < PP_MAX_DEPTH; k++) {
                if (pp_stack[k] == PPB_MACRO) in_def = true;
                if (pp_stack[k] == PPB_REP)   in_rep = true;
            }
            if ((dk == PPB_ENDMACRO || dk == PPB_ENDREP) && pp_depth > 0) {
                pp_depth--;
                in_def = in_def || (dk == PPB_ENDMACRO);
            }
            if (in_def || in_rep) {
                AsmNode *node = create_node(raw, OP_OTHER, NULL, NULL, NULL);
                if (in_def) node->pp_kind = PPK_MACRO_DEF;
                else if (trimmed[0] && trimmed[0] != ';' && trimmed[0] != '%') node->pp_kind = PPK_UNKNOWN_CODE;
                tail->next = node; node->prev = tail; tail = node;
                continue;
            }
        }

        // --- Blank Lines & Comments ---
        if (strlen(trimmed) == 0 || trimmed[0] == ';') {
            AsmNode *node = create_node(raw, OP_OTHER, NULL, NULL, NULL);
            tail->next = node; node->prev = tail; tail = node;
            continue;
        }

        // --- Extract Code (Remove Inline Comments) ---
        char code_part[256] = {0};
        char *comment_ptr = strchr(trimmed, ';');
        if (comment_ptr) {
            // Copy only the part before the comment. Clamp to code_part:
            // code longer than that (a long data directive) used to be
            // copied straight past the end of this stack buffer. Only the
            // mnemonic and operands are parsed from it; the full text is
            // kept in node->raw.
            size_t len = comment_ptr - trimmed;
            if (len >= sizeof(code_part)) len = sizeof(code_part) - 1;
            safe_str_copy(code_part, trimmed, len + 1);
        } else {
            safe_str_copy(code_part, trimmed, sizeof(code_part));
        }
        char *code_trimmed = trim(code_part);

        // --- Labels (e.g., "my_label:") ---
        // A label is one token. A data line whose visible text happens to
        // end in ':' -- cut short by the 255-character code buffer, or by a
        // ';' inside its string literal ("Score:;x") -- is not one.
        if (code_trimmed[strlen(code_trimmed) - 1] == ':' &&
            !strpbrk(code_trimmed, " \t\"")) {
            AsmNode *node = create_node(raw, OP_LABEL, NULL, NULL, NULL);
            tail->next = node; node->prev = tail; tail = node;
            continue;
        }

        // --- Instructions ---
        char mnem[32] = {0}, dst[128] = {0}, src[128] = {0};
        char *space_ptr = strpbrk(code_trimmed, " \t");

        // Extract mnemonic
        if (!space_ptr) {
            safe_str_copy(mnem, code_trimmed, sizeof(mnem));
        } else {
            size_t mnem_len = space_ptr - code_trimmed;
            if (mnem_len >= sizeof(mnem)) mnem_len = sizeof(mnem) - 1;
            safe_str_copy(mnem, code_trimmed, mnem_len + 1);

            // Parse operands
            char *operands = trim(space_ptr);
            char *comma_ptr = strchr(operands, ',');
            if (comma_ptr) {
                // Two operands: split at comma
                *comma_ptr = '\0';
                safe_str_copy(dst, trim(operands), sizeof(dst));
                safe_str_copy(src, trim(comma_ptr + 1), sizeof(src));
            } else {
                // Single operand
                safe_str_copy(dst, trim(operands), sizeof(dst));
            }
        }

        // Map mnemonic to OpType
        OpType type = OP_OTHER;
        if (str_case_eq (mnem, "HLT"))  type  = OP_HLT;
        else if (str_case_eq (mnem, "WAIT"))  type  = OP_WAIT;
        else if (str_case_eq (mnem, "JMP"))  type  = OP_JMP;
        else if (str_case_eq (mnem, "CALL"))  type  = OP_CALL;
        else if (str_case_eq (mnem, "RET"))  type  = OP_RET;
        else if (str_case_eq (mnem, "JT"))  type  = OP_JT;
        else if (str_case_eq (mnem, "JF"))  type  = OP_JF;
        else if (str_case_eq (mnem, "IEQ"))  type  = OP_IEQ;
        else if (str_case_eq (mnem, "INE"))  type  = OP_INE;
        else if (str_case_eq (mnem, "IGT"))  type  = OP_IGT;
        else if (str_case_eq (mnem, "IGE"))  type  = OP_IGE;
        else if (str_case_eq (mnem, "ILT"))  type  = OP_ILT;
        else if (str_case_eq (mnem, "ILE"))  type  = OP_ILE;
        else if (str_case_eq (mnem, "FEQ"))  type  = OP_FEQ;
        else if (str_case_eq (mnem, "FNE"))  type  = OP_FNE;
        else if (str_case_eq (mnem, "FGT"))  type  = OP_FGT;
        else if (str_case_eq (mnem, "FGE"))  type  = OP_FGE;
        else if (str_case_eq (mnem, "FLT"))  type  = OP_FLT;
        else if (str_case_eq (mnem, "FLE"))  type  = OP_FLE;
        else if (str_case_eq (mnem, "MOV"))  type  = OP_MOV;
        else if (str_case_eq (mnem, "LEA"))  type  = OP_LEA;
        else if (str_case_eq (mnem, "PUSH"))  type  = OP_PUSH;
        else if (str_case_eq (mnem, "POP"))  type  = OP_POP;
        else if (str_case_eq (mnem, "IN"))  type  = OP_IN;
        else if (str_case_eq (mnem, "OUT"))  type  = OP_OUT;
        else if (str_case_eq (mnem, "MOVS"))  type  = OP_MOVS;
        else if (str_case_eq (mnem, "SETS"))  type  = OP_SETS;
        else if (str_case_eq (mnem, "CMPS"))  type  = OP_CMPS;
        else if (str_case_eq (mnem, "CIF"))  type  = OP_CIF;
        else if (str_case_eq (mnem, "CFI"))  type  = OP_CFI;
        else if (str_case_eq (mnem, "CIB"))  type  = OP_CIB;
        else if (str_case_eq (mnem, "CFB"))  type  = OP_CFB;
        else if (str_case_eq (mnem, "NOT"))  type  = OP_NOT;
        else if (str_case_eq (mnem, "AND"))  type  = OP_AND;
        else if (str_case_eq (mnem, "OR"))  type  = OP_OR;
        else if (str_case_eq (mnem, "XOR"))  type  = OP_XOR;
        else if (str_case_eq (mnem, "BNOT"))  type  = OP_BNOT;
        else if (str_case_eq (mnem, "SHL"))  type  = OP_SHL;
        else if (str_case_eq (mnem, "IADD"))  type  = OP_IADD;
        else if (str_case_eq (mnem, "ISUB"))  type  = OP_ISUB;
        else if (str_case_eq (mnem, "IMUL"))  type  = OP_IMUL;
        else if (str_case_eq (mnem, "IDIV"))  type  = OP_IDIV;
        else if (str_case_eq (mnem, "IMOD"))  type  = OP_IMOD;
        else if (str_case_eq (mnem, "ISGN"))  type  = OP_ISGN;
        else if (str_case_eq (mnem, "IMIN"))  type  = OP_IMIN;
        else if (str_case_eq (mnem, "IMAX"))  type  = OP_IMAX;
        else if (str_case_eq (mnem, "IABS"))  type  = OP_IABS;
        else if (str_case_eq (mnem, "FADD"))  type  = OP_FADD;
        else if (str_case_eq (mnem, "FSUB"))  type  = OP_FSUB;
        else if (str_case_eq (mnem, "FMUL"))  type  = OP_FMUL;
        else if (str_case_eq (mnem, "FDIV"))  type  = OP_FDIV;
        else if (str_case_eq (mnem, "FMOD"))  type  = OP_FMOD;
        else if (str_case_eq (mnem, "FSGN"))  type  = OP_FSGN;
        else if (str_case_eq (mnem, "FMIN"))  type  = OP_FMIN;
        else if (str_case_eq (mnem, "FMAX"))  type  = OP_FMAX;
        else if (str_case_eq (mnem, "FABS"))  type  = OP_FABS;
        else if (str_case_eq (mnem, "FLR"))  type  = OP_FLR;
        else if (str_case_eq (mnem, "CEIL"))  type  = OP_CEIL;
        else if (str_case_eq (mnem, "ROUND"))  type  = OP_ROUND;
        else if (str_case_eq (mnem, "SIN"))  type  = OP_SIN;
        else if (str_case_eq (mnem, "ACOS"))  type  = OP_ACOS;
        else if (str_case_eq (mnem, "ATAN2"))  type  = OP_ATAN2;
        else if (str_case_eq (mnem, "LOG"))  type  = OP_LOG;
        else if (str_case_eq (mnem, "POW"))  type  = OP_POW;

        // A line that is not an instruction, a label, a preprocessor line or
        // one of v32as's own directives (integer, string, ...) is a macro
        // call: unknown code (see is_macro_call_node()). Its operands are
        // not parsed, so no pass rewrites them.
        if (type == OP_OTHER && code_trimmed[0] != '%' && !is_v32as_directive(mnem)) {
            AsmNode *node = create_node(raw, OP_OTHER, mnem, NULL, NULL);
            node->pp_kind = PPK_UNKNOWN_CODE;
            tail->next = node; node->prev = tail; tail = node;
            continue;
        }

        AsmNode *node = create_node(raw, type, mnem, dst, src);
        tail->next = node; node->prev = tail; tail = node;
    }

    (void)line_no;
    free(line);
    free(raw);
    fclose(fp);
    return dummy_head;
}

// ===================================================================
// VIRCON32 ASSEMBLY WRITER
// Writes a linked list of AsmNode structs to a Vircon32 assembly file.
// Preserves original formatting and blank lines.
//   - filename: Path to the output .asm file
//   - head: Head of the AsmNode list (dummy head node is skipped)
// ===================================================================
void write_vircon32_asm(const char *filename, AsmNode *head) {
    FILE *fp = v32opt_fopen_out(filename, "w");
    if (!fp) {
        fprintf(stderr, "v32opt: cannot open output file '%s': %s\n",
                filename, strerror(errno));
        exit(EXIT_FAILURE);
    }

    // Skip dummy head if present (identified by empty raw string)
    AsmNode *curr = (head && head->type == OP_OTHER && head->raw[0] == '\0') ? head->next : head;
    bool last_was_blank = false;

    while (curr) {
        const char *text = curr->raw;
        while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n' ||
               *text == '\v' || *text == '\f') text++;
        bool is_blank = (*text == '\0');

        // --- Blank Line Handling ---
        // Collapse consecutive blank lines to avoid excessive whitespace
        if (is_blank) {
            if (!last_was_blank) {
                fprintf(fp, "\n");
                last_was_blank = true;
            }
        } else {
            // Write non-blank line as-is
            write_unscoped(fp, curr->raw);
            // a volatile access whose text was rewritten by a pass keeps its mark
            if (node_is_volatile(curr) && !strstr(curr->raw, ";@")) fputs("  ;@v", fp);
            fputc('\n', fp);
            last_was_blank = false;
        }

        curr = curr->next;
    }

    // A full disk or a write error must not look like success.
    bool write_failed = ferror(fp) != 0;
    if (fclose(fp) != 0) write_failed = true;
    if (write_failed) {
        fprintf(stderr, "v32opt: error writing output file '%s'\n", filename);
        exit(EXIT_FAILURE);
    }
}

// ===================================================================
// INTEGER LITERAL RANGE CHECK
// Whether a folded integer result can be written back out as a decimal
// literal the Vircon32 assembler accepts: -2147483647..2147483647. (Its
// lexer rejects anything wider than 32 bits, and also -2147483648, since
// it reads the magnitude before applying the sign.) Folding passes skip a
// transform whose result falls outside this range: the arithmetic
// overflowed, and emitting it would either fail to assemble or bake in a
// value the hardware would never have computed.
// ===================================================================
bool fits_int_literal(long long v) {
    return v >= -2147483647LL && v <= 2147483647LL;
}

// ===================================================================
// POWER OF TWO CHECK
// Checks if a positive integer is a power of two (2, 4, 8, 16, ...).
// Uses bitwise trick: x & (x - 1) == 0 for powers of two.
//   - x: Integer to check
// Returns: true if x is a power of two, false otherwise
// ===================================================================
bool is_power_of_two(int x) {
    return (x > 0) && ((x & (x - 1)) == 0);
}

// ===================================================================
// LOG2 CALCULATION
// Computes the base-2 logarithm of a power-of-two integer.
// Used for determining shift amounts in strength reduction.
//   - x: Power-of-two integer
// Returns: log2(x) (e.g., 8 → 3, 16 → 4)
// ===================================================================
int get_log2(int x) {
    int log = 0;
    while (x > 1) {
        x >>= 1;  // Right shift (divide by 2)
        log++;
    }
    return log;
}
