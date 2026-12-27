#include "v32opt.h"

// ===================================================================
// NODE TRAVERSAL HELPERS
// ===================================================================

// ---------------------------------------------------------------
// Skip nodes that emit nothing into the binary: comments, blank lines
// and preprocessor directives ("%define ..."). Returns the first node
// that is an instruction, a label, or a DATA directive.
//
// BUG FIX: this used to skip every OP_OTHER node, data directives
// included, so ~15 adjacency-based patterns could "see through" an
// "integer"/"string"/"pointer" line. E.g. "JMP L / integer 5 / L:" looked
// like a jump to the immediately following label, and removing the JMP
// would make execution fall into the data. Returning the data node
// (an OP_OTHER that matches no instruction pattern) makes every caller
// decline, which is the conservative answer.
// ---------------------------------------------------------------
AsmNode *skip_other_nodes(AsmNode *start)
{
    AsmNode *node = start;
    while (node && node->type == OP_OTHER && !is_data_directive_node(node)) {
        node = node->next;
    }
    return node;
}

// ---------------------------------------------------------------
// Skip comment and blank OP_OTHER nodes only
// Stops at ANY directive (preprocessor or data)
// Returns the first non-comment/blank node after 'start', or NULL
//
// BUG FIX: the old test (raw[0] == ';') missed indented comments
// ("    ; ...", which is how most emitted comments look) and stopped
// there as if they were directives.
// ---------------------------------------------------------------
AsmNode *skip_comments_and_blanks(AsmNode *start)
{
    AsmNode *node = start;
    while (node && node->type == OP_OTHER && !is_directive_node(node)) {
        node = node->next;
    }
    return node;
}

// ---------------------------------------------------------------
// Get the next non-OP_OTHER node after 'curr'
// Returns NULL if no such node exists
// Example: next_non_other(jmp_node) -> label or instruction after comments
// ---------------------------------------------------------------
AsmNode *next_non_other(AsmNode *curr)
{
    return skip_other_nodes(curr ? curr->next : NULL);
}

// ===================================================================
// OPERAND ANALYSIS HELPERS
// ===================================================================

// ---------------------------------------------------------------
// Check if a string represents a register operand
// Uses get_reg_index() internally for robustness
// Returns: true if operand is R0-R15, SP, or BP
// Example: is_register_operand("R0") -> true
//          is_register_operand("_L1") -> false
// ---------------------------------------------------------------
bool is_register_operand(const char *operand)
{
    if (!operand) return false;
    return get_reg_index(operand) >= 0;
}

// ---------------------------------------------------------------
// Check if a string represents an immediate value
// Handles: decimal (42), negative (-10), hex (0x20, 0X20)
// Returns: true if the string is a numeric immediate
// Example: is_immediate_string("42") -> true
//          is_immediate_string("R0") -> false
// ---------------------------------------------------------------
bool is_immediate_string(const char *str)
{
    if (!str || !str[0]) return false;
    if (isdigit((unsigned char)str[0])) return true;
    if (str[0] == '-' && isdigit((unsigned char)str[1])) return true;
    if (str[0] == '0' && (str[1] == 'x' || str[1] == 'X')) return true;
    return false;
}

// ===================================================================
// EXISTING HELPERS (from original helpers.c)
// ===================================================================

// ---------------------------------------------------------------
// Check if an instruction modifies a specific register
// Accounts for read-only destinations (JMP, PUSH, JT, JF, CALL)
// Handles SP/BP implicitly modified by PUSH/POP
// Handles R0-R13 clobbered by CALL
// ---------------------------------------------------------------
// A register's number from any of its names: R0..R15, SP/BP, and the string instructions' aliases
// CR = R11, SR = R12, DR = R13 (which parse as symbols, not registers). -1 for anything else.
static int reg_canon(const char *s) {
    int i = get_reg_index(s);
    if (i >= 0) return i;
    if (!s || !s[0] || !s[1] || s[2]) return -1;
    char a = (char)toupper((unsigned char)s[0]), b = (char)toupper((unsigned char)s[1]);
    if (b != 'R') return -1;
    return a == 'C' ? 11 : a == 'S' ? 12 : a == 'D' ? 13 : -1;
}

