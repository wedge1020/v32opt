#include "v32opt.h"
#include "loops.h"

// ===================================================================
// LOOP-INVARIANT CODE MOTION   (-floop-hoist, -O3)
//
// A "chain" is a MOV/LEA into a register followed by operations on that
// register, all of whose inputs stay the same for the whole loop:
//
//   start:  ...                            MOV  R8, [BP+3]     ; once
//           MOV  R2, [BP+3]                IMUL R8, 7
//           IMUL R2, 7          ->   start:  ...
//           IADD R1, R2                     IADD R1, R8
//           ...
//           JMP  start
//
// Every instruction costs one cycle, so a chain is worth moving only when
// the loop ends up with fewer instructions:
//
//   move   the chain's register Rd is written nowhere else in the loop and
//          is dead at the loop's start: the chain goes in front of the loop
//          as it is.
//   fold   Rd is a temporary that is reused: the chain is computed into a
//          free register Rf in front of the loop, and the one instruction
//          that consumes it (right after the chain, Rd dead after it) reads
//          Rf instead. The chain is gone.
//   copy   as fold, but Rd is needed later: the chain (two instructions or
//          more) becomes "MOV Rd, Rf".
//
// Identical chains in one loop (the copies of an unrolled body) are handled
// together: one computation in front serves them all.
//
// SOUNDNESS.
//   * The loop: from a label to a backward JMP/JT/JF that names it; the
//     label has no other reference, labels inside have no reference from
//     outside, so everything entering the loop falls in from the front.
//     No CALL, computed jump, string instruction or directive inside.
//   * Inputs of a chain: immediates, registers nothing in the loop writes,
//     and [BP+n] words in a loop that writes no memory at all (no store,
//     no PUSH) and not BP.
//   * Operations: only ones that cannot fault, since the front of the loop
//     runs even when the body never does. No division by anything but a
//     non-zero, non -1 integer constant, no LOG/POW/ACOS/ATAN2, no memory
//     but [BP+n], no IN.
//   * "move" keeps every read of Rd seeing the same value: no path from the
//     loop's start reads Rd before the chain has written it (dead at start).
//   * Rf follows promote-loops' register rules (promote_pick_loop_register):
//     not mentioned in the loop, dead at its start, already saved by the
//     function or saved with a new PUSH/POP.
// Loops the profile calls cold are left alone. Inner loops come first (their
// back edge is first in the text), so a chain can move out twice.
//
// TRIGGER CAP: one slot per group of identical chains. Runs once, after
// loop-unroll-partial (whose guard computes "n - 3" every four rounds) and
// before loop-invert (main.c). The remainder loop that partial unrolling
// leaves has two references to its label and is not touched.
// ===================================================================

#define LH_MAX_CHAIN   16
#define LH_MAX_REGS     3        // new registers per loop
#define LH_MAX_COPIES   16       // identical chains handled together

static int reg_num(const char *r)                  // R0..R10 by name, else -1
{
    if (!r || toupper((unsigned char)r[0]) != 'R') return -1;
    int i = get_reg_index(r);
    return (i >= 0 && i <= 10) ? i : -1;
}

typedef struct {
    AsmNode *start, *back;
    bool     writes_memory, writes_bp;
} Loop;

static bool written_in_loop(const Loop *lp, const char *r, AsmNode *const *skip, int nskip)
{
    for (AsmNode *n = lp->start; n; n = n->next) {
        if (n->type != OP_LABEL && n->type != OP_OTHER && modifies_register(n, r)) {
            bool skipped = false;
            for (int i = 0; i < nskip; i++) if (skip[i] == n) skipped = true;
            if (!skipped) return true;
        }
        if (n == lp->back) break;
    }
    return false;
}

