#include "v32opt.h"

// -------------------------------------------------------------------
// OPTIMIZATION CATEGORY: Control Flow Graph & Global Data-Flow Analysis
// Builds CFG for interprocedural analysis and performs constant
// propagation/folding across basic blocks.
// -------------------------------------------------------------------

// ===================================================================
// CONTROL FLOW GRAPH: EDGE MANAGEMENT
// Adds a directed edge from source to destination block in the CFG.
// Handles dynamic resizing of predecessor/successor arrays.
//   - src: Source basic block
//   - dst: Destination basic block
// ===================================================================
void add_edge(BasicBlock *src, BasicBlock *dst) {
    if (!src || !dst) return;

    // Avoid duplicate edges
    for (int i = 0; i < src->num_succs; i++) {
        if (src->succs[i] == dst) return;
    }

    // Resize successor array if needed
    if (src->num_succs >= src->cap_succs) {
        src->cap_succs = src->cap_succs == 0 ? 4 : src->cap_succs * 2;
        src->succs = realloc(src->succs, src->cap_succs * sizeof(BasicBlock*));
    }
    src->succs[src->num_succs++] = dst;

    // Resize predecessor array if needed
    if (dst->num_preds >= dst->cap_preds) {
        dst->cap_preds = dst->cap_preds == 0 ? 4 : dst->cap_preds * 2;
        dst->preds = realloc(dst->preds, dst->cap_preds * sizeof(BasicBlock*));
    }
    dst->preds[dst->num_preds++] = src;
}

// ===================================================================
// BRANCH DETECTION UTILITIES
//
// FIX: Original code used case-sensitive strcmp against uppercase
// mnemonics ("JMP", "JT", etc.), but Vircon32 compiler emits lowercase
// ("jmp", "jt", "jf", "call", "ret", "hlt"). Using str_case_eq
// makes these work regardless of case.
// ===================================================================

// ===================================================================
// UNCONDITIONAL BRANCH CHECK
// Returns true if the instruction is an unconditional branch:
//   - JMP: Jump to label
//   - RET: Return from function
//   - HLT: Halt execution
// ===================================================================
bool is_unconditional_branch(AsmNode *node) {
    if (!node) return false;
    return (str_case_eq(node->mnemonic, "JMP") ||
            str_case_eq(node->mnemonic, "RET") ||
            str_case_eq(node->mnemonic, "HLT"));
}

// ===================================================================
// CONDITIONAL BRANCH CHECK
// Returns true if the instruction is a conditional branch:
//   - JT: Jump if true
//   - JF: Jump if false
// ===================================================================
bool is_conditional_branch(AsmNode *node) {
    if (!node) return false;
    return (str_case_eq(node->mnemonic, "JT") || str_case_eq(node->mnemonic, "JF"));
}

// ===================================================================
// BRANCH OR CALL CHECK
// Returns true if the instruction is any control transfer:
//   - Unconditional branches (JMP, RET, HLT)
//   - Conditional branches (JT, JF)
//   - Function calls (CALL)
// ===================================================================
// A macro call counts as a CALL: it may call anything (is_macro_call_node()).
bool is_branch_or_call(AsmNode *node) {
    return is_unconditional_branch(node) ||
           is_conditional_branch(node) ||
           (node && str_case_eq(node->mnemonic, "CALL")) ||
           is_macro_call_node(node);
}

// ===================================================================
// CFG: FIND BLOCK BY LABEL
// Searches the CFG for a block containing a specific label.
//   - cfg: Control Flow Graph
//   - label: Label name to search for
// Returns: Pointer to the BasicBlock, or NULL if not found
// ===================================================================
BasicBlock* find_block_by_label(ControlFlowGraph *cfg, const char *label) {
    for (int i = 0; i < cfg->num_blocks; i++) {
        BasicBlock *b = cfg->blocks[i];
        for (int l = 0; l < b->num_labels; l++) {
            if (strcmp(b->labels[l], label) == 0) return b;
        }
    }
    return NULL;
}

// ===================================================================
// CONTROL FLOW GRAPH CONSTRUCTION
//
// Builds a CFG from the assembly instruction list:
//   1. Creates blocks at label boundaries and branch targets
//   2. Links blocks via edges based on control flow
//   3. Handles both conditional and unconditional branches
//
// FIX: Uses str_case_eq for mnemonic matching (Vircon32 emits lowercase)
// ===================================================================
static void pin_blocks(ControlFlowGraph *cfg, AsmNode *head);