bool modifies_register(AsmNode *node, const char *reg_name)
{
    if (!node || !reg_name) return false;

    // A macro call is code v32opt cannot see: it may write any register (is_macro_call_node()).
    if (is_macro_call_node(node)) return true;

    // BUG FIX: MOVS / SETS / CMPS change CR, SR and DR (R11, R12, R13) without naming them -- a pass
    // that asked whether "MOVS" writes R12 was told no, and peephole-movs then deleted a second
    // "MOV R12, 300" after it as a duplicate.
    if (node->type == OP_MOVS || node->type == OP_SETS || node->type == OP_CMPS) {
        int c = reg_canon(reg_name);
        if (c >= 11 && c <= 13) return true;
    }

    // (first-letter precheck: only J... P... C... mnemonics can match; same answers, far fewer
    // string comparisons -- this runs hundreds of millions of times inside liveness queries)
    char m0 = (char)toupper((unsigned char)node->mnemonic[0]);
    bool dst_is_read_only = (m0 == 'J' || m0 == 'P' || m0 == 'C') &&
                            (str_case_eq(node->mnemonic, "JMP")  ||
                             str_case_eq(node->mnemonic, "PUSH") ||
                             str_case_eq(node->mnemonic, "JT")   ||
                             str_case_eq(node->mnemonic, "JF")   ||
                             str_case_eq(node->mnemonic, "CALL"));

    if (!dst_is_read_only && node->has_dst && node->dst_op.mode == MODE_REG) {
        if (str_case_eq(node->dst_op.reg, reg_name)) return true;
    }
    // ... and under either spelling: "MOV CR, 5" writes R11 (CR parses as a symbol operand)
    if (!dst_is_read_only && node->has_dst &&
        (node->dst_op.mode == MODE_REG || node->dst_op.mode == MODE_IMMEDIATE)) {
        int a = reg_canon(node->dst_op.mode == MODE_REG ? node->dst_op.reg : node->dst_op.raw);
        if (a >= 11 && a <= 13 && a == reg_canon(reg_name)) return true;
    }

    if (node->type == OP_PUSH || node->type == OP_POP) {
        if (str_case_eq(reg_name, "SP") || str_case_eq(reg_name, "R15")) return true;
    }

    // BUG FIX: CALL and RET also move SP -- the hardware pushes/pops the
    // return address -- even though neither names SP as an operand. Any
    // pass that asks "does this instruction change SP?" across a CALL or
    // RET was being told "no", which let SP-relative memory reasoning
    // (e.g. forwarding a store to [SP+k] across a call) silently span a
    // stack movement. Model them like PUSH/POP for SP/R15.
    if (node->type == OP_CALL || node->type == OP_RET) {
        if (str_case_eq(reg_name, "SP") || str_case_eq(reg_name, "R15")) return true;
    }

    if (m0 == 'C' && str_case_eq(node->mnemonic, "CALL")) {
        int idx = get_reg_index(reg_name);
        if (idx >= 0 && idx <= 13) return true;
    }

    return false;
}