static bool pure_op(const AsmNode *n)
{
    switch (n->type) {
        case OP_IADD: case OP_ISUB: case OP_IMUL: case OP_ISGN: case OP_IMIN: case OP_IMAX: case OP_IABS:
        case OP_FADD: case OP_FSUB: case OP_FMUL: case OP_FSGN: case OP_FMIN: case OP_FMAX: case OP_FABS:
        case OP_AND:  case OP_OR:   case OP_XOR:  case OP_NOT:  case OP_BNOT: case OP_SHL:
        case OP_IEQ:  case OP_INE:  case OP_IGT:  case OP_IGE:  case OP_ILT:  case OP_ILE:
        case OP_FEQ:  case OP_FNE:  case OP_FGT:  case OP_FGE:  case OP_FLT:  case OP_FLE:
        case OP_CIF:  case OP_CFI:  case OP_CIB:  case OP_CFB:
        case OP_FLR:  case OP_CEIL: case OP_ROUND: case OP_SIN:
            return true;
        case OP_IDIV: case OP_IMOD:
            return n->has_src && n->src_op.mode == MODE_IMMEDIATE && !n->src_op.is_float &&
                   is_numeric_immediate(&n->src_op) && n->src_op.immediate != 0 && n->src_op.immediate != -1;
        default:
            return false;
    }
}

// Is this source operand the same on every iteration? (rd: the chain's own register)
static bool invariant_input(const Loop *lp, const Operand *op, const char *rd, bool is_lea)
{
    if (op->mode == MODE_IMMEDIATE) return true;
    if (op->mode == MODE_REG)
        return reg_num(op->reg) >= 0 && !str_case_eq(op->reg, rd) && !written_in_loop(lp, op->reg, NULL, 0);
    if (op->mode == MODE_INDIRECT && str_case_eq(op->reg, "BP"))
        return !lp->writes_bp && (is_lea || !lp->writes_memory);
    return false;
}

// The chain starting at n (comments may sit between its instructions); 0 if none.
static int find_chain(const Loop *lp, AsmNode *n, AsmNode **chain)
{
    if ((n->type != OP_MOV && n->type != OP_LEA) || !n->has_dst || !n->has_src ||
        n->dst_op.mode != MODE_REG || reg_num(n->dst_op.reg) < 0 || node_is_volatile(n)) return 0;
    if (n->type == OP_LEA && n->src_op.mode != MODE_INDIRECT) return 0;
    const char *rd = n->dst_op.reg;
    if (!invariant_input(lp, &n->src_op, rd, n->type == OP_LEA)) return 0;
    int len = 0;
    chain[len++] = n;
    for (AsmNode *p = loop_next_code(n); p && p != lp->back && len < LH_MAX_CHAIN; p = loop_next_code(p)) {
        if (p->type == OP_LABEL || p->type == OP_OTHER || !pure_op(p) || node_is_volatile(p)) break;
        if (!p->has_dst || p->dst_op.mode != MODE_REG || !str_case_eq(p->dst_op.reg, rd)) break;
        if (p->has_src && !invariant_input(lp, &p->src_op, rd, false)) break;
        chain[len++] = p;
    }
    return len;
}

static void rebuild(AsmNode *n)
{
    if (n->has_dst && n->has_src) node_set_rawf(n, "    %s %s, %s", n->mnemonic, n->dst_op.raw, n->src_op.raw);
    else                          node_set_rawf(n, "    %s %s", n->mnemonic, n->dst_op.raw);
}

// The instruction after the chain, if it reads Rd only as its register source and Rd dies there.
static AsmNode *consumer(const Loop *lp, AsmNode *last, const char *rd)
{
    AsmNode *u = loop_next_code(last);
    if (!u || u == lp->back || u->type == OP_LABEL || u->type == OP_OTHER || node_is_volatile(u)) return NULL;
    if (!(u->type == OP_MOV || pure_op(u) || u->type == OP_IDIV || u->type == OP_IMOD ||
          u->type == OP_FDIV || u->type == OP_FMOD)) return NULL;
    if (!u->has_dst || !u->has_src || u->src_op.mode != MODE_REG || !str_case_eq(u->src_op.reg, rd)) return NULL;
    if (u->dst_op.mode == MODE_REG && str_case_eq(u->dst_op.reg, rd)) return NULL;
    if (u->dst_op.mode == MODE_INDIRECT && str_case_eq(u->dst_op.reg, rd)) return NULL;
    if (!u->next || !reg_dead_from(u->next, rd)) return NULL;
    return u;
}