ControlFlowGraph* build_cfg(AsmNode *head) {
    ControlFlowGraph *cfg = calloc(1, sizeof(ControlFlowGraph));
    if (!head) return cfg;

    BasicBlock *current_block = NULL;
    // Cap matches BasicBlock.labels[][] in inc/dataflow.h: a run of more
    // than 16 consecutive labels on the same instruction would silently
    // drop the extras, and a jump to a dropped label would find no block
    // -- no edge -- which can starve a block of predecessors and make
    // constant propagation too optimistic (unsound).
    char pending_labels[16][128];
    int pending_label_count = 0;

    // Skip dummy head if present
    AsmNode *curr = (head->type == OP_OTHER && head->raw[0] == '\0') ? head->next : head;

    // --- PHASE 1: CREATE BASIC BLOCKS ---
    while (curr) {
        // --- Label: Start new block ---
        if (curr->type == OP_LABEL) {
            char lbl[128] = {0};
            safe_str_copy(lbl, curr->raw, sizeof(lbl));
            char *colon = strchr(lbl, ':');
            if (colon) *colon = '\0';

            if (pending_label_count < 16) {
                safe_str_copy(pending_labels[pending_label_count++], trim(lbl), sizeof(pending_labels[0]));
            }

            current_block = NULL; // Force new block creation
            curr = curr->next;
            continue;
        }

        // Skip comments/blanks
        if (curr->type == OP_OTHER && (curr->raw[0] == '\0' || curr->raw[0] == ';')) {
            curr = curr->next;
            continue;
        }

        // --- Start new block if needed ---
        if (!current_block) {
            current_block = calloc(1, sizeof(BasicBlock));
            current_block->id = cfg->num_blocks;
            current_block->first_ins = curr;

            // Attach pending labels to this block
            for (int l = 0; l < pending_label_count; l++) {
                safe_str_copy(current_block->labels[l], pending_labels[l], sizeof(current_block->labels[l]));
            }
            current_block->num_labels = pending_label_count;
            pending_label_count = 0;

            // Add to CFG
            if (cfg->num_blocks >= cfg->cap_blocks) {
                cfg->cap_blocks = cfg->cap_blocks == 0 ? 8 : cfg->cap_blocks * 2;
                cfg->blocks = realloc(cfg->blocks, cfg->cap_blocks * sizeof(BasicBlock*));
            }
            cfg->blocks[cfg->num_blocks++] = current_block;
        }

        // Update last instruction in current block
        current_block->last_ins = curr;

        // --- Block terminator: branch or call ---
        if (is_branch_or_call(curr)) {
            current_block = NULL; // Next instruction starts new block
        }

        curr = curr->next;
    }

    // BUG FIX: labels at the very end of the file (no instruction follows
    // them) never got attached to any block, so a jump to such a label
    // found no target block and produced no CFG edge -- starving the real
    // destination of predecessors and letting constant propagation draw
    // overly optimistic conclusions. Register a final empty block to
    // carry them.
    if (pending_label_count > 0) {
        BasicBlock *tail = calloc(1, sizeof(BasicBlock));
        tail->id = cfg->num_blocks;
        for (int l = 0; l < pending_label_count; l++) {
            safe_str_copy(tail->labels[l], pending_labels[l], sizeof(tail->labels[l]));
        }
        tail->num_labels = pending_label_count;
        if (cfg->num_blocks >= cfg->cap_blocks) {
            cfg->cap_blocks = cfg->cap_blocks == 0 ? 8 : cfg->cap_blocks * 2;
            cfg->blocks = realloc(cfg->blocks, cfg->cap_blocks * sizeof(BasicBlock*));
        }
        cfg->blocks[cfg->num_blocks++] = tail;
    }

    // --- PHASE 2: ADD CONTROL FLOW EDGES ---
    for (int i = 0; i < cfg->num_blocks; i++) {
        BasicBlock *block = cfg->blocks[i];
        AsmNode *term = block->last_ins;

        if (!term) continue;

        // FIX: Use str_case_eq for case-insensitive matching
        if (str_case_eq(term->mnemonic, "JMP")) {
            // Unconditional jump: edge to target label
            BasicBlock *target = find_block_by_label(cfg, term->dst_op.raw);
            if (target) add_edge(block, target);
        }
        else if (is_conditional_branch(term)) {
            // Conditional branch: edge to target AND fallthrough
            BasicBlock *target = find_block_by_label(cfg, term->src_op.raw);
            if (target) add_edge(block, target);
            if (i + 1 < cfg->num_blocks) add_edge(block, cfg->blocks[i + 1]); // Fallthrough
        }
        else if (str_case_eq(term->mnemonic, "CALL")) {
            // Function call: edge to next block (return continues sequentially)
            if (i + 1 < cfg->num_blocks) add_edge(block, cfg->blocks[i + 1]);
        }
        else if (str_case_eq(term->mnemonic, "RET") || str_case_eq(term->mnemonic, "HLT")) {
            // End of execution path: no successors
        }
        else {
            // Non-branch: edge to next block (fallthrough)
            if (i + 1 < cfg->num_blocks) add_edge(block, cfg->blocks[i + 1]);
        }
    }

    pin_blocks(cfg, (head->type == OP_OTHER && head->raw[0] == '\0') ? head : NULL);
    return cfg;
}

