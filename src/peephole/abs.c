#include "v32opt.h"
#include "loops.h"

// ===================================================================
// PEEPHOLE: absolute value written as a branch   (-fpeephole-abs, -O1)
//
//   MOV  Rt, Rx          (or MOV Rx, Rt: either way Rt == Rx here)
//   ILT  Rt, 0           (ILE / JF,  IGE / JT,  IGT / JT)
//   JF   Rt, done
//   ISGN Rx              (or IMUL Rx, -1)
// done:
//
// becomes "MOV ... / IABS Rx / done:": one instruction and no branch.
//
// and the same on a word of the frame, as unpromoted code has it:
//
//   MOV  Rt, [BP+n]
//   ILT  Rt, 0
//   JF   Rt, done
//   MOV  Ra, [BP+n]      ->    MOV  Ra, [BP+n]
//   ISGN Ra                    IABS Ra
//   MOV  [BP+n], Ra            MOV  [BP+n], Ra
// done:                      (Ra and Rt dead after; the first MOV is then dead)
//
// The word is now written on both paths, with the value it already had when
// it was not negative. Only [BP+n], which is always writable, qualifies.
//
// SOUNDNESS. Integer only: the branch negates exactly the values below
// zero (and, for ILE/IGT, zero, which negates to itself), so Rx ends as
// IABS Rx on every 32-bit value, INT_MIN included (it negates to itself
// both ways). The float form (FLT / FSGN) is NOT rewritten: it differs
// from FABS on -0.0 and on NaNs. The compare's boolean in Rt is no longer
// made, so Rt must be dead after the negation (Rt and Rx are different
// registers). Nothing may enter between the copy and the negation: no
// label there.
//
// The label is removed when the branch was its only use (not in Lua mode),
// so the cleanup passes can see across it. TRIGGER CAP: one slot per rewrite.
// ===================================================================

static AsmNode *code_before(AsmNode *n)        // previous non-comment node, NULL at a label / directive
{
    for (n = n->prev; n && loop_is_comment(n); n = n->prev) ;
    return (n && n->type != OP_LABEL && n->type != OP_OTHER) ? n : NULL;
}

static bool is_int_imm(const Operand *op, long want)
{
    return op->mode == MODE_IMMEDIATE && !op->is_float && is_numeric_immediate(op) &&
           (long)op->immediate == want;
}

static bool copies(const AsmNode *n, const char *d, const char *s)
{
    return n->type == OP_MOV && n->has_dst && n->has_src &&
           n->dst_op.mode == MODE_REG && n->src_op.mode == MODE_REG &&
           str_case_eq(n->dst_op.reg, d) && str_case_eq(n->src_op.reg, s);
}

static bool bp_word(const Operand *op)
{
    return op->mode == MODE_INDIRECT && str_case_eq(op->reg, "BP");
}

static bool same_bp_word(const Operand *a, const Operand *b)
{
    return bp_word(a) && bp_word(b) && a->offset == b->offset;
}

// "MOV Rd, [BP+n]"
static bool loads_bp(const AsmNode *n, const char *rd)
{
    return n && n->type == OP_MOV && n->has_dst && n->has_src && n->dst_op.mode == MODE_REG &&
           str_case_eq(n->dst_op.reg, rd) && bp_word(&n->src_op);
}

// The label 'done' right after n (only comments and labels between), or NULL.
static AsmNode *label_after(const AsmNode *n, const char *done)
{
    for (AsmNode *p = n->next; p; p = p->next) {
        if (p->type == OP_LABEL) {
            char nm[128];
            get_label_name(p, nm, sizeof(nm));
            if (strcmp(nm, done) == 0) return p;
        } else if (!loop_is_comment(p)) break;
    }
    return NULL;
}

