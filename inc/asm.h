#ifndef __V32OPT_ASM_H
#define __V32OPT_ASM_H

// ===========================================================================
// asm.h -- the Vircon32 assembly language model
// ---------------------------------------------------------------------------
// Everything that describes an assembly program as parsed text: the
// instruction (OpType) and addressing-mode vocabulary, the AsmNode linked
// list that the whole optimizer manipulates, the operand/string utilities
// shared by every pass (tools.c, helpers.c), the generic control-flow
// predicates, and the .asm file parser/writer.
// ===========================================================================

// ---------------------------------------------------------------------------
// Instruction set (OpType) -- one entry per Vircon32 mnemonic the parser
// recognizes, plus OP_OTHER (comments, blanks, directives) and OP_LABEL.
// ---------------------------------------------------------------------------
typedef enum
{
    OP_HLT   = 0,
    OP_WAIT,
    OP_JMP,
    OP_CALL,
    OP_RET,
    OP_JT,
    OP_JF,
    OP_IEQ,
    OP_INE,
    OP_IGT,
    OP_IGE,
    OP_ILT,
    OP_ILE,
    OP_FEQ,
    OP_FNE,
    OP_FGT,
    OP_FGE,
    OP_FLT,
    OP_FLE,
    OP_MOV,
    OP_LEA,
    OP_PUSH,
    OP_POP,
    OP_IN,
    OP_OUT,
    OP_MOVS,
    OP_SETS,
    OP_CMPS,
    OP_CIF,
    OP_CFI,
    OP_CIB,
    OP_CFB,
    OP_NOT,
    OP_AND,
    OP_OR,
    OP_XOR,
    OP_BNOT,
    OP_SHL,
    OP_IADD,
    OP_ISUB,
    OP_IMUL,
    OP_IDIV,
    OP_IMOD,
    OP_ISGN,
    OP_IMIN,
    OP_IMAX,
    OP_IABS,
    OP_FADD,
    OP_FSUB,
    OP_FMUL,
    OP_FDIV,
    OP_FMOD,
    OP_FSGN,
    OP_FMIN,
    OP_FMAX,
    OP_FABS,
    OP_FLR,
    OP_CEIL,
    OP_ROUND,
    OP_SIN,
    OP_ACOS,
    OP_ATAN2,
    OP_LOG,
    OP_POW,
    OP_OTHER,
    OP_LABEL
} OpType;

// ---------------------------------------------------------------------------
// Addressing modes for parsed operands
// ---------------------------------------------------------------------------
typedef enum {
    MODE_NONE,
    MODE_REG,         // e.g., R0, R1, SP, BP
    MODE_IMMEDIATE,   // e.g., 42, -10, 0x20, 0.500000, symbol names
    MODE_INDIRECT     // e.g., [R1], [BP+4], [BP-8]
} AddressingMode;

typedef struct {
    AddressingMode mode;
    char reg[128];                // register or symbol name (a symbol was cut at 31 chars before)
    int offset;
    int immediate;
    char raw[128];
    bool is_float;
    float float_value;
} Operand;

// ---------------------------------------------------------------------------
// Lines v32opt cannot see into (AsmNode.pp_kind, set by the parser). v32opt
// reads one file and has no preprocessor: a macro's body usually sits in an
// %include'd file it never opens, so the line that invokes it ("SYS3 SYS_TEXT,
// 270, 120, R2") is all it has. Such a line, a %rep block's body and any other
// line that is not an instruction, a label, a comment or a known directive is
// PPK_UNKNOWN_CODE: code that may read and write every register and every
// memory word, and call anything (is_macro_call_node()). The lines of a
// %macro ... %endmacro definition in the file itself are PPK_MACRO_DEF: text
// for the preprocessor that emits nothing where it stands, never optimized as
// code (is_preprocessor_node() is true for them).
// ---------------------------------------------------------------------------
typedef enum {
    PPK_NONE = 0,
    PPK_MACRO_DEF,               // inside %macro/%imacro ... %endmacro (the two lines included)
    PPK_UNKNOWN_CODE             // a macro call, a %rep body line, an unknown mnemonic
} PpKind;

typedef struct AsmNode {
    OpType type;
    char *raw;                   // the line's text, heap-allocated to fit it
                                 // exactly (never NULL once a node is made):
                                 // set it only with node_set_raw/node_set_rawf
    char mnemonic[32];

    Operand dst_op;
    Operand src_op;
    bool has_dst;
    bool has_src;
    int  lv_fn;                  // liveness.c only: 1 + index of the call-target label of the
                                 // function the node sits in (0: none known)
    unsigned short lv_regs;      // liveness.c only, while it builds its tables: the registers R0..R10 the line names
    int  src_line;               // line of the input file (0: made by a pass)
    long long exec;              // times the profile says the line ran (0: not run / no profile)
    int  mark;                   // scratch flag a pass may use within one run (not preserved)
    bool debug_note;             // a "; [DEBUG <pass>] ..." comment that -d
                                 // inserted (not part of the input program)
    unsigned hints;              // NH_* flags from the compiler's ';@' hints (hints.h); copied by clone_node
    unsigned char pp_kind;       // PPK_*: what the preprocessor makes of an OP_OTHER line (set by the parser,
                                 // copied by clone_node; PPK_NONE for every node a pass makes)
    int  loc_file;               // source location from the ';@src' markers (srcmarks.h); copied by clone_node.
    int  loc_line;               //   loc_file: 0 = no marker yet, -1 = ';@src -' (no source), n > 0 = file number n
    int  loc_col;                //   (1-based index into the file-name table); loc_col 0 = no column

    struct AsmNode *prev;
    struct AsmNode *next;
} AsmNode;

