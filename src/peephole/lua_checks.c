#include "v32opt.h"
#include <stdint.h>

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

#define F_NUM     0x01    // a Lua number (not a NaN-boxed value)
#define F_WHOLE   0x02    // integer-valued, |v| <= 2^24: CFI / CIF round-trips exactly
#define F_GE1     0x04    // >= 1
#define F_TABLE   0x08    // a boxed table
#define F_IGE1    0x10    // (integer register) >= 1
#define F_COERCED 0x20    // a number, or a value __arith_coerce has already returned unchanged (coercing it again
                          // changes nothing: a numeric string became its number, anything else stays as it is)

#define NREG       11     // R0..R10 are tracked
#define MAX_SLOTS  32     // frame words tracked (loop counters and variables first)
#define MAX_GLOBS  16     // global words [var_x] tracked per function
#define NHOLD      (NREG + MAX_SLOTS + MAX_GLOBS)
#define H_SLOT(i)  (NREG + (i))
#define H_GLOB(i)  (NREG + MAX_SLOTS + (i))
#define MAX_LOOPS  32
#define MAX_FN_NODES 20000
#define WHOLE_MAX  16777216L
#define I32MIN     ((long long)INT32_MIN)
#define I32MAX     ((long long)INT32_MAX)
#define NUM_MAX    0x7EFFFFFFLL   // v32lua --int: math.maxinteger; 0x7F000000..0x7FFFFFFF are the boxed tags
#define WIDEN_AFTER 4             // a join whose ranges changed this often jumps to the next threshold

// One "holder" is a register R0..R10, a tracked frame word or a tracked global word. Per holder: the facts above,
// in --int mode the range [lo, hi] of the 32-bit value (signed), and a value number: two holders with the same
// non-zero vn hold the same value on every path to this point (a copy, a store, a load).
typedef struct {
    unsigned char f[NHOLD];
    int32_t lo[NHOLD], hi[NHOLD];
    int32_t vn[NHOLD];
} State;

typedef struct {
    int  si, bi;                 // index of the start label, of the back-edge JMP
    int  ctr, lim, stp;          // BP offsets (valid: has_*)
    bool has_lim, has_stp;
    unsigned char ctr_facts;     // what a load of the counter slot inside [si, bi] is
    bool int_ctr;                // --int: an integer loop (a float loop, "for x = 0.0, 1.0, 0.25", keeps floats)
    bool has_range;              // --int: and the counter is in [rlo, rhi] there
    long long rlo, rhi;
    const LoopFacts *lf;
} Loop;

typedef enum { G_NONE, G_NAN, G_INUM, G_TABLE, G_WHOLE, G_IGE1 } GuardKind;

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
    int      *nchg;              // joins: how often the state changed (widening)
    Guard    *guard;             // per node index: the guard that ends at that branch
    int       nslots;
    int       slot_off[MAX_SLOTS];
    int       nglobs;
    char      glob_name[MAX_GLOBS][64];
    bool      glob_weak[MAX_GLOBS];  // its address shows as a number: a store through a register may reach it
    Loop      loops[MAX_LOOPS];
    int       nloops;
    bool      frame_ok;          // frame words reachable only by name
} Fn;

// ---------------------------------------------------------------------------
// program-wide settings and facts (peephole_lua_checks / lua_loop_var fill them)
// ---------------------------------------------------------------------------
static bool g_int;               // v32lua --int output: numbers are 32-bit integers, tags 0x7F000000..0x7FFFFFFF
static bool g_nowrap;            // -fint-assume-no-tag-wrap

// The output of v32lua --int: the header says 'num=int', or (older output without it) the boxing defines say so.
bool lua_int_numbers(void) {
    if (hints_header_int()) return true;
    long tm = 0, nv = 0;
    bool f1 = true, f2 = true;
    if (define_numeric_value("BOXED_TESTMASK", &tm, NULL, &f1) && !f1 && ((unsigned long)tm & 0xFFFFFFFFUL) == 0xFF000000UL &&
        define_numeric_value("NAN_VALUE", &nv, NULL, &f2) && !f2 && ((unsigned long)nv & 0xFFFFFFFFUL) == 0x7F000000UL) {
        static bool warned = false;
        if (!warned && is_lua_mode()) {
            warned = true;
            fprintf(stderr, "v32opt: warning: integer-mode Lua output (%%define BOXED_TESTMASK 0xFF000000) without "
                            "'num=int' in its ';@hints' line: treated as v32lua --int\n");
        }
        return true;
    }
    return false;
}

// Global words whose address is taken somewhere ("MOV R1, var_x", a data word, a %define): a store through a register
// may write them, so they are never tracked. Sorted, for bsearch.
static char **g_esc;
static int    g_nesc;
// Global words whose address shows only as a number (v32lua's _ENV name table, a constant that happens to be equal):
// only a store through a register, MOVS/SETS, or a call that may make one can reach them. They are tracked, and
// those kill them ("weak" words).
static char **g_wesc;
static int    g_nwesc;
// Call targets that cannot change any global word (no store to one, no computed call or jump, no call to one that
// can: no Lua code can run in them, a metamethod included). Sorted by name.
typedef struct { char *name; bool keeps; bool keeps_num; } KeepEnt;
static KeepEnt *g_keep;
static int      g_nkeep;

// Named words other than globals that are a numeric %define ("%define RET_COUNT 0x37"), and the addresses of the
// global words: a store to such a word reaches a global only when its address is one of those (and then the global
// is a weak one: the number shows in the %define). Sorted, for bsearch.
typedef struct { char *name; long long addr; } DefEnt;
static DefEnt    *g_def;
static int        g_ndef;
static long long *g_vaddr;
static int        g_nvaddr;

static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static int cmp_def(const void *a, const void *b) { return strcmp(((const DefEnt *)a)->name, ((const DefEnt *)b)->name); }
static int cmp_ll(const void *a, const void *b) {
    long long x = *(const long long *)a, y = *(const long long *)b;
    return (x > y) - (x < y);
}
static int cmp_keep(const void *a, const void *b) { return strcmp(((const KeepEnt *)a)->name, ((const KeepEnt *)b)->name); }

static bool glob_escaped(const char *name) {
    return g_nesc > 0 && bsearch(&name, g_esc, (size_t)g_nesc, sizeof(char *), cmp_str) != NULL;
}
static bool glob_weak(const char *name) {
    return g_nwesc > 0 && bsearch(&name, g_wesc, (size_t)g_nwesc, sizeof(char *), cmp_str) != NULL;
}

// A store to the named word 'op' (not a global, not a frame word): 0 when it cannot reach a global word (a numeric
// %define whose address no global has), 1 when it may reach a weak one (its address is a global's), 2 when it is
// not known (any other name, or an offset).
static int named_store_reach(const Operand *op) {
    if (op->mode != MODE_INDIRECT || get_reg_index(op->reg) >= 0) return 0;
    if (strncmp(op->reg, "var_", 4) == 0) return 2;
    if (op->offset != 0 || g_ndef == 0) return 2;
    DefEnt key = { (char *)op->reg, 0 };
    const DefEnt *d = bsearch(&key, g_def, (size_t)g_ndef, sizeof(DefEnt), cmp_def);
    if (!d) return 2;
    long long a = d->addr & 0xFFFFFFFFLL;
    return (g_nvaddr > 0 && bsearch(&a, g_vaddr, (size_t)g_nvaddr, sizeof(long long), cmp_ll)) ? 1 : 0;
}

static bool call_keeps_globals(const AsmNode *call) {
    if (!call->has_dst || call->dst_op.mode != MODE_IMMEDIATE || g_nkeep == 0) return false;
    KeepEnt key = { (char *)call->dst_op.raw, false, false };
    char buf[128];
    safe_str_copy(buf, call->dst_op.raw, sizeof(buf));
    key.name = trim(buf);
    const KeepEnt *e = bsearch(&key, g_keep, (size_t)g_nkeep, sizeof(KeepEnt), cmp_keep);
    return e && e->keeps;
}

// ... and never stores through a register either (so it keeps the weak words too)
static bool call_keeps_weak(const AsmNode *call) {
    if (!call->has_dst || call->dst_op.mode != MODE_IMMEDIATE || g_nkeep == 0) return false;
    KeepEnt key = { NULL, false, false };
    char buf[128];
    safe_str_copy(buf, call->dst_op.raw, sizeof(buf));
    key.name = trim(buf);
    const KeepEnt *e = bsearch(&key, g_keep, (size_t)g_nkeep, sizeof(KeepEnt), cmp_keep);
    return e && e->keeps && e->keeps_num;
}

// a write to memory through a register (not the frame, not a word by name): it may reach a weak word
static bool stores_through_reg(const AsmNode *x) {
    if (x->type == OP_MOVS || x->type == OP_SETS) return true;
    if (!x->has_dst || x->dst_op.mode != MODE_INDIRECT || x->type == OP_PUSH) return false;
    if (x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF || x->type == OP_CALL) return false;
    if (get_reg_index(x->dst_op.reg) < 0) return false;            // a named word
    if (str_case_eq(x->dst_op.reg, "BP") || str_case_eq(x->dst_op.reg, "SP")) return false;
    return true;
}

static bool is_glob_name(const char *s) { return strncmp(s, "var_", 4) == 0; }

// a direct global word: "[var_x]"
static bool is_glob_word(const Operand *op) {
    return op->mode == MODE_INDIRECT && op->offset == 0 && is_glob_name(op->reg) && get_reg_index(op->reg) < 0;
}

// a named memory word other than a frame word: "[label]" (written by the runtime: may be a global)
static bool is_named_word(const Operand *op) {
    return op->mode == MODE_INDIRECT && get_reg_index(op->reg) < 0;
}

static void globals_free(void) {
    for (int i = 0; i < g_nesc; i++) free(g_esc[i]);
    free(g_esc); g_esc = NULL; g_nesc = 0;
    for (int i = 0; i < g_nwesc; i++) free(g_wesc[i]);
    free(g_wesc); g_wesc = NULL; g_nwesc = 0;
    for (int i = 0; i < g_nkeep; i++) free(g_keep[i].name);
    free(g_keep); g_keep = NULL; g_nkeep = 0;
    for (int i = 0; i < g_ndef; i++) free(g_def[i].name);
    free(g_def); g_def = NULL; g_ndef = 0;
    free(g_vaddr); g_vaddr = NULL; g_nvaddr = 0;
}

static void esc_add(char ***arr, int *n, int *cap, const char *s, size_t len) {
    if (*n >= *cap) {
        int nc = *cap ? *cap * 2 : 64;
        char **na = realloc(*arr, (size_t)nc * sizeof(char *));
        if (!na) return;
        *arr = na; *cap = nc;
    }
    char *c = malloc(len + 1);
    if (!c) return;
    memcpy(c, s, len); c[len] = '\0';
    (*arr)[(*n)++] = c;
}

static bool ident_char(int c) { return isalnum(c) || c == '_' || c == '.'; }