// ---------------------------------------------------------------
// Check if an instruction breaks a basic block (control flow)
// Returns true for: NULL, labels, JMP, RET, HLT
//
// NOTE ON JT/JF: deliberately NOT included here. This helper is the
// "how far can a purely local forward scan see" boundary shared by
// several different passes, and JT/JF need different treatment
// depending on what the caller does with what it finds past them:
//
//   - Passes that only PROPAGATE/FORWARD a value or REWRITE/DELETE an
//     instruction that is itself only reachable via straight fall-through
//     from the scan's start (peephole_loads' redundant-load-as-copy
//     rewrite, peephole_compiler_myopia's redundant-reload deletion,
//     peephole_immediate_prop's constant folding) are SAFE to scan past
//     a JT/JF: whatever they touch is never visited at all if the branch
//     is taken, so the branch-taken path is simply unaffected either way.
//     Stopping at JT/JF here would only cost optimizations, for no
//     safety benefit -- so this shared helper does not stop for them,
//     and those passes keep seeing past conditional branches.
//   - peephole_dead_stores is different: it deletes the ORIGINAL
//     PRODUCER of a value based only on proving no use along the
//     fall-through side, which is unsound if the branch-taken side
//     still needs it (a real, confirmed miscompilation -- see its own
//     comment and dedicated boundary check below). It uses its own
//     stricter helper, is_dead_store_scan_boundary(), instead of this
//     one.
//
// BUG FIX (CIB): CIB is Vircon32's integer-to-boolean *conversion*
// instruction (see CIF/CFI/CIB/CFB in the OpType enum) -- an ordinary
// ALU-style op with no control-flow effect whatsoever. It has no
// business being treated as an unconditional block terminator; that
// looks like a stray copy/paste of "JT"/"JF"/"CALL" that was never
// caught because treating a random arithmetic op as "unconditional
// end of block" only ever makes a pass MORE conservative (stops one
// instruction too early), never unsound -- so it never showed up as a
// visible bug, just a quiet loss of optimization opportunities on any
// code that used CIB. Removed.
// ---------------------------------------------------------------
bool is_control_flow_boundary(AsmNode *node)
{
    if (!node) return true;
    if (node->type == OP_LABEL) return true;
    if (str_case_eq(node->mnemonic, "JMP") ||
        str_case_eq(node->mnemonic, "RET") ||
        str_case_eq(node->mnemonic, "HLT")) {
        return true;
    }
    // A volatile access (compiler hint ';@v') is a barrier to every forward scan: nothing
    // may be forwarded, merged or proven redundant across it, and none of the windowed
    // load/store passes may look through it (hints.h).
    if (node_is_volatile(node)) return true;
    // A macro call is code v32opt cannot see (tools.c, is_macro_call_node()): it may read or write
    // any register or memory word, so no forward scan may carry a fact past it. Before, it parsed
    // as a data line and the scans stepped over it: peephole-dead-stores deleted "MOV R1, [SCORE]"
    // before "SYS3 SYS_NUMBER, 20, 0, R1", and peephole-compiler-myopia a reload after a call.
    if (is_macro_call_node(node)) return true;
    return false;
}

// ---------------------------------------------------------------
// Stricter boundary check used ONLY by peephole_dead_stores: everything
// is_control_flow_boundary() stops at, PLUS conditional branches (JT/JF).
//
// peephole_dead_stores proves a write is dead by scanning forward and
// concluding "nothing between here and there reads this register/memory
// before it gets overwritten." That conclusion is only sound if the scan
// actually covers every path execution can take -- and a JT/JF forks
// execution into two paths, only one of which (fall-through) a linear
// node-list scan ever sees. Without stopping here, a store that's dead
// on the fall-through path but still live at the branch target (reached
// only through the jump, never visited by this scan) could be wrongly
// deleted. Confirmed by reproduction: `MOV R1,5 / JT R4,L / MOV R1,10 /
// ... / L: MOV R0,R1` (expects the original 5) had its `MOV R1,5`
// deleted before this fix.
// ---------------------------------------------------------------
bool is_dead_store_scan_boundary(AsmNode *node)
{
    if (is_control_flow_boundary(node)) return true;
    if (!node) return true;
    if (str_case_eq(node->mnemonic, "JT") || str_case_eq(node->mnemonic, "JF")) {
        return true;
    }
    return false;
}