// ---------------------------------------------------------------------------
// Node & operand construction/inspection (tools.c)
// ---------------------------------------------------------------------------
Operand  parse_operand (const char *);
AsmNode *create_node   (const char *, OpType, const char *, const char *, const char *);
void     remove_node   (AsmNode    *);
extern unsigned long g_program_edits;   // count of edits through node_set_raw*/create_node/clone_node/remove_node
void     node_set_raw  (AsmNode *, const char *);
void     node_set_rawf (AsmNode *, const char *, ...)
         __attribute__((format(printf, 2, 3)));
bool     is_directive_node      (const AsmNode *);
bool     is_preprocessor_node   (const AsmNode *);
bool     is_data_directive_node (const AsmNode *);
bool     is_macro_call_node     (const AsmNode *);   // PPK_UNKNOWN_CODE: a macro call (or %rep body / unknown line)
bool     range_has_macro_call   (const AsmNode *from, const AsmNode *to);   // [from, to], to == NULL: to the end
int      count_macro_calls      (const AsmNode *head, char *first, size_t first_sz);

// %define symbol table (defines.c)
int      defines_build           (AsmNode *head);
void     defines_free            (void);
bool     define_exists           (const char *sym);
bool     define_visible_at       (const char *sym, const AsmNode *site);
bool     node_defines_visible_at (const AsmNode *node, const AsmNode *site);
bool     define_numeric_value    (const char *sym, long *ival, float *fval, bool *is_float);
bool     define_int_value        (const char *sym, int *out);
int      defines_resolve_operands(AsmNode *head);
AsmNode *clone_node    (AsmNode    *);

// ---------------------------------------------------------------------------
// Generic string utilities (tools.c)
// ---------------------------------------------------------------------------
void  safe_str_copy           (char *, const char *, size_t);
char *trim                    (char *);
bool  str_case_eq             (const char *, const char *);   // case-insensitive: mnemonics, register names
bool  name_eq                 (const char *, const char *);   // registers case-insensitive; labels/symbols/defines case-SENSITIVE
void  strip_comment_from_line (char *, const char    *, size_t);
void  normalize_whitespace    (char *, const char    *, size_t);
bool  is_power_of_two         (int);
bool  fits_int_literal        (long long);
int   get_log2                (int);

// ---------------------------------------------------------------------------
// Register & operand analysis (tools.c / helpers.c)
// ---------------------------------------------------------------------------
int   get_reg_index         (const char *);
bool  operands_equal        (const Operand *, const Operand *);
bool  is_numeric_immediate  (const Operand *);
long  parse_imm_val         (const char *);
void  get_label_name        (const AsmNode *, char *, size_t);
bool  is_fn_return_label    (const AsmNode *);   // "__function_<X>_return:" internal to function X (not a real function of that name)

// ---------------------------------------------------------------------------
// Node traversal helpers (helpers.c)
// ---------------------------------------------------------------------------
AsmNode *skip_other_nodes         (AsmNode *);
AsmNode *skip_comments_and_blanks (AsmNode *);
AsmNode *next_non_other           (AsmNode *);
bool     is_register_operand      (const char *);
bool     is_immediate_string      (const char *);

// ---------------------------------------------------------------------------
// Control-flow & register-effect predicates (helpers.c / cfg.c)
// ---------------------------------------------------------------------------
bool     is_unconditional_branch     (AsmNode *);
bool     is_conditional_branch       (AsmNode *);
bool     is_branch_or_call           (AsmNode *);
bool     modifies_register           (AsmNode *, const char *);
bool     is_control_flow_boundary    (AsmNode *);
bool     is_dead_store_scan_boundary (AsmNode *);
bool     is_register_read            (AsmNode *, const char *);
bool     is_live_out_register        (const char *);

// Control-flow-aware register liveness (liveness.c)
void     liveness_begin    (AsmNode *head);
void     liveness_end      (void);
bool     reg_dead_from     (AsmNode *start, const char *reg);
bool     reg_dead_at_label (const char *label, const char *reg);

// ---------------------------------------------------------------------------
// Assembly file parser & writer (tools.c)
// ---------------------------------------------------------------------------
AsmNode *parse_vircon32_asm (const char *);
void     write_vircon32_asm (const char *, AsmNode *);

// fopen for an output file: a missing folder in the path is created (all its parents too) and the open retried (tools.c)
FILE    *v32opt_fopen_out   (const char *, const char *);

#endif