static void globals_build(AsmNode *head) {
    globals_free();
    // 1. escaped globals: any mention of var_x that is not exactly "[var_x]" (or its label)
    int cap = 0;
    for (AsmNode *n = head; n; n = n->next) {
        if (!n->raw) continue;
        const char *s = n->raw;
        size_t len = strcspn(s, ";");                       // comments do not count
        size_t p0 = 0;
        {   // "%define var_x ADDRESS" declares the word: its name there is no escape (its value still is scanned)
            size_t k = strspn(s, " \t");
            if (strncasecmp(s + k, "%define", 7) == 0 && (s[k + 7] == ' ' || s[k + 7] == '\t')) {
                k += 7 + strspn(s + k + 7, " \t");
                while (k < len && ident_char((unsigned char)s[k])) k++;
                p0 = k;
            }
        }
        for (size_t p = p0; p + 4 <= len; p++) {
            if (strncmp(s + p, "var_", 4) != 0 || (p > 0 && ident_char((unsigned char)s[p - 1]))) continue;
            size_t q = p;
            while (q < len && ident_char((unsigned char)s[q])) q++;
            size_t a = p, b = q;
            while (a > 0 && (s[a - 1] == ' ' || s[a - 1] == '\t')) a--;
            while (b < len && (s[b] == ' ' || s[b] == '\t')) b++;
            bool direct = a > 0 && s[a - 1] == '[' && b < len && s[b] == ']';
            bool label  = n->type == OP_LABEL && b < len && s[b] == ':';
            if (!direct && !label) esc_add(&g_esc, &g_nesc, &cap, s + p, q - p);
            p = q;
        }
    }
    // 1b. a word's NUMERIC address used anywhere else (an immediate, a data word such as v32lua's _ENV name table,
    //     another %define) may reach it through a register: escaped too. So is a word whose address is not a number.
    {
        typedef struct { char name[64]; long long addr; } VarAddr;
        VarAddr *va = NULL; int nva = 0, vcap = 0, wcap = 0, dcap = 0;
        for (AsmNode *n = head; n; n = n->next) {
            if (!n->raw) continue;
            const char *s = n->raw;
            size_t k = strspn(s, " \t");
            if (strncasecmp(s + k, "%define", 7) != 0 || (s[k + 7] != ' ' && s[k + 7] != '\t')) continue;
            k += 7 + strspn(s + k + 7, " \t");
            size_t a = k;
            while (ident_char((unsigned char)s[k])) k++;
            if (k == a || k - a >= 64) continue;
            bool is_var = k - a >= 5 && strncmp(s + a, "var_", 4) == 0;
            char val[64];
            size_t v0 = k + strspn(s + k, " \t"), vl = strcspn(s + v0, " \t;\r\n");
            char *end = NULL;
            long long addr = 0;
            if (vl > 0 && vl < sizeof(val)) {
                memcpy(val, s + v0, vl); val[vl] = '\0';
                addr = strtoll(val, &end, 0);
            }
            if (!is_var) {                                  // another numeric %define: a word a store may name
                if (!end || *end || vl == 0) continue;
                if (g_ndef >= dcap) {
                    int nc = dcap ? dcap * 2 : 64;
                    DefEnt *nd = realloc(g_def, (size_t)nc * sizeof(DefEnt));
                    if (!nd) continue;                      // not listed: a store to it stays "not known"
                    g_def = nd; dcap = nc;
                }
                g_def[g_ndef].name = malloc(k - a + 1);
                if (!g_def[g_ndef].name) continue;
                memcpy(g_def[g_ndef].name, s + a, k - a);
                g_def[g_ndef].name[k - a] = '\0';
                g_def[g_ndef].addr = addr;
                g_ndef++;
                continue;
            }
            if (!end || *end || vl == 0) { esc_add(&g_esc, &g_nesc, &cap, s + a, k - a); continue; }
            if (nva >= vcap) {
                int nc = vcap ? vcap * 2 : 64;
                VarAddr *nv = realloc(va, (size_t)nc * sizeof(VarAddr));
                if (!nv) { esc_add(&g_esc, &g_nesc, &cap, s + a, k - a); continue; }
                va = nv; vcap = nc;
            }
            memcpy(va[nva].name, s + a, k - a); va[nva].name[k - a] = '\0';
            va[nva++].addr = addr;
        }
        for (AsmNode *n = nva ? head : NULL; n; n = n->next) {
            if (!n->raw) continue;
            const char *s = n->raw;
            size_t len = strcspn(s, ";"), p0 = 0;
            size_t k = strspn(s, " \t");
            if (strncasecmp(s + k, "%define", 7) == 0 && (s[k + 7] == ' ' || s[k + 7] == '\t')) {
                size_t a = k + 7 + strspn(s + k + 7, " \t");
                if (strncmp(s + a, "var_", 4) == 0) continue;     // a word's own address
            }
            for (size_t p = p0; p < len; p++) {
                if (!isdigit((unsigned char)s[p]) || (p > 0 && ident_char((unsigned char)s[p - 1]))) continue;
                size_t q = p;
                while (q < len && (isalnum((unsigned char)s[q]) || s[q] == '_')) q++;
                char tok[40];
                if (q - p < sizeof(tok)) {
                    memcpy(tok, s + p, q - p); tok[q - p] = '\0';
                    char *end = NULL;
                    long long v = strtoll(tok, &end, 0);
                    if (end && !*end)
                        for (int i = 0; i < nva; i++)
                            if ((v & 0xFFFFFFFFLL) == (va[i].addr & 0xFFFFFFFFLL))
                                esc_add(&g_wesc, &g_nwesc, &wcap, va[i].name, strlen(va[i].name));
                }
                p = q;
            }
        }
        // the globals' addresses; two globals at one address: neither is tracked (a store to one changes the other)
        g_vaddr = malloc((size_t)(nva ? nva : 1) * sizeof(long long));
        for (int i = 0; g_vaddr && i < nva; i++) g_vaddr[i] = va[i].addr & 0xFFFFFFFFLL;
        if (g_vaddr) {
            g_nvaddr = nva;
            qsort(g_vaddr, (size_t)nva, sizeof(long long), cmp_ll);
            for (int i = 0; i < nva; i++)
                for (int j = i + 1; j < nva; j++)
                    if ((va[i].addr & 0xFFFFFFFFLL) == (va[j].addr & 0xFFFFFFFFLL)) {
                        esc_add(&g_esc, &g_nesc, &cap, va[i].name, strlen(va[i].name));
                        esc_add(&g_esc, &g_nesc, &cap, va[j].name, strlen(va[j].name));
                    }
        } else {
            g_ndef = 0;                                     // no address list: no store by name is known harmless
        }
        if (g_ndef > 1) qsort(g_def, (size_t)g_ndef, sizeof(DefEnt), cmp_def);
        free(va);
    }
    if (g_nesc > 1) qsort(g_esc, (size_t)g_nesc, sizeof(char *), cmp_str);
    if (g_nwesc > 1) qsort(g_wesc, (size_t)g_nwesc, sizeof(char *), cmp_str);

    // 2. call targets that keep every global word: a least fixed point over the program
    int n = 0;
    for (AsmNode *x = head; x; x = x->next) n++;
    AsmNode **all = malloc((size_t)(n ? n : 1) * sizeof(AsmNode *));
    if (!all) return;
    n = 0;
    for (AsmNode *x = head; x; x = x->next) all[n++] = x;
    // labels by name
    typedef struct { char *name; int idx; } Lbl;
    int nl = 0;
    for (int i = 0; i < n; i++) if (all[i]->type == OP_LABEL) nl++;
    Lbl *lbl = malloc((size_t)(nl ? nl : 1) * sizeof(Lbl));
    if (!lbl) { free(all); return; }
    nl = 0;
    for (int i = 0; i < n; i++) {
        if (all[i]->type != OP_LABEL) continue;
        char b[128];
        get_label_name(all[i], b, sizeof(b));
        char *t = trim(b);
        lbl[nl].name = strdup(t);
        lbl[nl].idx = i;
        if (lbl[nl].name) nl++;
    }
    qsort(lbl, (size_t)nl, sizeof(Lbl), cmp_str);           // the name is the first member
    // the call targets
    int kcap = 0;
    for (int i = 0; i < n; i++) {
        const AsmNode *x = all[i];
        if (x->type != OP_CALL || !x->has_dst || x->dst_op.mode != MODE_IMMEDIATE) continue;
        char b[128];
        safe_str_copy(b, x->dst_op.raw, sizeof(b));
        char *t = trim(b);
        bool dup = false;
        for (int k = 0; k < g_nkeep && !dup; k++) if (strcmp(g_keep[k].name, t) == 0) dup = true;
        if (dup) continue;
        if (g_nkeep >= kcap) {
            int nc = kcap ? kcap * 2 : 64;
            KeepEnt *nk = realloc(g_keep, (size_t)nc * sizeof(KeepEnt));
            if (!nk) break;
            g_keep = nk; kcap = nc;
        }
        g_keep[g_nkeep].name = strdup(t);
        g_keep[g_nkeep].keeps = true;                        // optimistic start; the walks below take it back
        if (g_keep[g_nkeep].name) g_nkeep++;
    }
    if (g_nkeep > 1) qsort(g_keep, (size_t)g_nkeep, sizeof(KeepEnt), cmp_keep);

    // mode 0: keeps (no store to a named word); mode 1: keeps_num (nor through a register), among the ones that keep
    for (int k = 0; k < g_nkeep; k++) g_keep[k].keeps_num = true;
    int *stamp = calloc((size_t)(n ? n : 1), sizeof(int));
    int *stack = malloc((size_t)(n + 1) * sizeof(int));
    if (!stamp || !stack) {
        for (int k = 0; k < g_nkeep; k++) g_keep[k].keeps = g_keep[k].keeps_num = false;
    } else for (int mode = 0; mode < 2; mode++) {
        #define KF(e) (mode ? (e).keeps_num : (e).keeps)
        if (mode) for (int k = 0; k < g_nkeep; k++) g_keep[k].keeps_num = g_keep[k].keeps;
        int walk = 0;
        bool changed = true;
        for (int round = 0; changed && round < 64; round++) {
            changed = false;
            for (int k = 0; k < g_nkeep; k++) {
                if (!KF(g_keep[k])) continue;
                const char *key = g_keep[k].name;
                Lbl *e = bsearch(&key, lbl, (size_t)nl, sizeof(Lbl), cmp_str);
                bool touches = (e == NULL);
                walk++;
                int sp = 0, steps = 0;
                if (e) stack[sp++] = e->idx;
                while (sp > 0 && !touches) {
                    int i = stack[--sp];
                    for (; !touches; i++) {
                        if (i >= n || ++steps > 200000) { touches = true; break; }
                        if (stamp[i] == walk) break;
                        stamp[i] = walk;
                        const AsmNode *x = all[i];
                        if (x->type == OP_OTHER) {
                            if (is_directive_node(x) || is_preprocessor_node(x)) { touches = true; break; }
                            continue;
                        }
                        if (x->type == OP_LABEL) continue;
                        if (x->type == OP_RET || x->type == OP_HLT) break;
                        if (x->type == OP_CALL) {
                            if (!x->has_dst || x->dst_op.mode != MODE_IMMEDIATE) { touches = true; break; }
                            KeepEnt kk; char b[128];
                            safe_str_copy(b, x->dst_op.raw, sizeof(b));
                            kk.name = trim(b);
                            const KeepEnt *ce = bsearch(&kk, g_keep, (size_t)g_nkeep, sizeof(KeepEnt), cmp_keep);
                            if (!ce || !KF(*ce)) { touches = true; break; }
                            continue;
                        }
                        if (x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF) {
                            const Operand *t = (x->type == OP_JMP) ? &x->dst_op : &x->src_op;
                            bool has = (x->type == OP_JMP) ? x->has_dst : x->has_src;
                            if (!has || t->mode != MODE_IMMEDIATE) { touches = true; break; }
                            char b[128];
                            safe_str_copy(b, t->raw, sizeof(b));
                            const char *tk = trim(b);
                            Lbl *te = bsearch(&tk, lbl, (size_t)nl, sizeof(Lbl), cmp_str);
                            if (!te) { touches = true; break; }
                            if (x->type == OP_JMP) { i = te->idx - 1; continue; }
                            if (sp >= n) { touches = true; break; }
                            stack[sp++] = te->idx;
                            continue;
                        }
                        // a store to a named word (a global, or anything the runtime keeps by name)
                        // (a numeric %define whose address no global has cannot be one; one whose address a global has
                        // can be only a weak one)
                        if (x->has_dst && is_named_word(&x->dst_op) && x->type != OP_PUSH &&
                            x->type != OP_JMP && x->type != OP_JT && x->type != OP_JF) {
                            int reach = named_store_reach(&x->dst_op);
                            if (reach == 2 || (reach == 1 && mode)) { touches = true; break; }
                        }
                        if (mode && (stores_through_reg(x) || node_is_volatile(x))) { touches = true; break; }
                    }
                }
                if (touches) { if (mode) g_keep[k].keeps_num = false; else g_keep[k].keeps = false; changed = true; }
            }
        }
        if (changed) for (int k = 0; k < g_nkeep; k++) { if (mode) g_keep[k].keeps_num = false; else g_keep[k].keeps = false; }   // did not settle: trust none
        #undef KF
    }
    free(stamp); free(stack);
    for (int i = 0; i < nl; i++) free(lbl[i].name);
    free(lbl); free(all);
}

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