int peephole_abs(AsmNode *head)
{
    if (!head) return 0;
    int optimizations = 0;
    loop_labels_build_all(head);
    liveness_begin(head);

    for (AsmNode *cmp = head->next; cmp; cmp = cmp->next) {
        if (cmp->type != OP_ILT && cmp->type != OP_ILE && cmp->type != OP_IGE && cmp->type != OP_IGT) continue;
        if (!cmp->has_dst || !cmp->has_src || cmp->dst_op.mode != MODE_REG || !is_int_imm(&cmp->src_op, 0)) continue;
        const char *rt = cmp->dst_op.reg;

        AsmNode *br = loop_next_code(cmp);
        OpType want = (cmp->type == OP_ILT || cmp->type == OP_ILE) ? OP_JF : OP_JT;
        if (!br || br->type != want || !br->has_dst || br->dst_op.mode != MODE_REG ||
            !str_case_eq(br->dst_op.reg, rt)) continue;
        char tbuf[128];
        const char *done = loop_jump_target(br, tbuf, sizeof(tbuf));
        if (!done) continue;

        AsmNode *neg = loop_next_code(br), *load = NULL, *store = NULL;
        AsmNode *mv = code_before(cmp);
        if (!neg || !mv) continue;
        // the frame-word form: load it again, negate, store it back
        if (neg->type == OP_MOV && neg->has_dst && neg->dst_op.mode == MODE_REG &&
            loads_bp(neg, neg->dst_op.reg) && loads_bp(mv, rt) && same_bp_word(&mv->src_op, &neg->src_op)) {
            load = neg;
            neg = loop_next_code(load);
            store = neg ? loop_next_code(neg) : NULL;
            if (!store || store->type != OP_MOV || !store->has_src || store->src_op.mode != MODE_REG ||
                !same_bp_word(&store->dst_op, &load->src_op) ||
                !str_case_eq(store->src_op.reg, load->dst_op.reg)) continue;
        }
        if (!neg || !neg->has_dst || neg->dst_op.mode != MODE_REG) continue;
        if (!(neg->type == OP_ISGN ||
              (neg->type == OP_IMUL && neg->has_src && is_int_imm(&neg->src_op, -1)))) continue;
        const char *rx = neg->dst_op.reg;
        if (str_case_eq(rx, "SP") || str_case_eq(rx, "BP")) continue;
        if (load) {
            if (!str_case_eq(rx, load->dst_op.reg)) continue;
        } else if (str_case_eq(rx, rt) || !(copies(mv, rt, rx) || copies(mv, rx, rt))) {
            continue;
        }

        AsmNode *last = load ? store : neg;            // the branch skips exactly up to here
        AsmNode *label = label_after(last, done);
        if (!label || !last->next || !reg_dead_from(last->next, rt)) continue;
        if (load && !reg_dead_from(last->next, rx)) continue;
        if (node_is_volatile(cmp) || node_is_volatile(neg) || node_is_volatile(mv) ||
            (load && (node_is_volatile(load) || node_is_volatile(store))) || !trigger_allowed()) continue;

        char raw[64], reg[16];
        safe_str_copy(reg, rx, sizeof(reg));
        snprintf(raw, sizeof(raw), "    IABS %s", reg);
        AsmNode *abs_node = create_node(raw, OP_IABS, "IABS", reg, NULL);
        srcmarks_inherit(abs_node, neg);
        LoopLabel *l = loop_label_find(done);
        bool drop_label = l && !l->duplicate && l->refs == 1 && !is_lua_mode() &&
                          strncmp(done, "__function_", 11) != 0;
        insert_debug_comment(neg->prev, OPT_PEEPHOLE_ABS, neg->raw);
        loop_link_before(neg, abs_node);
        remove_node(neg);
        insert_debug_comment(cmp->prev, OPT_PEEPHOLE_ABS, cmp->raw);
        AsmNode *resume = cmp->prev;
        insert_debug_comment(br->prev, OPT_PEEPHOLE_ABS, br->raw);
        remove_node(cmp);
        remove_node(br);
        if (drop_label) {
            l->refs = 0;
            remove_node(label);
        }
        optimizations++;
        cmp = resume;
    }

    liveness_end();
    loop_labels_free();
    return optimizations;
}
