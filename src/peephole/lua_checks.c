#include "v32opt.h"

// ============================================================================
// peephole-lua-checks (-L lua only) -- delete the type checks v32lua emits that cannot fail,
// and use what ';@loop kind=for' says about counted loops.
//
// v32lua guards every table index and every arithmetic operand with a test of the NaN-boxed
// representation ("is it a number?", "is it a table?", "is it a whole number >= 1?") whose
// failing side calls a runtime helper. Most of those tests are provable from what the code
// has just done:
//
//     MOV R0, Rx ; AND R0, NAN_VALUE ; IEQ R0, NAN_VALUE ; JT R0, slow       Rx is a number?
//     MOV R0, Rx ; AND R0, BOXED_DATA ; IEQ R0, BOXED_TABLE ; JF R0, slow    Rx is a table?
//     MOV Rs, Rx ; CFI Rs ; MOV R0, Rs ; CIF R0 ; IEQ R0, Rx ; JF R0, slow  Rx is a whole number?
//     MOV R0, Ri ; ILT R0, 1 ; JT R0, slow                                   integer Ri >= 1?
//
// How it works
//   1. loop facts (only when ';@loop kind=for ...' came with the loop and the few things that can be
//      checked cheaply hold): `limit` / `step` loads become immediates when `to=` / `stepval=` are
//      given and their initializing stores go when nothing reads them any more;
//   2. a forward dataflow over the function (facts per register and per tracked frame word, met at
//      joins with AND, so a fact holds on EVERY path): a register is a number after FADD/FSUB/FMUL/
//      FDIV/FLR/CIF/MOV #float, after a guard that fell through, or when loaded from the counter of
//      a counted loop; a whole number >= 1 when it is such a counter, or a copy of one; a CALL
//      forgets everything it can clobber (`;@fn F clobbers=` keeps the rest);
//   3. a guard whose outcome the facts decide is deleted (with the dead coerce block that the
//      JF-over-a-block shape leaves behind). Deleting needs the scratch register (R0) dead
//      afterwards, which liveness.c proves.
//
// Assumptions worth naming
//   - the result of float arithmetic on numbers is a number: an overflow to Inf would test as "boxed"
//     in the original guard (exponent all ones) and be sent to the coercion helper; here it simply
//     continues as a number;
//   - the loop facts are true (a wrong hint is a compiler bug); cheap sanity checks (counter written
//     once in the loop, limit and step never, no jump into the body, no pointer into the frame) make
//     v32opt ignore the facts of a loop that visibly breaks them.
// ============================================================================

#define F_NUM    0x01     // a Lua number (not a NaN-boxed value)
#define F_WHOLE  0x02     // integer-valued, |v| <= 2^24: CFI / CIF round-trips exactly
#define F_GE1    0x04     // >= 1
#define F_TABLE  0x08     // a boxed table
#define F_IGE1   0x10     // (integer register) >= 1

#define NREG       11     // R0..R10 are tracked
#define MAX_SLOTS   8     // frame words tracked besides the loop counters
#define MAX_LOOPS  32
#define MAX_FN_NODES 20000
#define WHOLE_MAX  16777216L

typedef struct {
    unsigned char r[NREG];
    unsigned char s[MAX_SLOTS];
} State;

typedef struct {
    int  si, bi;                 // index of the start label, of the back-edge JMP
    int  ctr, lim, stp;          // BP offsets (valid: has_*)
    bool has_lim, has_stp;
    unsigned char ctr_facts;     // what a load of the counter slot inside [si, bi] is
    const LoopFacts *lf;
} Loop;

typedef enum { G_NONE, G_NAN, G_TABLE, G_WHOLE, G_IGE1 } GuardKind;

typedef struct {
    GuardKind kind;
    int  first;                  // index of the first node of the guard
    int  rx;                     // the register under test
    int  rt;                     // the scratch register
    bool jt;                     // the branch is JT (else JF)
} Guard;

typedef struct {
    AsmNode **nodes;
    int       n;
    State    *in;
    bool     *seen;
    Guard    *guard;             // per node index: the guard that ends at that branch
    int       nslots;
    int       slot_off[MAX_SLOTS];
    Loop      loops[MAX_LOOPS];
    int       nloops;
    bool      frame_ok;          // frame words reachable only by name
} Fn;

// ---------------------------------------------------------------------------
// small helpers
// ---------------------------------------------------------------------------
static int reg_of(const Operand *op) {
    if (op->mode != MODE_REG) return -1;
    if (op->reg[0] != 'R' && op->reg[0] != 'r') return -1;
    int r = get_reg_index(op->reg);
    return (r >= 0 && r < NREG) ? r : -1;
}

static bool is_bp_slot(const Operand *op, int *off) {
    if (op->mode != MODE_INDIRECT || !str_case_eq(op->reg, "BP")) return false;
    if (off) *off = op->offset;
    return true;
}

static bool sym_is(const Operand *op, const char *sym) {
    return op->mode == MODE_IMMEDIATE && name_eq(op->raw, sym);
}

static const char *branch_label(const AsmNode *n) {
    if (n->type == OP_JT || n->type == OP_JF) return n->has_src ? n->src_op.raw : NULL;
    return n->has_dst ? n->dst_op.raw : NULL;
}

static int find_label_idx(const Fn *f, const char *name) {
    if (!name) return -1;
    char buf[128];
    safe_str_copy(buf, name, sizeof(buf));
    char *t = trim(buf);
    char lbl[128];
    for (int i = 0; i < f->n; i++) {
        if (f->nodes[i]->type != OP_LABEL) continue;
        get_label_name(f->nodes[i], lbl, sizeof(lbl));
        if (name_eq(lbl, t)) return i;
    }
    return -1;
}

// ---------------------------------------------------------------------------
// guard recognition, ending at a JT/JF node b. All the nodes of a guard are adjacent in f->nodes
// (so no label sits between them).
// ---------------------------------------------------------------------------
static bool is_op(const AsmNode *n, OpType t) { return n->type == t; }

