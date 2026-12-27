#include "v32opt.h"

// ============================================================================
// hints.c -- reading the compiler's ';@' hints (see inc/hints.h, doc/hints.md)
//
// Everything here is advisory and defensive: an unknown token is ignored, a
// malformed attribute is ignored (or, for 'escapes=', degrades to "all slots
// escape"), and a hint line for a function that is not in the file does
// nothing. The one thing a hint can never do is make the program do something
// the unhinted optimizer would not have been willing to prove for itself in
// the same situation -- the caller of this module decides what a hint is
// worth (promote.c: per-slot escape facts; inline.c: noinline; the load/store
// peepholes: volatile; promote.c: the calling convention).
// ============================================================================

#define HINTS_VERSION 1

static FnHints *g_fn      = NULL;
static int      g_fn_n    = 0;
static int      g_fn_cap  = 0;
static bool     g_hdr_lua = false;         // the header said lang=lua
static bool     g_hdr_int = false;         // the header said num=int (v32lua --int: numbers are integers)
static AbiMode  g_hdr_abi = ABI_AUTO;      // what the file's header declared
static bool     g_hdr_seen = false;        // a valid ';@hints <version>' header was read
static LoopFacts *g_lf    = NULL;
static int      g_lf_n    = 0;
static int      g_lf_cap  = 0;

bool node_in_cold_block(const AsmNode *n) {
    return n && (n->hints & NH_COLD_BLK) != 0;
}

const LoopFacts *hints_loop_facts(const AsmNode *label) {
    if (!label || !(label->hints & NH_LOOP_FACTS)) return NULL;
    for (int i = 0; i < g_lf_n; i++) if (g_lf[i].label == label) return &g_lf[i];
    return NULL;
}

void hints_loop_drop_var(const AsmNode *label) {
    if (!label || !(label->hints & NH_LOOP_FACTS)) return;
    for (int i = 0; i < g_lf_n; i++) if (g_lf[i].label == label) g_lf[i].has_var = false;
    // the ';@loop' line: the comments above the label
    for (AsmNode *c = label->prev; c && c->type == OP_OTHER; c = c->prev) {
        const char *p = c->raw + strspn(c->raw, " \t");
        if (strncmp(p, ";@loop", 6) != 0) continue;
        const char *v = strstr(c->raw, " var=");
        if (!v) return;
        const char *e = v + 5;
        while (*e && *e != ' ' && *e != '\t' && *e != '\r' && *e != '\n') e++;
        char *nr = malloc(strlen(c->raw) + 1);
        if (!nr) return;
        memcpy(nr, c->raw, (size_t)(v - c->raw));
        strcpy(nr + (v - c->raw), e);
        node_set_raw(c, nr);
        free(nr);
        return;
    }
}

// A copy of a loop (lua-loop-version) gets the facts of the original on its start label, without 'var=':
// the copy has no ';@loop' line, and lua-loop-var leaves both loops alone.
bool hints_loop_copy(const AsmNode *from, AsmNode *to) {
    const LoopFacts *lf = hints_loop_facts(from);
    if (!lf || !to) return false;
    LoopFacts c = *lf;                                          // before a realloc moves it
    if (g_lf_n == g_lf_cap) {
        int ncap = g_lf_cap ? g_lf_cap * 2 : 16;
        LoopFacts *p = realloc(g_lf, (size_t)ncap * sizeof(LoopFacts));
        if (!p) return false;
        g_lf = p; g_lf_cap = ncap;
    }
    c.label = to;
    c.has_var = false;
    g_lf[g_lf_n++] = c;
    to->hints |= NH_LOOP_FACTS;
    return true;
}

bool node_is_volatile(const AsmNode *n) {
    return n && (n->hints & NH_VOLATILE) != 0;
}

bool abi_caller_save(void) {
    if (config.lang_mode == LANG_LUA) return true;          // v32lua is caller-save
    AbiMode m = config.abi;
    if (m == ABI_AUTO) m = g_hdr_abi;
    return m == ABI_CALLER_SAVE;
}

void hints_free(void) {
    free(g_lf); g_lf = NULL; g_lf_n = g_lf_cap = 0;
    free(g_fn);
    g_fn = NULL; g_fn_n = g_fn_cap = 0;
    g_hdr_abi = ABI_AUTO;
    g_hdr_lua = false;
    g_hdr_int = false;
    g_hdr_seen = false;
}

static int cmp_fn(const void *a, const void *b) {
    return strcmp(((const FnHints *)a)->name, ((const FnHints *)b)->name);
}

// Valid once hints_parse has returned (the table is sorted then).
const FnHints *hints_fn_of_call(const AsmNode *call) {
    if (!call || call->type != OP_CALL || !call->has_dst || call->dst_op.mode != MODE_IMMEDIATE) return NULL;
    char t[128];
    safe_str_copy(t, call->dst_op.raw, sizeof(t));
    return hints_fn(trim(t));
}