// -------------------------------------------------------------------
// Entries the edges above do not describe. The CFG only has jump and
// fall-through edges, so a block that control also reaches some other way
// must not take its entry state from its CFG predecessors alone:
//   - a label that is the target of a direct CALL (a function entry: the
//     caller's registers arrive with it -- and code above it may also fall
//     into it, as in "f0: MOV R6,5 / f1: MOV R2,R6" with "CALL f1" elsewhere);
//   - a label whose name appears anywhere except as the target of a
//     JMP/JT/JF/CALL ("MOV R0, L", "pointer L", "%define X L"): its address
//     is taken, so a computed JMP/CALL can reach it;
//   - the first block of the program (where the boot starts it);
//   - a block with no predecessor at all (nothing in the CFG explains how it
//     runs; if it is dead, being pessimistic costs nothing).
// Such a block is "pinned": every register is VAL_BOTTOM on entry, whatever
// its predecessors say (propagate_constants_cfg).
// -------------------------------------------------------------------
typedef struct { AsmNode *n; const char *target; bool *pin; } PinScan;

static void pin_token(LoopLabel *l, const char *tok, void *arg) {
    PinScan *ps = arg;
    bool plain_jump = ps->target && strcmp(tok, ps->target) == 0 &&
                      (ps->n->type == OP_JMP || ps->n->type == OP_JT || ps->n->type == OP_JF);
    if (!plain_jump) ps->pin[l - g_loop_labels] = true;   // CALL target, or address taken
}

static void pin_blocks(ControlFlowGraph *cfg, AsmNode *head) {
    if (!head) {                       // not the parser's dummy head: no label table, pin everything
        for (int i = 0; i < cfg->num_blocks; i++) cfg->blocks[i]->pinned = true;
        return;
    }
    loop_labels_build(head);
    bool *pin = calloc((size_t)g_loop_labels_n + 1, sizeof(bool));
    for (AsmNode *n = head->next; n; n = n->next) {
        if (n->type == OP_LABEL || n->debug_note) continue;
        char buf[128];
        PinScan ps = { n, NULL, pin };
        if (n->type == OP_JMP || n->type == OP_JT || n->type == OP_JF) ps.target = loop_jump_target(n, buf, sizeof(buf));
        loop_label_tokens_all(n, pin_token, &ps);
    }
    for (int i = 0; i < cfg->num_blocks; i++) {
        BasicBlock *b = cfg->blocks[i];
        b->pinned = (i == 0) || b->num_preds == 0;
        for (int k = 0; k < b->num_labels && !b->pinned; k++) {
            LoopLabel *l = loop_label_find(b->labels[k]);
            if (!l || l->duplicate || pin[l - g_loop_labels]) b->pinned = true;
        }
    }
    free(pin);
    loop_labels_free();
}