static void take_out(AsmNode *n)
{
    insert_debug_comment(n->prev, OPT_LOOP_HOIST, n->raw);
    remove_node(n);
}

// A copy of chain[0..len-1] in front of the loop, into register rf (NULL: unchanged).
static void emit_front(const Loop *lp, AsmNode **chain, int len, const char *rf)
{
    for (int i = 0; i < len; i++) {
        AsmNode *c = clone_node(chain[i]);
        if (rf) {
            c->dst_op = parse_operand(rf);
            rebuild(c);
        }
        loop_link_before(lp->start, c);
    }
}

static bool check_loop(Loop *lp)
{
    for (AsmNode *n = lp->start; n; n = n->next) {
        if (n->type == OP_LABEL) {
            if (n != lp->start) {
                char nm[128];
                get_label_name(n, nm, sizeof(nm));
                LoopLabel *l = loop_label_find(nm);
                if (!l || l->duplicate) return false;
                int inside = 0;
                for (AsmNode *q = lp->start; q; q = q->next) {
                    if (q->type != OP_LABEL && !q->debug_note && loop_mentions_reg(q, nm)) inside++;
                    if (q == lp->back) break;
                }
                if (inside != l->refs) return false;
            }
        } else if (!loop_is_comment(n)) {
            if (n->type == OP_OTHER || n->type == OP_CALL || n->type == OP_MOVS ||
                n->type == OP_SETS || n->type == OP_CMPS) return false;
            if (n->type == OP_JMP || n->type == OP_JT || n->type == OP_JF) {
                char b[128];
                const char *t = loop_jump_target(n, b, sizeof(b));
                if (!t || !loop_label_find(t)) return false;
            }
            if (n->type == OP_PUSH || (n->has_dst && n->dst_op.mode == MODE_INDIRECT &&
                n->type != OP_JMP && n->type != OP_JT && n->type != OP_JF)) lp->writes_memory = true;
            if (modifies_register(n, "BP")) lp->writes_bp = true;
        }
        if (n == lp->back) return true;
    }
    return false;
}

// Two instructions that read the same.
static bool same_ins(const AsmNode *a, const AsmNode *b)
{
    return a->type == b->type && a->has_dst == b->has_dst && a->has_src == b->has_src &&
           (!a->has_dst || strcmp(a->dst_op.raw, b->dst_op.raw) == 0) &&
           (!a->has_src || strcmp(a->src_op.raw, b->src_op.raw) == 0);
}

// The first instructions of the loop's copies of chain[0..len-1] (itself included), as an unrolled body has them.
static int find_copies(const Loop *lp, AsmNode **chain, int len, AsmNode **heads, int max)
{
    int count = 0;
    for (AsmNode *n = loop_next_code(lp->start); n && n != lp->back; n = loop_next_code(n)) {
        if (n->type == OP_LABEL || n->type == OP_OTHER) continue;
        AsmNode *other[LH_MAX_CHAIN];
        if (find_chain(lp, n, other) != len) continue;
        bool same = true;
        for (int i = 0; i < len; i++) if (!same_ins(chain[i], other[i])) same = false;
        if (!same) continue;
        if (count < max) heads[count++] = n;
        n = other[len - 1];
    }
    return count;
}

