#ifndef __V32OPT_HINTS_H
#define __V32OPT_HINTS_H

// ===========================================================================
// hints.h -- compiler hints (src/hints.c)
// ---------------------------------------------------------------------------
// A compiler (v32cc) may tell v32opt what it knows about the program in
// ';@' comment lines. They are ordinary comments to the assembler, so a file
// that carries them assembles exactly as before, and v32opt without them (or a
// v32opt that does not understand a line) loses nothing: every hint only ever
// LIFTS a conservative assumption, and an absent or unrecognized hint keeps it.
//
// See doc/hints.md for the format. In short:
//
//   ;@hints 1 abi=caller-save              file header (once, anywhere)
//   ;@fn __function_f noinline escapes=-5..-3,-1
//                                          one per function, named by its label
//   ;@loop hot unroll=4                    before a loop's start label
//   mov R0, [global_flag]   ;@v            this access is volatile
// ===========================================================================

#define  NH_VOLATILE   0x1u      // AsmNode.hints: a volatile memory access
// On a label node (a loop's start label), from a ';@loop' line before it:
#define  NH_LOOP_HOT       0x02u    //   'hot'
#define  NH_LOOP_COLD      0x04u    //   'cold'
#define  NH_LOOP_NOUNROLL  0x08u    //   'nounroll'
// On every label node: the heat of the function it sits in (';@fn ... hot|cold'), inherited by its loops
#define  NH_FN_HOT         0x10u
#define  NH_FN_COLD        0x20u
// ';@cold' before a label (hints.c): every node from that label to the first unconditional JMP/RET/HLT
#define  NH_COLD_BLK       0x40u    //   is a rarely taken block (a hint about frequency, never about correctness)
// On a loop's start label: ';@loop kind=for ...' gave facts about the loop (hints_loop_facts)
#define  NH_LOOP_FACTS     0x80u
// Made by the promote passes: the store / reload of a promoted register around a cold CALL (not a use of the slot)
#define  NH_PROMOTE_SPILL  0x100u
// ';@v' on an instruction with no memory operand (misplaced: doc/hints.md puts it on a load or store only)
#define  NH_VOL_NOMEM      0x200u
// ';@stackargs': on a 'CALL Rn', the callee reads no register; on a function's first PUSH (kept here on its label),
// the function reads no register that its caller set. Arguments are on the stack.
#define  NH_STACKARGS      0x400u
// 'unroll=N' / 'unroll=full': the count in the high half of AsmNode.hints (0: no request)
#define  NH_UNROLL_SHIFT   16
#define  NH_UNROLL_MASK    0xFFFF0000u
#define  HINT_UNROLL_FULL  0xFFFF

typedef enum {
    ABI_AUTO,                    // default: the file's ';@hints' header decides, else stock
    ABI_CALLEE_SAVE,             // the stock Vircon32 compiler: callees preserve R1 and up
    ABI_CALLER_SAVE              // v32cc, v32lua: nothing survives a CALL, callers save
} AbiMode;

typedef struct {
    char            name[128];   // the function's label, without the colon
    bool            noinline;
    bool            inline_kw;       // 'inline': the source asked for it (a soft request: a larger size limit)
    bool            alwaysinline;    // 'alwaysinline': inline it whatever its size (up to MAX_BODY_INS)
    bool            hot;             // 'hot': inline more readily, loops count as hot when no profile says otherwise
    bool            cold;            // 'cold': do not inline it; its loops are not grown (no unrolling, no inversion)
    bool            noreturn;
    bool            leaf;        // informational: v32opt still checks
    bool            naked;
    bool            escapes_known;   // an 'escapes=' attribute was given
    bool            escapes_all;     // ... and it said 'all' (or the list was unusable)
    bool            any_escaped;     // at least one slot is listed
    unsigned char   escaped[256];    // BP-relative word offset + 128 -> 1 if its address is taken
    bool            clobbers_known;  // a 'clobbers=' attribute was given (and could be read), and may be used
    bool            clobbers_parsed; // ... given and read, used or not (-fno-clobbers-hints, --clobbers-ignore)
    unsigned        clobbers;        // ... bit n = Rn may be written by a call to this function (and what it calls)
    bool            returns_known;   // a 'returns=' attribute was given (v32lua: at most N values come back, R0/R2/R3 first)
    int             returns;         // ... N, the most values any return of the function produces (0 or more)
    bool            nonzero;         // 'nonzero': R0 is never 0 when the call returns (v32lua's __malloc)
    int             line_lo, line_hi;    // 'lines=A..B': the function's source range (0: not given)
    unsigned        wrote_in;        // clobbers_snapshot: the registers (R0..R13) its body wrote in the input
    unsigned        wrote_out;       // clobbers_verify: ... and in the output
    unsigned        est;             // ... what a call to it can change now (its list, new writes, callees' est)
} FnHints;