// ===================================================================
// CFG EXPORT TO DOT
// Exports the CFG in Graphviz DOT format for visualization.
//   - filename: Output .dot file path
//   - cfg: Control Flow Graph to export
// ===================================================================
void export_cfg_to_dot(const char *filename, ControlFlowGraph *cfg) {
    FILE *fp = v32opt_fopen_out(filename, "w");
    if (!fp) return;

    fprintf(fp, "digraph Vircon32_CFG {\n");
    fprintf(fp, "    node [shape=box, fontname=\"Courier\"];\n\n");

    // --- Export each block ---
    for (int i = 0; i < cfg->num_blocks; i++) {
        BasicBlock *b = cfg->blocks[i];

        // Block header with labels
        fprintf(fp, "    block_%d [label=\"Block %d", b->id, b->id);
        if (b->num_labels > 0) {
            fprintf(fp, " (");
            for (int l = 0; l < b->num_labels; l++) {
                fprintf(fp, "%s%s", b->labels[l], (l < b->num_labels - 1) ? ", " : "");
            }
            fprintf(fp, ")");
        }
        fprintf(fp, "\\n----------------\\n");

        // Block instructions
        for (AsmNode *ins = b->first_ins; ins != NULL; ins = ins->next) {
            fprintf(fp, "%s\\n", ins->raw);
            if (ins == b->last_ins) break;
        }
        fprintf(fp, "\"];\n");

        // Edges to successors
        for (int s = 0; s < b->num_succs; s++) {
            fprintf(fp, "    block_%d -> block_%d;\n", b->id, b->succs[s]->id);
        }
    }

    fprintf(fp, "}\n");
    fclose(fp);
}

// ===================================================================
// CFG MEMORY CLEANUP
// Frees all memory allocated for a Control Flow Graph.
//   - cfg: CFG to free
// ===================================================================
void free_cfg(ControlFlowGraph *cfg) {
    if (!cfg) return;
    for (int i = 0; i < cfg->num_blocks; i++) {
        free(cfg->blocks[i]->preds);
        free(cfg->blocks[i]->succs);
        free(cfg->blocks[i]);
    }
    free(cfg->blocks);
    free(cfg);
}

// ===================================================================
// CONSTANT PROPAGATION: LATTICE MERGE
// Merges two register states according to lattice semantics:
//   - VAL_TOP (unknown) is identity element
//   - VAL_BOTTOM (conflicting) absorbs all
//   - VAL_CONST merges only if both are CONST with same value
//   - Otherwise results in VAL_BOTTOM
// ===================================================================
RegState merge_reg(RegState a, RegState b) {
    if (a.type == VAL_TOP) return b;
    if (b.type == VAL_TOP) return a;
    if (a.type == VAL_BOTTOM || b.type == VAL_BOTTOM) return (RegState){VAL_BOTTOM, 0};
    if (a.type == VAL_CONST && b.type == VAL_CONST && a.val == b.val) return a;
    return (RegState){VAL_BOTTOM, 0};
}

// ===================================================================
// SYMBOLIC IMMEDIATE CHECK
// parse_operand() maps any bare symbol it doesn't recognize (a jump
// label, or a %define'd constant name like BOXED_BOOLEAN/BOXED_NIL) to
// MODE_IMMEDIATE with .immediate forced to 0, since there's no numeric
// value to resolve at parse time -- the real value is only known to the
// assembler. Constant-tracking code must NEVER treat that fabricated 0
// as a real value; doing so silently corrupts any fold that depends on
// it (e.g. "IADD Rd, BOXED_BOOLEAN" would be folded as "Rd += 0").
// ===================================================================
static bool is_symbolic_immediate(const Operand *op) {
    if (!op || op->mode != MODE_IMMEDIATE) return false;
    if (!op->raw[0]) return false;
    if (!(isalpha((unsigned char)op->raw[0]) || op->raw[0] == '_')) return false;
    // A symbol naming an integer %define has a real, known value.
    if (is_numeric_immediate(op)) return false;
    return true;
}