// One group of identical chains, starting at `first`. 1: rewritten, 0: left, -1: stop the loop.
static int hoist_group(const Loop *lp, AsmNode *first, int *newregs)
{
    AsmNode *chain[LH_MAX_CHAIN], *heads[LH_MAX_COPIES];
    int len = find_chain(lp, first, chain);
    if (len == 0) return 0;
    int nc = find_copies(lp, chain, len, heads, LH_MAX_COPIES);
    if (nc == 0 || heads[0] != first) return 0;          // handled at its first copy

    char rd[16];
    safe_str_copy(rd, chain[0]->dst_op.reg, sizeof(rd));
    AsmNode *all[LH_MAX_COPIES * LH_MAX_CHAIN];
    int na = 0;
    for (int c = 0; c < nc; c++) {
        AsmNode *m[LH_MAX_CHAIN];
        find_chain(lp, heads[c], m);
        for (int i = 0; i < len; i++) all[na++] = m[i];
    }

    // move: nothing else writes Rd, and no path reads it before the chain did
    if (!written_in_loop(lp, rd, all, na) && lp->start->next && reg_dead_from(lp->start->next, rd)) {
        if (!trigger_allowed()) return -1;
        emit_front(lp, chain, len, NULL);
        for (int i = 0; i < na; i++) take_out(all[i]);
        return 1;
    }

    // a plain register or constant copy costs the same either way: leave it to the copy cleanup
    if (len == 1 && !(chain[0]->type == OP_LEA || chain[0]->src_op.mode == MODE_INDIRECT)) return 0;
    int saved = 0;
    for (int c = 0; c < nc; c++)
        saved += consumer(lp, all[c * len + len - 1], rd) ? len : len - 1;
    if (saved == 0 || *newregs >= LH_MAX_REGS) return 0;

    FrameInfo fi;
    if (!promote_loop_frame(&fi, lp->start)) return -1;
    bool fresh = false;
    int r = promote_pick_loop_register(lp->start, lp->back, &fi, 0, &fresh);
    if (r < 0 || !trigger_allowed()) return -1;
    if (fresh && !promote_frame_save_reg(&fi, r, OPT_LOOP_HOIST)) return -1;
    (*newregs)++;

    char rf[8];
    snprintf(rf, sizeof(rf), "R%d", r);
    emit_front(lp, chain, len, rf);
    for (int c = 0; c < nc; c++) {
        AsmNode **m = &all[c * len];
        AsmNode *use = consumer(lp, m[len - 1], rd);
        if (use) {
            insert_debug_comment(use->prev, OPT_LOOP_HOIST, use->raw);
            use->src_op = parse_operand(rf);
            rebuild(use);
            for (int i = 0; i < len; i++) take_out(m[i]);
        } else if (len > 1) {
            AsmNode *h = m[0];
            insert_debug_comment(h->prev, OPT_LOOP_HOIST, h->raw);
            h->type = OP_MOV;
            safe_str_copy(h->mnemonic, "MOV", sizeof(h->mnemonic));
            h->src_op = parse_operand(rf);
            rebuild(h);
            for (int i = 1; i < len; i++) take_out(m[i]);
        }
    }
    return 1;
}

static int hoist_loop(AsmNode *start, AsmNode *back)
{
    Loop lp = { start, back, false, false };
    if (!check_loop(&lp) || loop_heat(start, back) < 0) return 0;

    int done = 0, newregs = 0;
    for (AsmNode *n = loop_next_code(start); n && n != back; ) {
        int r = (n->type == OP_LABEL || n->type == OP_OTHER) ? 0 : hoist_group(&lp, n, &newregs);
        if (r < 0) break;
        if (r == 0) { n = loop_next_code(n); continue; }
        done++;
        n = loop_next_code(start);              // the loop changed: look again from the top
    }
    return done;
}

int peephole_loop_hoist(AsmNode *head)
{
    if (!head) return 0;
    loop_labels_build_all(head);
    liveness_begin(head);
    promote_bounds_begin(head);
    int optimizations = 0;

    AsmNode **seen = calloc((size_t)g_loop_labels_n + 1, sizeof(AsmNode *));   // labels already passed
    for (AsmNode *p = head->next; p; p = p->next) {
        if (p->type == OP_LABEL) {
            char nm[128];
            get_label_name(p, nm, sizeof(nm));
            LoopLabel *l = loop_label_find(nm);
            if (l && !l->duplicate) seen[l - g_loop_labels] = p;
            continue;
        }
        if (p->type != OP_JMP && p->type != OP_JT && p->type != OP_JF) continue;
        char b[128];
        const char *t = loop_jump_target(p, b, sizeof(b));
        LoopLabel *l = t ? loop_label_find(t) : NULL;
        if (!l || l->duplicate || l->refs != 1 || !seen[l - g_loop_labels] ||
            strncmp(t, "__function_", 11) == 0) continue;
        optimizations += hoist_loop(seen[l - g_loop_labels], p);
    }
    free(seen);
    liveness_end();
    loop_labels_free();
    return optimizations;
}