// Facts about a counted loop from ';@loop kind=for counter=-9 limit=-7 step=-8 stepval=1 from=1 to=200'.
// Frame words are BP-relative offsets (-9 = [BP-9]). All of them are promises of the compiler: the counter is
// written only by the loop's increment, limit and step only before the loop, none has its address taken, and the
// body never writes them. (v32opt checks what it cheaply can before using them: promote.c / lua_checks.c.)
typedef struct {
    const AsmNode *label;                       // the loop's start label
    bool  has_counter, has_limit, has_step;
    int   counter, limit, step;
    bool  has_stepval, has_from, has_to;
    long  stepval, from, to;
    bool  has_var;                              // 'var=N': the frame word of the visible loop variable (v32lua doc/HINTS.md)
    int   var;
} LoopFacts;

const LoopFacts *hints_loop_facts (const AsmNode *loop_label);   // NULL: none (or the label was cloned)
void           hints_loop_drop_var (const AsmNode *loop_label);  // the 'var=' fact no longer holds: forget it, and take it off the ';@loop' line
bool           hints_loop_copy  (const AsmNode *from, AsmNode *to);  // lua-loop-version: the facts of loop `from` on its copy `to` (no var=)
bool           node_in_cold_block (const AsmNode *);             // the node lies in a ';@cold' block
const FnHints *hints_fn_of_call   (const AsmNode *call);         // the ';@fn' of a direct CALL's target, or NULL

bool           hints_parse     (AsmNode *head);        // scan a freshly parsed program; true if any hint was seen
bool           hints_header_lua  (void);               // the header said 'lang=lua' (v32lua output)
bool           hints_header_int  (void);               // the header said 'num=int' (v32lua --int: integer numbers)
bool           hints_header_seen (void);               // a valid ';@hints N' header line was read
void           hints_free      (void);
bool           abi_caller_save (void);                 // the calling convention in force for this run
const FnHints *hints_fn        (const char *label);    // NULL: no ';@fn' line for it
bool           hints_line_in_other_fn (const FnHints *self, int line);  // inside another ';@fn lines=' range?
bool           hints_fn_slot_escapes (const FnHints *, int bp_offset);
bool           node_is_volatile(const AsmNode *);
int            hints_static_heat (const AsmNode *loop_label);    // -1 cold, 0 unknown, +1 hot: from ';@loop' / the function's ';@fn' (profile.c adds the measured one)
int            hints_loop_unroll (const AsmNode *loop_label);    // 0: no request, 1: nounroll, N >= 2: unroll N, HINT_UNROLL_FULL: as far as possible
void           clobbers_snapshot(AsmNode *head);      // after hints_parse: what each function with a clobbers= list writes now
int            clobbers_verify (AsmNode *head);        // before output: >0 when a list a caller relied on was broken (main reruns)
const char    *clobbers_broken (void);                 // ... the functions whose lists were broken, "F,G"
void           clobbers_rewrite(AsmNode *head);        // the output's ';@fn' lines get the lists as they are now
bool           clobbers_strict (void);                 // lists bind their own function (-fclobbers-strict, -L lua)
int            hints_verify    (AsmNode *head);        // safety net before output: warns about a volatile access a pass turned into a non-access

#endif