// the value of an integer immediate (a literal, or a %define passes may resolve)
static bool imm_value(const Operand *op, long long *v) {
    if (op->mode != MODE_IMMEDIATE || op->is_float || !is_numeric_immediate(op)) return false;
    const char *r = op->raw;
    while (isspace((unsigned char)*r)) r++;
    if (isdigit((unsigned char)r[0]) || r[0] == '-') {
        long x = parse_imm_val(r);
        *v = (long long)(int32_t)(uint32_t)(unsigned long)x;
    } else {
        *v = (long long)op->immediate;
    }
    return true;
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
                // float numbers: "AND NAN_VALUE / IEQ NAN_VALUE"; v32lua --int: "AND BOXED_TESTMASK / IEQ NAN_VALUE"
                // (the float shape means something else there: it is not matched)
                if (!g_int && sym_is(&a->src_op, "NAN_VALUE") && sym_is(&e->src_op, "NAN_VALUE")) {
                    g->kind = G_NAN; g->first = b - 3; g->rx = rx; return true;
                }
                if (g_int && sym_is(&a->src_op, "BOXED_TESTMASK") && sym_is(&e->src_op, "NAN_VALUE")) {
                    g->kind = G_INUM; g->first = b - 3; g->rx = rx; return true;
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
// holders
// ---------------------------------------------------------------------------
static int slot_index(const Fn *f, int off) {
    for (int i = 0; i < f->nslots; i++) if (f->slot_off[i] == off) return i;
    return -1;
}

static int glob_index(const Fn *f, const Operand *op) {
    if (!is_glob_word(op)) return -1;
    for (int i = 0; i < f->nglobs; i++) if (strcmp(f->glob_name[i], op->reg) == 0) return i;
    return -1;
}

// the holder an operand names: a register, a tracked frame word or a tracked global word (-1: none)
static int holder_of(const Fn *f, const Operand *op) {
    int r = reg_of(op);
    if (r >= 0) return r;
    int off;
    if (f->frame_ok && is_bp_slot(op, &off)) { int s = slot_index(f, off); return s >= 0 ? H_SLOT(s) : -1; }
    int g = glob_index(f, op);
    return g >= 0 ? H_GLOB(g) : -1;
}

// what is known about a holder (in --int mode "number" and ">= 1" come from its range)
static unsigned char hfacts(const State *s, int h) {
    unsigned char x = s->f[h];
    if (g_int) {
        x &= (unsigned char)~(F_NUM | F_IGE1 | F_WHOLE | F_GE1);
        if (s->hi[h] <= NUM_MAX) x |= F_NUM | F_COERCED;
        if (s->lo[h] >= 1) x |= F_IGE1;
    } else if (x & F_NUM) {
        x |= F_COERCED;
    }
    return x;
}

static void h_set(State *s, int h, int32_t vn, unsigned char f, long long lo, long long hi) {
    if (vn != 0)
        for (int k = 0; k < NHOLD; k++) if (k != h && s->vn[k] == vn) s->vn[k] = 0;   // they held an older value
    s->f[h] = f;
    s->lo[h] = (int32_t)(lo < I32MIN ? I32MIN : lo);
    s->hi[h] = (int32_t)(hi > I32MAX ? I32MAX : hi);
    s->vn[h] = vn;
}

static void h_kill(State *s, int h) { s->f[h] = 0; s->lo[h] = INT32_MIN; s->hi[h] = INT32_MAX; s->vn[h] = 0; }

static void h_copy(State *s, int d, int src) {
    s->f[d] = s->f[src]; s->lo[d] = s->lo[src]; s->hi[d] = s->hi[src]; s->vn[d] = s->vn[src];
}

static void state_unknown(State *s) { for (int h = 0; h < NHOLD; h++) h_kill(s, h); }

// ---------------------------------------------------------------------------
// --int: ranges of integer results
// ---------------------------------------------------------------------------
typedef struct { long long lo, hi; } Rng;
static const Rng RNG_FULL = { (long long)INT32_MIN, (long long)INT32_MAX };

static Rng rng_of(const Fn *f, const State *s, const Operand *op, bool *known_num) {
    long long v;
    int h = holder_of(f, op);
    Rng r = RNG_FULL;
    if (h >= 0) { r.lo = s->lo[h]; r.hi = s->hi[h]; }
    else if (imm_value(op, &v)) { r.lo = r.hi = v; }
    if (known_num) *known_num = r.hi <= NUM_MAX;
    return r;
}

// an exact result range (in 64 bits) as the 32-bit register holds it: a result that may wrap around is unknown --
// unless -fint-assume-no-tag-wrap says arithmetic on numbers stays within math.mininteger..math.maxinteger
static Rng int_result(Rng r, bool ins_num) {
    if (g_nowrap && ins_num) {
        if (r.lo < I32MIN) r.lo = I32MIN;
        if (r.hi > NUM_MAX) r.hi = NUM_MAX;
        if (r.lo > r.hi) { r.lo = I32MIN; r.hi = NUM_MAX; }
        return r;
    }
    if (r.lo < I32MIN || r.hi > I32MAX) return RNG_FULL;
    return r;
}

static long long q_trunc(long long a, long long b) { return a / b; }      // C: toward zero, as the CPU

static Rng rng_idiv(Rng a, Rng b, bool ins_num) {
    long long ds[4]; int nd = 0;
    long long cand[4] = { b.lo, b.hi, -1, 1 };
    for (int k = 0; k < 4; k++) if (cand[k] != 0 && cand[k] >= b.lo && cand[k] <= b.hi) ds[nd++] = cand[k];
    if (nd == 0) return RNG_FULL;                     // divides by 0 only: the CPU stops
    Rng r = { 0, 0 };
    bool first = true;
    long long as[2] = { a.lo, a.hi };
    for (int i = 0; i < 2; i++) for (int k = 0; k < nd; k++) {
        long long q = q_trunc(as[i], ds[k]);
        if (first || q < r.lo) r.lo = q;
        if (first || q > r.hi) r.hi = q;
        first = false;
    }
    return int_result(r, ins_num);                    // INT_MIN / -1 = 2^31 wraps
}

static Rng rng_imod(Rng a, Rng b) {
    long long m = b.hi > -b.lo ? b.hi : -b.lo;       // the largest |divisor|
    if (m <= 1) { Rng z = { 0, 0 }; return z; }      // x % 1 = 0, x % -1 = 0 (the CPU), 0: stops
    Rng r;
    if (a.lo >= 0)      { r.lo = 0;          r.hi = a.hi < m - 1 ? a.hi : m - 1; }
    else if (a.hi <= 0) { r.lo = a.lo > -(m - 1) ? a.lo : -(m - 1); r.hi = 0; }
    else                { r.lo = -(m - 1);   r.hi = m - 1; }
    return r;
}

static long long pow2_cover(long long x) {           // the smallest 2^k - 1 >= x (x >= 0)
    long long p = 1;
    while (p - 1 < x && p < (1LL << 32)) p <<= 1;
    return p - 1;
}

// the range of Rd after an integer instruction of v32lua --int code (RNG_FULL: unknown)
static Rng int_transfer(const Fn *f, const State *s, const AsmNode *n, int d) {
    Rng a = { s->lo[d], s->hi[d] };
    bool an = a.hi <= NUM_MAX, bn = true;
    Rng b = n->has_src ? rng_of(f, s, &n->src_op, &bn) : RNG_FULL;
    Rng r = RNG_FULL;
    switch (n->type) {
        case OP_IADD: r.lo = a.lo + b.lo; r.hi = a.hi + b.hi; return int_result(r, an && bn);
        case OP_ISUB: r.lo = a.lo - b.hi; r.hi = a.hi - b.lo; return int_result(r, an && bn);
        case OP_IMUL: {
            long long p[4] = { a.lo * b.lo, a.lo * b.hi, a.hi * b.lo, a.hi * b.hi };
            r.lo = r.hi = p[0];
            for (int k = 1; k < 4; k++) { if (p[k] < r.lo) r.lo = p[k]; if (p[k] > r.hi) r.hi = p[k]; }
            return int_result(r, an && bn);
        }
        case OP_IDIV: return rng_idiv(a, b, an && bn);
        case OP_IMOD: return rng_imod(a, b);
        case OP_ISGN: r.lo = -a.hi; r.hi = -a.lo; return int_result(r, an);
        case OP_IABS:
            if (a.lo >= 0)      r = a;
            else if (a.hi <= 0) { r.lo = -a.hi; r.hi = -a.lo; }
            else                { r.lo = 0; r.hi = -a.lo > a.hi ? -a.lo : a.hi; }
            return int_result(r, an);                 // abs(INT_MIN) wraps
        case OP_IMIN: r.lo = a.lo < b.lo ? a.lo : b.lo; r.hi = a.hi < b.hi ? a.hi : b.hi; return r;
        case OP_IMAX: r.lo = a.lo > b.lo ? a.lo : b.lo; r.hi = a.hi > b.hi ? a.hi : b.hi; return r;
        case OP_AND:
            if (a.lo >= 0 && b.lo >= 0) { r.lo = 0; r.hi = a.hi < b.hi ? a.hi : b.hi; }
            else if (b.lo >= 0)         { r.lo = 0; r.hi = b.hi; }
            else if (a.lo >= 0)         { r.lo = 0; r.hi = a.hi; }
            return r;
        case OP_OR: case OP_XOR:
            if (a.lo >= 0 && b.lo >= 0) { r.lo = 0; r.hi = pow2_cover(a.hi > b.hi ? a.hi : b.hi); }
            return r;
        case OP_NOT: r.lo = -a.hi - 1; r.hi = -a.lo - 1; return r;
        case OP_SHL: {
            long long v;
            if (!n->has_src || !imm_value(&n->src_op, &v)) return RNG_FULL;
            if (v == 0) return a;
            if (v > 0) {
                int k = (int)(v & 31);
                if (k == 0) return a;
                if (a.lo >= 0) { r.lo = a.lo << k; r.hi = a.hi << k; return int_result(r, an); }
                return g_nowrap && an ? int_result(RNG_FULL, true) : RNG_FULL;
            }
            int k = (int)((-v) & 31);
            if (k == 0) return a;
            if (a.lo >= 0) { r.lo = a.lo >> k; r.hi = a.hi >> k; }
            else           { r.lo = 0; r.hi = (long long)(0xFFFFFFFFULL >> k); }       // logical: the bit pattern
            return r;
        }
        case OP_IEQ: case OP_INE: case OP_IGT: case OP_IGE: case OP_ILT: case OP_ILE:
        case OP_FEQ: case OP_FNE: case OP_FGT: case OP_FGE: case OP_FLT: case OP_FLE:
        case OP_CIB: case OP_CFB: case OP_BNOT:
            r.lo = 0; r.hi = 1; return r;
        case OP_CIF:                                   // |int| <= 2^31: the float's bits are <= 0x4F000000 or negative
            r.lo = I32MIN; r.hi = 0x4F000000LL; return r;
        case OP_CFI:                                   // a float out of range converts to anything
            return g_nowrap ? int_result(RNG_FULL, true) : RNG_FULL;
        default:
            return RNG_FULL;
    }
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

static bool int_literal_whole(const Operand *op, long *v) {
    if (op->mode != MODE_IMMEDIATE || !op->is_float) return false;
    float x = op->float_value;
    if (x < 1.0f || x > (float)WHOLE_MAX) return false;
    if ((float)(long)x != x) return false;
    *v = (long)x;
    return true;
}

static bool is_coerce_call(const AsmNode *n) {
    return n->type == OP_CALL && n->has_dst && sym_is(&n->dst_op, "__arith_coerce");
}

// facts and range a value written from immediate `s` gets
static void imm_facts(const Operand *s, unsigned char *nf, long long *lo, long long *hi) {
    long iv;
    long long v;
    *nf = 0; *lo = I32MIN; *hi = I32MAX;
    if (g_int) {
        if (imm_value(s, &v)) { *lo = *hi = v; }
    } else if (s->mode == MODE_IMMEDIATE && s->is_float) {
        *nf = F_NUM;
        if (int_literal_whole(s, &iv)) *nf |= F_WHOLE | F_GE1;
    }
}

// ---------------------------------------------------------------------------
// transfer function. st: in; after the call st is the state after the instruction (fall-through edge).
// ---------------------------------------------------------------------------
static void transfer(const Fn *f, int idx, State *st) {
    const AsmNode *n = f->nodes[idx];
    if (n->type == OP_LABEL) return;
    int32_t fresh = (int32_t)idx + 1;                 // the value number of a value defined here

    if (n->type == OP_CALL) {
        const FnHints *h = hints_fn_of_call(n);
        for (int r = 0; r < NREG; r++) {
            if (h && h->clobbers_known && !((h->clobbers >> r) & 1u)) continue;
            h_kill(st, r);
        }
        if (!call_keeps_globals(n))
            for (int g = 0; g < f->nglobs; g++) h_kill(st, H_GLOB(g));
        else if (!call_keeps_weak(n))
            for (int g = 0; g < f->nglobs; g++) if (f->glob_weak[g]) h_kill(st, H_GLOB(g));
        if (is_coerce_call(n)) h_set(st, 0, fresh, F_COERCED, I32MIN, I32MAX);
        return;                                    // frame words are out of the callee's reach (frame_ok)
    }
    if (node_is_volatile(n))                          // a volatile access: others may change any global word
        for (int g = 0; g < f->nglobs; g++) h_kill(st, H_GLOB(g));
    if (stores_through_reg(n))                        // a store through a register may reach a weak word
        for (int g = 0; g < f->nglobs; g++) if (f->glob_weak[g]) h_kill(st, H_GLOB(g));
    if (n->has_dst && is_named_word(&n->dst_op) && n->type != OP_PUSH && n->type != OP_JMP &&
        n->type != OP_JT && n->type != OP_JF && n->type != OP_CALL && named_store_reach(&n->dst_op) == 1)
        for (int g = 0; g < f->nglobs; g++) if (f->glob_weak[g]) h_kill(st, H_GLOB(g));   // a %define at its address

    // memory words written by name
    if (n->has_dst && n->dst_op.mode == MODE_INDIRECT &&
        n->type != OP_PUSH && n->type != OP_JMP && n->type != OP_JT && n->type != OP_JF) {
        int hd = holder_of(f, &n->dst_op);
        if (hd >= NREG) {
            int hs = (n->type == OP_MOV && n->has_src) ? holder_of(f, &n->src_op) : -1;
            if (hs >= 0 && hs < NREG) {
                if (st->vn[hs] == 0) st->vn[hs] = fresh;   // name the value, so a check of either holder holds for both
                h_copy(st, hd, hs);
            }
            else if (n->type == OP_MOV && n->has_src && n->src_op.mode == MODE_IMMEDIATE) {
                unsigned char nf; long long lo, hi;
                imm_facts(&n->src_op, &nf, &lo, &hi);
                h_set(st, hd, fresh, nf, lo, hi);
            } else h_kill(st, hd);
        }
        return;
    }

    // register written?
    if (!n->has_dst || n->dst_op.mode != MODE_REG) return;
    switch (n->type) {
        case OP_JMP: case OP_JT: case OP_JF: case OP_PUSH: case OP_CALL: case OP_OUT: return;
        default: break;
    }
    if (str_case_eq(n->dst_op.reg, "BP"))             // the frame moved: no frame word is what it was
        for (int s = 0; s < f->nslots; s++) h_kill(st, H_SLOT(s));
    int d = reg_of(&n->dst_op);
    if (d < 0) return;

    if (n->type == OP_MOV && n->has_src) {
        const Operand *s = &n->src_op;
        int hs = holder_of(f, s);
        int off;
        if (hs >= 0) {
            if (st->vn[hs] == 0) st->vn[hs] = fresh;       // name the value, so a check of either holder holds for both
            h_copy(st, d, hs);
        } else if (s->mode == MODE_IMMEDIATE) {
            unsigned char nf; long long lo, hi;
            imm_facts(s, &nf, &lo, &hi);
            h_set(st, d, fresh, nf, lo, hi);
        } else {
            h_set(st, d, fresh, 0, I32MIN, I32MAX);
        }
        // the counter of a counted loop, read inside that loop
        if (is_bp_slot(s, &off)) {
            for (int i = 0; i < f->nloops; i++) {
                const Loop *l = &f->loops[i];
                if (l->ctr != off || idx < l->si || idx > l->bi) continue;
                st->f[d] |= l->ctr_facts;
                if (l->has_range) {
                    if (st->lo[d] < l->rlo) st->lo[d] = (int32_t)l->rlo;
                    if (st->hi[d] > l->rhi) st->hi[d] = (int32_t)l->rhi;
                    if (st->lo[d] > st->hi[d]) { st->lo[d] = (int32_t)l->rlo; st->hi[d] = (int32_t)l->rhi; }
                }
                break;
            }
        }
        return;
    }

    unsigned char nf = 0;
    long long lo = I32MIN, hi = I32MAX;
    if (g_int) {
        Rng r = int_transfer(f, st, n, d);
        lo = r.lo; hi = r.hi;
    } else if (is_float_arith(n->type)) {
        nf = F_NUM;
    } else if (n->type == OP_CFI) {
        // an integer now; >= 1 survives the conversion when the float was a whole number >= 1
        unsigned char old = st->f[d];
        nf = ((old & F_WHOLE) && (old & F_GE1)) ? F_IGE1 : 0;
    }
    h_set(st, d, fresh, nf, lo, hi);
}

// Narrow the holders that hold the value of holder h0 (its value number): facts added, range intersected.
// False: the range is empty (the edge is never taken).
static bool narrow(State *s, int h0, unsigned char addf, long long lo, long long hi) {
    int32_t vn = s->vn[h0];
    bool ok = true;
    for (int h = 0; h < NHOLD; h++) {
        if (h != h0 && (vn == 0 || s->vn[h] != vn)) continue;
        s->f[h] |= addf;
        if (lo > s->lo[h]) s->lo[h] = (int32_t)(lo > I32MAX ? I32MAX : lo);
        if (hi < s->hi[h]) s->hi[h] = (int32_t)(hi < I32MIN ? I32MIN : hi);
        if (s->lo[h] > s->hi[h] || lo > I32MAX || hi < I32MIN) ok = false;
    }
    return ok;
}

// facts the guard at branch b adds on its two edges
static void refine(const Guard *g, State *taken, State *fall) {
    switch (g->kind) {
        case G_NAN:                                                   // JT: boxed -> slow; JF: number -> skip the coerce
            narrow(g->jt ? fall : taken, g->rx, F_NUM | F_COERCED, I32MIN, I32MAX);
            break;
        case G_INUM:
            narrow(g->jt ? fall : taken, g->rx, F_COERCED, I32MIN, NUM_MAX);
            break;
        case G_TABLE:
            narrow(g->jt ? taken : fall, g->rx, F_TABLE, I32MIN, I32MAX);
            break;
        case G_WHOLE:
            if (!g_int) narrow(fall, g->rx, F_NUM | F_WHOLE, I32MIN, I32MAX);
            break;
        case G_IGE1:
            if (g_int) narrow(fall, g->rx, 0, 1, I32MAX);
            else       narrow(fall, g->rx, F_IGE1, I32MIN, I32MAX);
            break;
        default: break;
    }
}

// --int: "OPc Ra, X ; JT|JF Ra, L" -- what the outcome says about the value Ra had and X (refines its copies).
// pre: the state before the compare. False on an edge that cannot be taken.
static bool refine_compare(const Fn *f, int b, const State *pre, State *edge, bool outcome) {
    const AsmNode *c = f->nodes[b - 1];
    int ra = reg_of(&c->dst_op);
    if (ra < 0 || !c->has_src) return true;
    int hb = holder_of(f, &c->src_op);
    if (hb == ra) return true;
    Rng A = { pre->lo[ra], pre->hi[ra] };
    Rng B = rng_of(f, pre, &c->src_op, NULL);
    OpType t = c->type;
    if (!outcome) {                                   // a false compare is the opposite compare, true
        switch (t) {
            case OP_IGT: t = OP_ILE; break;
            case OP_IGE: t = OP_ILT; break;
            case OP_ILT: t = OP_IGE; break;
            case OP_ILE: t = OP_IGT; break;
            case OP_IEQ: t = OP_INE; break;
            case OP_INE: t = OP_IEQ; break;
            default: return true;
        }
    }
    Rng na = A, nb = B;
    switch (t) {
        case OP_IGT: if (B.lo + 1 > na.lo) na.lo = B.lo + 1; if (A.hi - 1 < nb.hi) nb.hi = A.hi - 1; break;
        case OP_IGE: if (B.lo > na.lo) na.lo = B.lo;         if (A.hi < nb.hi) nb.hi = A.hi;         break;
        case OP_ILT: if (B.hi - 1 < na.hi) na.hi = B.hi - 1; if (A.lo + 1 > nb.lo) nb.lo = A.lo + 1; break;
        case OP_ILE: if (B.hi < na.hi) na.hi = B.hi;         if (A.lo > nb.lo) nb.lo = A.lo;         break;
        case OP_IEQ:
            if (B.lo > na.lo) na.lo = B.lo;
            if (B.hi < na.hi) na.hi = B.hi;
            nb = na;
            break;
        case OP_INE:
            if (B.lo == B.hi) { if (na.lo == B.lo) na.lo++; else if (na.hi == B.lo) na.hi--; }
            if (A.lo == A.hi) { if (nb.lo == A.lo) nb.lo++; else if (nb.hi == A.lo) nb.hi--; }
            break;
        default: return true;
    }
    if (na.lo > na.hi || nb.lo > nb.hi) return false;
    // Ra itself now holds the outcome: narrow what still holds its old value (a copy, the frame word it came from)
    int32_t va = pre->vn[ra];
    if (va != 0)
        for (int h = 0; h < NHOLD; h++) {
            if (h == ra || edge->vn[h] != va) continue;
            if (na.lo > edge->lo[h]) edge->lo[h] = (int32_t)na.lo;
            if (na.hi < edge->hi[h]) edge->hi[h] = (int32_t)na.hi;
            if (edge->lo[h] > edge->hi[h]) return false;
        }
    if (hb >= 0 && hb != ra && !narrow(edge, hb, 0, nb.lo, nb.hi)) return false;
    return true;
}

static bool is_int_compare(OpType t) {
    return t == OP_IGT || t == OP_IGE || t == OP_ILT || t == OP_ILE || t == OP_IEQ || t == OP_INE;
}

static void meet(State *dst, const State *src) {
    for (int h = 0; h < NHOLD; h++) {
        dst->f[h] = hfacts(dst, h) & hfacts(src, h);
        if (src->lo[h] < dst->lo[h]) dst->lo[h] = src->lo[h];
        if (src->hi[h] > dst->hi[h]) dst->hi[h] = src->hi[h];
        if (dst->vn[h] != src->vn[h]) dst->vn[h] = 0;
    }
}

static long long widen_up(long long v) {
    static const long long t[] = { 0, 1, 255, 65535, 16777216LL, NUM_MAX, I32MAX };
    for (size_t k = 0; k < sizeof(t) / sizeof(t[0]); k++) if (v <= t[k]) return t[k];
    return I32MAX;
}

static long long widen_down(long long v) {
    static const long long t[] = { 1, 0, -1, -65536, -16777216LL, I32MIN };
    for (size_t k = 0; k < sizeof(t) / sizeof(t[0]); k++) if (v >= t[k]) return t[k];
    return I32MIN;
}

// ---------------------------------------------------------------------------
// dataflow over one function. Returns false if it did not settle (then nothing is deleted).
// ---------------------------------------------------------------------------
static bool run_dataflow(Fn *f) {
    int n = f->n;
    if (n <= 0) return false;
    for (int i = 0; i < n; i++) { f->seen[i] = false; f->nchg[i] = 0; f->guard[i].kind = G_NONE; }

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
            state_unknown(&f->in[i]);                           // unknown entry: nothing is known
            f->seen[i] = true;
        }
    }
    state_unknown(&f->in[0]);
    f->seen[0] = true;

    bool changed = true;
    for (int round = 0; changed && round < 100; round++) {
        changed = false;
        for (int i = 0; i < n; i++) {
            if (!f->seen[i]) continue;
            const AsmNode *x = f->nodes[i];
            State fall = f->in[i], taken;
            transfer(f, i, &fall);
            taken = fall;
            bool fall_ok = true, taken_ok = true;
            if (x->type == OP_JT || x->type == OP_JF) {
                if (f->guard[i].kind != G_NONE) refine(&f->guard[i], &taken, &fall);
                else if (g_int && i >= 1 && is_int_compare(f->nodes[i - 1]->type) && f->seen[i - 1] &&
                         x->has_dst && reg_of(&x->dst_op) >= 0 && reg_of(&f->nodes[i - 1]->dst_op) == reg_of(&x->dst_op)) {
                    bool jt = x->type == OP_JT;
                    taken_ok = refine_compare(f, i, &f->in[i - 1], &taken, jt);
                    fall_ok  = refine_compare(f, i, &f->in[i - 1], &fall, !jt);
                }
            }

            // edges
            int succ[2] = {-1, -1};
            const State *sst[2] = {&fall, &taken};
            bool ends = x->type == OP_JMP || x->type == OP_RET || x->type == OP_HLT;
            if (!ends && i + 1 < n && fall_ok) succ[0] = i + 1;
            if ((x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF) && target[i] >= 0 && taken_ok) succ[1] = target[i];
            for (int k = 0; k < 2; k++) {
                int t = succ[k];
                if (t < 0) continue;
                if (!f->seen[t]) { f->in[t] = *sst[k]; f->seen[t] = true; changed = true; }
                else {
                    State m = f->in[t];
                    meet(&m, sst[k]);
                    if (memcmp(&m, &f->in[t], sizeof(State)) != 0) {
                        if (++f->nchg[t] > WIDEN_AFTER) {
                            for (int h = 0; h < NHOLD; h++) {
                                if (m.lo[h] < f->in[t].lo[h]) m.lo[h] = (int32_t)widen_down(m.lo[h]);
                                if (m.hi[h] > f->in[t].hi[h]) m.hi[h] = (int32_t)widen_up(m.hi[h]);
                            }
                        }
                        f->in[t] = m;
                        changed = true;
                    }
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

static void twin_range(const Fn *f, int si, const char *lbl, int *lo);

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

    // nothing outside the loop may jump into its body (the start label itself is the entry). A loop that
    // lua-loop-version copied is the exception for the copy just above it: the copy runs the same iterations
    // with the same counter, and leaves it for the same point of this loop (twin_range).
    int tw_lo = -1;
    twin_range(f, si, lbl, &tw_lo);
    for (int i = 0; i < f->n; i++) {
        if (i >= si && i <= bi) continue;
        if (tw_lo >= 0 && i >= tw_lo && i < si) continue;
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
    if (g_int) {
        // v32lua --int: an integer loop steps its counter with IADD/ISUB; a float loop (a float start, limit or step)
        // with FADD/FSUB, and its from=/to= are floats: they are neither folded as integers nor used as a range.
        l->ctr_facts = 0;
        int w = -1;
        count_writes(f, si, bi, lf->counter, true, &w);
        if (w > si && f->nodes[w]->has_src) {
            int rs = reg_of(&f->nodes[w]->src_op);
            for (int k = w - 1; k > si && k >= w - 4 && rs >= 0; k--) {
                const AsmNode *x = f->nodes[k];
                if (x->type == OP_LABEL || !x->has_dst || reg_of(&x->dst_op) != rs) continue;
                l->int_ctr = x->type == OP_IADD || x->type == OP_ISUB;
                break;
            }
        }
        if (!l->int_ctr) return true;
        // the counter is an integer. With from=, to= and stepval= it stays in [from, to + step]
        // (or [to + step, from]); a loop whose limit is not known can run past math.maxinteger only by wrapping
        // around, which -fint-assume-no-tag-wrap rules out.
        l->ctr_facts = 0;
        if (lf->has_from && lf->has_to && lf->has_stepval && lf->stepval != 0) {
            long long fr = lf->from, to = lf->to, st = lf->stepval < 0 ? -(long long)lf->stepval : lf->stepval;
            long long lo = (fr < to ? fr : to) - st, hi = (fr > to ? fr : to) + st;
            if (lo >= I32MIN && hi <= I32MAX) { l->has_range = true; l->rlo = lo; l->rhi = hi; }
        } else if (g_nowrap && lf->has_from && lf->has_stepval && lf->from >= I32MIN && lf->from <= NUM_MAX) {
            l->has_range = true;
            if (lf->stepval > 0) { l->rlo = lf->from; l->rhi = NUM_MAX; }
            else                 { l->rlo = I32MIN;   l->rhi = lf->from; }
        }
        return true;
    }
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
    const char *fmt = g_int ? "%ld" : "%ld.0";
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
            if (g_int && !l->int_ctr) break;                 // a float loop of --int code: floats, not integers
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
        if (g_int && !l->int_ctr) continue;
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
        unsigned char fx = hfacts(st, g->rx);
        int del_from = g->first, del_to = b, dead_label = -1;
        bool prove = false;
        switch (g->kind) {
            case G_NAN: case G_INUM:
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
                } else if ((fx & F_COERCED) && !g->jt) {
                    // already coerced: the block "MOV R0,Rx ; CALL __arith_coerce ; MOV Rx,R0" would give back
                    // what Rx holds (a number stays one; any other value was returned unchanged the first time)
                    int lt = find_label_idx(f, branch_label(f->nodes[b]));
                    if (lt == b + 4 && g->rt == 0) {
                        const AsmNode *m1 = f->nodes[b + 1], *c = f->nodes[b + 2], *m2 = f->nodes[b + 3];
                        if (m1->type == OP_MOV && m1->has_dst && m1->has_src && reg_of(&m1->dst_op) == 0 &&
                            reg_of(&m1->src_op) == g->rx && is_coerce_call(c) &&
                            m2->type == OP_MOV && m2->has_dst && m2->has_src && reg_of(&m2->dst_op) == g->rx &&
                            reg_of(&m2->src_op) == 0) {
                            prove = true; dead_label = lt; del_to = lt - 1;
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

// the holders a function's dataflow tracks: frame words (loop variables, counters, limits, then the others it
// names) and the global words it names whose address is never taken
static void fn_holders(Fn *f) {
    // 2. frame words worth tracking: the ones stored from a register inside a counted loop (the loop variable),
    //    the counters and limits, then the others the function names, in order (frame_ok: only by name)
    if (f->frame_ok) {
        for (int li = 0; li < f->nloops; li++) {
            const Loop *l = &f->loops[li];
            for (int i = l->si; i <= l->bi; i++) {
                const AsmNode *x = f->nodes[i];
                int o;
                if (x->type == OP_MOV && x->has_dst && is_bp_slot(&x->dst_op, &o) && x->has_src && x->src_op.mode == MODE_REG &&
                    o != l->ctr && slot_index(f, o) < 0 && f->nslots < MAX_SLOTS)
                    f->slot_off[f->nslots++] = o;
            }
            if (slot_index(f, l->ctr) < 0 && f->nslots < MAX_SLOTS) f->slot_off[f->nslots++] = l->ctr;
            if (l->has_lim && slot_index(f, l->lim) < 0 && f->nslots < MAX_SLOTS) f->slot_off[f->nslots++] = l->lim;
        }
        for (int i = 0; i < f->n && f->nslots < MAX_SLOTS; i++) {
            const AsmNode *x = f->nodes[i];
            int o;
            if (x->type != OP_MOV) continue;
            if (x->has_dst && is_bp_slot(&x->dst_op, &o) && slot_index(f, o) < 0) f->slot_off[f->nslots++] = o;
            if (f->nslots < MAX_SLOTS && x->has_src && is_bp_slot(&x->src_op, &o) && slot_index(f, o) < 0)
                f->slot_off[f->nslots++] = o;
        }
    }
    // global words [var_x] the function names, whose address is never taken anywhere
    for (int i = 0; i < f->n && f->nglobs < MAX_GLOBS; i++) {
        const AsmNode *x = f->nodes[i];
        if (x->type != OP_MOV) continue;
        const Operand *ops[2] = { x->has_dst ? &x->dst_op : NULL, x->has_src ? &x->src_op : NULL };
        for (int k = 0; k < 2 && f->nglobs < MAX_GLOBS; k++) {
            if (!ops[k] || !is_glob_word(ops[k]) || strlen(ops[k]->reg) >= sizeof(f->glob_name[0])) continue;
            if (glob_index(f, ops[k]) >= 0 || glob_escaped(ops[k]->reg)) continue;
            f->glob_weak[f->nglobs] = glob_weak(ops[k]->reg);
            safe_str_copy(f->glob_name[f->nglobs++], ops[k]->reg, sizeof(f->glob_name[0]));
        }
    }
}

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
    f.nchg  = malloc((size_t)f.n * sizeof(int));
    f.guard = malloc((size_t)f.n * sizeof(Guard));
    int total = 0;
    if (!f.in || !f.seen || !f.nchg || !f.guard) goto out;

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

    fn_holders(&f);

    // 3. facts, and the guards they decide
    if (run_dataflow(&f)) total += apply_guards(&f);

out:
    free(f.nodes); free(f.in); free(f.seen); free(f.nchg); free(f.guard);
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
    g_int = lua_int_numbers();
    g_nowrap = g_int && config.opt_int_assume_no_tag_wrap;
    globals_build(head);
    int total = drop_oom_checks(head);
    liveness_begin(head);
    promote_bounds_begin(head);
    for (AsmNode *n = head->next; n; n = n->next) {
        if (!promote_function_entry(n)) continue;
        total += process_function(n);
    }
    liveness_end();
    globals_free();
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
    bool fcmp = cmp->type == OP_FGT || cmp->type == OP_FLT || cmp->type == OP_FGE || cmp->type == OP_FLE;
    bool icmp = cmp->type == OP_IGT || cmp->type == OP_ILT || cmp->type == OP_IGE || cmp->type == OP_ILE;
    if (!(fcmp || (g_int && icmp)) ||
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
    g_int = lua_int_numbers();
    g_nowrap = g_int && config.opt_int_assume_no_tag_wrap;
    int total = 0;
    promote_bounds_begin(head);
    for (AsmNode *n = head->next; n; n = n->next) {
        if (!promote_function_entry(n)) continue;
        total += loop_var_function(n);
    }
    return total;
}

// ============================================================================
// lua-loop-version (-L lua, -O3) -- a second copy of a loop whose table checks the entry decides.
//
// v32lua checks before each "t[i]" that t is a table. When t is a frame word or a global word the loop never
// writes, the check gives the same answer on every pass, but peephole-lua-checks can only drop it when the code
// before the loop already showed t is a table, which it seldom does. This pass checks t once, before the loop, and
// runs a copy of the loop when it is a table:
//
//          (init)                               (init)
//     start:                                    MOV Rk, [BP-1]   ; t           (one block per word, same Rk)
//        ...                                    MOV R0, Rk
//        MOV R2, [BP-1]                         AND R0, BOXED_DATA
//        MOV R0, R2                             IEQ R0, BOXED_TABLE
//        AND R0, BOXED_DATA          ->         JF  R0, start                 ; not a table: the loop as it was
//        IEQ R0, BOXED_TABLE                __v32opt_tvN_start:               ; the copy, every label renamed
//        JF  R0, slow                           ... (its checks of t are dropped by peephole-lua-checks)
//        ...                                    JMP __v32opt_tvN_start
//        JMP start                          start:
//                                               ... (unchanged)
//                                               JMP start
//
// A global word can change in the loop through a CALL that may store globals (the slow path of t[i] runs a
// metatable's __index), or through a volatile access; a word of either kind through a store in the loop. The copy
// leaves for the same point of the original at each such straight run of code (a JMP to a new label there), so on
// every path through the copy the word keeps the value checked at its entry. The original keeps its checks.
//
// Refused: a loop that is not the innermost one around the check, more than 300 instructions, any jump into it
// from outside or a label of it whose address is taken, a computed jump, a directive inside, the start label not
// reached by falling into it, the word changed in the loop's first straight run, no free register for Rk and R0 at
// the start. A loop is copied once; neither copy has 'var=' any more (lua-loop-var leaves both alone).
// One trigger slot per loop.
// ============================================================================
#include "loops.h"

#define TV_MAX_NODES  300
#define TV_MAX_BOUNDS 8
#define TV_MAX_WORDS  4
#define TV_PER_FN     16

typedef struct { char orig[128]; char copy[160]; } Twin;
static Twin *g_twin;
static int   g_ntwin, g_twin_cap;
static int   g_tv_seq;

static const Twin *twin_find(const char *orig) {
    for (int i = 0; i < g_ntwin; i++) if (strcmp(g_twin[i].orig, orig) == 0) return &g_twin[i];
    return NULL;
}

static bool twin_known(const char *name) {
    if (strncmp(name, "__v32opt_tv", 11) == 0) return true;
    for (int i = 0; i < g_ntwin; i++)
        if (strcmp(g_twin[i].orig, name) == 0 || strcmp(g_twin[i].copy, name) == 0) return true;
    return false;
}

// add_loop: the index range of the copy of loop `lbl` (its start label .. si - 1), and the check's branch to `lbl`
// right before it; -1 when the loop was not copied (or the layout changed since)
static void twin_range(const Fn *f, int si, const char *lbl, int *lo) {
    *lo = -1;
    const Twin *tw = twin_find(lbl);
    if (!tw) return;
    int ci = find_label_idx(f, tw->copy);
    if (ci < 1 || ci >= si) return;
    // between the copy's start and si: nothing but the copy (its labels all carry the prefix)
    char pre[48];
    size_t pl = strcspn(tw->copy + 11, "_");
    snprintf(pre, sizeof(pre), "%.*s", (int)(11 + pl + 1), tw->copy);
    for (int i = ci; i < si; i++) {
        if (f->nodes[i]->type != OP_LABEL) continue;
        char nm[160];
        get_label_name(f->nodes[i], nm, sizeof(nm));
        if (strncmp(nm, pre, strlen(pre)) != 0) return;
    }
    *lo = ci;
    const AsmNode *ck = f->nodes[ci - 1];                  // the check: JF R0, lbl
    if ((ck->type == OP_JT || ck->type == OP_JF) && ck->has_src && name_eq(branch_label(ck), lbl)) *lo = ci - 1;
}

static void twin_add(const char *orig, const char *copy) {
    if (g_ntwin == g_twin_cap) {
        int nc = g_twin_cap ? g_twin_cap * 2 : 16;
        Twin *p = realloc(g_twin, (size_t)nc * sizeof(Twin));
        if (!p) return;
        g_twin = p; g_twin_cap = nc;
    }
    safe_str_copy(g_twin[g_ntwin].orig, orig, sizeof(g_twin[0].orig));
    safe_str_copy(g_twin[g_ntwin].copy, copy, sizeof(g_twin[0].copy));
    g_ntwin++;
}

static void fn_free(Fn *f) {
    free(f->nodes); free(f->in); free(f->seen); free(f->nchg); free(f->guard);
    memset(f, 0, sizeof(*f));
}

// the nodes, loops, holders and dataflow of one function (no change to the code)
static bool fn_build(AsmNode *entry, Fn *f) {
    memset(f, 0, sizeof(*f));
    AsmNode *last = promote_function_last(entry);
    int n = 0;
    for (AsmNode *x = entry->next; x; x = x->next) { if (x->type != OP_OTHER) n++; if (x == last) break; }
    if (n < 8 || n > MAX_FN_NODES) return false;
    f->nodes = malloc((size_t)n * sizeof(AsmNode *));
    f->in    = malloc((size_t)n * sizeof(State));
    f->seen  = malloc((size_t)n * sizeof(bool));
    f->nchg  = malloc((size_t)n * sizeof(int));
    f->guard = malloc((size_t)n * sizeof(Guard));
    if (!f->nodes || !f->in || !f->seen || !f->nchg || !f->guard) { fn_free(f); return false; }
    for (AsmNode *x = entry->next; x; x = x->next) { if (x->type != OP_OTHER) f->nodes[f->n++] = x; if (x == last) break; }
    f->frame_ok = promote_function_complete(entry) && promote_frame_unaliased(entry->next);
    if (f->frame_ok)
        for (int i = 0; i < f->n; i++)
            if (f->nodes[i]->type == OP_LABEL && (f->nodes[i]->hints & NH_LOOP_FACTS)) add_loop(f, i);
    fn_holders(f);
    if (!run_dataflow(f)) { fn_free(f); return false; }
    return true;
}

static bool is_branch(const AsmNode *x) { return x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF; }

// the operand text of holder h ("[BP-3]", "[var_x]")
static void holder_text(const Fn *f, int h, char *buf, size_t sz) {
    if (h >= H_GLOB(0)) { snprintf(buf, sz, "[%s]", f->glob_name[h - H_GLOB(0)]); return; }
    int off = f->slot_off[h - H_SLOT(0)];
    snprintf(buf, sz, "[BP%s%d]", off < 0 ? "-" : "+", off < 0 ? -off : off);
}

// Does node x change holder h (or may it)?
static bool tv_kills(const Fn *f, const AsmNode *x, int h) {
    if (h >= H_GLOB(0)) {
        bool weak = f->glob_weak[h - H_GLOB(0)];
        if (x->type == OP_CALL && (!call_keeps_globals(x) || (weak && !call_keeps_weak(x)))) return true;
        if (node_is_volatile(x)) return true;
        if (weak && stores_through_reg(x)) return true;
        if (weak && x->has_dst && is_named_word(&x->dst_op) && x->type != OP_PUSH && !is_branch(x) &&
            x->type != OP_CALL && named_store_reach(&x->dst_op) == 1) return true;     // a %define at its address
    }
    if (x->has_dst && x->dst_op.mode == MODE_INDIRECT && x->type != OP_PUSH && !is_branch(x) &&
        holder_of(f, &x->dst_op) == h) return true;
    return false;
}

// the first node of the straight run of code k is in (after the last label or branch before it, inside (t, k])
static int tv_run_start(const Fn *f, int t, int k) {
    int j = k;
    while (j - 1 > t) {
        const AsmNode *p = f->nodes[j - 1];
        if (p->type == OP_LABEL || is_branch(p) || p->type == OP_RET || p->type == OP_HLT) break;
        j--;
    }
    return j;
}

// The tracked word the register r holds at node i, loaded in the same straight run of code (inside (t, i)):
// "MOV r, [word]", maybe through register copies. -1: none.
static int tv_word_of(const Fn *f, int t, int i, int r) {
    for (int k = i - 1; k > t; k--) {
        const AsmNode *x = f->nodes[k];
        if (x->type == OP_LABEL || is_branch(x) || x->type == OP_CALL || x->type == OP_RET || x->type == OP_HLT) return -1;
        if (!x->has_dst || x->dst_op.mode != MODE_REG || reg_of(&x->dst_op) != r) {
            if (x->has_dst && x->dst_op.mode == MODE_REG && get_reg_index(x->dst_op.reg) == r) return -1;
            continue;
        }
        if (x->type != OP_MOV || !x->has_src) return -1;
        int h = holder_of(f, &x->src_op);
        if (h >= NREG) {
            // and the word is not stored between the load and i
            for (int m = k + 1; m < i; m++) if (tv_kills(f, f->nodes[m], h)) return -1;
            return h;
        }
        if (h < 0 || h == r) return -1;
        r = h;                                          // a copy: follow the source register
    }
    return -1;
}

// one loop of the function: 1 when it was copied
static int tv_no(int why, const Fn *f, int gb) {
    static int dbg = -1;
    if (dbg < 0) dbg = getenv("V32OPT_LOOPVERSION_DEBUG") != NULL;
    if (dbg) {
        int l = gb;
        while (l > 0 && f->nodes[l]->type != OP_LABEL) l--;
        char nm[128];
        get_label_name(f->nodes[l], nm, sizeof(nm));
        fprintf(stderr, "lua-loop-version: check after %s (%s) refused (%d)\n", nm, f->nodes[gb]->raw, why);
    }
    return 0;
}

// Does an operand of x name label 'nm' (a jump target, or its address taken)?
static bool tv_names(const AsmNode *x, const char *nm) {
    char b[160];
    if (x->has_dst) { safe_str_copy(b, x->dst_op.raw, sizeof(b)); if (strcmp(trim(b), nm) == 0) return true; }
    if (x->has_src) { safe_str_copy(b, x->src_op.raw, sizeof(b)); if (strcmp(trim(b), nm) == 0) return true; }
    return false;
}

// The copy [first, last] lost its runs that may change a word (each is a jump to the original now): what is left of
// them is dead code, and its labels would read as entries with nothing known (so they would undo the copy's checks).
// Jumps to "L: JMP X" go to X; then the labels nothing names go, and the code no one reaches after a jump.
static void tv_prune(AsmNode *first, AsmNode *last, const char *keep) {
    bool changed = true;
    for (int round = 0; changed && round < 64; round++) {
        changed = false;
        // threading: a jump to a label that is followed by "JMP X" goes to X
        for (AsmNode *x = first; x; x = x->next) {
            if (x->type == OP_JMP || x->type == OP_JT || x->type == OP_JF) {
                Operand *op = (x->type == OP_JMP) ? &x->dst_op : &x->src_op;
                bool has = (x->type == OP_JMP) ? x->has_dst : x->has_src;
                if (has && op->mode == MODE_IMMEDIATE) {
                    char tb[160];
                    safe_str_copy(tb, op->raw, sizeof(tb));
                    const char *tn = trim(tb);
                    for (AsmNode *l = first; l; l = l->next) {
                        if (l->type == OP_LABEL) {
                            char ln[160];
                            get_label_name(l, ln, sizeof(ln));
                            if (strcmp(ln, tn) == 0) {
                                AsmNode *j = l->next;
                                while (j && j != last->next && j->type == OP_OTHER && !is_directive_node(j)) j = j->next;
                                if (j && j != last->next && j != x && j->type == OP_JMP && j->has_dst &&
                                    j->dst_op.mode == MODE_IMMEDIATE) {
                                    char nb[160], raw[220];
                                    safe_str_copy(nb, j->dst_op.raw, sizeof(nb));
                                    const char *nt = trim(nb);
                                    if (strcmp(nt, tn) != 0) {
                                        if (x->type == OP_JMP) snprintf(raw, sizeof(raw), "    JMP %s", nt);
                                        else snprintf(raw, sizeof(raw), "    %s %s, %s", x->type == OP_JT ? "JT" : "JF",
                                                      x->dst_op.reg, nt);
                                        AsmNode *nn = (x->type == OP_JMP)
                                            ? create_node(raw, OP_JMP, "JMP", nt, NULL)
                                            : create_node(raw, x->type, x->type == OP_JT ? "JT" : "JF", x->dst_op.reg, nt);
                                        nn->prev = x->prev; nn->next = x->next;
                                        if (x->prev) x->prev->next = nn;
                                        if (x->next) x->next->prev = nn;
                                        if (first == x) first = nn;
                                        if (last == x) last = nn;
                                        free(x->raw); free(x);
                                        x = nn;
                                        changed = true;
                                    }
                                }
                                break;
                            }
                        }
                        if (l == last) break;
                    }
                }
            }
            if (x == last) break;
        }
        // labels nothing in the copy names (its own first label stays: the code before falls into it)
        for (AsmNode *l = first; l; ) {
            AsmNode *nx = l->next;
            bool end = (l == last);
            if (l->type == OP_LABEL) {
                char ln[160];
                get_label_name(l, ln, sizeof(ln));
                bool named = strcmp(ln, keep) == 0;
                for (AsmNode *x = first; x && !named; x = x->next) {
                    if (x != l && tv_names(x, ln)) named = true;
                    if (x == last) break;
                }
                if (!named) {
                    if (l == first) first = nx;
                    if (l == last) last = l->prev;
                    remove_node(l);
                    changed = true;
                }
            }
            if (end) break;
            l = nx;
        }
        // the code after a jump, up to the next label: no one reaches it
        for (AsmNode *x = first; x; x = x->next) {
            if ((x->type == OP_JMP || x->type == OP_RET || x->type == OP_HLT) && x != last) {
                while (x->next && x != last && x->next->type != OP_LABEL && !is_directive_node(x->next)) {
                    AsmNode *d = x->next;
                    if (d == last) last = x;
                    remove_node(d);
                    changed = true;
                }
            }
            if (x == last) break;
        }
    }
}

// --- bounds tests in a counted loop's copy -------------------------------------------------------------------------
// v32lua's inline t[i] with i the loop counter (lua-loop-var reads the counter word itself):
//     MOV Ri, Rc ; MOV Rp, Rw ; AND Rp, BOXED_PAYLOAD ; ISUB Ri, K
//     MOV R0, [Rp] ; AND R0, TABLE_ARRAYSIZE ; ISUB R0, 1 ; ISUB R0, Ri ; OR R0, Ri ; ILT R0, 0 ; JT R0, slow
//     MOV R0, ...
// with Rc = [BP+counter] and Rw = a word the copy checks. In the copy the counter runs from its value at the start to
// the limit (a positive step: the compiler's promise, ';@loop'), and the table keeps its array (nothing in the copy
// can resize it: a call that may, or a store through a register, is a run the copy leaves at). So one test before
// the copy, start - K >= 0 and limit - K < capacity, makes the seven nodes from "MOV R0, [Rp]" to the JT dead in it.
typedef struct { int at; int word; long long k; } TvBounds;     // at: the "MOV R0, [Rp]" node

static bool tv_is(const AsmNode *x, OpType t, int dst, int src) {
    if (x->type != t || !x->has_dst || x->dst_op.mode != MODE_REG || reg_of(&x->dst_op) != dst) return false;
    if (src == -2) return true;
    return x->has_src && x->src_op.mode == MODE_REG && reg_of(&x->src_op) == src;
}
static bool tv_is_imm(const AsmNode *x, OpType t, int dst, const char *sym) {
    return x->type == t && x->has_dst && x->dst_op.mode == MODE_REG && reg_of(&x->dst_op) == dst &&
           x->has_src && sym_is(&x->src_op, sym);
}

// Does register r at node i hold the counter word [BP+ctr], loaded in the same straight run (inside (t, i))?
static bool tv_holds_ctr(const Fn *f, int t, int i, int r, int ctr) {
    for (int k = i - 1; k > t; k--) {
        const AsmNode *x = f->nodes[k];
        if (x->type == OP_LABEL || is_branch(x) || x->type == OP_CALL || x->type == OP_RET || x->type == OP_HLT) return false;
        if (!x->has_dst || x->dst_op.mode != MODE_REG || reg_of(&x->dst_op) != r) continue;
        int off;
        if (x->type == OP_MOV && x->has_src && is_bp_slot(&x->src_op, &off) && off == ctr) {
            for (int m = k + 1; m < i; m++) {                       // and the word is not written in between
                const AsmNode *y = f->nodes[m];
                int o2;
                if (y->has_dst && is_bp_slot(&y->dst_op, &o2) && o2 == ctr && y->type != OP_PUSH) return false;
            }
            return true;
        }
        return false;
    }
    return false;
}

static int tv_bounds(const Fn *f, int t, int b, const int *words, int nw, const LoopFacts *lf,
                     TvBounds *out, int max) {
    if (!g_int || !lf || !lf->has_counter || !lf->has_limit || !lf->has_stepval || lf->stepval <= 0) return 0;
    // the limit is not written in the loop (the counter only by its increment: the compiler's promise)
    for (int i = t + 1; i <= b; i++) {
        const AsmNode *x = f->nodes[i];
        int off;
        if (x->has_dst && x->type != OP_PUSH && is_bp_slot(&x->dst_op, &off) && off == lf->limit) return 0;
    }
    int n = 0;
    for (int j = t + 1; j + 11 <= b && n < max; j++) {
        const AsmNode *const *x = (const AsmNode *const *)&f->nodes[j];
        if (x[0]->type != OP_MOV || !x[0]->has_dst || x[0]->dst_op.mode != MODE_REG || !x[0]->has_src ||
            x[0]->src_op.mode != MODE_REG) continue;
        int ri = reg_of(&x[0]->dst_op), rc = reg_of(&x[0]->src_op);
        if (ri <= 0 || rc < 0 || ri == rc) continue;
        if (x[1]->type != OP_MOV || !x[1]->has_dst || x[1]->dst_op.mode != MODE_REG || !x[1]->has_src ||
            x[1]->src_op.mode != MODE_REG) continue;
        int rp = reg_of(&x[1]->dst_op), rw = reg_of(&x[1]->src_op);
        if (rp <= 0 || rw < 0 || rp == ri || rp == rc || rw == ri) continue;
        long long k;
        if (!tv_is_imm(x[2], OP_AND, rp, "BOXED_PAYLOAD")) continue;
        if (!tv_is(x[3], OP_ISUB, ri, -2) || !x[3]->has_src || !imm_value(&x[3]->src_op, &k) || k < 0 || k > 65536) continue;
        if (x[4]->type != OP_MOV || !x[4]->has_dst || x[4]->dst_op.mode != MODE_REG || reg_of(&x[4]->dst_op) != 0 ||
            !x[4]->has_src || x[4]->src_op.mode != MODE_INDIRECT || get_reg_index(x[4]->src_op.reg) != rp ||
            x[4]->src_op.offset != 0) continue;
        if (!tv_is_imm(x[5], OP_AND, 0, "TABLE_ARRAYSIZE")) continue;
        long long one;
        if (!tv_is(x[6], OP_ISUB, 0, -2) || !x[6]->has_src || !imm_value(&x[6]->src_op, &one) || one != 1) continue;
        if (!tv_is(x[7], OP_ISUB, 0, ri) || !tv_is(x[8], OP_OR, 0, ri)) continue;
        long long zero;
        if (!tv_is(x[9], OP_ILT, 0, -2) || !x[9]->has_src || !imm_value(&x[9]->src_op, &zero) || zero != 0) continue;
        if (x[10]->type != OP_JT || !x[10]->has_dst || x[10]->dst_op.mode != MODE_REG || reg_of(&x[10]->dst_op) != 0) continue;
        // R0 is dead after the JT: the next node writes it without reading it
        const AsmNode *nx = x[11];
        if (!nx->has_dst || nx->dst_op.mode != MODE_REG || reg_of(&nx->dst_op) != 0 || nx->type != OP_MOV ||
            !nx->has_src || (nx->src_op.mode == MODE_REG && reg_of(&nx->src_op) == 0) ||
            (nx->src_op.mode == MODE_INDIRECT && get_reg_index(nx->src_op.reg) == 0)) continue;
        // the table check of the same t[i] right before (it tests Rw, writes only R0): look past it
        int k0 = j;
        if (k0 - 1 > t && f->guard[k0 - 1].kind == G_TABLE && !f->guard[k0 - 1].jt && f->guard[k0 - 1].rx == rw &&
            f->guard[k0 - 1].rt == 0 && rc != 0)
            k0 = f->guard[k0 - 1].first;
        if (!tv_holds_ctr(f, t, k0, rc, lf->counter)) continue;
        int h = tv_word_of(f, t, k0, rw);
        int w = -1;
        for (int q = 0; q < nw; q++) if (words[q] == h) w = q;
        if (w < 0) continue;
        out[n].at = j + 4; out[n].word = w; out[n].k = k;
        n++;
        j += 10;
    }
    return n;
}

static int tv_try(Fn *f, AsmNode *head, int gb) {
    const Guard *g = &f->guard[gb];
    // the innermost loop around the check: the shortest back edge b -> t with t < g->first, gb <= b
    int t = -1, b = -1;
    for (int i = gb; i < f->n; i++) {
        const AsmNode *x = f->nodes[i];
        if (!is_branch(x)) continue;
        int lt = find_label_idx(f, branch_label(x));
        if (lt < 0 || lt >= g->first) continue;
        if (b < 0 || i - lt < b - t) { t = lt; b = i; }
        if (i - g->first > TV_MAX_NODES) break;
    }
    if (t < 1 || b < 0 || b - t > TV_MAX_NODES || b + 1 >= f->n) return tv_no(1, f, gb);
    char tname[128];
    get_label_name(f->nodes[t], tname, sizeof(tname));
    if (twin_known(tname)) return tv_no(2, f, gb);
    const AsmNode *pre = f->nodes[t - 1];
    if (pre->type == OP_JMP || pre->type == OP_RET || pre->type == OP_HLT) return tv_no(3, f, gb);     // entered by falling in

    // no other loop inside, no computed jump, no BP write, no directive; nothing outside jumps in or takes an address
    for (int i = t + 1; i <= b; i++) {
        const AsmNode *x = f->nodes[i];
        if (is_branch(x)) {
            if (x->type == OP_JMP ? (x->has_dst && x->dst_op.mode != MODE_IMMEDIATE)
                                  : (x->has_src && x->src_op.mode != MODE_IMMEDIATE)) return tv_no(4, f, gb);
            int lt = find_label_idx(f, branch_label(x));
            if (lt > t && lt <= i) return tv_no(5, f, gb);
        }
        if (x->has_dst && x->dst_op.mode == MODE_REG && str_case_eq(x->dst_op.reg, "BP")) return tv_no(6, f, gb);
    }
    for (AsmNode *x = f->nodes[t]; x && x != f->nodes[b]; x = x->next) {
        if (x->type != OP_OTHER || !x->raw) continue;
        const char *q = x->raw + strspn(x->raw, " \t\r\n");
        if (*q && *q != ';') return tv_no(7, f, gb);
    }
    for (int i = 0; i < f->n; i++) {
        const AsmNode *x = f->nodes[i];
        if (x->type == OP_LABEL) continue;
        int lt = -1;
        if (is_branch(x)) {
            if (i >= t && i <= b) continue;
            lt = find_label_idx(f, branch_label(x));
            if (lt >= t && lt <= b) return tv_no(8, f, gb);
        } else if (x->type != OP_CALL && x->has_src && x->src_op.mode == MODE_IMMEDIATE) {
            lt = find_label_idx(f, x->src_op.raw);
            if (lt >= t && lt <= b) return tv_no(9, f, gb);
        }
    }

    // the words: every unproven table check of the loop on a word it may keep
    int words[TV_MAX_WORDS], nw = 0;
    for (int i = t + 1; i <= b; i++) {
        const Guard *q = &f->guard[i];
        if (q->kind != G_TABLE || q->jt || !f->seen[q->first]) continue;
        const State *st = &f->in[q->first];
        if (hfacts(st, q->rx) & F_TABLE) continue;
        int h = tv_word_of(f, t, q->first, q->rx);
        if (h < 0) continue;
        bool dup = false;
        for (int k = 0; k < nw; k++) if (words[k] == h) dup = true;
        if (!dup && nw < TV_MAX_WORDS) words[nw++] = h;
    }
    if (nw == 0) return tv_no(10, f, gb);

    // the runs that may change a word: the copy leaves for the original there
    int *runs = malloc((size_t)(b - t + 1) * sizeof(int));
    if (!runs) return tv_no(11, f, gb);
    int nr = 0;
    bool hot_kill = false;                  // one of them is not a slow path
    for (int i = t + 1; i <= b; i++) {
        bool k = false;
        for (int w = 0; w < nw && !k; w++) k = tv_kills(f, f->nodes[i], words[w]);
        if (!k) continue;
        // only a rarely taken block may leave the copy (a slow path): leaving it on a common path would run the
        // copy for an iteration or so and pay the check each time the loop starts
        if (!node_in_cold_block(f->nodes[i])) hot_kill = true;
        int s = tv_run_start(f, t, i);
        if (s == t + 1) { free(runs); return tv_no(12, f, gb); }          // the first run: no copy would be left
        bool have = false;
        for (int r = 0; r < nr; r++) if (runs[r] == s) have = true;
        if (!have) runs[nr++] = s;
    }
    // Leaving the copy on a common path (not a slow path) runs it for an iteration or so, and pays the check each time
    // the loop starts. That is worth it only when the copy saves a check on every iteration it runs: one of the
    // checks comes before anything else in the loop can branch (after the loop's own exit test).
    if (hot_kill) {
        bool every = false;
        for (int i = t + 1; i <= b && !every; i++) {
            const AsmNode *x = f->nodes[i];
            if (x->type == OP_OTHER && !is_directive_node(x)) continue;
            if (x->type == OP_LABEL || x->type == OP_JMP || x->type == OP_RET || x->type == OP_HLT ||
                is_directive_node(x)) break;
            if (x->type == OP_CALL) {
                bool k = false;
                for (int w = 0; w < nw && !k; w++) k = tv_kills(f, x, words[w]);
                if (k) break;
                continue;
            }
            if (x->type != OP_JT && x->type != OP_JF) continue;
            const Guard *q = &f->guard[i];
            if (q->kind == G_TABLE && !q->jt && f->seen[q->first]) {
                int h = tv_word_of(f, t, q->first, q->rx);
                for (int w = 0; w < nw; w++) if (words[w] == h) every = true;
                if (every) break;
            }
            int lt = find_label_idx(f, branch_label(x));
            if (lt >= t && lt <= b) break;                 // a branch inside the loop: the rest is conditional
        }
        if (!every) { free(runs); return tv_no(13, f, gb); }
    }
    // the check in question must stay live in the copy (not between a run start and the next label)
    for (int r = 0; r < nr; r++) {
        int e = runs[r];
        while (e <= b && f->nodes[e]->type != OP_LABEL) e++;
        if (gb >= runs[r] && g->first < e) { free(runs); return tv_no(13, f, gb); }
    }

    // R0 and Rk free at the start
    if (!reg_dead_from(f->nodes[t], "R0")) { free(runs); return tv_no(14, f, gb); }
    int rk = -1;
    for (int r = 1; r < NREG && rk < 0; r++) {
        char rn[8];
        snprintf(rn, sizeof(rn), "R%d", r);
        if (reg_dead_from(f->nodes[t], rn)) rk = r;
    }
    if (rk < 0 || !trigger_allowed()) { free(runs); return tv_no(15, f, gb); }

    // bounds tests the copy can do without (counted loops)
    const LoopFacts *lfb = hints_loop_facts(f->nodes[t]);
    LoopFacts lfc;
    if (lfb) lfc = *lfb;
    TvBounds bnd[TV_MAX_BOUNDS];
    int nbnd = lfb ? tv_bounds(f, t, b, words, nw, &lfc, bnd, TV_MAX_BOUNDS) : 0;
    {   // none inside a run the copy leaves at
        int keep = 0;
        for (int q = 0; q < nbnd; q++) {
            bool in_run = false;
            for (int r = 0; r < nr && !in_run; r++) {
                int e = runs[r];
                while (e <= b && f->nodes[e]->type != OP_LABEL) e++;
                if (bnd[q].at + 6 >= runs[r] && bnd[q].at < e) in_run = true;
            }
            if (!in_run) bnd[keep++] = bnd[q];
        }
        nbnd = keep;
    }

    // ---- rewrite ----
    int seq = ++g_tv_seq;
    char pre_s[32];
    snprintf(pre_s, sizeof(pre_s), "__v32opt_tv%d_", seq);
    int nl = 1;
    for (int i = t; i <= b; i++) if (f->nodes[i]->type == OP_LABEL) nl++;
    LoopRename *rn = calloc((size_t)nl, sizeof(LoopRename));
    AsmNode **cp = calloc((size_t)(b - t + 1), sizeof(AsmNode *));
    if (!rn || !cp) { free(rn); free(cp); free(runs); return tv_no(16, f, gb); }
    nl = 0;
    for (int i = t; i <= b; i++) {
        if (f->nodes[i]->type != OP_LABEL) continue;
        get_label_name(f->nodes[i], rn[nl].from, sizeof(rn[nl].from));
        snprintf(rn[nl].to, sizeof(rn[nl].to), "%s%s", pre_s, rn[nl].from);
        nl++;
    }
    AsmNode *start = f->nodes[t];
    hints_loop_drop_var(start);
    char dbg[200];
    snprintf(dbg, sizeof(dbg), "loop %s copied: its table checks are made once, before it", tname);
    insert_debug_comment(start->prev, OPT_LUA_LOOP_VERSION, dbg);

    // the check, one block per word
    char rks[8], raw[256], wt[96];
    snprintf(rks, sizeof(rks), "R%d", rk);
    for (int w = 0; w < nw; w++) {
        holder_text(f, words[w], wt, sizeof(wt));
        snprintf(raw, sizeof(raw), "    MOV %s, %s", rks, wt);
        loop_link_before(start, create_node(raw, OP_MOV, "MOV", rks, wt));
        snprintf(raw, sizeof(raw), "    MOV R0, %s", rks);
        loop_link_before(start, create_node(raw, OP_MOV, "MOV", "R0", rks));
        loop_link_before(start, create_node("    AND R0, BOXED_DATA", OP_AND, "AND", "R0", "BOXED_DATA"));
        loop_link_before(start, create_node("    IEQ R0, BOXED_TABLE", OP_IEQ, "IEQ", "R0", "BOXED_TABLE"));
        snprintf(raw, sizeof(raw), "    JF R0, %s", tname);
        loop_link_before(start, create_node(raw, OP_JF, "JF", "R0", tname));
    }
    // the bounds: start - K >= 0, limit - K < the array's capacity (after the table checks: the words are tables)
    for (int q = 0; q < nbnd; q++) {
        bool dup = false;
        for (int p = 0; p < q; p++) if (bnd[p].word == bnd[q].word && bnd[p].k == bnd[q].k) dup = true;
        if (dup) continue;
        char ct[32], lt[32];
        snprintf(ct, sizeof(ct), "[BP%s%d]", lfc.counter < 0 ? "-" : "+", lfc.counter < 0 ? -lfc.counter : lfc.counter);
        snprintf(lt, sizeof(lt), "[BP%s%d]", lfc.limit < 0 ? "-" : "+", lfc.limit < 0 ? -lfc.limit : lfc.limit);
        char ks[32];
        snprintf(ks, sizeof(ks), "%lld", bnd[q].k);
        snprintf(raw, sizeof(raw), "    MOV %s, %s", rks, ct);
        loop_link_before(start, create_node(raw, OP_MOV, "MOV", rks, ct));
        snprintf(raw, sizeof(raw), "    ILT %s, %s", rks, ks);
        loop_link_before(start, create_node(raw, OP_ILT, "ILT", rks, ks));
        snprintf(raw, sizeof(raw), "    JT %s, %s", rks, tname);
        loop_link_before(start, create_node(raw, OP_JT, "JT", rks, tname));
        holder_text(f, words[bnd[q].word], wt, sizeof(wt));
        snprintf(raw, sizeof(raw), "    MOV %s, %s", rks, wt);
        loop_link_before(start, create_node(raw, OP_MOV, "MOV", rks, wt));
        snprintf(raw, sizeof(raw), "    AND %s, BOXED_PAYLOAD", rks);
        loop_link_before(start, create_node(raw, OP_AND, "AND", rks, "BOXED_PAYLOAD"));
        char ind[16];
        snprintf(ind, sizeof(ind), "[%s]", rks);
        snprintf(raw, sizeof(raw), "    MOV %s, %s", rks, ind);
        loop_link_before(start, create_node(raw, OP_MOV, "MOV", rks, ind));
        snprintf(raw, sizeof(raw), "    AND %s, TABLE_ARRAYSIZE", rks);
        loop_link_before(start, create_node(raw, OP_AND, "AND", rks, "TABLE_ARRAYSIZE"));
        snprintf(raw, sizeof(raw), "    MOV R0, %s", lt);
        loop_link_before(start, create_node(raw, OP_MOV, "MOV", "R0", lt));
        if (bnd[q].k) {
            snprintf(raw, sizeof(raw), "    ISUB R0, %s", ks);
            loop_link_before(start, create_node(raw, OP_ISUB, "ISUB", "R0", ks));
        }
        snprintf(raw, sizeof(raw), "    IGE R0, %s", rks);
        loop_link_before(start, create_node(raw, OP_IGE, "IGE", "R0", rks));
        snprintf(raw, sizeof(raw), "    JT R0, %s", tname);
        loop_link_before(start, create_node(raw, OP_JT, "JT", "R0", tname));
    }
    if (nbnd) {
        snprintf(dbg, sizeof(dbg), "loop %s copied: %d bounds test%s made once, before it", tname, nbnd, nbnd == 1 ? "" : "s");
        insert_debug_comment(start->prev, OPT_LUA_LOOP_VERSION, dbg);
    }
    // the copy
    for (int i = t; i <= b; i++) {
        bool gone = false;
        for (int q = 0; q < nbnd && !gone; q++) if (i >= bnd[q].at && i <= bnd[q].at + 6) gone = true;
        if (gone) continue;                              // a bounds test made before the copy
        AsmNode *c = loop_clone_renamed(f->nodes[i], rn, nl);
        if (!c) continue;
        if (f->nodes[i]->type == OP_LABEL) c->hints = f->nodes[i]->hints & ~NH_LOOP_FACTS;
        loop_link_before(start, c);
        cp[i - t] = c;
    }
    if (cp[0]) hints_loop_copy(start, cp[0]);
    // its way out at the end: where the original falls out of its last instruction
    // (a copy ending in its back-edge JMP needs none: it leaves only through its exit test)
    if (f->nodes[b]->type != OP_JMP) {
        AsmNode *nx = f->nodes[b + 1];
        char xn[160];
        if (nx->type == OP_LABEL) get_label_name(nx, xn, sizeof(xn));
        else {
            snprintf(xn, sizeof(xn), "%sexit", pre_s);
            snprintf(raw, sizeof(raw), "%s:", xn);
            AsmNode *lab = create_node(raw, OP_LABEL, NULL, NULL, NULL);
            loop_link_before(f->nodes[b]->next ? f->nodes[b]->next : nx, lab);
        }
        snprintf(raw, sizeof(raw), "    JMP %s", xn);
        loop_link_before(start, create_node(raw, OP_JMP, "JMP", xn, NULL));
    }
    // the runs that may change a word: a label in the original, a jump to it in the copy
    for (int r = 0; r < nr; r++) {
        int s = runs[r];
        if (!cp[s - t]) continue;
        char en[160];
        snprintf(en, sizeof(en), "%se%d", pre_s, r + 1);
        snprintf(raw, sizeof(raw), "%s:", en);
        loop_link_before(f->nodes[s], create_node(raw, OP_LABEL, NULL, NULL, NULL));
        snprintf(raw, sizeof(raw), "    JMP %s", en);
        loop_link_before(cp[s - t], create_node(raw, OP_JMP, "JMP", en, NULL));
    }
    // what is left of those runs in the copy is dead
    {
        AsmNode *cfirst = NULL;
        for (int i = 0; i <= b - t && !cfirst; i++) cfirst = cp[i];
        if (cfirst && start->prev && start->prev != cfirst->prev) tv_prune(cfirst, start->prev, rn[0].to);
    }
    twin_add(tname, rn[0].to);
    (void)head;
    free(rn); free(cp); free(runs);
    return 1;
}

static int version_function(AsmNode *head, AsmNode *entry) {
    int done = 0;
    for (int round = 0; round < TV_PER_FN; round++) {
        Fn f;
        if (!fn_build(entry, &f)) break;
        int got = 0;
        for (int b = 0; b < f.n && !got; b++) {
            const Guard *g = &f.guard[b];
            if (g->kind != G_TABLE || g->jt || !f.seen[g->first]) continue;
            if (hfacts(&f.in[g->first], g->rx) & F_TABLE) continue;
            got = tv_try(&f, head, b);
        }
        fn_free(&f);
        if (!got) break;
        done++;
        liveness_end();                    // the labels changed
        liveness_begin(head);
    }
    return done;
}


// The copies' own labels (only their copy names them) that nothing names any more, after a jump: they and the code
// after them up to the next label are dead (a check the copy dropped left its slow path behind). Gone, so that no
// later pass reads them as entries with nothing known.
static int tv_sweep(AsmNode *head) {
    int removed = 0;
    for (int round = 0; round < 8; round++) {
        int nref = 0, cap = 0;
        char **ref = NULL;
        for (AsmNode *x = head; x; x = x->next) {
            if (x->type == OP_LABEL) continue;
            for (int k = 0; k < 2; k++) {
                const Operand *op = k ? &x->src_op : &x->dst_op;
                if (!(k ? x->has_src : x->has_dst) || op->mode != MODE_IMMEDIATE) continue;
                if (!strstr(op->raw, "v32opt_tv")) continue;
                if (nref >= cap) {
                    int nc = cap ? cap * 2 : 64;
                    char **nr2 = realloc(ref, (size_t)nc * sizeof(char *));
                    if (!nr2) { for (int i = 0; i < nref; i++) free(ref[i]); free(ref); return removed; }
                    ref = nr2; cap = nc;
                }
                char b[160];
                safe_str_copy(b, op->raw, sizeof(b));
                ref[nref] = strdup(trim(b));
                if (ref[nref]) nref++;
            }
        }
        if (nref > 1) qsort(ref, (size_t)nref, sizeof(char *), cmp_str);
        int got = 0;
        for (AsmNode *x = head ? head->next : NULL; x; ) {
            AsmNode *nx = x->next;
            if (x->type == OP_LABEL) {
                char ln[160];
                get_label_name(x, ln, sizeof(ln));
                const char *key = ln;
                if (strncmp(ln, "__v32opt_tv", 11) == 0 &&
                    !(nref && bsearch(&key, ref, (size_t)nref, sizeof(char *), cmp_str))) {
                    const AsmNode *pv = x->prev;
                    while (pv && pv->type == OP_OTHER && !is_directive_node(pv)) pv = pv->prev;
                    if (pv && (pv->type == OP_JMP || pv->type == OP_RET || pv->type == OP_HLT)) {
                        AsmNode *y = x->next;
                        remove_node(x);
                        while (y && y->type != OP_LABEL && !is_directive_node(y)) {
                            AsmNode *yn = y->next;
                            remove_node(y);
                            y = yn;
                        }
                        nx = y;
                        got++;
                    }
                }
            }
            x = nx;
        }
        for (int i = 0; i < nref; i++) free(ref[i]);
        free(ref);
        removed += got;
        if (!got) break;
    }
    return removed;
}

int lua_loop_version(AsmNode *head)
{
    if (!is_lua_mode() || !head) return 0;
    int swept = tv_sweep(head);
    g_int = lua_int_numbers();
    g_nowrap = g_int && config.opt_int_assume_no_tag_wrap;
    globals_build(head);
    liveness_begin(head);
    promote_bounds_begin(head);
    int total = 0;
    for (AsmNode *n = head->next; n; n = n->next) {
        if (!promote_function_entry(n)) continue;
        total += version_function(head, n);
    }
    liveness_end();
    globals_free();
    return total + swept;
}