// ---------------------------------------------------------------
// Robustly check if an instruction READS a specific register
// Checks: explicit src, indirect memory, ALU read-modify-write, PUSH
// ---------------------------------------------------------------
bool is_register_read(AsmNode *node, const char *reg_name)
{
    if (!node || !reg_name) return false;

    // A macro call may read any register (is_macro_call_node()).
    if (is_macro_call_node(node)) return true;

    // MOVS / SETS / CMPS read CR, SR and DR (R11..R13) without naming them (see modifies_register)
    if (node->type == OP_MOVS || node->type == OP_SETS || node->type == OP_CMPS) {
        int c = reg_canon(reg_name);
        if (c >= 11 && c <= 13) return true;
    }

    if (node->has_src && node->src_op.mode == MODE_REG) {
        if (str_case_eq(node->src_op.reg, reg_name)) return true;
    }

    if (node->has_src && node->src_op.mode == MODE_INDIRECT) {
        if (str_case_eq(node->src_op.reg, reg_name)) return true;
    }
    if (node->has_dst && node->dst_op.mode == MODE_INDIRECT) {
        if (str_case_eq(node->dst_op.reg, reg_name)) return true;
    }

    if (node->type != OP_MOV && node->has_dst && node->dst_op.mode == MODE_REG) {
        if (str_case_eq(node->dst_op.reg, reg_name)) return true;
    }

    if (node->type == OP_PUSH) {
        if (node->has_dst && node->dst_op.mode == MODE_REG && str_case_eq(node->dst_op.reg, reg_name)) return true;
        if (node->has_src && node->src_op.mode == MODE_REG && str_case_eq(node->src_op.reg, reg_name)) return true;
    }

    return false;
}

// ---------------------------------------------------------------
// Check if a register is "Live-Out" across function returns
// In Vircon32: R0, SP, and BP survive a RET.
//
// In -L lua mode R2 and R3 must ALSO be treated as live-out. v32lua's calling
// convention returns values 1-3 of any multi-return function in
// R0/R2/R3 (see MAX_EXTRA_RETURN_SLOTS and get_extra_return_slot_access()
// in v32lua.c) -- only return values beyond the third spill to memory.
// A pass that trusted this function to mean "only R0 survives a RET"
// would be free to discard a live write to R2/R3 immediately before a
// RET in a multi-return function, silently dropping the 2nd/3rd return
// value.
// ---------------------------------------------------------------
bool is_live_out_register(const char *reg_name)
{
    if (!reg_name) return true;
    if (str_case_eq(reg_name, "R0")) return true;
    // R2/R3 carry v32lua's extra return values; the C compilers return in
    // R0 only (the stock one also restores every register it uses), so
    // outside -L lua they are ordinary temporaries.
    if (config.lang_mode == LANG_LUA) {
        if (str_case_eq(reg_name, "R2")) return true;
        if (str_case_eq(reg_name, "R3")) return true;
    }
    if (str_case_eq(reg_name, "SP")) return true;
    if (str_case_eq(reg_name, "BP")) return true;
    return false;
}

// ---------------------------------------------------------------
// Safely parse integer immediates (hex, decimal, negative)
// Returns 0 on NULL or empty string
// ---------------------------------------------------------------
long parse_imm_val(const char *raw_val)
{
    if (!raw_val || raw_val[0] == '\0') return 0;
    return strtol(raw_val, NULL, 0);
}

// ---------------------------------------------------------------
// Check if an operand is a numeric immediate (not float)
// ---------------------------------------------------------------
bool is_numeric_immediate(const Operand *op)
{
    if (op->mode != MODE_IMMEDIATE || op->is_float) return false;
    const char *raw = op->raw;
    if (!raw || !raw[0]) return false;
    while (isspace((unsigned char)*raw)) raw++;
    if (isdigit((unsigned char)raw[0])) return true;
    if (raw[0] == '-' && isdigit((unsigned char)raw[1])) return true;
    if (raw[0] == '0' && (raw[1] == 'x' || raw[1] == 'X')) return true;
    // A symbol naming an integer %define is numeric too, provided its
    // value is the one this operand carries (re-validated here, so a
    // rewritten operand can never pass with a stale value).
    int dv;
    return define_int_value(raw, &dv) && op->immediate == dv;
}