const FnHints *hints_fn(const char *label) {
    if (!label || g_fn_n == 0) return NULL;
    FnHints key;
    safe_str_copy(key.name, label, sizeof(key.name));
    return bsearch(&key, g_fn, (size_t)g_fn_n, sizeof(FnHints), cmp_fn);
}

bool hints_line_in_other_fn(const FnHints *self, int line) {
    for (int i = 0; i < g_fn_n; i++)
        if (&g_fn[i] != self && g_fn[i].line_lo > 0 && line >= g_fn[i].line_lo && line <= g_fn[i].line_hi) return true;
    return false;
}

bool hints_fn_slot_escapes(const FnHints *h, int off) {
    if (!h || !h->escapes_known) return false;
    if (h->escapes_all) return true;
    if (off < -128 || off > 127) return true;               // outside the table: unknown, so assume yes
    return h->escaped[off + 128] != 0;
}

static FnHints *fn_slot(const char *name) {
    for (int i = 0; i < g_fn_n; i++)
        if (strcmp(g_fn[i].name, name) == 0) return &g_fn[i];
    if (g_fn_n == g_fn_cap) {
        int ncap = g_fn_cap ? g_fn_cap * 2 : 64;
        FnHints *p = realloc(g_fn, (size_t)ncap * sizeof(FnHints));
        if (!p) return NULL;
        g_fn = p; g_fn_cap = ncap;
    }
    FnHints *h = &g_fn[g_fn_n++];
    memset(h, 0, sizeof(*h));
    safe_str_copy(h->name, name, sizeof(h->name));
    return h;
}

// "-5..-3,-1,+2" -> marks. Returns false if anything in the list is unusable.
static bool parse_escape_list(FnHints *h, const char *s) {
    while (*s) {
        char *end;
        long a = strtol(s, &end, 10);
        if (end == s) return false;
        long b = a;
        s = end;
        if (s[0] == '.' && s[1] == '.') {
            s += 2;
            b = strtol(s, &end, 10);
            if (end == s) return false;
            s = end;
        }
        if (a > b || a < -128 || b > 127) return false;
        for (long o = a; o <= b; o++) { h->escaped[o + 128] = 1; h->any_escaped = true; }
        if (*s == ',') s++;
        else if (*s) return false;
    }
    return true;
}

// "R0", "R0-R3", "R0,R2,R5-R7" -> bit mask (bit n = Rn). false: anything unreadable, or an empty set
// is fine ("none"), but a register above R15 or a reversed range is not.
static bool parse_reg_set(const char *s, unsigned *mask) {
    unsigned m = 0;
    if (strcmp(s, "none") == 0) { *mask = 0; return true; }
    while (*s) {
        if (*s != 'R' && *s != 'r') return false;
        char *end;
        long a = strtol(s + 1, &end, 10);
        if (end == s + 1 || a < 0 || a > 15) return false;
        long b = a;
        s = end;
        if (*s == '-') {
            if (*(s + 1) != 'R' && *(s + 1) != 'r') return false;
            b = strtol(s + 2, &end, 10);
            if (end == s + 2 || b < a || b > 15) return false;
            s = end;
        }
        for (long r = a; r <= b; r++) m |= 1u << r;
        if (*s == ',') s++;
        else if (*s) return false;
    }
    *mask = m;
    return true;
}

// 'key=N' with an integer N (optionally signed); false if tok is not that key / not a number
static bool tok_int(const char *tok, const char *key, long *out) {
    size_t kl = strlen(key);
    if (strncmp(tok, key, kl) != 0 || tok[kl] != '=') return false;
    char *end;
    errno = 0;
    long v = strtol(tok + kl + 1, &end, 10);
    if (end == tok + kl + 1 || *end != '\0' || errno) return false;
    *out = v;
    return true;
}

static bool parse_loop_fact(LoopFacts *lf, const char *tok) {
    long v;
    if (tok_int(tok, "counter", &v) && v >= -128 && v <= 127) { lf->has_counter = true; lf->counter = (int)v; return true; }
    if (tok_int(tok, "limit",   &v) && v >= -128 && v <= 127) { lf->has_limit   = true; lf->limit   = (int)v; return true; }
    if (tok_int(tok, "step",    &v) && v >= -128 && v <= 127) { lf->has_step    = true; lf->step    = (int)v; return true; }
    if (tok_int(tok, "var",     &v) && v >= -128 && v <= 127) { lf->has_var     = true; lf->var     = (int)v; return true; }
    if (tok_int(tok, "stepval", &v)) { lf->has_stepval = true; lf->stepval = v; return true; }
    if (tok_int(tok, "from",    &v)) { lf->has_from    = true; lf->from    = v; return true; }
    if (tok_int(tok, "to",      &v)) { lf->has_to      = true; lf->to      = v; return true; }
    return false;
}