// MOVS / SETS / CMPS change CR, SR and DR (R11..R13) without naming them, and an instruction may name
// those three by their aliases, which parse as symbols ("MOV CR, 5"): forget what is known about them.
static void forget_string_regs(const AsmNode *node, BlockState *st) {
    bool all = node->type == OP_MOVS || node->type == OP_SETS || node->type == OP_CMPS;
    for (int r = 11; r <= 13; r++) {
        bool hit = all;
        if (!hit && node->has_dst && node->dst_op.mode == MODE_IMMEDIATE &&
            node->type != OP_JMP && node->type != OP_CALL && node->type != OP_PUSH && node->type != OP_OUT) {
            static const char *alias[3] = { "CR", "SR", "DR" };
            hit = str_case_eq(node->dst_op.raw, alias[r - 11]);
        }
        if (hit) st->regs[r] = (RegState){VAL_BOTTOM, 0};
    }
}

// ===================================================================
// CONSTANT PROPAGATION: TRANSFER FUNCTION
// Applies the effect of a basic block's instructions to the state.
//   - block: Basic block to process
// Returns: true if the block's output state changed
//
// FIXES:
//   - CALL invalidates ALL registers (R0-R15) - a called function may
//     overwrite any register, and we have no interprocedural info
//   - MOV/IADD now check dst_op.mode == MODE_REG to avoid treating
//     indirect operands (e.g., [BP+2]) as register writes
//   - Float immediates (e.g., "0.500000") are flagged as is_float in
//     parse_operand and must NOT be treated as VAL_CONST here
//   - Any instruction writing to a register that isn't MOV/IADD
//     (ISUB, IMUL, IDIV, comparisons, etc.) invalidates that register
// ===================================================================
bool apply_transfer_function(BasicBlock *block) {
    BlockState current = block->in_state;

    for (AsmNode *node = block->first_ins; node != NULL; node = node->next) {
        // --- CALL: Invalidate all registers ---
        // A function call may modify any register (especially R0 for return value).
        // Without interprocedural analysis, we must assume the worst.
        // A macro call (is_macro_call_node()) is code v32opt cannot see: the same.
        if (str_case_eq(node->mnemonic, "CALL") || is_macro_call_node(node)) {
            for (int r = 0; r < 16; r++) {
                current.regs[r] = (RegState){VAL_BOTTOM, 0};
            }
            if (node == block->last_ins) break;
            continue;
        }

        // --- MOV: Register-to-register or immediate ---
        if (node->type == OP_MOV && node->dst_op.mode == MODE_REG) {
            int dst_reg = get_reg_index(node->dst_op.reg);
            if (dst_reg >= 0) {
                if (node->src_op.mode == MODE_IMMEDIATE && !node->src_op.is_float) {
                    if (is_symbolic_immediate(&node->src_op)) {
                        current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                    } else {
                        current.regs[dst_reg] = (RegState){VAL_CONST, node->src_op.immediate};
                    }
                } else if (node->src_op.mode == MODE_REG) {
                    int src_reg = get_reg_index(node->src_op.reg);
                    current.regs[dst_reg] = (src_reg >= 0) ? current.regs[src_reg] : (RegState){VAL_BOTTOM, 0};
                } else {
                    current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                }
            }
        }

        // --- IADD: Register addition ---
        else if (node->type == OP_IADD && node->dst_op.mode == MODE_REG) {
            int dst_reg = get_reg_index(node->dst_op.reg);
            if (dst_reg >= 0) {
                RegState dst_st = current.regs[dst_reg];
                // FIX: Float immediate guard, AND symbolic immediate guard
                // (see is_symbolic_immediate() -- without this, "IADD Rd,
                // BOXED_BOOLEAN" was folded as "Rd += 0").
                RegState src_st;
                if (node->src_op.mode == MODE_IMMEDIATE && !node->src_op.is_float &&
                    !is_symbolic_immediate(&node->src_op)) {
                    src_st = (RegState){VAL_CONST, node->src_op.immediate};
                } else if (node->src_op.mode == MODE_REG) {
                    src_st = current.regs[get_reg_index(node->src_op.reg)];
                } else {
                    src_st = (RegState){VAL_BOTTOM, 0};
                }

                if (dst_st.type == VAL_CONST && src_st.type == VAL_CONST) {
                    {
                    // Track the sum only while it stays a writable literal
                    // (see fits_int_literal); an overflowing add is unknown.
                    long long sum = (long long)dst_st.val + src_st.val;
                    current.regs[dst_reg] = fits_int_literal(sum)
                        ? (RegState){VAL_CONST, (int)sum}
                        : (RegState){VAL_BOTTOM, 0};
                }
                } else {
                    current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                }
            }
        }

        // --- All other register-writing instructions ---
        else if (node->has_dst && node->dst_op.mode == MODE_REG && node->type != OP_PUSH) {
            int dst_reg = get_reg_index(node->dst_op.reg);
            if (dst_reg >= 0) {
                current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
            }
        }

        forget_string_regs(node, &current);
        if (node == block->last_ins) break;
    }

    bool changed = memcmp(&block->out_state, &current, sizeof(BlockState)) != 0;
    block->out_state = current;
    return changed;
}