// ---------------------------------------------------------------
// Structurally verify if two operands are identical
// Handles: REG, INDIRECT, IMMEDIATE modes
// ---------------------------------------------------------------
// In helpers.c, modify operands_equal():
bool operands_equal(const Operand *op1, const Operand *op2) {
    if (op1->mode != op2->mode) return false;

    if (op1->mode == MODE_REG) {
        return name_eq(op1->reg, op2->reg);
    }
    if (op1->mode == MODE_INDIRECT) {
        return name_eq(op1->reg, op2->reg) && (op1->offset == op2->offset);
    }
	if (op1->mode == MODE_IMMEDIATE) {
        if (op1->is_float != op2->is_float) return false;
        if (op1->is_float) return op1->float_value == op2->float_value;

        // BUG FIX (round 9 root cause): the previous check ("if raw starts
        // with '_', compare raw strings instead of value") assumed every
        // label operand is one of the compiler's own internally-generated
        // names (__function_X, __if_X, __literal_string_N, ...). It missed
        // bare global variable/array names used as address-of immediates
        // (e.g. "global_bblastBalls"), which don't start with '_'.
        //
        // parse_operand() unconditionally sets ->immediate = 0 for EVERY
        // symbolic operand (the real address is resolved later, by the
        // assembler), so ->immediate can never be trusted to compare two
        // symbolic operands, or a symbol against a genuine literal 0, for
        // equality. The only reliable signal is whether the raw text is
        // actually a numeric literal -- which is exactly the same test
        // parse_operand() itself uses to decide whether to treat a token as
        // a number in the first place (first char a digit, or '-' followed
        // by a digit). Anything else is a symbol and must be compared by
        // name, never by its (always-zero) ->immediate value.
        bool op1_is_numeric_literal = isdigit((unsigned char)op1->raw[0]) ||
            (op1->raw[0] == '-' && isdigit((unsigned char)op1->raw[1]));
        bool op2_is_numeric_literal = isdigit((unsigned char)op2->raw[0]) ||
            (op2->raw[0] == '-' && isdigit((unsigned char)op2->raw[1]));

        if (op1_is_numeric_literal && op2_is_numeric_literal) {
            return op1->immediate == op2->immediate;
        }
        // At least one side is a symbol: only equal if they're literally
        // the same text (covers symbol-vs-symbol and symbol-vs-0 alike).
        return name_eq(op1->raw, op2->raw);
    }
    return name_eq(op1->raw, op2->raw);
}

// ---------------------------------------------------------------
// Is this OP_LABEL a function's own internal "__function_<X>_return:" label
// (the epilogue target of function <X>), as opposed to the entry label of a
// REAL function whose name merely ends in "_return" (e.g. Lua
// "function get_return()" -> "__function_get_return:")?
//
//   1. A ';@fn' hint naming this very label says it is a function: trusted.
//   2. Otherwise it is internal only if the function it would belong to,
//      "__function_<X>:", is defined earlier in the program. If there is no
//      such function, nothing can own the label, so it starts a function.
//
// (When both "get" and "get_return" are real functions and no hints say so,
// the label is still taken as internal: the old, conservative reading.)
// ---------------------------------------------------------------
bool is_fn_return_label(const AsmNode *n)
{
    char lbl[256];
    get_label_name(n, lbl, sizeof(lbl));
    size_t len = strlen(lbl);
    if (len < 11 + 1 + 7 || strncmp(lbl, "__function_", 11) != 0 ||
        !str_case_eq(lbl + len - 7, "_return"))
        return false;
    if (hints_fn(lbl)) return false;

    size_t stem_len = len - 11 - 7;                    // "<X>"
    for (const AsmNode *p = n->prev; p; p = p->prev) {
        if (p->type != OP_LABEL) continue;
        char other[256];
        get_label_name(p, other, sizeof(other));
        if (strncmp(other, "__function_", 11) == 0 &&
            strlen(other) == 11 + stem_len &&
            strncmp(other + 11, lbl + 11, stem_len) == 0)
            return true;
    }
    return false;
}

// ---------------------------------------------------------------
// Extract clean label name from an OP_LABEL node
// Removes trailing colon and trims whitespace
// Example: get_label_name(label_node, buf, 128) -> buf = "my_label"
// ---------------------------------------------------------------
void get_label_name(const AsmNode *node, char *buf, size_t buf_size)
{
    buf[0] = '\0';
    if (!node || node->type != OP_LABEL) return;

    safe_str_copy(buf, node->raw, buf_size);
    char *colon = strchr(buf, ':');
    if (colon) *colon = '\0';

    char *trimmed = trim(buf);
    if (trimmed != buf) {
        memmove(buf, trimmed, strlen(trimmed) + 1);
    }
}