// Does a JMP/JT/JF between the start of the function and `before` (exclusive) target the label `name`?
static bool label_jumped_to_before(const AsmNode *before, const char *name) {
    for (const AsmNode *x = before->prev; x; x = x->prev) {
        if (x->type == OP_LABEL) {
            char nm[128];
            get_label_name(x, nm, sizeof(nm));
            if (strncmp(nm, "__function_", 11) == 0 && !is_fn_return_label(x)) return false;
        }
        if (x->type != OP_JMP && x->type != OP_JT && x->type != OP_JF) continue;
        const Operand *t = x->type == OP_JMP ? &x->dst_op : &x->src_op;
        if ((x->type == OP_JMP ? x->has_dst : x->has_src) && t->mode == MODE_IMMEDIATE && name_eq(t->raw, name)) return true;
    }
    return false;
}

// ';@cold' before a label: the block that starts at the next label and runs to its first unconditional
// JMP / RET / HLT (inclusive) is cold. `from` is the node after the ';@cold' line.
static bool mark_cold_block(AsmNode *from) {
    AsmNode *l = from;
    while (l && l->type == OP_OTHER) {                           // comments and blank lines between
        const char *q = l->raw;
        while (*q == ' ' || *q == '\t') q++;
        if (*q && *q != ';') return false;                       // a directive: not a block
        l = l->next;
    }
    if (!l || l->type != OP_LABEL) return false;
    // the terminator must come before another function starts; otherwise the hint means nothing
    AsmNode *end = NULL;
    int steps = 0;
    for (AsmNode *n = l->next; n && steps < 4096; n = n->next, steps++) {
        if (n->type == OP_LABEL) {
            char nm[128];
            get_label_name(n, nm, sizeof(nm));
            if (strncmp(nm, "__function_", 11) == 0 && !is_fn_return_label(n)) return false;
            // The slow path usually falls into the join label that the hot path jumped over it to reach. The
            // block ends there: a label that a jump BEFORE the cold label already targets is where the hot
            // path continues, not part of the cold block.
            if (label_jumped_to_before(l, nm)) { end = n->prev; break; }
        }
        if (n->type == OP_JMP || n->type == OP_RET || n->type == OP_HLT) { end = n; break; }
        if (n->type == OP_OTHER && is_data_directive_node(n)) return false;
    }
    if (!end) return false;
    for (AsmNode *n = l; n; n = n->next) {
        n->hints |= NH_COLD_BLK;
        if (n == end) break;
    }
    return true;
}