// ===================================================================
// CONSTANT PROPAGATION: WORKLIST ALGORITHM
// Propagates constants through the CFG using a worklist algorithm:
//   1. Initialize all blocks' in-state to VAL_TOP
//   2. For each block, merge out-states from all predecessors
//   3. Apply transfer function to compute new out-state
//   4. If out-state changed, add successors to worklist
//   5. Repeat until no changes (fixed point)
// ===================================================================
void propagate_constants_cfg(ControlFlowGraph *cfg) {
    if (!cfg || cfg->num_blocks == 0) return;

    bool *in_worklist = calloc(cfg->num_blocks, sizeof(bool));
    int *worklist = malloc(cfg->num_blocks * sizeof(int));
    int worklist_size = 0;

    // Initialize worklist with all blocks
    for (int i = 0; i < cfg->num_blocks; i++) {
        worklist[worklist_size++] = i;
        in_worklist[i] = true;
    }

    while (worklist_size > 0) {
        int b_idx = worklist[--worklist_size];
        in_worklist[b_idx] = false;
        BasicBlock *block = cfg->blocks[b_idx];

        // Compute in-state: merge all predecessor out-states
        BlockState new_in;
        for (int r = 0; r < 16; r++)
            new_in.regs[r] = block->pinned ? (RegState){VAL_BOTTOM, 0} : (RegState){VAL_TOP, 0};

        for (int p = 0; p < block->num_preds && !block->pinned; p++) {
            BasicBlock *pred = block->preds[p];
            for (int r = 0; r < 16; r++) {
                new_in.regs[r] = merge_reg(new_in.regs[r], pred->out_state.regs[r]);
            }
        }
        block->in_state = new_in;

        // Apply transfer function and propagate if changed
        if (apply_transfer_function(block)) {
            for (int s = 0; s < block->num_succs; s++) {
                int succ_id = block->succs[s]->id;
                if (!in_worklist[succ_id]) {
                    worklist[worklist_size++] = succ_id;
                    in_worklist[succ_id] = true;
                }
            }
        }
    }

    free(in_worklist);
    free(worklist);
}