static bool match_guard(const Fn *f, int b, Guard *g) {
    const AsmNode *br = f->nodes[b];
    if (br->type != OP_JT && br->type != OP_JF) return false;
    if (!br->has_dst || !br->has_src || br->dst_op.mode != MODE_REG) return false;
    int rt = reg_of(&br->dst_op);
    if (rt < 0) return false;
    g->jt = br->type == OP_JT;
    g->rt = rt;

    // number / table tests: MOV Rt,Rx ; AND Rt,K1 ; IEQ Rt,K2 ; JT|JF Rt,L
    if (b >= 3) {
        const AsmNode *m = f->nodes[b - 3], *a = f->nodes[b - 2], *e = f->nodes[b - 1];
        if (is_op(m, OP_MOV) && is_op(a, OP_AND) && is_op(e, OP_IEQ) &&
            m->has_dst && m->has_src && a->has_dst && a->has_src && e->has_dst && e->has_src &&
            reg_of(&m->dst_op) == rt && reg_of(&a->dst_op) == rt && reg_of(&e->dst_op) == rt) {
            int rx = reg_of(&m->src_op);
            if (rx >= 0 && rx != rt) {
                if (sym_is(&a->src_op, "NAN_VALUE") && sym_is(&e->src_op, "NAN_VALUE")) {
                    g->kind = G_NAN; g->first = b - 3; g->rx = rx; return true;
                }
                if (sym_is(&a->src_op, "BOXED_DATA") && sym_is(&e->src_op, "BOXED_TABLE")) {
                    g->kind = G_TABLE; g->first = b - 3; g->rx = rx; return true;
                }
            }
        }
    }
    // integer >= 1: MOV Rt,Ri ; ILT Rt,1 ; JT Rt,L
    if (b >= 2 && g->jt) {
        const AsmNode *m = f->nodes[b - 2], *l = f->nodes[b - 1];
        if (is_op(m, OP_MOV) && is_op(l, OP_ILT) && m->has_dst && m->has_src && l->has_dst && l->has_src &&
            reg_of(&m->dst_op) == rt && reg_of(&l->dst_op) == rt &&
            l->src_op.mode == MODE_IMMEDIATE && !l->src_op.is_float && l->src_op.immediate == 1 &&
            strcmp(l->src_op.raw, "1") == 0) {
            int ri = reg_of(&m->src_op);
            if (ri >= 0 && ri != rt) { g->kind = G_IGE1; g->first = b - 2; g->rx = ri; return true; }
        }
    }
    // whole number: MOV Rs,Rx ; CFI Rs ; MOV Rt,Rs ; CIF Rt ; IEQ Rt,Rx ; JF Rt,L
    if (b >= 5 && !g->jt) {
        const AsmNode *m1 = f->nodes[b - 5], *c1 = f->nodes[b - 4], *m2 = f->nodes[b - 3],
                      *c2 = f->nodes[b - 2], *e = f->nodes[b - 1];
        if (is_op(m1, OP_MOV) && is_op(c1, OP_CFI) && is_op(m2, OP_MOV) && is_op(c2, OP_CIF) && is_op(e, OP_IEQ) &&
            m1->has_dst && m1->has_src && c1->has_dst && m2->has_dst && m2->has_src && c2->has_dst &&
            e->has_dst && e->has_src) {
            int rs = reg_of(&m1->dst_op), rx = reg_of(&m1->src_op);
            if (rs >= 0 && rx >= 0 && rs != rx && rs != rt && rx != rt &&
                reg_of(&c1->dst_op) == rs && reg_of(&m2->dst_op) == rt && reg_of(&m2->src_op) == rs &&
                reg_of(&c2->dst_op) == rt && reg_of(&e->dst_op) == rt && reg_of(&e->src_op) == rx) {
                g->kind = G_WHOLE; g->first = b - 5; g->rx = rx; return true;
            }
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// transfer function
// ---------------------------------------------------------------------------
static int slot_index(const Fn *f, int off) {
    for (int i = 0; i < f->nslots; i++) if (f->slot_off[i] == off) return i;
    return -1;
}

static bool int_literal_whole(const Operand *op, long *v) {
    if (op->mode != MODE_IMMEDIATE || !op->is_float) return false;
    float x = op->float_value;
    if (x < 1.0f || x > (float)WHOLE_MAX) return false;
    if ((float)(long)x != x) return false;
    *v = (long)x;
    return true;
}

static bool is_float_arith(OpType t) {
    switch (t) {
        case OP_FADD: case OP_FSUB: case OP_FMUL: case OP_FDIV: case OP_FMOD:
        case OP_FLR: case OP_CEIL: case OP_ROUND: case OP_FABS: case OP_FMIN: case OP_FMAX:
        case OP_CIF:
            return true;
        default:
            return false;
    }
}

// st: in; after the call st is the state after the instruction (fall-through edge).
static void transfer(const Fn *f, int idx, State *st) {
    const AsmNode *n = f->nodes[idx];
    if (n->type == OP_LABEL) return;

    if (n->type == OP_CALL) {
        const FnHints *h = hints_fn_of_call(n);
        for (int r = 0; r < NREG; r++) {
            if (h && h->clobbers_known && !((h->clobbers >> r) & 1u)) continue;
            st->r[r] = 0;
        }
        return;                                    // frame words are out of the callee's reach (frame_ok)
    }

    // frame words written by name
    int off;
    if (n->has_dst && is_bp_slot(&n->dst_op, &off)) {
        int si = slot_index(f, off);
        if (si >= 0) {
            int rs = (n->type == OP_MOV && n->has_src) ? reg_of(&n->src_op) : -1;
            st->s[si] = rs >= 0 ? st->r[rs] : 0;
        }
    }

    // register written?
    if (!n->has_dst || n->dst_op.mode != MODE_REG) return;
    switch (n->type) {
        case OP_JMP: case OP_JT: case OP_JF: case OP_PUSH: case OP_CALL: return;
        default: break;
    }
    int d = reg_of(&n->dst_op);
    if (d < 0) return;

    unsigned char nf = 0;
    if (n->type == OP_MOV && n->has_src) {
        const Operand *s = &n->src_op;
        int rs = reg_of(s);
        long iv;
        if (rs >= 0) {
            nf = st->r[rs];
        } else if (is_bp_slot(s, &off)) {
            nf = 0;
            // the counter of a counted loop, read inside that loop
            for (int i = 0; i < f->nloops; i++) {
                const Loop *l = &f->loops[i];
                if (l->ctr == off && idx >= l->si && idx <= l->bi) { nf = l->ctr_facts; break; }
            }
            if (!nf) {
                int si = slot_index(f, off);
                if (si >= 0) nf = st->s[si];
            }
        } else if (s->mode == MODE_IMMEDIATE && s->is_float) {
            nf = F_NUM;
            if (int_literal_whole(s, &iv)) nf |= F_WHOLE | F_GE1;
        }
    } else if (is_float_arith(n->type)) {
        nf = F_NUM;
    } else if (n->type == OP_CFI) {
        // an integer now; >= 1 survives the conversion when the float was a whole number >= 1
        unsigned char old = st->r[d];
        nf = ((old & F_WHOLE) && (old & F_GE1)) ? F_IGE1 : 0;
    }
    st->r[d] = nf;
}

// facts the guard at branch b adds on its two edges
static void refine(const Guard *g, State *taken, State *fall) {
    switch (g->kind) {
        case G_NAN:
            (g->jt ? fall : taken)->r[g->rx] |= F_NUM;           // JT: boxed -> slow; JF: number -> skip the coerce
            break;
        case G_TABLE:
            (g->jt ? taken : fall)->r[g->rx] |= F_TABLE;
            break;
        case G_WHOLE:
            fall->r[g->rx] |= F_NUM | F_WHOLE;
            break;
        case G_IGE1:
            fall->r[g->rx] |= F_IGE1;
            break;
        default: break;
    }
}

static void meet(State *dst, const State *src) {
    for (int i = 0; i < NREG; i++) dst->r[i] &= src->r[i];
    for (int i = 0; i < MAX_SLOTS; i++) dst->s[i] &= src->s[i];
}

static void state_top(State *s) {
    memset(s->r, 0xFF, sizeof(s->r));
    memset(s->s, 0xFF, sizeof(s->s));
}

// ---------------------------------------------------------------------------
// dataflow over one function. Returns false if it did not settle (then nothing is deleted).
// ---------------------------------------------------------------------------
static bool run_dataflow(Fn *f) {
    int n = f->n;
    for (int i = 0; i < n; i++) { state_top(&f->in[i]); f->seen[i] = false; f->guard[i].kind = G_NONE; }

    bool computed = false;                       // a jump through a register may reach any label
    for (int i = 0; i < n; i++) {
        const AsmNode *x = f->nodes[i];
        if (x->type == OP_JMP && x->has_dst && x->dst_op.mode != MODE_IMMEDIATE) computed = true;
        if ((x->type == OP_JT || x->type == OP_JF) && x->has_src && x->src_op.mode != MODE_IMMEDIATE) computed = true;
        Guard g;
        memset(&g, 0, sizeof(g));
        if ((x->type == OP_JT || x->type == OP_JF) && !match_guard(f, i, &g)) g.kind = G_NONE;
        f->guard[i] = g;
    }

    // predecessors of labels: jumps to them, fall-through into them, their address taken
    bool *has_pred = calloc((size_t)n, sizeof(bool));
    bool *force0   = calloc((size_t)n, sizeof(bool));
    int  *target   = malloc((size_t)n * sizeof(int));
    if (!has_pred || !force0 || !target) { free(has_pred); free(force0); free(target); return false; }
    for (int i = 0; i < n; i++) {
        target[i] = -1;
        const AsmNode *x = f->nodes[i];
        if (x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF) {
            int t = find_label_idx(f, branch_label(x));
            target[i] = t;
            if (t >= 0) has_pred[t] = true;
        } else if (x->type != OP_LABEL && x->has_src && x->src_op.mode == MODE_IMMEDIATE &&
                   x->type != OP_CALL) {
            int t = find_label_idx(f, x->src_op.raw);          // "MOV R0, label": the address escapes
            if (t >= 0) force0[t] = true;
        }
    }
    for (int i = 0; i < n; i++) {
        if (f->nodes[i]->type != OP_LABEL) continue;
        bool falls = i > 0 && f->nodes[i - 1]->type != OP_JMP && f->nodes[i - 1]->type != OP_RET &&
                     f->nodes[i - 1]->type != OP_HLT;
        if (computed || force0[i] || (!has_pred[i] && !falls)) {
            memset(&f->in[i], 0, sizeof(State));               // unknown entry: nothing is known
            f->seen[i] = true;
        } else if (i > 0 && falls) {
            // fall-through from the node before is handled by the edge below
        }
    }
    memset(&f->in[0], 0, sizeof(State));
    f->seen[0] = true;

    bool changed = true;
    for (int round = 0; changed && round < 40; round++) {
        changed = false;
        for (int i = 0; i < n; i++) {
            if (!f->seen[i]) continue;
            const AsmNode *x = f->nodes[i];
            State fall = f->in[i], taken;
            transfer(f, i, &fall);
            taken = fall;
            if ((x->type == OP_JT || x->type == OP_JF) && f->guard[i].kind != G_NONE)
                refine(&f->guard[i], &taken, &fall);

            // edges
            int succ[2] = {-1, -1};
            const State *sst[2] = {&fall, &taken};
            bool ends = x->type == OP_JMP || x->type == OP_RET || x->type == OP_HLT;
            if (!ends && i + 1 < n) succ[0] = i + 1;
            if ((x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF) && target[i] >= 0) succ[1] = target[i];
            for (int k = 0; k < 2; k++) {
                int t = succ[k];
                if (t < 0) continue;
                if (!f->seen[t]) { f->in[t] = *sst[k]; f->seen[t] = true; changed = true; }
                else {
                    State m = f->in[t];
                    meet(&m, sst[k]);
                    if (memcmp(&m, &f->in[t], sizeof(State)) != 0) { f->in[t] = m; changed = true; }
                }
            }
        }
    }
    free(has_pred); free(force0); free(target);
    return !changed;
}

// ---------------------------------------------------------------------------
// loop facts: validate, and use
// ---------------------------------------------------------------------------
static int count_writes(const Fn *f, int from, int to, int off, bool mov_only_ok, int *first_idx) {
    int c = 0;
    for (int i = from; i <= to && i < f->n; i++) {
        const AsmNode *x = f->nodes[i];
        int o;
        if (x->has_dst && is_bp_slot(&x->dst_op, &o) && o == off) {
            // PUSH/JMP/CALL read their operand; everything else with an indirect destination writes it
            if (x->type == OP_PUSH || x->type == OP_JMP || x->type == OP_CALL || x->type == OP_JT || x->type == OP_JF) continue;
            if (mov_only_ok && x->type != OP_MOV) c += 100;
            if (c == 0 || first_idx) { if (first_idx && c == 0) *first_idx = i; }
            c++;
        }
    }
    return c;
}

static bool add_loop(Fn *f, int si) {
    if (f->nloops >= MAX_LOOPS) return false;
    const LoopFacts *lf = hints_loop_facts(f->nodes[si]);
    if (!lf || !lf->has_counter) return false;

    // the back edge: the first jump back to the start label
    char lbl[128];
    get_label_name(f->nodes[si], lbl, sizeof(lbl));
    int bi = -1;
    for (int i = si + 1; i < f->n; i++) {
        const AsmNode *x = f->nodes[i];
        if (x->type == OP_JMP && x->has_dst && name_eq(x->dst_op.raw, lbl)) { bi = i; break; }
    }
    if (bi < 0) return false;

    // nothing outside the loop may jump into its body (the start label itself is the entry)
    for (int i = 0; i < f->n; i++) {
        if (i >= si && i <= bi) continue;
        const AsmNode *x = f->nodes[i];
        if (x->type != OP_JMP && x->type != OP_JT && x->type != OP_JF) continue;
        int t = find_label_idx(f, branch_label(x));
        if (t > si && t <= bi) return false;
        if (t == si) return false;                      // a jump to the start from outside would skip its init
    }
    // the counter is written once in the loop (its increment), limit and step never
    int w = count_writes(f, si, bi, lf->counter, true, NULL);
    if (w != 1) return false;
    if (lf->has_limit && count_writes(f, si, bi, lf->limit, false, NULL) != 0) return false;
    if (lf->has_step  && count_writes(f, si, bi, lf->step,  false, NULL) != 0) return false;

    Loop *l = &f->loops[f->nloops++];
    memset(l, 0, sizeof(*l));
    l->si = si; l->bi = bi; l->lf = lf;
    l->ctr = lf->counter;
    l->has_lim = lf->has_limit; l->lim = lf->limit;
    l->has_stp = lf->has_step;  l->stp = lf->step;
    l->ctr_facts = F_NUM;
    if (lf->has_from && lf->has_stepval && lf->from >= 1 && lf->stepval >= 1) {
        l->ctr_facts |= F_GE1;
        if (lf->has_to && lf->to >= lf->from && lf->to + lf->stepval <= WHOLE_MAX) l->ctr_facts |= F_WHOLE;
    }
    return true;
}

// Does anything but the stores in `skip` read the frame word `off` of this function?
static bool slot_read_anywhere(const Fn *f, int off) {
    for (int i = 0; i < f->n; i++) {
        const AsmNode *x = f->nodes[i];
        if (!x) continue;
        int o;
        if (x->has_src && is_bp_slot(&x->src_op, &o) && o == off) return true;
        if (x->has_dst && is_bp_slot(&x->dst_op, &o) && o == off && x->type != OP_MOV) return true;
    }
    return false;
}

static bool set_imm_load(AsmNode *n, long v) {
    if (!trigger_allowed()) return false;
    insert_debug_comment(n->prev, OPT_PEEPHOLE_LUA_CHECKS, n->raw);
    // the counter, limit and step of a v32lua --int loop are integers: a float
    // immediate (1.0 = 0x3F800000) would end the loop after one pass
    const char *fmt = hints_header_int() ? "%ld" : "%ld.0";
    char imm[48];
    snprintf(imm, sizeof(imm), fmt, v);
    node_set_rawf(n, "    MOV %s, %s", n->dst_op.raw, imm);
    n->src_op = parse_operand(imm);
    return true;
}

// `step` / `limit` loads of a counted loop become immediates; their initializing stores go when unread.
static int fold_loop_constants(Fn *f) {
    int done = 0;
    for (int li = 0; li < f->nloops; li++) {
        Loop *l = &f->loops[li];
        const LoopFacts *lf = l->lf;
        for (int i = l->si; i <= l->bi; i++) {
            AsmNode *x = f->nodes[i];
            int o;
            if (x->type != OP_MOV || !x->has_src || !x->has_dst || x->dst_op.mode != MODE_REG) continue;
            if (!is_bp_slot(&x->src_op, &o)) continue;
            if (l->has_stp && lf->has_stepval && o == l->stp) { if (set_imm_load(x, lf->stepval)) done++; }
            else if (l->has_lim && lf->has_to && o == l->lim) { if (set_imm_load(x, lf->to)) done++; }
        }
    }
    return done;
}

static int drop_dead_inits(Fn *f) {
    int done = 0;
    for (int li = 0; li < f->nloops; li++) {
        const Loop *l = &f->loops[li];
        const LoopFacts *lf = l->lf;
        int offs[2] = { (l->has_stp && lf->has_stepval) ? l->stp : 1000, (l->has_lim && lf->has_to) ? l->lim : 1000 };
        for (int k = 0; k < 2; k++) {
            int off = offs[k];
            if (off == 1000 || slot_read_anywhere(f, off)) continue;
            for (int i = 0; i < f->n; i++) {
                AsmNode *x = f->nodes[i];
                int o;
                if (!x) continue;
                if (x->type != OP_MOV || !x->has_dst || !is_bp_slot(&x->dst_op, &o) || o != off) continue;
                if (!x->has_src || x->src_op.mode != MODE_REG) continue;
                AsmNode *nodes[1] = { x };
                AsmNode *cur = x;
                if (remove_with_debug(&cur, nodes, 1, OPT_PEEPHOLE_LUA_CHECKS)) { done++; f->nodes[i] = NULL; }
            }
        }
    }
    return done;
}

// ---------------------------------------------------------------------------
// the deletions
// ---------------------------------------------------------------------------
static bool label_referenced(const Fn *f, int lidx) {
    char lbl[128];
    get_label_name(f->nodes[lidx], lbl, sizeof(lbl));
    for (int i = 0; i < f->n; i++) {
        const AsmNode *x = f->nodes[i];
        if (!x || x->type == OP_LABEL) continue;
        if (x->has_dst && x->dst_op.mode == MODE_IMMEDIATE && name_eq(x->dst_op.raw, lbl)) return true;
        if (x->has_src && x->src_op.mode == MODE_IMMEDIATE && name_eq(x->src_op.raw, lbl)) return true;
    }
    return false;
}

static int apply_guards(Fn *f) {
    int total = 0;
    int cap = f->n;
    // phase 1: choose
    typedef struct { int from, to; int dead_label; } Del;     // delete nodes [from, to]; for the JF shape also up to the label
    Del *dels = malloc((size_t)(cap ? cap : 1) * sizeof(Del));
    if (!dels) return 0;
    int nd = 0;
    for (int i = 0; i < f->n; i++) f->nodes[i] ? (void)(f->nodes[i]->mark = 0) : (void)0;

    for (int b = 0; b < f->n; b++) {
        const Guard *g = &f->guard[b];
        if (g->kind == G_NONE || !f->seen[g->first]) continue;
        const State *st = &f->in[g->first];
        unsigned char fx = st->r[g->rx];
        int del_from = g->first, del_to = b, dead_label = -1;
        bool prove = false;
        switch (g->kind) {
            case G_NAN:
                if (fx & F_NUM) {
                    if (g->jt) prove = true;                                    // never boxed: JT never taken
                    else {                                                      // JF over a coerce block: always taken
                        int lt = find_label_idx(f, branch_label(f->nodes[b]));
                        if (lt > b && lt - b <= 64) {
                            bool simple = true;
                            for (int k = b + 1; k < lt && simple; k++) {
                                const AsmNode *y = f->nodes[k];
                                if (y->type == OP_JMP || y->type == OP_JT || y->type == OP_JF ||
                                    y->type == OP_RET || y->type == OP_HLT) simple = false;
                                if (y->type == OP_LABEL && label_referenced(f, k)) simple = false;
                            }
                            // the target must not be reached by anything that needs the block's effects
                            if (simple) { prove = true; dead_label = lt; del_to = lt - 1; }
                        }
                    }
                }
                break;
            case G_TABLE:
                if ((fx & F_TABLE) && !g->jt) prove = true;
                break;
            case G_WHOLE:
                if ((fx & F_WHOLE) && (fx & F_NUM)) { prove = true; del_from = g->first + 2; }
                break;
            case G_IGE1:
                if (fx & F_IGE1) prove = true;
                break;
            default: break;
        }
        if (!prove) continue;

        // the scratch register must be dead afterwards (on the fall-through side, or at the join label)
        char rname[8];
        snprintf(rname, sizeof(rname), "R%d", g->rt);
        AsmNode *after = (dead_label >= 0) ? f->nodes[dead_label] : f->nodes[b]->next;
        if (!after || !reg_dead_from(after, rname)) continue;
        // and the JF-shape block deletes the writes of other registers too: they must not be read after the
        // join, which the block's own semantics would make unnecessary only if the branch was always taken --
        // it is, so nothing it would have written is ever observed (the block never runs).

        // do not overlap an earlier choice
        bool clash = false;
        for (int k = del_from; k <= del_to && !clash; k++) if (f->nodes[k]->mark) clash = true;
        if (clash) continue;
        for (int k = del_from; k <= del_to; k++) f->nodes[k]->mark = 1;
        dels[nd].from = del_from; dels[nd].to = del_to; dels[nd].dead_label = dead_label;
        nd++;
    }

    // phase 2: delete (instructions only: labels stay, liveness.c indexes them)
    for (int d = 0; d < nd; d++) {
        AsmNode *list[PEEPHOLE_MAX_SCAN_DISTANCE];
        int cnt = 0;
        bool too_big = false;
        for (int k = dels[d].from; k <= dels[d].to; k++) {
            if (f->nodes[k]->type == OP_LABEL) continue;
            if (cnt >= PEEPHOLE_MAX_SCAN_DISTANCE) { too_big = true; break; }
            list[cnt++] = f->nodes[k];
        }
        if (too_big || cnt == 0) continue;
        // all-or-nothing: trigger_allowed() is consulted once for the whole group by remove_with_debug
        AsmNode *cur = list[0];
        bool volatile_hit = false;
        for (int k = 0; k < cnt; k++) if (node_is_volatile(list[k])) volatile_hit = true;
        if (volatile_hit) continue;
        // remove_with_debug removes them one by one from a snapshot; nodes are not adjacent in the list when
        // labels/comments sit between, which is fine for it
        if (remove_with_debug(&cur, list, cnt, OPT_PEEPHOLE_LUA_CHECKS)) {
            total += cnt;
        }
    }
    free(dels);
    return total;
}


// Spill removal around calls (3.4) is deliberately NOT done here: v32lua pushes call arguments and removes them with
// "IADD SP,k ; POP Rn", so "PUSH Rn ... CALL f ... POP Rn" is often an argument, not a spill (an earlier version of this
// pass broke __mv_to_table's call that way). Telling them apart needs the callee's arity.

// ---------------------------------------------------------------------------
// per function
// ---------------------------------------------------------------------------
static int process_function(AsmNode *entry) {
    AsmNode *last = promote_function_last(entry);
    Fn f;
    memset(&f, 0, sizeof(f));

    for (int pass = 0; pass < 2; pass++) {          // 0: count, 1: fill
        int n = 0;
        for (AsmNode *x = entry->next; x; x = x->next) {
            if (x->type != OP_OTHER) {
                if (pass == 1) f.nodes[n] = x;
                n++;
            }
            if (x == last) break;
        }
        if (pass == 0) {
            if (n < 8 || n > MAX_FN_NODES) return 0;
            f.nodes = malloc((size_t)n * sizeof(AsmNode *));
            if (!f.nodes) return 0;
            f.n = n;
        }
    }
    f.in    = malloc((size_t)f.n * sizeof(State));
    f.seen  = malloc((size_t)f.n * sizeof(bool));
    f.guard = malloc((size_t)f.n * sizeof(Guard));
    int total = 0;
    if (!f.in || !f.seen || !f.guard) goto out;

    // The frame words of THIS function only: a range the next function cuts short while its own
    // frame goes on (a nested definition) cannot say whether a word is read elsewhere.
    f.frame_ok = promote_function_complete(entry) && promote_frame_unaliased(entry->next);

    // loops with facts
    if (f.frame_ok) {
        for (int i = 0; i < f.n; i++)
            if (f.nodes[i]->type == OP_LABEL && (f.nodes[i]->hints & NH_LOOP_FACTS)) add_loop(&f, i);
    }

    // 1. constants
    if (f.nloops > 0) {
        total += fold_loop_constants(&f);
        total += drop_dead_inits(&f);
        if (total) {
            // some nodes were deleted: rebuild the array (labels are still all there)
            int n = 0;
            for (AsmNode *x = entry->next; x; x = x->next) {
                if (x->type != OP_OTHER) {
                    // map the loops' indices by recomputing them below
                    f.nodes[n++] = x;
                }
                if (x == last) break;
            }
            f.n = n;
            f.nloops = 0;
            for (int i = 0; i < f.n; i++)
                if (f.nodes[i]->type == OP_LABEL && (f.nodes[i]->hints & NH_LOOP_FACTS)) add_loop(&f, i);
        }
    }

    // 2. frame words worth tracking: the ones stored from a register inside a counted loop (the loop variable)
    for (int li = 0; li < f.nloops; li++) {
        const Loop *l = &f.loops[li];
        for (int i = l->si; i <= l->bi; i++) {
            const AsmNode *x = f.nodes[i];
            int o;
            if (x->type == OP_MOV && x->has_dst && is_bp_slot(&x->dst_op, &o) && x->has_src && x->src_op.mode == MODE_REG &&
                o != l->ctr && slot_index(&f, o) < 0 && f.nslots < MAX_SLOTS)
                f.slot_off[f.nslots++] = o;
        }
    }

    // 3. facts, and the guards they decide
    if (run_dataflow(&f)) total += apply_guards(&f);

out:
    free(f.nodes); free(f.in); free(f.seen); free(f.guard);
    return total;
}

// ---------------------------------------------------------------------------
// The dead out-of-memory checks after an allocation.
//
// Since v32lua 20261120-dev `__malloc` never returns 0: when the heap would run into the stack it jumps to
// `__oom_handler` itself and halts. The runtime still tests the result after many of its calls:
//
//     CALL __malloc            (or __malloc_owned)
//     IADD SP, 1               any number of: stack adjusts, PUSH, POP of another register,
//     POP  R6                  copies of the result, instructions that write other registers
//     MOV  R4, R0
//     IEQ  R4, 0          ->   MOV R4, 0        (exactly what IEQ leaves in a register known to be non-zero)
//     JT   R4, __oom_handler   (deleted)
//
// and "JF Rn, __oom_handler" (the form peephole-zero-test makes of the same test) on a register holding the result
// is deleted.
//
// The copy and the MOV are usually dead after that; peephole-dead-regs removes them. A register is known to be
// non-zero from the CALL on while nothing writes it; MOV Rd, Rs passes the fact on. The walk stops at the first
// label, branch, CALL, RET, directive or volatile instruction, after 32 instructions, or when no register holds the
// result any more.
//
// Which calls: those whose ';@fn' line says 'nonzero' (v32lua 20261124-dev and later puts it on __malloc and
// __malloc_owned); for them any zero test of the result is dead, whatever it jumps to. A file without the
// hint (v32lua 20261120-dev .. 20261123-dev) gets the rule for CALL __malloc / __malloc_owned and tests that go to
// __oom_handler only, and only when it defines __malloc_owned, which came with the never-0 __malloc: an older
// v32lua's __malloc returned 0, and a C program's __malloc may too. -L lua mode only.
// One trigger slot per check removed.
// ---------------------------------------------------------------------------
#define OOM_SCAN_MAX 32

// A call whose result is known to be non-zero: hinted 'nonzero', or (fallback) __malloc / __malloc_owned.
// *any_target: every zero test of the result is dead (the hint); otherwise only one that goes to __oom_handler.
static bool is_nonzero_call(const AsmNode *n, bool fallback, bool *any_target) {
    *any_target = false;
    if (n->type != OP_CALL) return false;
    const FnHints *h = hints_fn_of_call(n);
    if (h && h->nonzero) { *any_target = true; return true; }
    return fallback && n->has_dst && n->dst_op.mode == MODE_IMMEDIATE &&
           (name_eq(n->dst_op.raw, "__malloc") || name_eq(n->dst_op.raw, "__malloc_owned"));
}

static bool defines_label(AsmNode *head, const char *name) {
    char lbl[128];
    for (AsmNode *n = head; n; n = n->next) {
        if (n->type != OP_LABEL) continue;
        get_label_name(n, lbl, sizeof(lbl));
        if (name_eq(lbl, name)) return true;
    }
    return false;
}

// The next node that is an instruction or a label; NULL at a directive (data, %define, ...) or the end.
static AsmNode *next_insn(AsmNode *n) {
    for (n = n->next; n; n = n->next) {
        if (n->type != OP_OTHER) return n;
        if (is_directive_node(n) || is_preprocessor_node(n)) return NULL;
    }
    return NULL;
}

static int drop_oom_checks(AsmNode *head) {
    bool fallback = defines_label(head, "__malloc_owned");
    int done = 0;
    for (AsmNode *c = head; c; c = c->next) {
        bool any_target;
        if (!is_nonzero_call(c, fallback, &any_target)) continue;
        unsigned nz = 1u;                                   // bit r: Rr holds the (non-zero) result
        AsmNode *x = c;
        for (int steps = 0; nz && steps < OOM_SCAN_MAX; steps++) {
            x = next_insn(x);
            if (!x || x->type == OP_LABEL || node_is_volatile(x)) break;
            int rd = (x->has_dst && x->dst_op.mode == MODE_REG) ? get_reg_index(x->dst_op.reg) : -1;

            if (x->type == OP_IEQ && rd >= 0 && rd < 14 && ((nz >> rd) & 1u) && x->has_src &&
                x->src_op.mode == MODE_IMMEDIATE && !x->src_op.is_float && is_numeric_immediate(&x->src_op) &&
                parse_imm_val(x->src_op.raw) == 0) {
                AsmNode *j = next_insn(x);
                if (j && j->type == OP_JT && j->has_dst && j->dst_op.mode == MODE_REG &&
                    get_reg_index(j->dst_op.reg) == rd && j->has_src && (any_target || sym_is(&j->src_op, "__oom_handler")) &&
                    !node_is_volatile(j) && trigger_allowed()) {
                    insert_debug_comment(x->prev, OPT_PEEPHOLE_LUA_CHECKS, x->raw);
                    insert_debug_comment(j->prev, OPT_PEEPHOLE_LUA_CHECKS, j->raw);
                    x->type = OP_MOV;
                    safe_str_copy(x->mnemonic, "MOV", sizeof(x->mnemonic));
                    x->src_op = parse_operand("0");
                    node_set_rawf(x, "    MOV %s, 0", x->dst_op.raw);
                    remove_node(j);
                    done++;
                }
                break;                                      // one check per allocation
            }
            // the shape peephole-zero-test leaves: "JF R0, __oom_handler" is taken only when R0 is 0
            if (x->type == OP_JF && rd >= 0 && rd < 14 && ((nz >> rd) & 1u) && x->has_src &&
                (any_target || sym_is(&x->src_op, "__oom_handler"))) {
                AsmNode *list[1] = { x };
                AsmNode *cur = x;
                if (remove_with_debug(&cur, list, 1, OPT_PEEPHOLE_LUA_CHECKS)) done++;
                break;
            }
            if (is_branch_or_call(x) || x->type == OP_RET || x->type == OP_HLT || x->type == OP_WAIT) break;
            if (x->type == OP_MOV && rd >= 0 && rd < 14) {
                int rs = (x->has_src && x->src_op.mode == MODE_REG) ? get_reg_index(x->src_op.reg) : -1;
                bool keep = rs >= 0 && rs < 14 && ((nz >> rs) & 1u);
                nz = keep ? (nz | (1u << rd)) : (nz & ~(1u << rd));
                continue;
            }
            char rn[8];
            for (int r = 0; r < 14; r++) {
                if (!((nz >> r) & 1u)) continue;
                snprintf(rn, sizeof(rn), "R%d", r);
                if (modifies_register(x, rn)) nz &= ~(1u << r);
            }
        }
    }
    return done;
}

int peephole_lua_checks(AsmNode *head)
{
    if (!is_lua_mode() || !head) return 0;
    int total = drop_oom_checks(head);
    liveness_begin(head);
    promote_bounds_begin(head);
    for (AsmNode *n = head->next; n; n = n->next) {
        if (!promote_function_entry(n)) continue;
        total += process_function(n);
    }
    liveness_end();
    return total;
}

// ============================================================================
// lua-loop-var (-L lua, -O2) -- the loop variable of a numeric for read from the counter slot.
//
// v32lua keeps the visible variable `i` of `for i = a, b, s` in its own frame word and copies the hidden counter
// into it at the top of every iteration. With ';@loop kind=for counter=c ... var=v' (v32lua doc/HINTS.md: between
// the start and the end label nothing but that copy writes [BP+v], and the variable is not captured, not assigned,
// the function not variadic) the copy is not needed: inside the loop [BP+c] holds the same value until the step
// stores the next one, and the step is the last thing before the back edge.
//
//     start: MOV Ra, [BP+c]            start: MOV Ra, [BP+c]
//            MOV Rk, Ra                       MOV Rk, Ra          (dead now: left to peephole-dead-regs)
//            <limit> / Fcmp Ra, X             <limit> / Fcmp Ra, X
//            JT  Ra, end                      JT  Ra, end
//            MOV [BP+v], Rk          ->       (deleted)
//            ... MOV Rn, [BP+v] ...           ... MOV Rn, [BP+c] ...
//            MOV [BP+c], Rs                   MOV [BP+c], Rs
//            JMP start                        JMP start
//      end:                             end:
//
// The loop is "start .. end" in the text (cold and _slow blocks inside it included). Refused unless:
//   1. the ';@loop' facts pass add_loop() (counter written once, limit and step never, no jump into the body, the
//      function's frame unaliased and its range complete) and carry var= (V_FACTS);
//   2. the header is exactly the shape above, Rk distinct from Ra and untouched before the copy, the copy follows the
//      exit JT with only comments between (V_HEADER);
//   3. [BP+c] is written once in start..end, by the MOV right before the back-edge JMP (V_STEP);
//   4. everything else in start..end that names [BP+v] is a plain load "MOV Rn, [BP+v]" (V_USE);
//   5. no label of start..end other than start is the target of a jump from outside, its address is not taken, the
//      function has no computed jump (but v32lua's closure return), no instruction of the loop is volatile (V_ENTRY);
//   6. at every way out of the loop (the end label, and each jump from inside to a label outside start..end), every
//      path writes [BP+v] before reading it, up to a RET/HLT (or v32lua's closure return, is_closure_return); a computed jump, a label outside the function, running
//      off the function or the step budget refuse the loop (V_EXIT). The old code left the last value of `i` there,
//      the new one the start value: only a later read could tell.
// Then the ';@var' record of the variable is re-pointed at the counter slot, and 'var=' is taken off the ';@loop'
// line (the fact no longer holds). One trigger slot per loop.
// Shape B (counter already promoted to a register) does not match: the pass runs before promote-loops.
// V32OPT_LOOPVAR_DEBUG=1 prints the reason a loop with 'var=' was refused (stderr).
// ============================================================================
enum { V_OK, V_FACTS, V_HEADER, V_STEP, V_USE, V_ENTRY, V_EXIT, V_NREASONS };
static const char *v_reason[V_NREASONS] = { "rewritten", "facts", "header", "step", "use", "entry", "exit" };

static bool slot_is(const Operand *op, int off) {
    int o;
    return is_bp_slot(op, &o) && o == off;
}

static bool mentions_slot(const AsmNode *x, int off) {
    return (x->has_dst && slot_is(&x->dst_op, off)) || (x->has_src && slot_is(&x->src_op, off));
}

// v32lua's return from a closure with upvalues: "MOV SP, BP / POP BP / MOV Rn, [SP] / IADD SP, k / JMP Rn". The frame
// is gone and Rn is the caller's return address: a RET, for the rules below.
static bool is_closure_return(const Fn *f, int i) {
    if (i < 4) return false;
    const AsmNode *j = f->nodes[i], *a = f->nodes[i - 1], *m = f->nodes[i - 2], *p = f->nodes[i - 3], *s = f->nodes[i - 4];
    if (!j || !a || !m || !p || !s) return false;
    if (j->type != OP_JMP || !j->has_dst || j->dst_op.mode != MODE_REG) return false;
    if (a->type != OP_IADD || !str_case_eq(a->dst_op.reg, "SP") || a->dst_op.mode != MODE_REG ||
        a->src_op.mode != MODE_IMMEDIATE || a->src_op.is_float) return false;
    if (m->type != OP_MOV || m->dst_op.mode != MODE_REG || !str_case_eq(m->dst_op.reg, j->dst_op.reg) ||
        m->src_op.mode != MODE_INDIRECT || !str_case_eq(m->src_op.reg, "SP") || m->src_op.offset != 0) return false;
    if (p->type != OP_POP || p->dst_op.mode != MODE_REG || !str_case_eq(p->dst_op.reg, "BP")) return false;
    return s->type == OP_MOV && s->dst_op.mode == MODE_REG && str_case_eq(s->dst_op.reg, "SP") &&
           s->src_op.mode == MODE_REG && str_case_eq(s->src_op.reg, "BP");
}

// rule 6: from node index `start`, is [BP+v] written before any read on every path?
static bool slot_dead_from(const Fn *f, int start, int off) {
    bool *seen = calloc((size_t)f->n, sizeof(bool));
    int  *stack = malloc((size_t)(f->n + 2) * 2 * sizeof(int));
    if (!seen || !stack) { free(seen); free(stack); return false; }
    int sp = 0, steps = 0;
    bool ok = true;
    stack[sp++] = start;
    while (sp > 0 && ok) {
        int i = stack[--sp];
        for (;;) {
            if (i < 0 || i >= f->n || ++steps > 20000) { ok = false; break; }
            if (seen[i]) break;
            seen[i] = true;
            const AsmNode *x = f->nodes[i];
            if (mentions_slot(x, off)) {
                if (x->type == OP_MOV && x->has_dst && slot_is(&x->dst_op, off) && !(x->has_src && slot_is(&x->src_op, off)))
                    break;                                          // written: this path is done
                ok = false; break;                                  // read (or anything else)
            }
            if (x->type == OP_RET || x->type == OP_HLT || is_closure_return(f, i)) break;
            if (x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF) {
                const Operand *t = (x->type == OP_JMP) ? &x->dst_op : &x->src_op;
                if ((x->type == OP_JMP ? !x->has_dst : !x->has_src) || t->mode != MODE_IMMEDIATE) { ok = false; break; }
                int ti = find_label_idx(f, t->raw);
                if (ti < 0) { ok = false; break; }
                if (x->type == OP_JMP) { i = ti; continue; }
                if (sp >= 2 * f->n) { ok = false; break; }
                stack[sp++] = ti;
            }
            i++;
        }
    }
    free(seen); free(stack);
    return ok;
}

static int loop_var_one(Fn *f, const Loop *l, AsmNode *entry) {
    const LoopFacts *lf = l->lf;
    int si = l->si, bi = l->bi, c = l->ctr, v = lf->var;
    if (v == c || (lf->has_limit && v == lf->limit) || (lf->has_step && v == lf->step)) return V_FACTS;

    // 2. the header
    int i = si + 1;
    if (i >= f->n) return V_HEADER;
    const AsmNode *ld = f->nodes[i];
    if (ld->type != OP_MOV || !ld->has_dst || !ld->has_src || !slot_is(&ld->src_op, c)) return V_HEADER;
    int ra = reg_of(&ld->dst_op), rk = -1;
    if (ra < 0) return V_HEADER;
    i++;
    if (i < f->n && f->nodes[i]->type == OP_MOV && f->nodes[i]->has_src && reg_of(&f->nodes[i]->src_op) == ra &&
        reg_of(&f->nodes[i]->dst_op) >= 0 && reg_of(&f->nodes[i]->dst_op) != ra) {
        rk = reg_of(&f->nodes[i]->dst_op);
        i++;
    }
    if (rk < 0) return V_HEADER;                        // the compare destroys Ra: the copy needs Rk
    int nlim = 0;
    while (i < f->n && f->nodes[i]->type == OP_MOV && nlim < 2) {      // the limit: MOV Rx, <anything but a store>
        const AsmNode *x = f->nodes[i];
        int rx = reg_of(&x->dst_op);
        if (rx < 0 || rx == ra || rx == rk) return V_HEADER;
        if (x->has_src && (slot_is(&x->src_op, v))) return V_HEADER;
        nlim++; i++;
    }
    if (i >= f->n) return V_HEADER;
    const AsmNode *cmp = f->nodes[i];
    if (!(cmp->type == OP_FGT || cmp->type == OP_FLT || cmp->type == OP_FGE || cmp->type == OP_FLE) ||
        reg_of(&cmp->dst_op) != ra || (cmp->has_src && (reg_of(&cmp->src_op) == rk || slot_is(&cmp->src_op, v))))
        return V_HEADER;
    i++;
    if (i >= f->n) return V_HEADER;
    const AsmNode *jt = f->nodes[i];
    if (jt->type != OP_JT || reg_of(&jt->dst_op) != ra || !jt->has_src || jt->src_op.mode != MODE_IMMEDIATE) return V_HEADER;
    int e = find_label_idx(f, jt->src_op.raw);
    if (e <= bi) return V_HEADER;                       // the end label lies after the back edge
    i++;
    if (i >= f->n) return V_HEADER;
    AsmNode *copy = f->nodes[i];
    if (copy->type != OP_MOV || !copy->has_dst || !slot_is(&copy->dst_op, v) || !copy->has_src || reg_of(&copy->src_op) != rk)
        return V_HEADER;
    int ci = i;

    // 3. the counter: written once in start..end, right before the back edge
    int first = -1;
    if (count_writes(f, si, e - 1, c, true, &first) != 1 || first != bi - 1) return V_STEP;

    // 4. the other mentions of [BP+v]
    for (int k = si; k < e; k++) {
        const AsmNode *x = f->nodes[k];
        if (k == ci || !mentions_slot(x, v)) continue;
        if (x->type != OP_MOV || !x->has_dst || x->dst_op.mode != MODE_REG || !slot_is(&x->src_op, v)) return V_USE;
    }

    // 5. entries
    for (int k = 0; k < f->n; k++) {
        const AsmNode *x = f->nodes[k];
        if (x->type == OP_JMP && x->has_dst && x->dst_op.mode != MODE_IMMEDIATE && !is_closure_return(f, k)) return V_ENTRY;
        if ((x->type == OP_JT || x->type == OP_JF) && x->has_src && x->src_op.mode != MODE_IMMEDIATE) return V_ENTRY;
        if (k >= si && k < e) {
            if (node_is_volatile(x)) return V_ENTRY;
            continue;
        }
        if (x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF) {
            int t = find_label_idx(f, branch_label(x));
            if (t >= si && t < e) return V_ENTRY;
        } else if (x->type != OP_LABEL && x->type != OP_CALL && x->has_src && x->src_op.mode == MODE_IMMEDIATE) {
            int t = find_label_idx(f, x->src_op.raw);
            if (t >= si && t < e) return V_ENTRY;
        }
    }
    for (int k = si; k < e; k++) {                       // an address taken inside the loop
        const AsmNode *x = f->nodes[k];
        if (x->type == OP_LABEL || x->type == OP_CALL || x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF) continue;
        if (x->has_src && x->src_op.mode == MODE_IMMEDIATE) {
            int t = find_label_idx(f, x->src_op.raw);
            if (t >= si && t < e) return V_ENTRY;
        }
    }

    // 6. the ways out
    if (!slot_dead_from(f, e, v)) return V_EXIT;
    for (int k = si; k < e; k++) {
        const AsmNode *x = f->nodes[k];
        if (x->type != OP_JMP && x->type != OP_JT && x->type != OP_JF) continue;
        if (is_closure_return(f, k)) continue;
        int t = find_label_idx(f, branch_label(x));
        if (t < 0) return V_EXIT;
        if (t >= si && t <= e) continue;
        if (!slot_dead_from(f, t, v)) return V_EXIT;
    }

    if (!trigger_allowed()) return -1;

    // rewrite: the loads, the copy, the records
    char addr[32];
    snprintf(addr, sizeof(addr), "[BP%s%d]", c < 0 ? "-" : "+", c < 0 ? -c : c);
    for (int k = si; k < e; k++) {
        AsmNode *x = f->nodes[k];
        if (k == ci || !x->has_src || !slot_is(&x->src_op, v)) continue;
        insert_debug_comment(x->prev, OPT_LUA_LOOP_VAR, x->raw);
        x->src_op = parse_operand(addr);
        node_set_rawf(x, "    MOV %s, %s", x->dst_op.raw, addr);
    }
    insert_debug_comment(copy->prev, OPT_LUA_LOOP_VAR, copy->raw);
    remove_node(copy);
    f->nodes[ci] = NULL;

    // the variable's ';@var' record: the nearest one above the loop at BP<v> now lives in the counter slot
    char cslot[24];
    snprintf(cslot, sizeof(cslot), "BP%+d", c);
    for (AsmNode *p = f->nodes[si]->prev; p && p != entry; p = p->prev) {
        if (p->type != OP_OTHER) continue;
        if (varloc_has(p, p->next, v)) { varloc_rewrite(p, p->next, v, cslot); break; }
    }
    hints_loop_drop_var(f->nodes[si]);
    return V_OK;
}

static int loop_var_function(AsmNode *entry) {
    AsmNode *last = promote_function_last(entry);
    Fn f;
    memset(&f, 0, sizeof(f));
    int n = 0;
    bool any_var = false;
    for (AsmNode *x = entry->next; x; x = x->next) {
        if (x->type != OP_OTHER) {
            n++;
            if (x->type == OP_LABEL && (x->hints & NH_LOOP_FACTS)) {
                const LoopFacts *lf = hints_loop_facts(x);
                if (lf && lf->has_var) any_var = true;
            }
        }
        if (x == last) break;
    }
    if (!any_var || n < 8 || n > MAX_FN_NODES) return 0;
    f.nodes = malloc((size_t)n * sizeof(AsmNode *));
    if (!f.nodes) return 0;
    f.n = 0;
    for (AsmNode *x = entry->next; x; x = x->next) {
        if (x->type != OP_OTHER) f.nodes[f.n++] = x;
        if (x == last) break;
    }
    bool dbg = getenv("V32OPT_LOOPVAR_DEBUG") != NULL;
    f.frame_ok = promote_function_complete(entry) && promote_frame_unaliased(entry->next);

    int done = 0;
    // one loop at a time; the node array is rebuilt after each rewrite (one node is gone)
    for (int k = 0; k < f.n; k++) {
        AsmNode *lab = f.nodes[k];
        if (!lab || lab->type != OP_LABEL || !(lab->hints & NH_LOOP_FACTS)) continue;
        const LoopFacts *lf = hints_loop_facts(lab);
        if (!lf || !lf->has_var) continue;
        int r;
        f.nloops = 0;
        const char *why = "";
        if (!f.frame_ok) { r = V_FACTS; why = "(frame)"; }
        else if (!add_loop(&f, k)) { r = V_FACTS; why = "(loop)"; }
        else r = loop_var_one(&f, &f.loops[0], entry);
        if (dbg && r >= 0) {
            char nm[128];
            get_label_name(lab, nm, sizeof(nm));
            fprintf(stderr, "lua-loop-var: %s %s%s\n", nm, v_reason[r], why);
        }
        if (r == V_OK) {
            done++;
            int m = 0;
            for (int q = 0; q < f.n; q++) if (f.nodes[q]) f.nodes[m++] = f.nodes[q];
            f.n = m;
        }
    }
    free(f.nodes);
    return done;
}

int lua_loop_var(AsmNode *head)
{
    if (!is_lua_mode() || !head) return 0;
    int total = 0;
    promote_bounds_begin(head);
    for (AsmNode *n = head->next; n; n = n->next) {
        if (!promote_function_entry(n)) continue;
        total += loop_var_function(n);
    }
    return total;
}