static void parse_fn_line(char *rest) {
    char *save = NULL;
    char *name = strtok_r(rest, " \t", &save);
    if (!name) return;
    FnHints *h = fn_slot(name);
    if (!h) return;
    for (char *tok = strtok_r(NULL, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
        if      (strcmp(tok, "noinline") == 0) h->noinline = true;
        else if (strcmp(tok, "inline")   == 0) h->inline_kw    = true;
        else if (strcmp(tok, "alwaysinline") == 0) h->alwaysinline = true;
        else if (strcmp(tok, "hot")      == 0) h->hot  = true;
        else if (strcmp(tok, "cold")     == 0) h->cold = true;
        else if (strcmp(tok, "noreturn") == 0) h->noreturn = true;
        else if (strcmp(tok, "leaf")     == 0) h->leaf     = true;
        else if (strcmp(tok, "naked")    == 0) h->naked    = true;
        else if (strcmp(tok, "nonzero")  == 0) h->nonzero  = true;
        else if (strncmp(tok, "escapes=", 8) == 0) {
            const char *v = tok + 8;
            h->escapes_known = true;
            h->escapes_all = false;
            h->any_escaped = false;
            memset(h->escaped, 0, sizeof(h->escaped));
            if (strcmp(v, "none") == 0) {
                // nothing's address is taken
            } else if (strcmp(v, "all") == 0 || !parse_escape_list(h, v)) {
                h->escapes_all = true;                       // 'all', or a list we can't trust
                h->any_escaped = true;
            }
        }
        else if (strncmp(tok, "lines=", 6) == 0) {
            int a = 0, b = 0;
            if (sscanf(tok + 6, "%d..%d", &a, &b) == 2 && a > 0 && b >= a) { h->line_lo = a; h->line_hi = b; }
        }
        else if (strncmp(tok, "clobbers=", 9) == 0) {
            unsigned m;
            if (parse_reg_set(tok + 9, &m)) {
                char key[136];
                snprintf(key, sizeof(key), ",%s,", name);
                h->clobbers_parsed = true;
                h->clobbers = m;
                // -fno-clobbers-hints / --clobbers-ignore (the reruns of clobbers_verify): read, kept for the
                // output's ';@fn' line, not relied on
                h->clobbers_known = config.opt_clobbers_hints && !strstr(config.clobbers_ignore, key);
            }
        }
        else if (strncmp(tok, "returns=", 8) == 0) {
            char *end = NULL;
            long v = strtol(tok + 8, &end, 10);
            if (end != tok + 8 && *end == '\0' && v >= 0 && v <= 1000) { h->returns_known = true; h->returns = (int)v; }
        }
        // anything else (future attributes): ignored
    }
    // Control never comes back from a noreturn function: nothing a caller keeps in a register is lost to the call.
    // (Its clobbers= list, if it has one, stays as it was for the output's line.) A longjmp out of it lands after a
    // setjmp, whose function has escapes=all and no list: no value is kept in a register there.
    if (h->noreturn) {
        h->clobbers = 0;
        h->clobbers_known = config.opt_clobbers_hints;
    }
}

// The text after ';@' on a line, or NULL. For an instruction line only a
// trailing comment counts; a ';' inside a data directive's string is not one.
static const char *hint_text(const char *raw) {
    const char *p = strstr(raw, ";@");
    return p ? p + 2 : NULL;
}

// The input declared itself compiler output with a ';@hints' header (of a version we read).
bool hints_header_seen(void) { return g_hdr_seen; }
bool hints_header_lua(void) { return g_hdr_lua; }
bool hints_header_int(void) { return g_hdr_int; }

bool hints_parse(AsmNode *head) {
    bool any = false;
    bool in_cold_region = false;                       // between ';@cold {' and ';@cold }'
    for (AsmNode *n = head ? head->next : NULL; n; n = n->next) {
        if (in_cold_region && n->type != OP_OTHER) {
            // the region is straight-line code the hot path falls into and out of: a label or a jump ends it
            if (n->type == OP_LABEL || n->type == OP_JMP || n->type == OP_JT || n->type == OP_JF ||
                n->type == OP_RET || n->type == OP_HLT) in_cold_region = false;
            else n->hints |= NH_COLD_BLK;
        }
        if (n->type == OP_OTHER) {
            // a whole-line hint: only if the line STARTS with ';@' (after blanks)
            const char *p = n->raw;
            while (*p == ' ' || *p == '\t') p++;
            if (p[0] != ';' || p[1] != '@') continue;
            char buf[1024];
            safe_str_copy(buf, p + 2, sizeof(buf));
            char *save = NULL;
            char *kw = strtok_r(buf, " \t", &save);
            if (!kw) continue;
            if (strcmp(kw, "hints") == 0) {
                char *ver = strtok_r(NULL, " \t", &save);
                if (!ver || atoi(ver) != HINTS_VERSION) {
                    fprintf(stderr, "v32opt: ignoring compiler hints of an unknown version ('%s')\n", ver ? ver : "");
                    hints_free();
                    return false;                              // all or nothing
                }
                any = true;
                g_hdr_seen = true;
                for (char *tok = strtok_r(NULL, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
                    if (strncmp(tok, "abi=", 4) == 0) {
                        if      (strcmp(tok + 4, "caller-save") == 0) g_hdr_abi = ABI_CALLER_SAVE;
                        else if (strcmp(tok + 4, "callee-save") == 0) g_hdr_abi = ABI_CALLEE_SAVE;
                    } else if (strcmp(tok, "lang=lua") == 0) g_hdr_lua = true;
                    else if (strcmp(tok, "num=int") == 0) g_hdr_int = true;
                }
            } else if (strcmp(kw, "fn") == 0) {
                parse_fn_line(save ? save : (char *)"");
                any = true;
            } else if (strcmp(kw, "cold") == 0) {
                char *arg = strtok_r(NULL, " \t", &save);
                if (arg && strcmp(arg, "{") == 0) {
                    if (!in_cold_region) { in_cold_region = true; any = true; }       // a second '{' changes nothing
                } else if (arg && strcmp(arg, "}") == 0) {
                    in_cold_region = false;
                } else if (mark_cold_block(n->next)) any = true;
            } else if (strcmp(kw, "loop") == 0) {
                // the attributes belong to the next label (the loop's start), if that is what follows
                unsigned bits = 0;
                LoopFacts lf;
                memset(&lf, 0, sizeof(lf));
                bool is_for = false, any_fact = false;
                for (char *tok = strtok_r(NULL, " \t", &save); tok; tok = strtok_r(NULL, " \t", &save)) {
                    if      (strcmp(tok, "kind=for") == 0) is_for = true;
                    else if (parse_loop_fact(&lf, tok))    any_fact = true;
                    else if (strcmp(tok, "hot") == 0)      bits |= NH_LOOP_HOT;
                    else if (strcmp(tok, "cold") == 0)     bits |= NH_LOOP_COLD;
                    else if (strcmp(tok, "nounroll") == 0) bits = (bits & ~NH_UNROLL_MASK) | NH_LOOP_NOUNROLL;
                    else if (strncmp(tok, "unroll=", 7) == 0) {
                        const char *v = tok + 7;
                        long c = strcmp(v, "full") == 0 ? HINT_UNROLL_FULL : strtol(v, NULL, 10);
                        if (c >= 2 && c <= HINT_UNROLL_FULL)
                            bits = (bits & ~(NH_UNROLL_MASK | NH_LOOP_NOUNROLL)) | ((unsigned)c << NH_UNROLL_SHIFT);
                        else if (c == 1)
                            bits = (bits & ~NH_UNROLL_MASK) | NH_LOOP_NOUNROLL;
                    }                                               // anything else: ignored
                }
                AsmNode *l = n->next;
                while (l && l->type == OP_OTHER) {                  // blank lines and comments between
                    const char *q = l->raw;
                    while (*q == ' ' || *q == '\t') q++;
                    if (*q && *q != ';') { l = NULL; break; }       // a directive: not a loop label
                    l = l->next;
                }
                if (l && l->type == OP_LABEL && is_for && any_fact) {
                    // facts only mean something for the kind they were written for
                    if (g_lf_n == g_lf_cap) {
                        int ncap = g_lf_cap ? g_lf_cap * 2 : 16;
                        LoopFacts *p = realloc(g_lf, (size_t)ncap * sizeof(LoopFacts));
                        if (p) { g_lf = p; g_lf_cap = ncap; }
                    }
                    if (g_lf_n < g_lf_cap) {
                        lf.label = l;
                        g_lf[g_lf_n++] = lf;
                        bits |= NH_LOOP_FACTS;
                    }
                }
                if (l && l->type == OP_LABEL && bits) { l->hints |= bits; any = true; }
            }
            continue;
        }
        // instruction lines: a trailing ';@v' marks a volatile access
        if (n->type == OP_LABEL || n->type > OP_POW) continue;
        const char *t = hint_text(n->raw);
        if (!t) continue;
        const char *semi = strchr(n->raw, ';');
        if (semi != t - 2) continue;                            // the FIRST ';' must be the hint's
        for (const char *q = t; *q; ) {
            while (*q == ' ' || *q == '\t') q++;
            const char *e = q;
            while (*e && *e != ' ' && *e != '\t') e++;
            size_t len = (size_t)(e - q);
            if (len == 9 && strncmp(q, "stackargs", 9) == 0 && (n->type == OP_CALL || n->type == OP_PUSH)) {
                AsmNode *at = n;
                if (n->type == OP_PUSH)                              // the function's entry: the mark goes to its label
                    for (at = n->prev; at && at->type == OP_OTHER; ) at = at->prev;
                if (at && (at == n || at->type == OP_LABEL)) { at->hints |= NH_STACKARGS; any = true; }
            }
            if ((len == 1 && *q == 'v') || (len == 8 && strncmp(q, "volatile", 8) == 0)) {
                n->hints |= NH_VOLATILE;
                any = true;
                // ';@v' belongs on a load or a store (doc/hints.md). On anything else it says nothing
                // about memory: say so once, here, instead of hints_verify() claiming at the end that
                // an access was removed. The instruction is still treated as a barrier (harmless).
                bool mem = (n->has_dst && n->dst_op.mode == MODE_INDIRECT) ||
                           (n->has_src && n->src_op.mode == MODE_INDIRECT);
                if (!mem) {
                    n->hints |= NH_VOL_NOMEM;
                    static bool warned = false;
                    if (!warned) {
                        warned = true;
                        fprintf(stderr, "v32opt: warning: ';@v' on an instruction that accesses no memory "
                                        "(input line %d: %s): the hint marks loads and stores only\n",
                                n->src_line, n->raw);
                    }
                }
            }
            q = e;
        }
    }
    if (g_fn_n > 1) qsort(g_fn, (size_t)g_fn_n, sizeof(FnHints), cmp_fn);

    // The heat of a function (';@fn ... hot|cold') is passed to every label that follows it, up to the next
    // function label: that is how a loop finds out which function it is in (hints_static_heat).
    if (g_fn_n > 0) {
        unsigned heat = 0;
        for (AsmNode *n = head ? head->next : NULL; n; n = n->next) {
            if (n->type != OP_LABEL) continue;
            char nm[128];
            get_label_name(n, nm, sizeof(nm));
            if (strncmp(nm, "__function_", 11) == 0) {
                const FnHints *f = hints_fn(nm);
                heat = f ? (f->cold ? NH_FN_COLD : f->hot ? NH_FN_HOT : 0) : 0;
            }
            n->hints |= heat;
        }
    }
    return any;
}

int hints_static_heat(const AsmNode *l) {
    if (!l) return 0;
    if (l->hints & NH_LOOP_COLD) return -1;
    if (l->hints & NH_LOOP_HOT)  return +1;
    if (l->hints & NH_FN_COLD)   return -1;
    if (l->hints & NH_FN_HOT)    return +1;
    return 0;
}

int hints_loop_unroll(const AsmNode *l) {
    if (!l) return 0;
    unsigned c = (l->hints & NH_UNROLL_MASK) >> NH_UNROLL_SHIFT;
    if (c) return (int)c;
    return (l->hints & NH_LOOP_NOUNROLL) ? 1 : 0;
}

// ---------------------------------------------------------------------------
// Safety net, run just before the output is written: every node still carrying the
// volatile mark must still be a memory access. A pass that rewrote a volatile load into
// a register copy (or otherwise lost the access) has ignored the hint; say so rather
// than silently shipping it. Returns the number of such nodes.
// ---------------------------------------------------------------------------
// ---- clobbers= stays true -----------------------------------------------------------------------------
// A caller may rely on a callee's ';@fn G clobbers=' list: promote-loops-calls keeps a value in a register the
// list leaves out across 'CALL G', and so do the cold-call reloads (and, under -L lua, the check dataflow). The
// list was true of the input; it stops being true when a pass makes G -- or something G calls -- write a register
// it did not write before. Two ways to keep the output right:
//
//   strict (-fclobbers-strict, and always under -L lua): a function's own list binds its own promotions too
//     (pick_register, FrameInfo.keep), so the lists stay true. Costs the callee: a leaf function whose list is
//     R0-R2 cannot keep its locals in R3 and up.
//   free (the default for C): every function may use any register. At the end, est(G) bounds what a call to G
//     can now change: its list, plus the registers its body writes that it did not write in the input, plus
//     est() of what it calls, to a fixed point. A register in est(G) but not in G's list that is live after a
//     'CALL G' (liveness.c) is a value some pass kept there on the strength of the old list: a broken promise.
//     Then main() redoes the run strict; if even that breaks a list, without the lists (-fno-clobbers-hints).
//     Otherwise the ';@fn' lines of the output get est() as their lists, so they are still true if the output
//     is optimized again.
//
// The code is cut into regions at every function label (a '__function_' entry, a label with a ';@fn' line) and at
// every label a CALL names (v32lua's runtime routines call helpers of their own that have no ';@fn' line), the cut
// made once, on the input. Per region: the registers (R0..R13) it writes in the input and in the output, and the
// regions it calls. grow*(R) = what R writes now and did not before, plus grow*() of what it calls. Then
// est(G) = G's list | grow*(G): the list already covered everything G and its callees wrote in the input (that is
// what the compiler promised), so only new writes can make it wrong. Flow-insensitive: a register saved and
// restored around its use counts as written; a pass that removed such a save and kept the write would not be seen
// (none removes PUSH/POP pairs).

typedef struct { char name[128]; unsigned in, out, grow; int *calls; int ncalls, cap; FnHints *h; } ClobRegion;
static ClobRegion *g_rg;
static int g_nrg, g_caprg;
static int *g_rg_hash;                 // open addressing, size g_rg_hsz, -1 empty
static int g_rg_hsz;

static unsigned str_hash(const char *s) { unsigned h = 2166136261u; while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return h; }
static int rg_find(const char *nm) {
    if (!g_rg_hsz) return -1;
    for (unsigned i = str_hash(nm) & (unsigned)(g_rg_hsz - 1);; i = (i + 1) & (unsigned)(g_rg_hsz - 1)) {
        if (g_rg_hash[i] < 0) return -1;
        if (strcmp(g_rg[g_rg_hash[i]].name, nm) == 0) return g_rg_hash[i];
    }
}
static int rg_add(const char *nm) {
    int k = rg_find(nm);
    if (k >= 0) return k;
    if (g_nrg * 2 >= g_rg_hsz) {                     // grow the table, rehash
        int nsz = g_rg_hsz ? g_rg_hsz * 2 : 1024;
        int *nh = malloc(sizeof(int) * (size_t)nsz);
        if (!nh) return -1;
        for (int i = 0; i < nsz; i++) nh[i] = -1;
        for (int j = 0; j < g_nrg; j++)
            for (unsigned i = str_hash(g_rg[j].name) & (unsigned)(nsz - 1);; i = (i + 1) & (unsigned)(nsz - 1))
                if (nh[i] < 0) { nh[i] = j; break; }
        free(g_rg_hash);
        g_rg_hash = nh;
        g_rg_hsz = nsz;
    }
    if (g_nrg == g_caprg) {
        int nc = g_caprg ? g_caprg * 2 : 256;
        ClobRegion *n = realloc(g_rg, sizeof(ClobRegion) * (size_t)nc);
        if (!n) return -1;
        g_rg = n;
        g_caprg = nc;
    }
    ClobRegion *r = &g_rg[g_nrg];
    memset(r, 0, sizeof(*r));
    safe_str_copy(r->name, nm, sizeof(r->name));
    r->h = (FnHints *)hints_fn(nm);
    for (unsigned i = str_hash(nm) & (unsigned)(g_rg_hsz - 1);; i = (i + 1) & (unsigned)(g_rg_hsz - 1))
        if (g_rg_hash[i] < 0) { g_rg_hash[i] = g_nrg; break; }
    return g_nrg++;
}

static bool call_target(const AsmNode *n, char *nm, size_t sz) {
    if (n->type != OP_CALL || !n->has_dst || n->dst_op.mode != MODE_IMMEDIATE) return false;
    safe_str_copy(nm, trim((char *)n->dst_op.raw), sz);
    return nm[0] && (isalpha((unsigned char)nm[0]) || nm[0] == '_' || nm[0] == '.');
}

static unsigned node_writes(AsmNode *n) {
    static const char *names[14] = { "R0","R1","R2","R3","R4","R5","R6","R7","R8","R9","R10","R11","R12","R13" };
    unsigned m = 0;
    // a CALL counts as what its callee writes (the region it names), not as "everything"
    if (n->type == OP_LABEL || n->type == OP_OTHER || n->type == OP_CALL) return 0;
    for (int r = 0; r < 14; r++) if (modifies_register(n, names[r])) m |= 1u << r;
    return m;
}

// the region a label starts, or -1 (an ordinary label inside a region)
static int region_at(const AsmNode *n) {
    if (n->type != OP_LABEL || is_fn_return_label(n)) return -1;
    char nm[128];
    get_label_name(n, nm, sizeof(nm));
    return rg_find(nm);
}

// in (snapshot) or out: what each region writes; out also records the calls
static void walk_regions(AsmNode *head, bool snapshot) {
    int cur = -1;
    char nm[128];
    for (int i = 0; i < g_nrg; i++) { if (snapshot) g_rg[i].in = 0; g_rg[i].out = 0; g_rg[i].ncalls = 0; }
    for (AsmNode *n = head ? head->next : NULL; n; n = n->next) {
        int k = region_at(n);
        if (k >= 0) { cur = k; continue; }
        if (cur < 0) continue;
        ClobRegion *r = &g_rg[cur];
        unsigned w = node_writes(n);
        if (snapshot) r->in |= w; else r->out |= w;
        if (!snapshot && call_target(n, nm, sizeof(nm))) {
            int t = rg_find(nm);
            if (t >= 0 && g_rg[t].h && g_rg[t].h->noreturn) continue;   // never back: no caller sees what it writes
            if (t < 0) continue;                    // a call nobody listed reaches: the lists did not count on it
            if (r->ncalls == r->cap) {
                int nc = r->cap ? r->cap * 2 : 8;
                int *p = realloc(r->calls, sizeof(int) * (size_t)nc);
                if (!p) continue;
                r->calls = p;
                r->cap = nc;
            }
            r->calls[r->ncalls++] = t;
        }
    }
}

// est() of every listed function (FnHints.est)
static void compute_est(AsmNode *head) {
    walk_regions(head, false);
    for (int i = 0; i < g_nrg; i++) g_rg[i].grow = g_rg[i].out & ~g_rg[i].in & 0x3FFFu;
    bool changed = true;
    while (changed) {
        changed = false;
        for (int i = 0; i < g_nrg; i++)
            for (int j = 0; j < g_rg[i].ncalls; j++) {
                unsigned g = g_rg[i].grow | g_rg[g_rg[i].calls[j]].grow;
                if (g != g_rg[i].grow) { g_rg[i].grow = g; changed = true; }
            }
    }
    for (int i = 0; i < g_fn_n; i++) g_fn[i].est = g_fn[i].clobbers;
    for (int i = 0; i < g_nrg; i++)
        if (g_rg[i].h && g_rg[i].h->clobbers_parsed) g_rg[i].h->est = g_rg[i].h->clobbers | g_rg[i].grow;
}

void clobbers_snapshot(AsmNode *head) {
    // the regions: function labels, labels with a ';@fn' line, and every label a CALL names
    char nm[128];
    bool any = false;
    for (int i = 0; i < g_fn_n; i++) if (g_fn[i].clobbers_parsed) any = true;
    if (!any) return;                                // no list to keep true
    for (AsmNode *n = head ? head->next : NULL; n; n = n->next) {
        if (n->type == OP_LABEL && !is_fn_return_label(n)) {
            get_label_name(n, nm, sizeof(nm));
            if ((strncmp(nm, "__function_", 11) == 0) || strcmp(nm, "__global_scope_initialization") == 0 || hints_fn(nm))
                rg_add(nm);
        } else if (call_target(n, nm, sizeof(nm))) {
            rg_add(nm);
        }
    }
    walk_regions(head, true);
}

bool clobbers_strict(void) {
    return config.opt_clobbers_strict || config.lang_mode == LANG_LUA;
}

static char g_broken[4096];
const char *clobbers_broken(void) { return g_broken; }

static void note_broken(const char *name) {
    char key[136];
    snprintf(key, sizeof(key), ",%s,", name);
    char wrapped[sizeof(g_broken) + 2];
    snprintf(wrapped, sizeof(wrapped), ",%s,", g_broken);
    if (strstr(wrapped, key)) return;
    size_t L = strlen(g_broken);
    snprintf(g_broken + L, sizeof(g_broken) - L, "%s%s", L ? "," : "", name);
}

static bool g_est_done;
int clobbers_verify(AsmNode *head) {
    g_broken[0] = 0;
    g_est_done = false;
    if (g_fn_n == 0) return 0;
    compute_est(head);
    g_est_done = true;
    if (!config.opt_clobbers_hints) return 0;
    int grown = 0;
    for (int i = 0; i < g_fn_n; i++) {
        FnHints *h = &g_fn[i];
        if (!h->clobbers_known || h->noreturn || h->est == h->clobbers) continue;
        grown++;
        if (config.verbose) {
            printf("clobbers: %s may now also change", h->name);
            for (int r = 0; r < 14; r++) if (((h->est & ~h->clobbers) >> r) & 1u) printf(" R%d", r);
            printf("\n");
        }
    }
    if (!grown) return 0;
    if (clobbers_strict()) return grown;            // strict: the lists had to stay true
    // free: only a value kept in a register across a call that may now change it is wrong
    static const char *names[11] = { "R0","R1","R2","R3","R4","R5","R6","R7","R8","R9","R10" };
    int bad = 0;
    liveness_begin(head);
    for (AsmNode *n = head ? head->next : NULL; n; n = n->next) {
        if (n->type != OP_CALL) continue;
        const FnHints *c = hints_fn_of_call(n);
        if (!c || !c->clobbers_known || c->noreturn) continue;
        unsigned extra = c->est & ~c->clobbers;
        for (int r = 1; r <= 10; r++) {
            if (!((extra >> r) & 1u)) continue;
            if (reg_dead_from(n->next, names[r])) continue;
            bad++;
            note_broken(c->name);
            if (config.verbose)
                printf("clobbers: R%d is live across a call of %s (input line %d), which may now change it\n",
                       r, c->name, n->src_line);
        }
    }
    liveness_end();
    return bad;
}

// The ';@fn' lines of the output: clobbers= becomes est() (free mode: a function may have grown).
void clobbers_rewrite(AsmNode *head) {
    if (!g_est_done) return;
    for (AsmNode *n = head ? head->next : NULL; n; n = n->next) {
        if (n->type != OP_OTHER) continue;
        const char *p = n->raw;
        while (*p == ' ' || *p == '\t') p++;
        if (strncmp(p, ";@fn ", 5) != 0) continue;
        char name[128];
        int k = 0;
        const char *q = p + 5;
        while (*q && *q != ' ' && *q != '\t' && k < 127) name[k++] = *q++;
        name[k] = 0;
        const FnHints *h = hints_fn(name);
        if (!h || !h->clobbers_parsed || h->noreturn || h->est == h->clobbers) continue;
        const char *t = strstr(p, " clobbers=");
        if (!t) continue;
        const char *e = t + 10;
        while (*e && *e != ' ' && *e != '\t') e++;
        char list[96] = "", buf[2048];
        size_t L = 0;
        for (int r = 0; r < 14; ) {
            if (!((h->est >> r) & 1u)) { r++; continue; }
            int s = r;
            while (r + 1 < 14 && ((h->est >> (r + 1)) & 1u)) r++;
            L += (size_t)snprintf(list + L, sizeof(list) - L, "%s", L ? "," : "");
            L += (size_t)(s == r ? snprintf(list + L, sizeof(list) - L, "R%d", s)
                                 : snprintf(list + L, sizeof(list) - L, "R%d-R%d", s, r));
            r++;
        }
        snprintf(buf, sizeof(buf), "%.*s clobbers=%s%s", (int)(t - n->raw), n->raw, list[0] ? list : "none", e);
        node_set_raw(n, buf);
    }
}

int hints_verify(AsmNode *head) {
    int bad = 0;
    for (AsmNode *n = head ? head->next : NULL; n; n = n->next) {
        if (!node_is_volatile(n) || (n->hints & NH_VOL_NOMEM)) continue;
        bool mem = (n->has_dst && n->dst_op.mode == MODE_INDIRECT) ||
                   (n->has_src && n->src_op.mode == MODE_INDIRECT);
        if (!mem) {
            bad++;
            fprintf(stderr, "v32opt: warning: a volatile access was optimized away or rewritten "
                            "(input line %d: %s) -- please report this\n", n->src_line, n->raw);
        }
    }
    return bad;
}