// ===================================================================
// CONSTANT FOLDING: APPLY PROPAGATED CONSTANTS
// Replaces register operands with constant values where possible.
// Uses the results of propagate_constants_cfg() to fold:
//   - MOV R1, R2 → MOV R1, const (if R2 has known constant value)
//   - Updates the raw text to reflect the folded constant
//
// FIXES:
//   - Same CALL invalidation as apply_transfer_function
//   - Same mode checks for indirect operands
//   - Same float immediate guards
//   - Has its own register state tracking (must mirror transfer function)
// ===================================================================
int fold_constants_cfg(ControlFlowGraph *cfg) {
    int optimizations = 0;
    if (!cfg) return 0;

    for (int i = 0; i < cfg->num_blocks; i++) {
        BasicBlock *block = cfg->blocks[i];
        BlockState current = block->in_state;

        for (AsmNode *node = block->first_ins; node != NULL; node = node->next) {
            // --- CALL: Invalidate all registers ---
            if (str_case_eq(node->mnemonic, "CALL") || is_macro_call_node(node)) {   // or a macro call
                for (int r = 0; r < 16; r++) {
                    current.regs[r] = (RegState){VAL_BOTTOM, 0};
                }
                if (node == block->last_ins) break;
                continue;
            }

            // === FIX: Skip folding boxed-tagging ops (OR/AND/IADD with
            // BOXED_*) -- is_boxed_tagging() was widened past OR-only; see
            // tools.c patch. ===
            if (is_lua_mode() && is_boxed_tagging(node)) {
                if (node->dst_op.mode == MODE_REG) {
                    int dst_reg = get_reg_index(node->dst_op.reg);
                    if (dst_reg >= 0) {
                        current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                    }
                }
                if (node == block->last_ins) break;
                continue;
            }

            // === FIX: Skip MOV with label immediates ===
            if (node->type == OP_MOV && node->dst_op.mode == MODE_REG &&
                node->src_op.mode == MODE_IMMEDIATE) {
                if (is_symbolic_immediate(&node->src_op)) {
                    int dst_reg = get_reg_index(node->dst_op.reg);
                    if (dst_reg >= 0) {
                        current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                    }
                    if (node == block->last_ins) break;
                    continue;
                }
            }

            // --- MOV R1, R2: Fold if R2 is constant ---
            if (node->type == OP_MOV && node->dst_op.mode == MODE_REG) {
                if (node->src_op.mode == MODE_REG) {
                    int src_reg = get_reg_index(node->src_op.reg);
                    if (src_reg >= 0) {
                        RegState src_st = current.regs[src_reg];
                        if (src_st.type == VAL_CONST && fits_int_literal(src_st.val) &&
                            trigger_allowed()) {
                            node->src_op.mode = MODE_IMMEDIATE;
                            node->src_op.immediate = src_st.val;
                            snprintf(node->src_op.raw, sizeof(node->src_op.raw), "%d", src_st.val);
                            node_set_rawf(node, "    MOV %s, %d",
                                     node->dst_op.raw, src_st.val);
                            optimizations++;
                        }
                    }
                }
            }

            // --- Update state for MOV (mirrors apply_transfer_function) ---
            if (node->type == OP_MOV && node->dst_op.mode == MODE_REG) {
                int dst_reg = get_reg_index(node->dst_op.reg);
                if (dst_reg >= 0) {
                    if (node->src_op.mode == MODE_IMMEDIATE && !node->src_op.is_float) {
                        // FIX: Don't track labels
                        if (is_symbolic_immediate(&node->src_op)) {
                            current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                        } else {
                            current.regs[dst_reg] = (RegState){VAL_CONST, node->src_op.immediate};
                        }
                    } else if (node->src_op.mode == MODE_REG) {
                        int src_reg = get_reg_index(node->src_op.reg);
                        current.regs[dst_reg] = (src_reg >= 0) ? current.regs[src_reg] : (RegState){VAL_BOTTOM, 0};
                    } else {
                        current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                    }
                }
            }
            // --- Update state for IADD ---
            else if (node->type == OP_IADD && node->dst_op.mode == MODE_REG) {
                int dst_reg = get_reg_index(node->dst_op.reg);
                if (dst_reg >= 0) {
                    RegState dst_st = current.regs[dst_reg];
                    // FIX: same symbolic-immediate guard as apply_transfer_function()
                    // -- without it, "IADD Rd, BOXED_BOOLEAN" was folded as "Rd += 0".
                    RegState src_st;
                    if (node->src_op.mode == MODE_IMMEDIATE && !node->src_op.is_float &&
                        !is_symbolic_immediate(&node->src_op)) {
                        src_st = (RegState){VAL_CONST, node->src_op.immediate};
                    } else if (node->src_op.mode == MODE_REG) {
                        src_st = current.regs[get_reg_index(node->src_op.reg)];
                    } else {
                        src_st = (RegState){VAL_BOTTOM, 0};
                    }
                    if (dst_st.type == VAL_CONST && src_st.type == VAL_CONST) {
                        {
                    // Track the sum only while it stays a writable literal
                    // (see fits_int_literal); an overflowing add is unknown.
                    long long sum = (long long)dst_st.val + src_st.val;
                    current.regs[dst_reg] = fits_int_literal(sum)
                        ? (RegState){VAL_CONST, (int)sum}
                        : (RegState){VAL_BOTTOM, 0};
                }
                    } else {
                        current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                    }
                }
            }
            // --- Invalidate for all other register-writing instructions ---
            else if (node->has_dst && node->dst_op.mode == MODE_REG && node->type != OP_PUSH) {
                int dst_reg = get_reg_index(node->dst_op.reg);
                if (dst_reg >= 0) {
                    current.regs[dst_reg] = (RegState){VAL_BOTTOM, 0};
                }
            }

            forget_string_regs(node, &current);
            if (node == block->last_ins) break;
        }
    }

    return optimizations;
}
