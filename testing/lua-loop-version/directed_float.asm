;; directed_float.asm: v32lua -w --no-build-scripts -o directed_float.asm directed.lua (v32lua 20261214-dev); this comment line added by hand
;; --- Global Variable RAM Map ---
%define  V32_CART_PAGE            0x20000000
%define  NAN_VALUE                0x7F800000
%define  BOXED_CATEGORY           0x80000000 ; RAM(1), ROM(0)
%define  BOXED_TYPE               0x00400000 ; TABLE/FUNCTION (0), STRING (1)
%define  BOXED_DATA               0xFFC00000 ; common bitmask to indicate boxed data
%define  BOXED_FUNCTION           0x7F800000 ; bitmask for boxed lua function (ROM)
%define  BOXED_ROMSTRING          0x7FC00000 ; bitmank for boxed lua string literal (ROM)
%define  BOXED_TABLE              0xFF800000 ; bitmask for boxed lua table (RAM)
%define  BOXED_RAMSTRING          0xFFC00000 ; starting at offset 4
%define  BOXED_NIL                0xFFC00000
%define  BOXED_FALSE              0xFFC00001
%define  BOXED_BOOLEAN            0xFFC00001
%define  BOXED_TRUE               0xFFC00002
%define  BOXED_TOMBSTONE          0xFFC00003 ; future feature
%define  BOXED_PAYLOAD            0x003FFFFF
%define  TABLE_ARRAYSIZE          0x0000FFFF
%define  BOXED_CLOSURE_FLAG       0x00200000
%define  CLOSURE_ADDR_MASK        0x001FFFFF
%define  HEAP_POINTER             0x00000000
%define  FTOA_SCRATCH_PTR_A       0x00000001
%define  FTOA_SCRATCH_PTR_B       0x00000002
%define  VIRCON32_BTN_PREV_STATE  0x00000007
%define  VIRCON32_SFX_CURSOR      0x00000033
%define  V32IO_GAMEPAD            0x00000034
%define  VIRCON32_MUSIC_CHANNEL_MASK 0x00000035
%define  VIRCON32_SFX_CHANNEL_MASK   0x00000036
%define  RET_COUNT                0x00000037
%define  MV_BUF                   0x00000038
%define  MV_MAX                   32
%define  META_CALL_DEPTH          0x00000058
%define  META_CALL_STACK          0x00000059
%define  META_CALL_STACK_SIZE     32
%define  STRLEN_CACHE            0x00000079
%define  VIRCON32_MEMCARD_BASE       0x30000000
%define  VIRCON32_MEMCARD_DATA_BASE  0x30000018
%define  VIRCON32_MEMCARD_CURSOR_ADDR 0x30000017
%define  VIRCON32_MEMCARD_END        0x3003FFFF
%define  var_PRINT_EX_ON          0x00000003
%define  var_PRINT_EX_SX          0x00000004
%define  var_PRINT_EX_SY          0x00000005
%define  var_PRINT_EX_ADV         0x00000006
%define  var_r_p01                0x0000007B
%define  var_r_p02                0x0000007C
%define  var_r_p03                0x0000007D
%define  var_r_p04                0x0000007E
%define  var_r_p05                0x0000007F
%define  var_r_p06                0x00000080
%define  var_r_p07                0x00000081
%define  var_r_p08                0x00000082
%define  var_r_p09                0x00000083
%define  var_g                    0x00000084
%define  var_h                    0x00000085
%define  func_p01                 0x00000086
%define  var_s                    0x00000087
%define  func_p02                 0x00000088
%define  func_p03                 0x00000089
%define  func_p04                 0x0000008A
%define  func_p05                 0x0000008B
%define  func_p06                 0x0000008C
%define  func_p07                 0x0000008D
%define  func_p08_swap            0x0000008E
%define  func_p08                 0x0000008F
%define  func_p09                 0x00000090
%define  func_main                0x00000091
%define  FREE_MASK                0x00000092
%define  FREE_BINS                0x00000093
%define  HEAP_START               0x000000A9

;; Highest used global RAM address: 0x000000A8
;; Dynamic heap will start at runtime address: 0x000000A9


    ;@hints 1 abi=caller-save lang=lua
;; --- Compiled Code Entry Vector ---
    MOV   SP, 0x003FFFFF
    MOV   BP, SP
    MOV   R0, __v32lua_code_end
    ISUB  R0, V32_CART_PAGE
    IGE   R0, 0x00200000 ; past bit 21: functions would read as closures
    JF    R0, __v32lua_layout_code_ok
    MOV   R1, __const_str_err_rom_code
    OR    R1, BOXED_ROMSTRING
    JMP   __panic_with_message
__v32lua_layout_code_ok:
    MOV   R0, __v32lua_rom_end
    ISUB  R0, V32_CART_PAGE
    IGT   R0, 0x00400000 ; the 22-bit payload reaches 4M words
    JF    R0, __v32lua_layout_ok
    MOV   R1, __const_str_err_rom_data
    OR    R1, BOXED_ROMSTRING
    JMP   __panic_with_message
__v32lua_layout_ok:
    CALL  __global_scope_initialization  ; Run top-level setups first
    CALL  __function_main ; Execute main execution cycle
    HLT   ; Safe-guard halt

;; --- Function Definitions ---
    JMP   __p01_skip
__function_p01:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 19 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0x00000000 ; 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 's'
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p01_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p01_num_1:
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 0x3F800000 ; 1
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1
__p01_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p01_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R3, [var_g] ; load 'g'
    MOV   R4, [BP - 5] ; load 'i'
    MOV   R0, R3 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p01_idx_slow_2
    MOV   R5, R4
    CFI   R5
    MOV   R0, R5
    CIF   R0
    IEQ   R0, R4
    JF    R0, __p01_idx_slow_2 ; not a whole number (or -0)
    MOV   R6, R3
    AND   R6, BOXED_PAYLOAD
    ISUB  R5, 1 ; zero-based index
    MOV   R0, [R6] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R5
    OR    R0, R5
    ILT   R0, 0
    JT    R0, __p01_idx_slow_2
    MOV   R0, [R6+2] ; array data
    IADD  R0, R5
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __p01_idx_done_2
    ;@cold
__p01_idx_slow_2:
    PUSH  R3
    PUSH  R4
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__p01_idx_done_2:
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p01_num_3
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p01_num_3:
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    FADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __p01_for_start_0 ; Loop back to condition
__p01_for_end_0:
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p01_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p01_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p01 escapes=none
    ;@fn __function_p01 returns=1
__p01_skip:
    JMP   __p02_skip
__function_p02:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 19 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0x00000000 ; 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 's'
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p02_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p02_num_1:
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 0x3F800000 ; 1
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1
__p02_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p02_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R3, [var_g] ; load 'g'
    MOV   R4, [BP - 5] ; load 'i'
    MOV   R0, R3 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p02_idx_slow_2
    MOV   R5, R4
    CFI   R5
    MOV   R0, R5
    CIF   R0
    IEQ   R0, R4
    JF    R0, __p02_idx_slow_2 ; not a whole number (or -0)
    MOV   R6, R3
    AND   R6, BOXED_PAYLOAD
    ISUB  R5, 1 ; zero-based index
    MOV   R0, [R6] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R5
    OR    R0, R5
    ILT   R0, 0
    JT    R0, __p02_idx_slow_2
    MOV   R0, [R6+2] ; array data
    IADD  R0, R5
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __p02_idx_done_2
    ;@cold
__p02_idx_slow_2:
    PUSH  R3
    PUSH  R4
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__p02_idx_done_2:
    PUSH  R2 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R4, [var_h] ; load 'h'
    MOV   R5, [BP - 5] ; load 'i'
    MOV   R0, R4 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p02_idx_slow_3
    MOV   R6, R5
    CFI   R6
    MOV   R0, R6
    CIF   R0
    IEQ   R0, R5
    JF    R0, __p02_idx_slow_3 ; not a whole number (or -0)
    MOV   R7, R4
    AND   R7, BOXED_PAYLOAD
    ISUB  R6, 1 ; zero-based index
    MOV   R0, [R7] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R6
    OR    R0, R6
    ILT   R0, 0
    JT    R0, __p02_idx_slow_3
    MOV   R0, [R7+2] ; array data
    IADD  R0, R6
    MOV   R0, [R0]
    MOV   R3, R0
    JMP   __p02_idx_done_3
    ;@cold
__p02_idx_slow_3:
    PUSH  R4
    PUSH  R5
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R3, R0
__p02_idx_done_3:
    POP   R2 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p02_num_4
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p02_num_4:
    MOV   R0, R3
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p02_num_5
    ;@cold {
    MOV   R0, R3
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R3, R0
    ;@cold }
__p02_num_5:
    FMUL  R2, R3
    POP   R1 ; reload spilled left operand
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    FADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __p02_for_start_0 ; Loop back to condition
__p02_for_end_0:
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p02_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p02_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p02 escapes=none
    ;@fn __function_p02 returns=1
__p02_skip:
    JMP   __p03_skip
__function_p03:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 19 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0x00000000 ; 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 's'
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p03_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p03_num_1:
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 0x40000000 ; 2
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 0x40000000 ; 2
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=2
__p03_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p03_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R3, [var_g] ; load 'g'
    MOV   R4, [BP - 5] ; load 'i'
    MOV   R0, R3 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p03_idx_slow_2
    MOV   R5, R4
    CFI   R5
    MOV   R0, R5
    CIF   R0
    IEQ   R0, R4
    JF    R0, __p03_idx_slow_2 ; not a whole number (or -0)
    MOV   R6, R3
    AND   R6, BOXED_PAYLOAD
    ISUB  R5, 1 ; zero-based index
    MOV   R0, [R6] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R5
    OR    R0, R5
    ILT   R0, 0
    JT    R0, __p03_idx_slow_2
    MOV   R0, [R6+2] ; array data
    IADD  R0, R5
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __p03_idx_done_2
    ;@cold
__p03_idx_slow_2:
    PUSH  R3
    PUSH  R4
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__p03_idx_done_2:
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p03_num_3
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p03_num_3:
    FADD  R1, R2
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R3, [var_h] ; load 'h'
    PUSH  R3 ; Arg1: Table Pointer
    MOV   R3, [BP - 5] ; load 'i'
    PUSH  R3 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R4, 0x3F800000 ; 1
    POP   R3 ; reload spilled left operand
    FSUB  R3, R4
    POP   R4 ; the table
    MOV   R0, R4 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p03_idx_slow_4
    MOV   R5, R3
    CFI   R5
    MOV   R0, R5
    CIF   R0
    IEQ   R0, R3
    JF    R0, __p03_idx_slow_4 ; not a whole number (or -0)
    MOV   R6, R4
    AND   R6, BOXED_PAYLOAD
    ISUB  R5, 1 ; zero-based index
    MOV   R0, [R6] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R5
    OR    R0, R5
    ILT   R0, 0
    JT    R0, __p03_idx_slow_4
    MOV   R0, [R6+2] ; array data
    IADD  R0, R5
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __p03_idx_done_4
    ;@cold
__p03_idx_slow_4:
    PUSH  R4
    PUSH  R3
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__p03_idx_done_4:
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p03_num_5
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p03_num_5:
    FSUB  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    FADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __p03_for_start_0 ; Loop back to condition
__p03_for_end_0:
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p03_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p03_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p03 escapes=none
    ;@fn __function_p03 returns=1
__p03_skip:
    JMP   __p04_skip
__function_p04:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 20 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0x00000000 ; 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 's'
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p04_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p04_num_1:
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 0x3F800000 ; 1
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1
__p04_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p04_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R2, [var_g] ; load 'g'
    MOV   R3, [BP - 5] ; load 'i'
    MOV   R0, R2 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p04_idx_slow_2
    MOV   R4, R3
    CFI   R4
    MOV   R0, R4
    CIF   R0
    IEQ   R0, R3
    JF    R0, __p04_idx_slow_2 ; not a whole number (or -0)
    MOV   R5, R2
    AND   R5, BOXED_PAYLOAD
    ISUB  R4, 1 ; zero-based index
    MOV   R0, [R5] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R4
    OR    R0, R4
    ILT   R0, 0
    JT    R0, __p04_idx_slow_2
    MOV   R0, [R5+2] ; array data
    IADD  R0, R4
    MOV   R0, [R0]
    MOV   R1, R0
    JMP   __p04_idx_done_2
    ;@cold
__p04_idx_slow_2:
    PUSH  R2
    PUSH  R3
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R1, R0
__p04_idx_done_2:
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 6], R1 ; init local 'v'
    MOV   R1, [BP - 6] ; load 'v'
    MOV   R0, R1
    AND   R0, 0xFFFFFFFE
    IEQ   R0, BOXED_NIL ; R0 = 1 if nil or false
    JT    R0, __p04_else_3
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R2, [BP - 6] ; load 'v'
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p04_num_4
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p04_num_4:
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
    JMP   __p04_end_if_3
__p04_else_3:
__p04_end_if_3:
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    FADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __p04_for_start_0 ; Loop back to condition
__p04_for_end_0:
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p04_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p04_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p04 escapes=none
    ;@fn __function_p04 returns=1
__p04_skip:
    JMP   __p05_skip
__function_p05:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 20 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0x00000000 ; 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 's'
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p05_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p05_num_1:
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 0x00000000 ; 0
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1
__p05_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p05_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R2, [var_g] ; load 'g'
    MOV   R3, [BP - 5] ; load 'i'
    MOV   R0, R2 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p05_idx_slow_2
    MOV   R4, R3
    CFI   R4
    MOV   R0, R4
    CIF   R0
    IEQ   R0, R3
    JF    R0, __p05_idx_slow_2 ; not a whole number (or -0)
    MOV   R5, R2
    AND   R5, BOXED_PAYLOAD
    ISUB  R4, 1 ; zero-based index
    MOV   R0, [R5] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R4
    OR    R0, R4
    ILT   R0, 0
    JT    R0, __p05_idx_slow_2
    MOV   R0, [R5+2] ; array data
    IADD  R0, R4
    MOV   R0, [R0]
    MOV   R1, R0
    JMP   __p05_idx_done_2
    ;@cold
__p05_idx_slow_2:
    PUSH  R2
    PUSH  R3
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R1, R0
__p05_idx_done_2:
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 6], R1 ; init local 'v'
    MOV   R1, [BP - 6] ; load 'v'
    MOV   R0, R1
    AND   R0, 0xFFFFFFFE
    IEQ   R0, BOXED_NIL ; R0 = 1 if nil or false
    JT    R0, __p05_else_3
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R2, [BP - 6] ; load 'v'
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p05_num_4
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p05_num_4:
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
    JMP   __p05_end_if_3
__p05_else_3:
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R2, 0x447A0000 ; 1000
    POP   R1 ; reload spilled left operand
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
__p05_end_if_3:
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    FADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __p05_for_start_0 ; Loop back to condition
__p05_for_end_0:
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p05_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p05_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p05 escapes=none
    ;@fn __function_p05 returns=1
__p05_skip:
    JMP   __p06_skip
__function_p06:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 19 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0x00000000 ; 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 's'
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p06_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p06_num_1:
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 0x3F800000 ; 1
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1
__p06_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p06_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R3, [var_g] ; load 'g'
    MOV   R4, [BP - 5] ; load 'i'
    MOV   R0, R3 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p06_idx_slow_2
    MOV   R5, R4
    CFI   R5
    MOV   R0, R5
    CIF   R0
    IEQ   R0, R4
    JF    R0, __p06_idx_slow_2 ; not a whole number (or -0)
    MOV   R6, R3
    AND   R6, BOXED_PAYLOAD
    ISUB  R5, 1 ; zero-based index
    MOV   R0, [R6] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R5
    OR    R0, R5
    ILT   R0, 0
    JT    R0, __p06_idx_slow_2
    MOV   R0, [R6+2] ; array data
    IADD  R0, R5
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __p06_idx_done_2
    ;@cold
__p06_idx_slow_2:
    PUSH  R3
    PUSH  R4
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__p06_idx_done_2:
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p06_num_3
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p06_num_3:
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
    MOV   R1, [BP - 5] ; load 'i'
    MOV   R0, 0x40400000 ; 3
    FEQ   R1, R0 ; a boxed value is a NaN: never equal
    JF    R1, __p06_else_4
    MOV   R1, [var_h] ; load 'h'
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_g], R1 ; store 'g'
    JMP   __p06_end_if_4
__p06_else_4:
__p06_end_if_4:
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    FADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __p06_for_start_0 ; Loop back to condition
__p06_for_end_0:
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p06_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p06_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p06 escapes=none
    ;@fn __function_p06 returns=1
__p06_skip:
    JMP   __p07_skip
__function_p07:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 18 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p07_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p07_num_1:
    MOV   [BP - 1], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 2], R1 ; Save loop step to stack
    MOV   R1, 0x3F800000 ; 1
    MOV   [BP - 3], R1 ; Save loop control counter to stack
    MOV   [BP - 4], R1 ; init local 'i'
    ;@loop kind=for counter=-3 limit=-1 step=-2 var=-4 stepval=1
__p07_for_start_0:
    MOV   R1, [BP - 3]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 1]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p07_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 4], R3 ; init local 'i'
    MOV   R5, [var_g] ; load 'g'
    MOV   R6, [BP - 4] ; load 'i'
    MOV   R0, R5 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p07_idx_slow_2
    MOV   R7, R6
    CFI   R7
    MOV   R0, R7
    CIF   R0
    IEQ   R0, R6
    JF    R0, __p07_idx_slow_2 ; not a whole number (or -0)
    MOV   R8, R5
    AND   R8, BOXED_PAYLOAD
    ISUB  R7, 1 ; zero-based index
    MOV   R0, [R8] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R7
    OR    R0, R7
    ILT   R0, 0
    JT    R0, __p07_idx_slow_2
    MOV   R0, [R8+2] ; array data
    IADD  R0, R7
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __p07_idx_done_2
    ;@cold
__p07_idx_slow_2:
    PUSH  R5
    PUSH  R6
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__p07_idx_done_2:
    PUSH  R2 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R5, 0x3F800000 ; 1
    POP   R2 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p07_num_3
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p07_num_3:
    FADD  R2, R5
    PUSH  R2 ; spill value (protect across possible nested CALLs in table/key exprs)
    MOV   R3, [var_g] ; load 'g'
    PUSH  R3 ; spill table pointer (protect across possible nested CALLs in key expr)
    MOV   R4, [BP - 4] ; load 'i'
    POP   R3 ; reload spilled table pointer
    POP   R2 ; reload spilled value
    PUSH  R3 ; table pointer
    PUSH  R4 ; key
    PUSH  R2 ; value
    CALL  __builtin_table_set ; store key-value pair in table
    IADD  SP, 3 ; clean up stack arguments
    MOV   R1, [BP - 3]
    MOV   R2, [BP - 2]
    FADD  R1, R2 ; control += step
    MOV   [BP - 3], R1 ; Save incremented control counter
    JMP   __p07_for_start_0 ; Loop back to condition
__p07_for_end_0:
    MOV   R2, [var_g] ; load 'g'
    MOV   R3, [BP + 2] ; load 'n'
    MOV   R0, R2 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p07_idx_slow_4
    MOV   R0, R3
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE
    JT    R0, __p07_idx_slow_4 ; not a number
    MOV   R4, R3
    CFI   R4
    MOV   R0, R4
    CIF   R0
    IEQ   R0, R3
    JF    R0, __p07_idx_slow_4 ; not a whole number (or -0)
    MOV   R5, R2
    AND   R5, BOXED_PAYLOAD
    ISUB  R4, 1 ; zero-based index
    MOV   R0, [R5] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R4
    OR    R0, R4
    ILT   R0, 0
    JT    R0, __p07_idx_slow_4
    MOV   R0, [R5+2] ; array data
    IADD  R0, R4
    MOV   R0, [R0]
    MOV   R1, R0
    JMP   __p07_idx_done_4
    ;@cold
__p07_idx_slow_4:
    PUSH  R2
    PUSH  R3
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R1, R0
__p07_idx_done_4:
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p07_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p07_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p07 escapes=none
    ;@fn __function_p07 returns=1
__p07_skip:
    JMP   __p08_swap_skip
__function_p08_swap:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 14 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, [var_h] ; load 'h'
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    MOV   R1, [var_g] ; load 'g'
    PUSH  R1 ; Pass 1: hold evaluated RHS value #1 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #1
    MOV   [var_h], R1 ; store 'h'
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_g], R1 ; store 'g'
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p08_swap_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p08_swap escapes=none
    ;@fn __function_p08_swap returns=0
__p08_swap_skip:
    JMP   __p08_skip
__function_p08:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 19 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0x00000000 ; 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 's'
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p08_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p08_num_1:
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 0x3F800000 ; 1
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1
__p08_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p08_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R3, [var_g] ; load 'g'
    MOV   R4, [BP - 5] ; load 'i'
    MOV   R0, R3 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p08_idx_slow_2
    MOV   R5, R4
    CFI   R5
    MOV   R0, R5
    CIF   R0
    IEQ   R0, R4
    JF    R0, __p08_idx_slow_2 ; not a whole number (or -0)
    MOV   R6, R3
    AND   R6, BOXED_PAYLOAD
    ISUB  R5, 1 ; zero-based index
    MOV   R0, [R6] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R5
    OR    R0, R5
    ILT   R0, 0
    JT    R0, __p08_idx_slow_2
    MOV   R0, [R6+2] ; array data
    IADD  R0, R5
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __p08_idx_done_2
    ;@cold
__p08_idx_slow_2:
    PUSH  R3
    PUSH  R4
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__p08_idx_done_2:
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p08_num_3
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p08_num_3:
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
    MOV   R1, [BP - 5] ; load 'i'
    MOV   R0, 0x40000000 ; 2
    FEQ   R1, R0 ; a boxed value is a NaN: never equal
    JF    R1, __p08_else_4
    CALL  __function_p08_swap ; direct call (known function)
    MOV   R1, R0 ; Store return value
    JMP   __p08_end_if_4
__p08_else_4:
__p08_end_if_4:
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    FADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __p08_for_start_0 ; Loop back to condition
__p08_for_end_0:
    CALL  __function_p08_swap ; direct call (known function)
    MOV   R1, R0 ; Store return value
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p08_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p08_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p08 escapes=none
    ;@fn __function_p08 returns=1
__p08_skip:
    JMP   __p09_skip
__function_p09:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 20 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0x00000000 ; 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 's'
    MOV   R1, [BP + 2] ; load 'n'
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p09_num_1
    ;@cold {
    MOV   R0, R1
    CALL  __for_number_limit
    MOV   R1, R0
    ;@cold }
__p09_num_1:
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 0x3F800000 ; 1
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1
__p09_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __p09_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R1, [BP - 5] ; load 'i'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R2, 0x3F800000 ; 1
    POP   R1 ; reload spilled left operand
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 6], R1 ; init local 'j'
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R3, [var_g] ; load 'g'
    MOV   R4, [BP - 6] ; load 'j'
    MOV   R0, R3 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __p09_idx_slow_2
    MOV   R5, R4
    CFI   R5
    MOV   R0, R5
    CIF   R0
    IEQ   R0, R4
    JF    R0, __p09_idx_slow_2 ; not a whole number (or -0)
    MOV   R6, R3
    AND   R6, BOXED_PAYLOAD
    ISUB  R5, 1 ; zero-based index
    MOV   R0, [R6] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ISUB  R0, 1
    ISUB  R0, R5
    OR    R0, R5
    ILT   R0, 0
    JT    R0, __p09_idx_slow_2
    MOV   R0, [R6+2] ; array data
    IADD  R0, R5
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __p09_idx_done_2
    ;@cold
__p09_idx_slow_2:
    PUSH  R3
    PUSH  R4
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__p09_idx_done_2:
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __p09_num_3
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__p09_num_3:
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 's'
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    FADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __p09_for_start_0 ; Loop back to condition
__p09_for_end_0:
    MOV   R1, [BP - 1] ; load 's'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __p09_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__p09_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_p09 escapes=none
    ;@fn __function_p09 returns=1
__p09_skip:
    JMP   __main_skip
__function_main:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 18 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x41A00000 ; 20
    PUSH  R2
    CALL  __function_p01 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p01], R1 ; store 'r_p01'
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x41200000 ; 10
    PUSH  R2
    CALL  __function_p02 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p02], R1 ; store 'r_p02'
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x41800000 ; 16
    PUSH  R2
    CALL  __function_p03 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p03], R1 ; store 'r_p03'
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x41C80000 ; 25
    PUSH  R2
    CALL  __function_p04 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p04], R1 ; store 'r_p04'
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x40C00000 ; 6
    PUSH  R2
    CALL  __function_p05 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p05], R1 ; store 'r_p05'
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x41000000 ; 8
    PUSH  R2
    CALL  __function_p06 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p06], R1 ; store 'r_p06'
    CALL  __builtin_table_new
    MOV   R1, R0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_g], R1 ; store 'g'
    MOV   R1, 0x41A00000 ; 20
    MOV   [BP - 1], R1 ; Save loop limit to stack
    MOV   R1, 1.000000 ; Default step = 1.0
    MOV   [BP - 2], R1 ; Save loop step to stack
    MOV   R1, 0x3F800000 ; 1
    MOV   [BP - 3], R1 ; Save loop control counter to stack
    MOV   [BP - 4], R1 ; init local 'i'
    ;@loop kind=for counter=-3 limit=-1 step=-2 var=-4 stepval=1 from=1 to=20
__main_for_start_0:
    MOV   R1, [BP - 3]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 1]
    FGT   R1, R2 ; Check if control > limit (exit condition)
    JT    R1, __main_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 4], R3 ; init local 'i'
    MOV   R2, [BP - 4] ; load 'i'
    PUSH  R2 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R5, 0x40400000 ; 3
    POP   R2 ; reload spilled left operand
    FMUL  R2, R5
    PUSH  R2 ; spill value (protect across possible nested CALLs in table/key exprs)
    MOV   R3, [var_g] ; load 'g'
    PUSH  R3 ; spill table pointer (protect across possible nested CALLs in key expr)
    MOV   R4, [BP - 4] ; load 'i'
    POP   R3 ; reload spilled table pointer
    POP   R2 ; reload spilled value
    PUSH  R3 ; table pointer
    PUSH  R4 ; key
    PUSH  R2 ; value
    CALL  __builtin_table_set ; store key-value pair in table
    IADD  SP, 3 ; clean up stack arguments
    MOV   R1, [BP - 3]
    MOV   R2, [BP - 2]
    FADD  R1, R2 ; control += step
    MOV   [BP - 3], R1 ; Save incremented control counter
    JMP   __main_for_start_0 ; Loop back to condition
__main_for_end_0:
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x41400000 ; 12
    PUSH  R2
    CALL  __function_p07 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R3, [var_g] ; load 'g'
    MOV   R4, 0x3F800000 ; 1
    MOV   R0, R3 ; inline t[i]
    AND   R0, BOXED_DATA
    IEQ   R0, BOXED_TABLE
    JF    R0, __main_idx_slow_1
    MOV   R6, R3
    AND   R6, BOXED_PAYLOAD
    MOV   R0, [R6] ; flags: array capacity in the low 16 bits
    AND   R0, TABLE_ARRAYSIZE
    ILT   R0, 1 ; capacity < i ?
    JT    R0, __main_idx_slow_1
    MOV   R0, [R6+2] ; array data
    MOV   R0, [R0]
    MOV   R2, R0
    JMP   __main_idx_done_1
    ;@cold
__main_idx_slow_1:
    PUSH  R3
    PUSH  R4
    CALL  __builtin_table_get
    IADD  SP, 2
    MOV   R2, R0
__main_idx_done_1:
    POP   R1 ; reload spilled left operand
    MOV   R0, R1
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __main_num_2
    ;@cold {
    MOV   R0, R1
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R1, R0
    ;@cold }
__main_num_2:
    MOV   R0, R2
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __main_num_3
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__main_num_3:
    FADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p07], R1 ; store 'r_p07'
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x40C00000 ; 6
    PUSH  R2
    CALL  __function_p08 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p08], R1 ; store 'r_p08'
    ; --- Pushing explicit arguments Right-to-Left ---
    MOV   R2, 0x41700000 ; 15
    PUSH  R2
    CALL  __function_p09 ; direct call (known function)
    IADD  SP, 1 ; Clean up call arguments
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p09], R1 ; store 'r_p09'
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__main_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_main escapes=none
    ;@fn __function_main returns=0
__main_skip:

; --- Global Variable & Runtime Initialization ---
__global_scope_initialization:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 18 ; Reserve stack for top-level locals + spills
    MOV   R0, HEAP_START ; heap start (see variable map)
    MOV   [HEAP_POINTER], R0
    CALL  __globals_to_nil
    MOV   R0, 0
    MOV   [FTOA_SCRATCH_PTR_A], R0 ; must start at 0 -- see generate_global_setup() comment
    MOV   [FTOA_SCRATCH_PTR_B], R0 ; must start at 0 -- see generate_global_setup() comment
    MOV   R0, 0
    MOV   [FREE_MASK], R0 ; no freed blocks yet (memory.s __mfree)
    MOV   R1, VIRCON32_BTN_PREV_STATE ; zero-init btnp() prev-state     table
    MOV   R2, 44
    MOV   R3, 0
__vircon32_btn_prev_state_zero_loop:
    JF    R2, __vircon32_btn_prev_state_zero_done
    MOV   [R1], R3
    IADD  R1, 1
    ISUB  R2, 1
    JMP   __vircon32_btn_prev_state_zero_loop
__vircon32_btn_prev_state_zero_done:
    OUT   INP_SelectedGamepad, 0 ; gamepad 0 selected, and known to be
    MOV   R1, 0
    MOV   [V32IO_GAMEPAD], R1 ; (the port can't be read back: v32io.s)
    MOV   R1, 1 ; sfx.play() round-robin starts at channel 1
    MOV   [VIRCON32_SFX_CURSOR], R1
    MOV   R1, 0 ; no channels claimed by either namespace yet
    MOV   [VIRCON32_MUSIC_CHANNEL_MASK], R1
    MOV   [VIRCON32_SFX_CHANNEL_MASK], R1
    MOV   [META_CALL_DEPTH], R1 ; no __call trampolines pending
    MOV   [STRLEN_CACHE], R1 ; no long string measured yet
    MOV   R0, BOXED_NIL
    MOV   [var_PRINT_EX_ON], R0 ; nil-init global 'PRINT_EX_ON'
    MOV   [var_PRINT_EX_SX], R0 ; nil-init global 'PRINT_EX_SX'
    MOV   [var_PRINT_EX_SY], R0 ; nil-init global 'PRINT_EX_SY'
    MOV   [var_PRINT_EX_ADV], R0 ; nil-init global 'PRINT_EX_ADV'
    MOV   [var_r_p01], R0 ; nil-init global 'r_p01'
    MOV   [var_r_p02], R0 ; nil-init global 'r_p02'
    MOV   [var_r_p03], R0 ; nil-init global 'r_p03'
    MOV   [var_r_p04], R0 ; nil-init global 'r_p04'
    MOV   [var_r_p05], R0 ; nil-init global 'r_p05'
    MOV   [var_r_p06], R0 ; nil-init global 'r_p06'
    MOV   [var_r_p07], R0 ; nil-init global 'r_p07'
    MOV   [var_r_p08], R0 ; nil-init global 'r_p08'
    MOV   [var_r_p09], R0 ; nil-init global 'r_p09'
    MOV   [var_g], R0 ; nil-init global 'g'
    MOV   [var_h], R0 ; nil-init global 'h'
    MOV   [var_s], R0 ; nil-init global 's'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p01], R2 ; store 'r_p01'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p02], R2 ; store 'r_p02'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p03], R2 ; store 'r_p03'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p04], R2 ; store 'r_p04'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p05], R2 ; store 'r_p05'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p06], R2 ; store 'r_p06'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p07], R2 ; store 'r_p07'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p08], R2 ; store 'r_p08'
    MOV   R2, 0x00000000 ; 0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_r_p09], R2 ; store 'r_p09'
    CALL  __builtin_table_new
    MOV   R2, R0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_g], R2 ; store 'g'
    CALL  __builtin_table_new
    MOV   R2, R0
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_h], R2 ; store 'h'
    MOV   R2, 0x41A00000 ; 20
    MOV   [BP - 1], R2 ; Save loop limit to stack
    MOV   R2, 1.000000 ; Default step = 1.0
    MOV   [BP - 2], R2 ; Save loop step to stack
    MOV   R2, 0x3F800000 ; 1
    MOV   [BP - 3], R2 ; Save loop control counter to stack
    MOV   [BP - 4], R2 ; init local 'i'
    ;@loop kind=for counter=-3 limit=-1 step=-2 var=-4 stepval=1 from=1 to=20
__global_for_start_0:
    MOV   R2, [BP - 3]
    MOV   R4, R2 ; preserve control value -- FGT/FLT below is destructive
    MOV   R3, [BP - 1]
    FGT   R2, R3 ; Check if control > limit (exit condition)
    JT    R2, __global_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 4], R4 ; init local 'i'
    MOV   R3, [BP - 4] ; load 'i'
    PUSH  R3 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R6, 0x40400000 ; 3
    POP   R3 ; reload spilled left operand
    MOV   R0, R3
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __global_num_1
    ;@cold {
    MOV   R0, R3
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R3, R0
    ;@cold }
__global_num_1:
    FMUL  R3, R6
    PUSH  R3 ; spill value (protect across possible nested CALLs in table/key exprs)
    MOV   R4, [var_g] ; load 'g'
    PUSH  R4 ; spill table pointer (protect across possible nested CALLs in key expr)
    MOV   R5, [BP - 4] ; load 'i'
    POP   R4 ; reload spilled table pointer
    POP   R3 ; reload spilled value
    PUSH  R4 ; table pointer
    PUSH  R5 ; key
    PUSH  R3 ; value
    CALL  __builtin_table_set ; store key-value pair in table
    IADD  SP, 3 ; clean up stack arguments
    MOV   R3, [BP - 4] ; load 'i'
    PUSH  R3 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R6, 0x42C80000 ; 100
    POP   R3 ; reload spilled left operand
    MOV   R0, R3
    AND   R0, NAN_VALUE
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __global_num_2
    ;@cold {
    MOV   R0, R3
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R3, R0
    ;@cold }
__global_num_2:
    FADD  R3, R6
    PUSH  R3 ; spill value (protect across possible nested CALLs in table/key exprs)
    MOV   R4, [var_h] ; load 'h'
    PUSH  R4 ; spill table pointer (protect across possible nested CALLs in key expr)
    MOV   R5, [BP - 4] ; load 'i'
    POP   R4 ; reload spilled table pointer
    POP   R3 ; reload spilled value
    PUSH  R4 ; table pointer
    PUSH  R5 ; key
    PUSH  R3 ; value
    CALL  __builtin_table_set ; store key-value pair in table
    IADD  SP, 3 ; clean up stack arguments
    MOV   R2, [BP - 3]
    MOV   R3, [BP - 2]
    FADD  R2, R3 ; control += step
    MOV   [BP - 3], R2 ; Save incremented control counter
    JMP   __global_for_start_0 ; Loop back to condition
__global_for_end_0:
    ;; Load and box address of the mangled function
    MOV   R2, __function_p01
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p01], R2 ; store 'p01'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p02
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p02], R2 ; store 'p02'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p03
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p03], R2 ; store 'p03'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p04
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p04], R2 ; store 'p04'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p05
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p05], R2 ; store 'p05'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p06
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p06], R2 ; store 'p06'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p07
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p07], R2 ; store 'p07'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p08_swap
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p08_swap], R2 ; store 'p08_swap'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p08
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p08], R2 ; store 'p08'
    ;; Load and box address of the mangled function
    MOV   R2, __function_p09
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_p09], R2 ; store 'p09'
    ;; Load and box address of the mangled function
    MOV   R2, __function_main
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_main], R2 ; store 'main'
    MOV   SP, BP
    POP   BP
    RET  
;; runtime trimmed to what this program reaches: 362 of 841 routines/labels, 2867 of 6972 lines (--no-runtime-trim keeps it all)

;; ===========================================================================
;; v32lua Runtime Library Routines
;; ===========================================================================
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; Vircon32 NaN-Boxed Routines for Lua Runtime Environment (runtime.s)
;;
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

;; ===========================================================================
;; SECTION: DEFINES
;; ===========================================================================
;;  V32_CART_PAGE   0x20000000 (0x10000000 when built with -b)
;;  NAN_VALUE       0x7F800000
;;  BOXED_CATEGORY  0x80000000 // sign bit used for RAM (1) vs ROM (0)
;;  BOXED_TYPE      0x00400000 // TABLE/FUNCTION (0) vs STRING (1)
;;  BOXED_DATA      0xFFC00000 // common bitmask to indicate boxed data
;;  BOXED_FUNCTION  0x7F800000 // bitmask for boxed lua function (ROM)
;;  BOXED_ROMSTRING 0x7FC00000 // bitmank for boxed lua string literal (ROM)
;;  BOXED_TABLE     0xFF800000 // bitmask for boxed lua table (RAM)
;;  BOXED_RAMSTRING 0xFFC00000 // starts at offset 4 (includes nil/false/true)
;;  BOXED_NIL       0xFFC00000
;;  BOXED_FALSE     0xFFC00001
;;  BOXED_BOOLEAN   0xFFC00001 // mathing our way to true/false
;;  BOXED_TRUE      0xFFC00002
;;  BOXED_TOMBSTONE 0xFFC00003 // future feature
;;  BOXED_PAYLOAD   0x003FFFFF
;;  TABLE_ARRAYSIZE 0x0000FFFF

;; ===========================================================================
;; SECTION: MEMORY MANAGEMENT & ERROR HANDLING
;; ===========================================================================

;; ---------------------------------------------------------------------------
;; __malloc_owned: __malloc for a block that belongs to something that may be
;; older than the allocation itself -- the new array or hash part of an
;; existing table, or a long-lived runtime buffer kept in a fixed pointer.
;; Incoming Stack: [BP+2] = Number of words requested (as __malloc)
;; In: R0 = RAW address of the owner (a table header), 0 = a long-lived
;;     runtime buffer. Returns and clobbers exactly like __malloc.
;; Without --gc arena it IS __malloc (the label falls through). With it, a
;; block whose owner is older than the innermost open arena is pinned: the
;; arena's release keeps the heap up to the end of it (arena.s), so the
;; owner never ends up pointing at freed memory.
;; ---------------------------------------------------------------------------
    ;@fn __malloc_owned clobbers=R0-R3,R6 nonzero
__malloc_owned:

;; ---------------------------------------------------------------------------
;; Memory Allocator: Carves out raw word blocks from HEAP_POINTER
;; Incoming Stack: [BP+2] = Number of words requested
;; Returns: R0 = Raw pointer to allocated memory. Never returns on
;;          Out-Of-Memory: it goes straight to __oom_handler (the red panic
;;          screen). It used to return 0 and leave the check to the caller,
;;          and about half the callers never made it -- they then wrote
;;          their block over RAM word 0 (HEAP_POINTER) and onwards. The
;;          callers' old `IEQ Rn, 0 / JT Rn, __oom_handler` checks are now
;;          dead but harmless.
;; With --gc marksweep (marksweep.s) the version under ;#if GC_MARKSWEEP
;; runs instead: every block carries a 2-word header just below the address
;; it returns ([P-2] = P XOR GC_MAGIC, [P-1] = size | GC_SIG | flags), and a
;; heap top that would reach the stack runs a collection first.
;; ---------------------------------------------------------------------------
    ;@fn __malloc clobbers=R0-R3,R6 nonzero
__malloc:
    PUSH  BP
    MOV   BP, SP
    MOV   R1, [FREE_MASK]
    JT    R1, __malloc_reuse  ; a freed block may fit (see __mfree below)

__malloc_bump:
    MOV   R1, [BP+2]          ; R1 = Requested size in words
    MOV   R0, [HEAP_POINTER]  ; R0 = Address of new allocation block
         
    ;; Calculate potential new heap top
    MOV   R2, R0
    IADD  R2, R1              ; R2 = Potential new HEAP_POINTER
         
    ;; Stack Collision Check: SP grows down, Heap grows up!
    ;; We maintain a 1024-word safety buffer between Heap and Stack.
    MOV   R3, SP
    ISUB  R3, 1024            ; R3 = Lowest safe memory address for stack
    MOV   R6, R2
    IGE   R6, R3              ; Will the new heap top collide with the stack?
    JT    R6, __malloc_oom    ; If Heap >= SafeBoundary, allocation fails!
         
    ;; Success: Commit new heap top and return base address in R0
    MOV   [HEAP_POINTER], R2
    JMP   __malloc_done
         
__malloc_oom:
    JMP   __oom_handler       ; fatal: halts, never returns

__malloc_done:
    MOV   SP, BP
    POP   BP
    RET  

;; --- Reuse a freed block -------------------------------------------------
;; R1 = FREE_MASK (non-zero). Registers: R0-R3 and R6 only (the __malloc
;; contract). Size classes ("bins"): bin k holds free blocks of 2^k to
;; 2^(k+1)-1 words; FREE_MASK bit k is set while bin k is not empty.
;; floor(log2 n) is three instructions: CIF makes n a float, whose
;; exponent field is it (n < 2^22, so exact).
;;   1. first fit among the first 4 blocks of n's own bin (they may be
;;      smaller than n -- the table blocks freed in practice are 8, 16, ...
;;      array words and 18, 34, ... hash words, so this is where an equal
;;      size is found);
;;   2. otherwise the head of the smallest non-empty bin above it: every
;;      block there is >= 2^(k+1) > n;
;;   3. otherwise a fresh block from the heap top (__malloc_bump).
;; A taken block is split: a remainder of 2 words or more goes back into
;; its own bin. The block's old contents are left as they are -- every
;; allocation site initialises what it allocates.
__malloc_reuse:
    MOV   R0, [BP+2]          ; R0 = n
    MOV   R2, R0
    ILT   R2, 2
    JF    R2, __malloc_reuse_n
    MOV   R0, 2               ; a 1-word request takes a 2-word block
__malloc_reuse_n:
    MOV   R3, R0
    CIF   R3
    SHL   R3, -23
    ISUB  R3, 127             ; R3 = k = floor(log2 n)
    IADD  R3, FREE_BINS       ; R3 = the link to follow: &bin[k]
    MOV   R6, 4               ; blocks to look at in bin k
__malloc_fit_loop:
    MOV   R1, [R3]            ; R1 = candidate block
    JF    R1, __malloc_fit_none
    MOV   R2, [R1+1]          ; its size
    IGE   R2, R0
    JT    R2, __malloc_fit_take
    MOV   R3, R1              ; the next link is this block's word 0
    ISUB  R6, 1
    JT    R6, __malloc_fit_loop
    JMP   __malloc_fit_none
__malloc_fit_take:
    MOV   R2, [R1]
    MOV   [R3], R2            ; unlink it
    MOV   R2, R0
    CIF   R2
    SHL   R2, -23
    ISUB  R2, 127             ; R2 = the bin it came from
    JMP   __malloc_took

__malloc_fit_none:
    MOV   R2, R0
    CIF   R2
    SHL   R2, -23
    ISUB  R2, 127             ; k
    MOV   R3, 2
    SHL   R3, R2
    ISUB  R3, 1               ; bits 0..k
    NOT   R3                  ; bits above k
    MOV   R1, [FREE_MASK]
    AND   R1, R3
    JF    R1, __malloc_bump   ; nothing big enough: fresh memory
    MOV   R3, R1
    ISGN  R3
    AND   R1, R3              ; lowest set bit: the smallest bin that fits
    CIF   R1
    SHL   R1, -23
    ISUB  R1, 127
    MOV   R2, R1              ; R2 = j
    MOV   R3, R2
    IADD  R3, FREE_BINS
    MOV   R1, [R3]            ; its first block
    MOV   R6, [R1]
    MOV   [R3], R6            ; unlink it

;; R1 = the block, R0 = n, R2 = the bin it was in
__malloc_took:
    MOV   R3, R2
    IADD  R3, FREE_BINS
    MOV   R3, [R3]
    JT    R3, __malloc_split  ; the bin still has blocks
    MOV   R3, 1
    SHL   R3, R2
    NOT   R3
    MOV   R6, [FREE_MASK]
    AND   R6, R3
    MOV   [FREE_MASK], R6     ; bin now empty
__malloc_split:
    MOV   R2, [R1+1]
    ISUB  R2, R0              ; R2 = what is left over
    MOV   R3, R2
    ILT   R3, 2
    JT    R3, __malloc_reuse_done
    MOV   R3, R1
    IADD  R3, R0              ; R3 = the remainder block
    MOV   [R3+1], R2
    CIF   R2
    SHL   R2, -23
    ISUB  R2, 127             ; its bin
    MOV   R6, R2
    IADD  R6, FREE_BINS
    MOV   R0, [R6]
    MOV   [R3], R0
    MOV   [R6], R3            ; pushed on its bin
    MOV   R0, 1
    SHL   R0, R2
    MOV   R6, [FREE_MASK]
    OR    R6, R0
    MOV   [FREE_MASK], R6
__malloc_reuse_done:
    MOV   R0, R1
    JMP   __malloc_done

;; ---------------------------------------------------------------------------
;; __mfree: give a block back for __malloc to reuse.
;; Incoming Stack: [BP+3] = RAW block address, [BP+2] = its size in words
;; (exactly what was allocated, or the tail of it). Preserves every register.
;; The free-list layout -- FREE_MASK bit k while bin k is not empty, 22 bins
;; at FREE_BINS (bin k: 2^k .. 2^(k+1)-1 words), block header [next, size]
;; -- is also read by v32sim's --heap report: tell v32sim if it changes.
;; Used where the runtime KNOWS a block is garbage: the array or hash part a
;; table has just outgrown (table.s), the unused tail of a number's text
;; (string.s). Blocks under 2 words are dropped (a free block keeps its
;; next pointer and its size in its first two words).
;; With --gc arena, a block inside an open arena is not kept (the release
;; frees it anyway, and a list entry above the heap top after the release
;; would be handed out twice), and __malloc does not reuse blocks while an
;; arena is open (an object made there must lie above the mark, or the
;; release would not free it and --gc-check would take it for an old one).
;; With --gc marksweep the size argument is not needed: the block's header
;; has it (marksweep.s __gc_free_run makes it a free block).
;; ---------------------------------------------------------------------------
    ;@fn __mfree clobbers=none
__mfree:
    PUSH  BP
    MOV   BP, SP
    PUSH  R0
    PUSH  R1
    PUSH  R2
    PUSH  R3
    MOV   R1, [BP+2]          ; size
    MOV   R0, R1
    ILT   R0, 2
    JT    R0, __mfree_done
    MOV   R0, [BP+3]          ; block
    MOV   [R0+1], R1
    CIF   R1
    SHL   R1, -23
    ISUB  R1, 127             ; its bin
    MOV   R2, R1
    IADD  R2, FREE_BINS
    MOV   R3, [R2]
    MOV   [R0], R3
    MOV   [R2], R0            ; pushed on its bin
    MOV   R2, 1
    SHL   R2, R1
    MOV   R3, [FREE_MASK]
    OR    R3, R2
    MOV   [FREE_MASK], R3
__mfree_done:
    POP   R3
    POP   R2
    POP   R1
    POP   R0
    MOV   SP, BP
    POP   BP
    RET  

;; ---------------------------------------------------------------------------
;; Out-Of-Memory Handler: Safely halts execution when memory is exhausted
;; ---------------------------------------------------------------------------
__oom_handler:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 1

    MOV   R0, [HEAP_POINTER]
    CIF   R0                        ; word address -> float (Lua number)
    MOV   [BP-1], R0

    MOV   R0, 0xFF000080
    OUT   GPU_ClearColor, R0
    OUT   GPU_Command, GPUCommand_ClearScreen

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 0
    PUSH  R0
    MOV   R0, __const_str_panic_banner
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __print_string

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 20
    PUSH  R0
    MOV   R0, __const_str_err_oom
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __print_string

    ;; Heap-words-used diagnostic. Deliberately NOT routed through
    ;; print()/tostring() -- see __panic_print_uint's header comment.
    MOV   R0, 20
    PUSH  R0                       ; X
    MOV   R0, 40
    PUSH  R0                       ; Y
    MOV   R0, [HEAP_POINTER]
    PUSH  R0                       ; value
    CALL  __panic_print_uint

    JMP   __panic_halt

;; ---------------------------------------------------------------------------
;; __panic_with_message: the red panic screen with one ROM message, then halt.
;; In: R1 = boxed ROM string. Never returns. Allocation-free (safe to use
;; before __global_scope_initialization and with a full heap).
;; Used by the cartridge-layout check in the entry vector (generator.c) and
;; by the arena allocator.
;; ---------------------------------------------------------------------------
__panic_with_message:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 1
    MOV   [BP-1], R1

    MOV   R0, 0xFF000080
    OUT   GPU_ClearColor, R0
    OUT   GPU_Command, GPUCommand_ClearScreen

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 0
    PUSH  R0
    MOV   R0, __const_str_panic_banner
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __print_string

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 20
    PUSH  R0
    MOV   R0, [BP-1]
    PUSH  R0
    CALL  __print_string

    JMP   __panic_halt

;; ===========================================================================
;; SECTION: FUNCTION TRAMPOLINE
;; ===========================================================================

; ============================================================================
; __builtin_exec: Safely validates and executes a boxed function pointer (R0)
; ============================================================================
__builtin_exec:
    ; 1. Isolate and validate the NaN-box tag bits
    MOV   R1, R0
    AND   R1, BOXED_DATA          ; Isolate upper tag bits (adjust if your tag mask differs)
    IEQ   R1, BOXED_FUNCTION          ; Is this tagged as a boxed function pointer?
    JT    R1, __exec_valid            ; If valid, jump to unboxing and execution

    ; 2. Not a function: a table whose metatable has __call is callable --
    ;    __call(t, ...). Anything else is the runtime error.
    MOV   R1, R0
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_TABLE
    JF    R1, __runtime_error_not_callable
    PUSH  R0
    MOV   R1, __mm_str_call
    OR    R1, BOXED_ROMSTRING
    CALL  __table_metamethod          ; R0 = __call, or nil
    MOV   R1, R0
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_FUNCTION
    JF    R1, __exec_call_not_callable
    ;; The table becomes the first argument: it takes the return address's
    ;; slot (right above the caller's arguments); the return address goes
    ;; on a small side stack and the callee returns through
    ;; __exec_call_return, which drops the table and goes back -- so the
    ;; caller's own argument clean-up stays balanced.
    MOV   R2, R0                       ; R2 = __call
    POP   R0                           ; R0 = the table
    POP   R1                           ; R1 = caller's return address
    PUSH  R0                          ; the table: argument 1
    MOV   R0, [META_CALL_DEPTH]
    MOV   R3, R0
    IGE   R3, META_CALL_STACK_SIZE
    JT    R3, __runtime_error_not_callable   ; nested too deep
    IADD  R0, META_CALL_STACK
    MOV   [R0], R1
    MOV   R0, [META_CALL_DEPTH]
    IADD  R0, 1
    MOV   [META_CALL_DEPTH], R0
    MOV   R1, __exec_call_return
    PUSH  R1
    IADD  R13, 1                      ; one more argument (variadic ABI)
    MOV   R0, R2
    JMP   __exec_valid
__exec_call_not_callable:
    POP   R0
    JMP   __runtime_error_not_callable

;; A __call handler returns here: SP -> the table argument. Keeps R0, R2,
;; R3 (the return values).
__exec_call_return:
    IADD  SP, 1
    MOV   R1, [META_CALL_DEPTH]
    ISUB  R1, 1
    MOV   [META_CALL_DEPTH], R1
    IADD  R1, META_CALL_STACK
    MOV   R1, [R1]
    JMP   R1

__exec_valid:
    ;; One return value unless the callee says otherwise: a compiled Lua
    ;; function stores its real count on return (node_return()); runtime
    ;; routines reached through here don't, and leave R2/R3 as scratch.
    MOV   R1, 1
    MOV   [RET_COUNT], R1
    MOV   R2, R0
    AND   R2, BOXED_CLOSURE_FLAG
    JT    R2, __exec_closure

    ; --- plain function: unchanged fast path ---
    AND   R0, BOXED_PAYLOAD
    OR    R0, V32_CART_PAGE
    JMP   R0

; ----------------------------------------------------------------------------
; Closure case: R0's payload is a RAM address of a closure record:
;   [0] code address (needs V32_CART_PAGE OR'd back in, same as plain funcs)
;   [1] upvalue count
;   [2..] boxed-upvalue pointers, in the order the callee expects them
;
; We push the upvalues onto the stack right here, in the caller's frame,
; BEFORE the tail-jump -- so from the target function's own prologue
; (PUSH BP; MOV BP,SP) they look exactly like ordinary trailing hidden
; parameters, indistinguishable from what a direct call would have pushed.
; ----------------------------------------------------------------------------
__exec_closure:
    MOV   R1, R0
    AND   R1, CLOSURE_ADDR_MASK
    SHL   R1, 1                        ; R1 = closure record address (boxed / 2)

    ; "CALL __builtin_exec" already pushed a return address before we got
    ; here. Pushing upvalues now would land them ON TOP of it instead of
    ; below it -- the callee's prologue would then see the return address
    ; at [BP+2] (where it expects its first upvalue) and the upvalue at
    ; [BP+1] (where it expects the return address), and the callee's own
    ; RET would pop a box pointer and jump to it as code. Pull the return
    ; address off first, push the upvalues underneath where it was, then
    ; push it back on top -- reproducing exactly the frame a direct call
    ; with pre-pushed upvalue arguments would produce.
    POP   R5                          ; R5 = return address

    MOV   R2, [R1+1]                   ; R2 = upvalue count
    MOV   R3, R1
    IADD  R3, 2                       ; R3 = base of upvalue pointer array
    IADD  R3, R2
    ISUB  R3, 1                       ; R3 = address of the LAST upvalue slot

__exec_push_upvalue_loop:
    JF    R2, __exec_push_done   ; Jump if R2 == 0 (exit when no more upvalues)
    MOV   R4, [R3]
    PUSH  R4
    ISUB  R3, 1
    ISUB  R2, 1
    JMP   __exec_push_upvalue_loop

__exec_push_done:
    PUSH  R5                          ; return address back on top, above the upvalues

    MOV   R0, [R1]                    ; R0 = code address
    OR    R0, V32_CART_PAGE
    JMP   R0

; ==============================================================================
; Runtime Panic Handler
; ==============================================================================
__runtime_error_not_callable:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 1
    MOV   [BP-1], R0                ; __builtin_exec leaves it here untouched

    MOV   R0, 0xFF000080            ; A=FF, B=00, G=00, R=80 (see hex_to_v32_color)
    OUT   GPU_ClearColor, R0
    OUT   GPU_Command, GPUCommand_ClearScreen

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 0
    PUSH  R0
    MOV   R0, __const_str_panic_banner
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __builtin_print

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 20
    PUSH  R0
    MOV   R0, __const_str_err_call_nil
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __builtin_print

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 40
    PUSH  R0
    MOV   R0, [BP-1]
    PUSH  R0
    CALL  __builtin_print

    JMP   __panic_halt
__for_number_limit:
    PUSH  R1
    MOV   R1, __const_str_err_for_limit
    JMP   __for_number
__for_number:
    PUSH  R2
    PUSH  R3
    MOV   R2, R0                    ; the value, for the panic screen
    CALL  __arith_coerce
    MOV   R3, R0
    AND   R3, NAN_VALUE
    IEQ   R3, NAN_VALUE
    JT    R3, __runtime_error_for
    POP   R3
    POP   R2
    POP   R1
    RET  

__runtime_error_for:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 2
    MOV   [BP-1], R2                ; the value that wasn't a number
    MOV   [BP-2], R1                ; the message: __builtin_print overwrites R1

    MOV   R0, 0xFF000080
    OUT   GPU_ClearColor, R0
    OUT   GPU_Command, GPUCommand_ClearScreen

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 0
    PUSH  R0
    MOV   R0, __const_str_panic_banner
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __builtin_print

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 20
    PUSH  R0
    MOV   R0, [BP-2]
    OR    R0, BOXED_ROMSTRING      ; the message
    PUSH  R0
    CALL  __builtin_print

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 40
    PUSH  R0
    MOV   R0, [BP-1]
    PUSH  R0
    CALL  __builtin_print

    JMP   __panic_halt

__panic_halt:
    WAIT                             ; Yield CPU frame to prevent runaway execution
    JMP   __panic_halt            ; Trap CPU in an infinite loop

;; ---------------------------------------------------------------------------
;; __panic_print_uint: allocation-free decimal printer for panic diagnostics.
;;
;; Panic handlers can't safely route a diagnostic number through the normal
;; print()/tostring()/ftoa() pipeline: __builtin_ftoa_scratch_a allocates its
;; 48-word scratch buffer lazily, on its very first call in the whole cart's
;; run. If that first call happens to land here -- because the OOM panic IS
;; the first thing that ever needed to print a number -- __malloc fails (the
;; heap is, after all, exactly why we're here), which re-enters
;; __oom_handler and loops forever instead of ever showing the value. This
;; touches no heap at all.
;;
;; Incoming Stack: [BP+4] = X, [BP+3] = Y, [BP+2] = non-negative raw integer
;; Clobbers: R0-R6
;; ---------------------------------------------------------------------------
    ;@fn __panic_print_uint clobbers=R1-R7
__panic_print_uint:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 12                  ; up to 11 digits + null, built right-to-left

    MOV   R1, [BP+2]
    MOV   R2, BP
    ISUB  R2, 1
    MOV   R3, 0
    MOV   [R2], R3                ; null terminator

    MOV   R3, R1
    IEQ   R3, 0
    JF    R3, __panic_uint_extract
    ISUB  R2, 1
    MOV   R3, 48                  ; '0'
    MOV   [R2], R3
    JMP   __panic_uint_done

__panic_uint_extract:
    MOV   R3, R1
    IEQ   R3, 0
    JT    R3, __panic_uint_done

    MOV   R3, R1
    MOV   R4, 10
    IMOD  R3, R4
    MOV   R4, 10
    IDIV  R1, R4
    IADD  R3, 48                  ; digit -> ASCII

    ISUB  R2, 1
    MOV   [R2], R3
    JMP   __panic_uint_extract

__panic_uint_done:
    MOV   R1, [BP+4]               ; X
    MOV   R3, [BP+3]               ; Y

    PUSH  R2                       ; raw string pointer
    PUSH  R3                       ; Y
    PUSH  R1                       ; X
    CALL  __bios_print_text

    MOV   SP, BP
    POP   BP
    RET  
;; ===========================================================================
;; SECTION: TABLE OPERATIONS
;; ===========================================================================

;; ---------------------------------------------------------------------------
;; Core Memory Allocator: Creates a new Table struct on the heap
;; Returns: R0 = Tagged Table Pointer (0x7F80....)
;; Register Usage: R1 (Callee-Saved for the CALLER's benefit -- separate from
;;                 the R2/R3/R6 save below, which only protects values across
;;                 the internal CALL __malloc)
;; ---------------------------------------------------------------------------
;; __table_key_streq (internal): R4 = stored key, R2 = search key
;;   -> R4 = 1 if BOTH are strings with equal contents, else 0.
;;   Preserves every other register.
;; Table keys used to be compared bitwise only, i.e. strings by ADDRESS:
;; t["ab"] = 1; t["a" .. "b"] read nil, and t["q" .. 1] = 5 twice created two
;; entries. Only literals worked, because equal literals share one ROM label.
;; Called only after the bitwise compare failed; the tag pre-check keeps
;; numeric / table / boolean keys off the slow path.
;; ---------------------------------------------------------------------------
    ;@fn __table_key_streq clobbers=R4
__table_key_streq:
    PUSH  R0
    MOV   R0, R2
    AND   R0, 0x7FC00000
    IEQ   R0, 0x7FC00000          ; search key string-tagged (ROM or RAM)?
    JF    R0, __table_key_streq_no
    MOV   R0, R4
    AND   R0, 0x7FC00000
    IEQ   R0, 0x7FC00000          ; stored key string-tagged?
    JF    R0, __table_key_streq_no
    ;; nil/false/true share the RAM-string tag with payload < 4
    MOV   R0, R2
    AND   R0, BOXED_PAYLOAD
    ILT   R0, 4
    JT    R0, __table_key_streq_no
    MOV   R0, R4
    AND   R0, BOXED_PAYLOAD
    ILT   R0, 4
    JT    R0, __table_key_streq_no

    ;; Inline char-by-char compare (one char per word, NUL-terminated). Most
    ;; mismatching keys differ in the first character, so this exits almost
    ;; immediately -- a full __builtin_eq per non-matching key made field
    ;; lookups in celeste's object tables ~40% slower overall.
    PUSH  R1
    PUSH  R2
    PUSH  R3
    MOV   R0, R2
    CALL  __unbox_string          ; R0 = address (uses R1)
    MOV   R2, R0
    MOV   R0, R4
    CALL  __unbox_string
    MOV   R4, R0                  ; R4 = stored key address, R2 = search key address
__table_key_streq_loop:
    MOV   R0, [R2]
    MOV   R1, [R4]
    MOV   R3, R0
    IEQ   R3, R1
    JF    R3, __table_key_streq_diff
    IEQ   R0, 0                   ; both hit NUL together -> equal
    JT    R0, __table_key_streq_same
    IADD  R2, 1
    IADD  R4, 1
    JMP   __table_key_streq_loop
__table_key_streq_same:
    MOV   R4, 1
    JMP   __table_key_streq_out
__table_key_streq_diff:
    MOV   R4, 0
__table_key_streq_out:
    POP   R3
    POP   R2
    POP   R1
    POP   R0
    RET  
__table_key_streq_no:
    MOV   R4, 0
    POP   R0
    RET  

;; ---------------------------------------------------------------------------
    ;@fn __builtin_table_new clobbers=R0
__builtin_table_new:
    PUSH  BP
    MOV   BP, SP

    ;; --- Callee-Save: preserve R1 for the CALLER ---
    ;; R1 is an ordinary general-purpose register the compiler can hand out
    ;; for any live value, so a caller can easily have something live in R1
    ;; across a `{}` table-constructor call (e.g. an earlier argument already
    ;; evaluated into R1 before a later argument is a table literal). This
    ;; function uses R1 as scratch below for the OOM check / header init
    ;; without ever saving it -- silently destroying that caller value.
    PUSH  R1

    ;; Save registers clobbered by __malloc
    PUSH  R2
    PUSH  R3
    PUSH  R6

    MOV   R0, 5
    PUSH  R0
    CALL  __malloc
    IADD  SP, 1

    ;; Restore registers
    POP   R6
    POP   R3
    POP   R2

    MOV   R1, R0
    IEQ   R1, 0
    JT    R1, __oom_handler   ; Fatal path -- halts the CPU, never returns, so
                              ; no need to restore R1 before jumping here.

    ;; Initialize table header
    MOV   R1, 0
    MOV   [R0], R1            ; Word 0: flags = nil
    MOV   [R0+1], R1          ; Word 1: length = 0
    MOV   [R0+2], R1          ; Word 2: array pointer = null
    MOV   [R0+3], R1          ; Word 3: hash pointer = null
    MOV   [R0+4], R1          ; Word 4: metatable (boxed table) = none

    OR    R0, BOXED_TABLE

    ;; --- Callee-Restore ---
    POP   R1

    MOV   SP, BP
    POP   BP
    RET  

;; ---------------------------------------------------------------------------
;; Table Read Indexer: t[k] -> Returns Value in R0 (or Nil if not found)
;; Incoming Stack: [BP+3] = Tagged Table Pointer, [BP+2] = Key
;; Register Usage: R1-R7 (Audited: reduced from 9 registers down to 7!)
;; ---------------------------------------------------------------------------
    ;@fn __builtin_table_get clobbers=R0,R6-R13
__builtin_table_get:
    PUSH  BP
    MOV   BP, SP

    ;; --- Callee-Save (only R1-R5 are used here; helpers save their own) ---
    PUSH  R1
    PUSH  R2
    PUSH  R3
    PUSH  R4
    PUSH  R5

    MOV   R1, [BP+3]          ; R1 = Tagged Table Pointer
    MOV   R2, [BP+2]          ; R2 = Search Key

    MOV   R4, R1
    AND   R4, BOXED_DATA
    IEQ   R4, BOXED_TABLE
    JF    R4, __table_get_non_table ; strings resolve methods; else trap
    AND   R1, BOXED_PAYLOAD   ; R1 = raw header address

    ;; --- Array part: whole-number key in 1..capacity -> O(1) read ---
    MOV   R3, R2
    AND   R3, NAN_VALUE
    IEQ   R3, NAN_VALUE       ; boxed (not a number)?
    JT    R3, __builtin_table_get_hash
    MOV   R3, R2
    CFI   R3                  ; R3 = (int) key
    MOV   R4, R3
    CIF   R4
    INE   R4, R2              ; fractional?
    JT    R4, __builtin_table_get_hash_num
    MOV   R4, R3
    ILT   R4, 1
    JT    R4, __builtin_table_get_hash_num
    MOV   R5, [R1]
    AND   R5, TABLE_ARRAYSIZE ; capacity
    MOV   R4, R3
    IGT   R4, R5
    JT    R4, __builtin_table_get_numhash
    MOV   R5, [R1+2]          ; array data
    IADD  R5, R3
    ISUB  R5, 1
    MOV   R0, [R5]
    MOV   R4, R0
    IEQ   R4, BOXED_NIL       ; a hole: the metatable's __index may answer
    JT    R4, __builtin_table_get_not_found
    JMP   __builtin_table_get_done

__builtin_table_get_hash_num:
    ;; -0 and 0 are the same key
    MOV   R4, R2
    IEQ   R4, 0x80000000
    JF    R4, __builtin_table_get_numhash
    MOV   R2, 0
;; A number key in the hash part (0, negative, fractional, beyond the array,
;; or a sparse key like y*100+x): probe inline. Same hash as __table_hash's
;; scalar case; the key is a number, so a stored key is equal only bitwise
;; (no string-content compare). R1 = header, R2 = key.
__builtin_table_get_numhash:
    MOV   R5, [R1+3]          ; hash block
    MOV   R4, R5
    IEQ   R4, 0
    JT    R4, __builtin_table_get_not_found
    MOV   R0, R2
    IMUL  R0, 0x9E3779B1
    MOV   R4, R0
    SHL   R4, -16
    XOR   R0, R4
    MOV   R3, [R5]
    ISUB  R3, 1
    AND   R0, R3              ; slot index
__tget_numhash_probe:
    MOV   R4, R0
    SHL   R4, 1
    IADD  R4, R5              ; slot - 2
    MOV   R3, [R4+2]          ; stored key
    IEQ   R3, R2
    JT    R3, __tget_numhash_hit
    MOV   R3, [R4+2]
    IEQ   R3, BOXED_NIL
    JT    R3, __builtin_table_get_not_found   ; empty slot: absent
    IADD  R0, 1
    MOV   R3, [R5]
    ISUB  R3, 1
    AND   R0, R3
    JMP   __tget_numhash_probe
__tget_numhash_hit:
    MOV   R0, [R4+3]
    MOV   R4, R0
    IEQ   R4, BOXED_NIL       ; a deleted key: as absent
    JT    R4, __builtin_table_get_not_found
    JMP   __builtin_table_get_done
__builtin_table_get_hash:
    MOV   R5, [R1+3]          ; hash block
    MOV   R4, R5
    IEQ   R4, 0
    JT    R4, __builtin_table_get_not_found
    CALL  __table_hash_find   ; R0 = slot address or 0
    MOV   R4, R0
    IEQ   R4, 0
    JT    R4, __builtin_table_get_not_found
    MOV   R0, [R0+1]
    MOV   R4, R0
    IEQ   R4, BOXED_NIL       ; a deleted key: as absent
    JT    R4, __builtin_table_get_not_found
    JMP   __builtin_table_get_done

;; --- Indexing a non-table: Lua strings index the string library --------
;; `s:sub(1, 2)` compiles to get(s, "sub") + call(self = s). Strings have
;; no metatable here, so this resolves the name directly to a wrapper with
;; the normal Lua function ABI (see __strmeth_* in string.s). Anything else
;; (or an unknown name on a string) is still the not-a-table runtime error.
__table_get_non_table:
    MOV   R4, R1
    AND   R4, BOXED_DATA
    IEQ   R4, BOXED_ROMSTRING
    JT    R4, __table_get_string_method
    MOV   R4, R1
    AND   R4, BOXED_DATA
    IEQ   R4, BOXED_RAMSTRING
    JF    R4, __runtime_error_not_table
    MOV   R4, R1
    AND   R4, BOXED_PAYLOAD
    ILT   R4, 4                   ; nil/false/true share the RAM-string tag
    JT    R4, __runtime_error_not_table
__table_get_string_method:
    PUSH  R2
    CALL  __builtin_string_method_lookup
    IADD  SP, 1
    MOV   R4, R0
    IEQ   R4, BOXED_NIL
    JT    R4, __runtime_error_not_table
    JMP   __builtin_table_get_done

__builtin_table_get_not_found:
    MOV   R0, R1              ; absent: nil, or the metatable's __index
    MOV   R0, [R0+4]          ; (R1 = the header here)
    JT    R0, __builtin_table_get_meta
    MOV   R0, BOXED_NIL

__builtin_table_get_done:
    POP   R5
    POP   R4
    POP   R3
    POP   R2
    POP   R1
    MOV   SP, BP
    POP   BP
    RET  
__builtin_table_get_meta:
    MOV   R0, [BP+3]
    MOV   R1, [BP+2]
    CALL  __table_index_miss
    JMP   __builtin_table_get_done

;; ===========================================================================
;; TABLE STORAGE (2026-09 rewrite)
;; ---------------------------------------------------------------------------
;; Header (5 words): [0] array capacity (low 16 bits), [1] length (the
;; border # reports), [2] array data pointer, [3] hash block pointer,
;; [4] metatable (a boxed table, 0 = none -- see METATABLES below).
;;
;; ARRAY PART: keys 1..capacity live in a plain word array (nil = absent):
;; O(1) reads/writes. It grows by doubling (min 8) when a key lands at most
;; 2x past the current capacity -- i.e. arrays built by appending, or
;; filled in any order from 1 -- and any of the new range's keys already
;; in the hash part are moved into it, so a key is never in both parts.
;;
;; HASH PART: open addressing, linear probing, power-of-two capacity, kept
;; at most 1/2 full. Block: [0] capacity, [1] used slots, then capacity
;; (key, value) pairs; an empty slot's key is BOXED_NIL (nil is never a
;; key). Deleting stores a nil value and leaves the key in place (keeps
;; probe chains intact); growing drops those.
;;
;; STRING KEYS hash by CONTENT (FNV-1a over the characters), so a string
;; built at runtime finds the same slot as the literal. String literals
;; carry their hash precomputed by the compiler in the word just before
;; them (the __string_pool_start..__string_pool_end block), so the usual
;; `obj.field` lookup never touches the characters at all.
;; ===========================================================================

;; __table_hash: R0 = key -> R0 = 32-bit hash. Preserves every other register.
    ;@fn __table_hash clobbers=R0
__table_hash:
    PUSH  R1
    PUSH  R2
    MOV   R1, R0
    AND   R1, 0x7FC00000
    IEQ   R1, 0x7FC00000      ; string-tagged (or nil/false/true)?
    JF    R1, __table_hash_scalar
    MOV   R1, R0
    AND   R1, BOXED_PAYLOAD
    ILT   R1, 4               ; nil/false/true
    JT    R1, __table_hash_scalar
    MOV   R1, R0
    AND   R1, BOXED_CATEGORY
    JT    R1, __table_hash_content      ; RAM string
    ;; ROM string: a pooled literal has its hash stored just before it
    MOV   R1, R0
    AND   R1, BOXED_PAYLOAD
    OR    R1, V32_CART_PAGE   ; R1 = ROM address
    MOV   R2, __string_pool_start
    IGT   R2, R1
    JT    R2, __table_hash_content
    MOV   R2, __string_pool_end
    IGT   R2, R1
    JF    R2, __table_hash_content
    ISUB  R1, 1
    MOV   R0, [R1]
    POP   R2
    POP   R1
    RET  
__table_hash_content:
    PUSH  R3
    CALL  __unbox_string      ; R0 = address (uses R1)
    MOV   R1, R0
    MOV   R0, 0x811C9DC5      ; FNV-1a offset basis
__table_hash_content_loop:
    MOV   R2, [R1]
    MOV   R3, R2
    IEQ   R3, 0
    JT    R3, __table_hash_content_done
    AND   R2, 0xFF
    XOR   R0, R2
    IMUL  R0, 16777619        ; FNV prime (32-bit wraparound)
    IADD  R1, 1
    JMP   __table_hash_content_loop
__table_hash_content_done:
    POP   R3
    POP   R2
    POP   R1
    RET  
__table_hash_scalar:
    IMUL  R0, 0x9E3779B1      ; Fibonacci hashing of the key bits
    MOV   R1, R0
    SHL   R1, -16             ; (negative count = logical right shift)
    XOR   R0, R1
    POP   R2
    POP   R1
    RET  

;; __table_hash_find: R5 = hash block, R2 = key (not nil)
;;   -> R0 = address of the key's slot, or 0 if absent;
;;      R3 = the empty slot the probe stopped at (insertion point).
;;   Preserves everything else.
    ;@fn __table_hash_find clobbers=R0,R3
__table_hash_find:
    PUSH  R4
    PUSH  R6
    PUSH  R7
    MOV   R0, R2
    CALL  __table_hash
    MOV   R7, [R5]
    ISUB  R7, 1               ; R7 = capacity - 1 (mask)
    AND   R0, R7              ; R0 = slot index
__table_hash_find_loop:
    MOV   R3, R0
    SHL   R3, 1
    IADD  R3, R5
    IADD  R3, 2               ; R3 = slot address
    MOV   R4, [R3]
    MOV   R6, R4
    IEQ   R6, BOXED_NIL
    JT    R6, __table_hash_find_absent
    MOV   R6, R4
    IEQ   R6, R2
    JT    R6, __table_hash_find_hit
    CALL  __table_key_streq   ; equal-content strings at different addresses
    JT    R4, __table_hash_find_hit
    IADD  R0, 1
    AND   R0, R7
    JMP   __table_hash_find_loop
__table_hash_find_hit:
    MOV   R0, R3
    JMP   __table_hash_find_out
__table_hash_find_absent:
    MOV   R0, 0
__table_hash_find_out:
    POP   R7
    POP   R6
    POP   R4
    RET  

;; __table_hash_new: R0 = capacity (power of two) -> R0 = new empty block.
;; Preserves everything else.
    ;@fn __table_hash_new clobbers=R0
__table_hash_new:
    PUSH  R1
    PUSH  R2
    PUSH  R3
    PUSH  R6
    MOV   R1, R0
    MOV   R2, R0
    SHL   R2, 1
    IADD  R2, 2
    PUSH  R1                  ; __malloc clobbers R1-R3, R6
    PUSH  R2
    CALL  __malloc_owned
    IADD  SP, 1
    POP   R1
    MOV   R2, R0
    IEQ   R2, 0
    JT    R2, __oom_handler
    MOV   [R0], R1            ; capacity
    MOV   R2, 0
    MOV   [R0+1], R2          ; used
    MOV   R2, R0
    IADD  R2, 2
    MOV   R3, BOXED_NIL
__table_hash_new_fill:
    MOV   R6, R1
    IEQ   R6, 0
    JT    R6, __table_hash_new_done
    MOV   [R2], R3
    IADD  R2, 2
    ISUB  R1, 1
    JMP   __table_hash_new_fill
__table_hash_new_done:
    POP   R6
    POP   R3
    POP   R2
    POP   R1
    RET  

;; __table_hash_grow: R1 = raw table header. Replaces its hash block with
;; one of twice the capacity, re-inserting every live entry (nil-valued
;; ones are dropped). Preserves everything.
    ;@fn __table_hash_grow clobbers=none
__table_hash_grow:
    PUSH  R0
    PUSH  R2
    PUSH  R3
    PUSH  R4
    PUSH  R5
    PUSH  R6
    PUSH  R7
    PUSH  R8
    MOV   R6, [R1+3]          ; old block
    MOV   R7, [R6]            ; old capacity
    MOV   R0, R7
    SHL   R0, 1
    CALL  __table_hash_new
    MOV   R5, R0              ; new block
    MOV   [R1+3], R5
    IADD  R6, 2               ; old slot pointer
__table_hash_grow_loop:
    MOV   R8, R7
    IEQ   R8, 0
    JT    R8, __table_hash_grow_done
    MOV   R2, [R6]
    MOV   R8, R2
    IEQ   R8, BOXED_NIL
    JT    R8, __table_hash_grow_next
    MOV   R4, [R6+1]
    MOV   R8, R4
    IEQ   R8, BOXED_NIL
    JT    R8, __table_hash_grow_next
    CALL  __table_hash_find   ; R3 = empty slot (keys are unique)
    MOV   [R3], R2
    MOV   [R3+1], R4
    MOV   R8, [R5+1]
    IADD  R8, 1
    MOV   [R5+1], R8
__table_hash_grow_next:
    IADD  R6, 2
    ISUB  R7, 1
    JMP   __table_hash_grow_loop
__table_hash_grow_done:
    ;; The old block is garbage now (nothing keeps a pointer into it: the
    ;; header points at the new one): back to __malloc for reuse. R6 ran to
    ;; its end; its size is 2 + 2 * old capacity = 2 + new capacity.
    MOV   R7, [R5]
    IADD  R7, 2
    ISUB  R6, R7              ; R6 = the old block
    PUSH  R6
    PUSH  R7
    CALL  __mfree
    IADD  SP, 2
    POP   R8
    POP   R7
    POP   R6
    POP   R5
    POP   R4
    POP   R3
    POP   R2
    POP   R0
    RET  

;; __table_hash_store: R1 = raw header, R2 = key (not nil), R3 = value.
;; Preserves everything.
    ;@fn __table_hash_store clobbers=none
__table_hash_store:
    PUSH  R0
    PUSH  R3
    PUSH  R4
    PUSH  R5
    PUSH  R6
    MOV   R6, R3              ; R6 = value
    MOV   R5, [R1+3]
    MOV   R4, R5
    INE   R4, 0
    JT    R4, __table_hash_store_have
    MOV   R4, R6
    IEQ   R4, BOXED_NIL       ; deleting from an empty hash: nothing to do
    JT    R4, __table_hash_store_done
    MOV   R0, 8
    CALL  __table_hash_new
    MOV   R5, R0
    MOV   [R1+3], R5
__table_hash_store_have:
    CALL  __table_hash_find
    MOV   R4, R0
    IEQ   R4, 0
    JT    R4, __table_hash_store_insert
    MOV   [R0+1], R6          ; existing key: overwrite (nil = delete)
    JMP   __table_hash_store_done
__table_hash_store_insert:
    MOV   R4, R6
    IEQ   R4, BOXED_NIL       ; absent key set to nil: nothing to do
    JT    R4, __table_hash_store_done
    ;; keep the block at most 1/2 full: (used + 1) * 2 > capacity -> grow.
    ;; (3/4 made linear-probe chains long: a lookup of an absent field,
    ;; e.g. `o.solid_obj` on objects without one, averaged ~8 probes.)
    MOV   R4, [R5+1]
    IADD  R4, 1
    SHL   R4, 1
    MOV   R0, [R5]
    IGT   R4, R0
    JF    R4, __table_hash_store_put
    CALL  __table_hash_grow
    MOV   R5, [R1+3]
    CALL  __table_hash_find   ; new insertion slot in R3
__table_hash_store_put:
    MOV   [R3], R2
    MOV   [R3+1], R6
    MOV   R4, [R5+1]
    IADD  R4, 1
    MOV   [R5+1], R4
__table_hash_store_done:
    POP   R6
    POP   R5
    POP   R4
    POP   R3
    POP   R0
    RET  

;; __table_border_follow: R1 = raw header, R2 = key just stored in the hash
;; part, R3 = its value. The array part holds at most TABLE_ARRAYSIZE
;; (65535) slots, so a longer sequence continues in the hash part, and the
;; border (#t, header word 1) must follow it: when the key stored is
;; border + 1, advance the border over every following key present in the
;; hash. Without it `t[#t+1] = v` kept rewriting key 65536 and table.concat
;; stopped at 65535 elements. Preserves every register.
    ;@fn __table_border_follow clobbers=none
__table_border_follow:
    PUSH  R0
    PUSH  R2
    PUSH  R3
    PUSH  R4
    PUSH  R5
    PUSH  R6
    MOV   R4, R3
    IEQ   R4, BOXED_NIL
    JT    R4, __table_border_follow_out   ; a deletion never extends it
    MOV   R4, R2
    AND   R4, NAN_VALUE
    IEQ   R4, NAN_VALUE
    JT    R4, __table_border_follow_out   ; not a number key
    MOV   R4, R2
    CFI   R4
    MOV   R5, R4
    CIF   R5
    INE   R5, R2
    JT    R5, __table_border_follow_out   ; fractional
    MOV   R5, [R1+1]
    IADD  R5, 1
    INE   R5, R4
    JT    R5, __table_border_follow_out   ; not the key right after the border
    MOV   R6, [R1+3]                      ; hash block
__table_border_follow_loop:
    MOV   [R1+1], R4                      ; border = this key
    IADD  R4, 1
    MOV   R2, R4
    CIF   R2
    MOV   R6, [R1+3]
    MOV   R5, R6
    CALL  __table_hash_find               ; R0 = slot or 0
    MOV   R5, R0
    IEQ   R5, 0
    JT    R5, __table_border_follow_out
    MOV   R5, [R0+1]
    IEQ   R5, BOXED_NIL
    JF    R5, __table_border_follow_loop
__table_border_follow_out:
    POP   R6
    POP   R5
    POP   R4
    POP   R3
    POP   R2
    POP   R0
    RET  

;; __table_array_grow: R1 = raw header, R4 = key that must fit (int >= 1).
;; New capacity = max(8, 2 * capacity), doubled until it covers R4. Copies
;; the old array, nil-fills the rest, then moves any of the new range's
;; keys out of the hash part. Preserves everything.
    ;@fn __table_array_grow clobbers=none
__table_array_grow:
    PUSH  R0
    PUSH  R2
    PUSH  R3
    PUSH  R5
    PUSH  R6
    PUSH  R7
    PUSH  R8
    MOV   R5, [R1]
    AND   R5, TABLE_ARRAYSIZE ; R5 = old capacity
    MOV   R6, R5
    SHL   R6, 1
    MOV   R7, R6
    ILT   R7, 8
    JF    R7, __table_array_grow_cap
    MOV   R6, 8
__table_array_grow_cap:
    MOV   R7, R6
    ILT   R7, R4
    JF    R7, __table_array_grow_alloc
    SHL   R6, 1
    JMP   __table_array_grow_cap
__table_array_grow_alloc:
    ;; The capacity lives in 16 bits of the header's first word, so it can
    ;; never pass TABLE_ARRAYSIZE (65535). Doubling 32768 gave 65536, which
    ;; overflowed into the flag bits and read back as capacity 0: a table
    ;; holding 32769 elements lost every one of them. Clamp, and if the array
    ;; is already that big there is nothing to grow (callers send keys beyond
    ;; it to the hash part).
    MOV   R7, R6
    IGT   R7, TABLE_ARRAYSIZE
    JF    R7, __table_array_grow_fits
    MOV   R6, TABLE_ARRAYSIZE
__table_array_grow_fits:
    MOV   R7, R6
    ILE   R7, R5
    JT    R7, __table_array_grow_done
    PUSH  R1                  ; __malloc clobbers R1-R3, R6
    PUSH  R6
    PUSH  R6
    CALL  __malloc_owned
    IADD  SP, 1
    POP   R6
    POP   R1
    MOV   R7, R0
    IEQ   R7, 0
    JT    R7, __oom_handler
    ;; copy old contents, nil-fill the rest
    MOV   R2, [R1+2]          ; old data (may be 0 when capacity 0)
    MOV   R3, 0
__table_array_grow_copy:
    MOV   R7, R3
    IGE   R7, R6
    JT    R7, __table_array_grow_copied
    MOV   R8, BOXED_NIL
    MOV   R7, R3
    ILT   R7, R5
    JF    R7, __table_array_grow_put
    MOV   R8, R2
    IADD  R8, R3
    MOV   R8, [R8]
__table_array_grow_put:
    MOV   R7, R0
    IADD  R7, R3
    MOV   [R7], R8
    IADD  R3, 1
    JMP   __table_array_grow_copy
__table_array_grow_copied:
    MOV   [R1+2], R0
    MOV   R7, [R1]
    AND   R7, 0xFFFF0000
    OR    R7, R6
    MOV   [R1], R7
    ;; The old array (R2, R5 words; none when the capacity was 0) is
    ;; garbage now: back to __malloc for reuse
    JF    R2, __table_array_grow_freed
    PUSH  R2
    PUSH  R5
    CALL  __mfree
    IADD  SP, 2
__table_array_grow_freed:
    ;; migrate keys old_capacity+1 .. new_capacity out of the hash part
    MOV   R8, [R1+3]
    MOV   R7, R8
    IEQ   R7, 0
    JT    R7, __table_array_grow_done
    MOV   R3, R5              ; R3 = index - 1
__table_array_grow_migrate:
    MOV   R7, R3
    IGE   R7, R6
    JT    R7, __table_array_grow_done
    PUSH  R3
    PUSH  R5
    MOV   R2, R3
    IADD  R2, 1
    CIF   R2                  ; key as a Lua number
    MOV   R5, R8
    CALL  __table_hash_find
    MOV   R7, R0
    POP   R5
    POP   R3
    IEQ   R7, 0
    JT    R7, __table_array_grow_migrate_next
    MOV   R2, [R0+1]          ; value
    MOV   R7, BOXED_NIL
    MOV   [R0+1], R7          ; delete from hash
    MOV   R7, [R1+2]
    IADD  R7, R3
    MOV   [R7], R2
__table_array_grow_migrate_next:
    IADD  R3, 1
    JMP   __table_array_grow_migrate
__table_array_grow_done:
    POP   R8
    POP   R7
    POP   R6
    POP   R5
    POP   R3
    POP   R2
    POP   R0
    RET  

;; ---------------------------------------------------------------------------
;; Table Write Indexer: t[k] = v
;; Incoming Stack: [BP+4] = Table Pointer, [BP+3] = Key, [BP+2] = Value
;; Preserves R1-R8.
;; ---------------------------------------------------------------------------
    ;@fn __builtin_table_set clobbers=R0,R9-R13
__builtin_table_set:
    PUSH  BP
    MOV   BP, SP
    PUSH  R1
    PUSH  R2
    PUSH  R3
    PUSH  R4
    PUSH  R5
    PUSH  R6
    PUSH  R7
    PUSH  R8

    MOV   R1, [BP+4]          ; R1 = Tagged Table Pointer
    MOV   R2, [BP+3]          ; R2 = Key
    MOV   R3, [BP+2]          ; R3 = Value
    MOV   R4, R1
    AND   R4, BOXED_DATA
    IEQ   R4, BOXED_TABLE
    JF    R4, __runtime_error_not_table
    AND   R1, BOXED_PAYLOAD

    ;; nil key: nothing can be stored (Lua raises an error; ignored here)
    MOV   R4, R2
    IEQ   R4, BOXED_NIL
    JT    R4, __builtin_table_set_done

    ;; a metatable: __newindex may take a key the table doesn't have
    MOV   R4, [R1+4]
    JT    R4, __builtin_table_set_meta
__builtin_table_set_raw:

    ;; --- whole-number key >= 1? ---
    MOV   R4, R2
    AND   R4, NAN_VALUE
    IEQ   R4, NAN_VALUE
    JT    R4, __builtin_table_set_hash
    MOV   R4, R2
    CFI   R4                  ; R4 = (int) key
    MOV   R5, R4
    CIF   R5
    INE   R5, R2
    JT    R5, __builtin_table_set_hash_num
    MOV   R5, R4
    ILT   R5, 1
    JT    R5, __builtin_table_set_hash_num

    MOV   R5, [R1]
    AND   R5, TABLE_ARRAYSIZE ; capacity
    MOV   R6, R4
    IGT   R6, R5
    JF    R6, __builtin_table_set_array
    ;; beyond capacity: grow the array if the key is within 2x of it
    ;; (min 8) and a real value is being stored; otherwise hash it
    MOV   R6, R3
    IEQ   R6, BOXED_NIL
    JT    R6, __builtin_table_set_hash
    MOV   R6, R5
    SHL   R6, 1
    MOV   R7, R6
    ILT   R7, 8
    JF    R7, __builtin_table_set_grow_limit
    MOV   R6, 8
__builtin_table_set_grow_limit:
    MOV   R7, R4
    IGT   R7, R6
    JT    R7, __builtin_table_set_hash
    MOV   R7, R4
    IGT   R7, TABLE_ARRAYSIZE ; past the largest possible array part
    JT    R7, __builtin_table_set_hash
    CALL  __table_array_grow

__builtin_table_set_array:
    MOV   R6, [R1+2]
    IADD  R6, R4
    ISUB  R6, 1
    MOV   [R6], R3
    ;; --- keep the border (#t) in step ---
    MOV   R7, [R1+1]          ; length
    MOV   R6, R3
    IEQ   R6, BOXED_NIL
    JT    R6, __builtin_table_set_array_nil
    MOV   R6, R7
    IADD  R6, 1
    IEQ   R6, R4              ; appended right after the border?
    JF    R6, __builtin_table_set_done
    ;; extend over any values already stored beyond it
    MOV   R5, [R1]
    AND   R5, TABLE_ARRAYSIZE
    MOV   R8, [R1+2]
__builtin_table_set_extend:
    MOV   R6, R4
    IGE   R6, R5
    JT    R6, __builtin_table_set_extend_hash
    MOV   R6, R8
    IADD  R6, R4
    MOV   R6, [R6]            ; slot for key R4 + 1
    IEQ   R6, BOXED_NIL
    JT    R6, __builtin_table_set_extended
    IADD  R4, 1
    JMP   __builtin_table_set_extend
__builtin_table_set_extend_hash:
    ;; the border reached the end of the array part: if the hash part holds
    ;; key capacity+1, pull that range into the array and keep going
    MOV   R6, R5
    IGE   R6, TABLE_ARRAYSIZE ; array part already at its maximum: nowhere to pull to
    JT    R6, __builtin_table_set_extended
    MOV   R6, [R1+3]
    MOV   R7, R6
    IEQ   R7, 0
    JT    R7, __builtin_table_set_extended
    PUSH  R2
    PUSH  R5
    MOV   R2, R4
    IADD  R2, 1
    CIF   R2
    MOV   R5, R6
    CALL  __table_hash_find
    POP   R5
    POP   R2
    MOV   R7, R0
    IEQ   R7, 0
    JT    R7, __builtin_table_set_extended
    MOV   R7, [R0+1]
    IEQ   R7, BOXED_NIL
    JT    R7, __builtin_table_set_extended
    PUSH  R4
    IADD  R4, 1
    CALL  __table_array_grow   ; migrates capacity+1 .. new capacity
    POP   R4
    MOV   R5, [R1]
    AND   R5, TABLE_ARRAYSIZE
    MOV   R8, [R1+2]
    JMP   __builtin_table_set_extend
__builtin_table_set_extended:
    MOV   [R1+1], R4
    JMP   __builtin_table_set_done
__builtin_table_set_array_nil:
    ;; clearing a slot inside the border moves the border below it
    MOV   R6, R4
    IGT   R6, R7
    JT    R6, __builtin_table_set_done
    ISUB  R4, 1
    MOV   [R1+1], R4
    JMP   __builtin_table_set_done

__builtin_table_set_hash_num:
    MOV   R4, R2
    IEQ   R4, 0x80000000      ; -0 is the same key as 0
    JF    R4, __builtin_table_set_hash
    MOV   R2, 0
__builtin_table_set_hash:
    CALL  __table_hash_store
    CALL  __table_border_follow

    JMP   __builtin_table_set_done
__builtin_table_set_meta:
    MOV   R0, [BP+4]
    CALL  __table_newindex    ; R0 = 1 when __newindex took it
    JF    R0, __builtin_table_set_raw

__builtin_table_set_done:
    POP   R8
    POP   R7
    POP   R6
    POP   R5
    POP   R4
    POP   R3
    POP   R2
    POP   R1
    MOV   SP, BP
    POP   BP
    RET  

;; ---------------------------------------------------------------------------
;; Runtime Panic Handlers for Table Errors
;; ---------------------------------------------------------------------------
__runtime_error_not_table:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 1
    MOV   [BP-1], R1                ; the value that wasn't a table

    MOV   R0, 0xFF000080
    OUT   GPU_ClearColor, R0
    OUT   GPU_Command, GPUCommand_ClearScreen

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 0
    PUSH  R0
    MOV   R0, __const_str_panic_banner
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __builtin_print

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 20
    PUSH  R0
    MOV   R0, __const_str_err_not_table
    OR    R0, BOXED_ROMSTRING
    PUSH  R0
    CALL  __builtin_print

    MOV   R0, 20
    PUSH  R0
    MOV   R0, 40
    PUSH  R0
    MOV   R0, [BP-1]
    PUSH  R0
    CALL  __builtin_print

    JMP   __panic_halt


;; ===========================================================================
;; METATABLES. A table's header word 4 holds its metatable (a boxed table)
;; or 0. Supported: __index and __newindex (a table or a function),
;; __call (exec.s), __tostring (string.s), __len (memory.s), __metatable
;; (getmetatable). Not the arithmetic / comparison / concatenation events:
;; operators compile to bare float instructions, and checking every one of
;; them for a table would slow all arithmetic down.
;;
;; Everything here sits on MISS paths only: a key the table has is read and
;; written exactly as before; the metatable is consulted when a read finds
;; nothing (not found, a nil array slot, a deleted key) or a write adds a
;; key the table doesn't have -- as in Lua. (The inline fast paths the
;; compiler emits for t.k / t[i] return what the table holds without a
;; call; they only differ from Lua for a key that holds nil after being
;; set to nil inside the array part, which reads nil instead of asking
;; __index.)
;; ===========================================================================

__mm_str_index:
    string "__index"
__mm_str_newindex:
    string "__newindex"
__mm_str_call:
    string "__call"
__mm_str_tostring:
    string "__tostring"
__mm_str_len:
    string "__len"
__mm_str_metatable:
    string "__metatable"

;; __table_rawget_rk (internal): R0 = boxed table, R1 = key -> R0 = t[k]
;; without its metatable. Preserves R1-R5; R6-R13 may change.
    ;@fn __table_rawget_rk clobbers=R0,R6-R13
__table_rawget_rk:
    PUSH  R2
    PUSH  R3
    MOV   R2, R0
    AND   R2, BOXED_PAYLOAD
    MOV   R3, [R2+4]
    PUSH  R3                  ; the metatable, set aside for the raw read
    MOV   R3, 0
    MOV   [R2+4], R3
    PUSH  R2
    PUSH  R0
    PUSH  R1
    CALL  __builtin_table_get
    IADD  SP, 2
    POP   R2
    POP   R3
    MOV   [R2+4], R3
    POP   R3
    POP   R2
    RET  

;; __table_metamethod (internal): R0 = boxed table, R1 = event name (boxed
;; ROM string) -> R0 = the table's metatable's handler, or nil.
;; Preserves R1-R5; R6-R13 may change (see __builtin_table_get).
    ;@fn __table_metamethod clobbers=R0,R6-R13
__table_metamethod:
    PUSH  R2
    MOV   R2, R0
    AND   R2, BOXED_PAYLOAD
    MOV   R0, [R2+4]
    JF    R0, __table_metamethod_none
    CALL  __table_rawget_rk
    POP   R2
    RET  
__table_metamethod_none:
    MOV   R0, BOXED_NIL
    POP   R2
    RET  

;; __table_call_handler (internal): calls the Lua function R0 with R1
;; arguments, pushed by the caller before the CALL (last argument first, so
;; the first one sits right above the return address). R1-R13 are saved
;; and restored around the call (a Lua function may use them all); the
;; caller pops its arguments afterwards. -> R0 = the first result.
__table_call_handler:
    PUSH  BP
    MOV   BP, SP              ; [BP+1] return address, [BP+2 ..] arguments
    PUSH  R1
    PUSH  R2
    PUSH  R3
    PUSH  R4
    PUSH  R5
    PUSH  R6
    PUSH  R7
    PUSH  R8
    PUSH  R9
    PUSH  R10
    PUSH  R11
    PUSH  R12
    PUSH  R13
    MOV   R3, R1              ; push them again above the saved registers
__table_call_handler_copy:
    JF    R3, __table_call_handler_go
    ISUB  R3, 1
    MOV   R4, BP
    IADD  R4, 2
    IADD  R4, R3
    MOV   R4, [R4]
    PUSH  R4
    JMP   __table_call_handler_copy
__table_call_handler_go:
    MOV   R13, R1             ; argument count (variadic ABI)
    CALL  __builtin_exec
    MOV   SP, BP
    ISUB  SP, 13
    POP   R13
    POP   R12
    POP   R11
    POP   R10
    POP   R9
    POP   R8
    POP   R7
    POP   R6
    POP   R5
    POP   R4
    POP   R3
    POP   R2
    POP   R1
    POP   BP
    RET  

;; __table_index_miss (internal): R0 = boxed table, R1 = key, absent from
;; it -> R0 = nil, or what the metatable's __index gives: __index is a
;; table -> that table's [key] (its own metatable included, so chains
;; work), a function -> __index(t, key). Preserves R1-R3; R4-R13 may change
;; (the lookups it makes go through __builtin_table_get).
    ;@fn __table_index_miss clobbers=R0,R4-R13
__table_index_miss:
    PUSH  R2
    PUSH  R3
    MOV   R2, R0
    AND   R2, BOXED_PAYLOAD
    MOV   R2, [R2+4]
    JF    R2, __table_index_miss_nil      ; no metatable: nil (the usual case)
    MOV   R3, R0                          ; R3 = the table
    PUSH  R1
    MOV   R1, __mm_str_index
    OR    R1, BOXED_ROMSTRING
    CALL  __table_metamethod              ; R0 = __index
    POP   R1
    MOV   R2, R0
    IEQ   R2, BOXED_NIL
    JT    R2, __table_index_miss_done
    MOV   R2, R0
    AND   R2, BOXED_DATA
    IEQ   R2, BOXED_TABLE
    JF    R2, __table_index_miss_fn
    PUSH  R0
    PUSH  R1
    CALL  __builtin_table_get             ; __index[key]
    IADD  SP, 2
    JMP   __table_index_miss_done
__table_index_miss_fn:
    PUSH  R1                              ; (saved)
    PUSH  R1                              ; __index(t, key): key ...
    PUSH  R3                              ; ... then t, the first argument
    MOV   R1, 2
    CALL  __table_call_handler
    IADD  SP, 2
    POP   R1
    JMP   __table_index_miss_done
__table_index_miss_nil:
    MOV   R0, BOXED_NIL
__table_index_miss_done:
    POP   R3
    POP   R2
    RET  

;; __table_newindex (internal): R0 = boxed table, R2 = key, R3 = value, the
;; table having a metatable -> R0 = 1 if its __newindex took the store (the
;; key is absent from the table and __newindex is set: a table -> stored
;; there, with its own metatable; a function -> __newindex(t, key, value)),
;; 0 for an ordinary store. Preserves R1, R4; R2-R3, R5-R13 may change.
    ;@fn __table_newindex clobbers=R0,R2-R3,R5-R13
__table_newindex:
    PUSH  R1
    PUSH  R4
    MOV   R4, R0                          ; R4 = the table
    MOV   R1, R2
    CALL  __table_rawget_rk
    MOV   R1, R0
    IEQ   R1, BOXED_NIL
    JF    R1, __table_newindex_no         ; present: an ordinary store
    MOV   R0, R4
    MOV   R1, __mm_str_newindex
    OR    R1, BOXED_ROMSTRING
    CALL  __table_metamethod
    MOV   R1, R0
    IEQ   R1, BOXED_NIL
    JT    R1, __table_newindex_no
    MOV   R1, R0
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_TABLE
    JF    R1, __table_newindex_fn
    PUSH  R0                              ; __newindex[key] = value
    PUSH  R2
    PUSH  R3
    CALL  __builtin_table_set
    IADD  SP, 3
    JMP   __table_newindex_yes
__table_newindex_fn:
    PUSH  R3                              ; __newindex(t, key, value)
    PUSH  R2
    PUSH  R4
    MOV   R1, 3
    CALL  __table_call_handler
    IADD  SP, 3
__table_newindex_yes:
    MOV   R0, 1
    POP   R4
    POP   R1
    RET  
__table_newindex_no:
    MOV   R0, 0
    POP   R4
    POP   R1
    RET  

;; __table_unary_meta (internal): R0 = a value, R1 = event name -> if R0 is
;; a table whose metatable has a function for the event: R0 = handler(t),
;; R1 = 1; else R1 = 0 and R0 unchanged. Preserves R2; R3-R13 may change.
    ;@fn __table_unary_meta clobbers=R0-R1,R3-R13
__table_unary_meta:
    PUSH  R2
    MOV   R2, R0
    AND   R2, BOXED_DATA
    IEQ   R2, BOXED_TABLE
    JF    R2, __table_unary_meta_no
    MOV   R2, R0
    AND   R2, BOXED_PAYLOAD
    MOV   R2, [R2+4]
    JF    R2, __table_unary_meta_no
    MOV   R2, R0                          ; the table
    CALL  __table_metamethod
    MOV   R1, R0
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_FUNCTION
    JF    R1, __table_unary_meta_restore  ; (a closure has the same tag)
    PUSH  R2
    MOV   R1, 1
    CALL  __table_call_handler
    IADD  SP, 1
    MOV   R1, 1
    POP   R2
    RET  
__table_unary_meta_restore:
    MOV   R0, R2
__table_unary_meta_no:
    MOV   R1, 0
    POP   R2
    RET  
;; ===========================================================================
;; SECTION: STRING OPERATIONS
;; ===========================================================================

;; ===========================================================================
;; Internal Helper: __unbox_string
;; Input:  R0 = NaN-boxed String (RAM or ROM)
;; Output: R0 = Raw Vircon32 Memory Address (Page bit applied if in ROM)
;; Clobbers: R1
;; ===========================================================================
    ;@fn __unbox_string clobbers=R0-R1
__unbox_string:
    MOV   R1, R0
    AND   R1, BOXED_CATEGORY      ; Check Bit 31 (1 = RAM, 0 = ROM) String
    AND   R0, BOXED_PAYLOAD       ; Strip the entire NaN tag (22-bit offset)

    INE   R1, 0                   ; If Bit 31 is non-zero, it is a RAM string
    JT    R1, __unbox_string_end  ; Jump to end (RAM starts at 0x00000000)

    ;; It is a ROM string: Apply Vircon32 Cartridge Page Bit (Bit 29)
    OR    R0, V32_CART_PAGE

__unbox_string_end:
    RET  

;; ---------------------------------------------------------------------------
;; Universal Equality (==): Returns BOXED_TRUE / BOXED_FALSE in R0.
;; (This header used to say "raw integer 1 / 0" -- it never did; both boxed
;; booleans are non-zero, so a caller testing JT R0 always saw "equal".)
;; Incoming Stack: [BP+3] = Left_Val, [BP+2] = Right_Val
;; Handles: bitwise-identical values (fast path), string comparisons, and
;;         numeric comparisons (raw IEEE 754 floats in NaN-boxing scheme)
;; ---------------------------------------------------------------------------
    ;@fn __builtin_eq clobbers=R0-R4
__builtin_eq:
    PUSH  BP
    MOV   BP, SP

    MOV   R1, [BP+3]
    MOV   R2, [BP+2]

    ;; Fast-path: If bitwise identical, they are strictly equal
    IEQ   R1, R2
    JT    R1, __eq_return_true

    ;; --- Check if both operands are raw numbers (not tagged) ---
    ;; In NaN-boxing: numbers are raw floats, other types have BOXED_DATA tag
    MOV   R1, [BP+3]
    MOV   R3, R1
    AND   R3, NAN_VALUE       ; exponent all ones = NaN-boxed (not a number);
    IEQ   R3, NAN_VALUE       ; (BOXED_DATA caught every float >= 2.0 or < 0)
    JF    R3, __eq_check_right_number

    ;; Left is tagged, so not a number - check if it's a string
    JMP   __eq_check_left_string

__eq_check_right_number:
    MOV   R3, R2
    AND   R3, NAN_VALUE       ; exponent all ones = NaN-boxed (not a number);
    IEQ   R3, NAN_VALUE       ; (BOXED_DATA caught every float >= 2.0 or < 0)
    JF    R3, __eq_both_numbers

    ;; Right is tagged, left is not - different types, not equal
    JMP   __eq_return_false

__eq_both_numbers:
    ;; Both operands are raw floats - use float equality
    FEQ   R1, R2
    JT    R1, __eq_return_true
    JMP   __eq_return_false

;; --- String comparison path ---
__eq_check_left_string:
    MOV   R1, [BP+3]
    MOV   R3, R1
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_ROMSTRING
    JT    R3, __eq_left_valid

    MOV   R3, R1
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_RAMSTRING
    JF    R3, __eq_return_false

    ;; FIXED: tag matches RAMSTRING, but nil/true/false/tombstone share
    ;; that tag with payload < 4 -- only payload >= 4 is a real RAM string.
    MOV   R3, R1
    AND   R3, BOXED_PAYLOAD
    ILT   R3, 4
    JT    R3, __eq_return_false

__eq_left_valid:
    ;; Validate RIGHT Operand is a String
    MOV   R3, R2
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_ROMSTRING
    JT    R3, __eq_right_valid

    MOV   R3, R2
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_RAMSTRING
    JF    R3, __eq_return_false

    ;; FIXED: same payload check for the right operand.
    MOV   R3, R2
    AND   R3, BOXED_PAYLOAD
    ILT   R3, 4
    JT    R3, __eq_return_false

__eq_right_valid:
    ;; Unbox both validated string pointers!
    MOV   R0, R1
    CALL  __unbox_string
    PUSH  R0                  ; Save unboxed Left pointer

    MOV   R0, R2
    CALL  __unbox_string
    MOV   R2, R0              ; R2 = Unboxed Right pointer
    POP   R1                  ; R1 = Unboxed Left pointer

__eq_strcmp_loop:
    MOV   R3, [R1]
    MOV   R4, [R2]

    ;; Compare current characters
    INE   R3, R4
    JT    R3, __eq_return_false   ; Characters differ -> strings not equal

    ;; Check for null terminator (0x00)
    MOV   R3, [R1]
    IEQ   R3, 0
    JT    R3, __eq_return_true    ; Both hit null terminator: strings equal!

    ;; Advance pointers to next character
    IADD  R1, 1
    IADD  R2, 1
    JMP   __eq_strcmp_loop

__eq_return_true:
    MOV   R0, BOXED_TRUE          ; Return boxed Boolean True
    MOV   SP, BP                  ; Stack Restore
    POP   BP
    RET  

__eq_return_false:
    MOV   R0, BOXED_FALSE         ; Return boxed Boolean False
    MOV   SP, BP                  ; Stack Restore
    POP   BP
    RET  

;; ---------------------------------------------------------------------------
;; __str_length: R0 = raw string address -> R4 = its length (an integer).
;; Clobbers R0 only. Strings carry no length and are never changed once
;; built, so the length of a LONG string (>= 64 words: the number-to-text
;; scratch buffers, which are rewritten in place, are shorter) is remembered
;; in STRLEN_CACHE -- a loop calling string.byte(s, i) over one big string
;; measures it once, not once per call.
;; ---------------------------------------------------------------------------
    ;@fn __str_length clobbers=R0,R4
__str_length:
    MOV   R4, STRLEN_CACHE
    MOV   R4, [R4]
    IEQ   R4, R0
    JF    R4, __str_length_scan
    MOV   R4, STRLEN_CACHE
    IADD  R4, 1
    MOV   R4, [R4]
    RET  
__str_length_scan:
    PUSH  R1
    PUSH  R5
    MOV   R5, R0                  ; base
    MOV   R1, R0
    MOV   R4, 0
__str_length_loop:
    MOV   R0, [R1]
    JF    R0, __str_length_done
    IADD  R1, 1
    IADD  R4, 1
    JMP   __str_length_loop
__str_length_done:
    MOV   R0, R4
    ILT   R0, 64
    JT    R0, __str_length_ret
    MOV   R0, STRLEN_CACHE
    MOV   [R0], R5
    IADD  R0, 1
    MOV   [R0], R4
__str_length_ret:
    POP   R5
    POP   R1
    RET  

;; ---------------------------------------------------------------------------
;; Length Operator Dispatch (#): Returns length as an IEEE 754 Float in R0 
;; Incoming Stack: [BP+2] = Target Value 
;; ---------------------------------------------------------------------------
;; ===========================================================================
;; Runtime Built-in: __builtin_string_len
;; ABI: Arg 1 at [BP+2] (Stack Parameter), Caller cleans up.
;;      Arg 1 MUST be the BOXED string value -- this routine unboxes it
;;      itself. Callers that pre-unboxed their string and passed the RAW
;;      pointer caused a SECOND unbox here: harmless for ROM strings
;;      (OR-ing the cart page bit back on is idempotent) but a RAM/heap
;;      address got misread as a ROM address, yielding a garbage length
;;      and silently wrong results for any string built at runtime.
;; Returns: R0 = Length of string as a Lua Float.
;; ===========================================================================
    ;@fn __builtin_string_len clobbers=R0-R1
__builtin_string_len:
    PUSH  BP
    MOV   BP, SP

    ;; 1. Fetch argument from caller's stack frame
    ;; [BP+0] is old BP, [BP+1] is Return Address, [BP+2] is Arg 1
    MOV   R0, [BP+2]

    ;; 2. Unbox to get raw hardware address
    ;; (handles RAM vs ROM automatically)
    CALL  __unbox_string

    ;; 3. Length: __str_length scans once and remembers the last long string,
    ;; so `for i = 1, #s` / `i <= #s` over a big string measures it once
    PUSH  R4
    CALL  __str_length
    MOV   R1, R4
    POP   R4

__string_len_done:
    ;; 4. Convert integer count in R1 to a Vircon32 Float in R0
    MOV   R0, R1
    CIF   R0                     ; Cast Integer to Float (Standard Lua number)

    MOV   SP, BP
    POP   BP
    RET  

;; ---------------------------------------------------------------------------
;; Built-in: tostring(), SHARED SCRATCH variant "A".
;;
;; Use instead of __builtin_tostring wherever the resulting string is
;; immediately consumed and never needs to survive as an independent Lua
;; value. Non-float results (nil, true/false, pass-through strings,
;; table/function name constants) are already ROM constants or
;; pass-throughs with no allocation at all, so this only actually changes
;; behavior for the float case -- see __builtin_ftoa_scratch_a for the
;; full rationale. Used by print()'s implicit coercion and
;; __builtin_strcat's LEFT-operand coercion.
;; ---------------------------------------------------------------------------
__builtin_tostring_scratch_a:
    PUSH  BP
    MOV   BP, SP
    MOV   R5, 1                ; mode 1: shared scratch buffer A
    JMP   __tostring_shared_body
    ;; falls straight through into the shared body below

;; ===========================================================================
;; Shared dispatch body -- reached from all three entry points above.
;; R5 holds the mode (0/1/2) selected by whichever entry point was called.
;; None of the primitive/string/table/function checks below touch R1, R3,
;; R4, or R6 in a way that matters across this call, and NONE of them
;; touch R5 at all, so the mode flag survives intact all the way down to
;; the float branch at the bottom, where it's finally read.
;; ===========================================================================
__tostring_shared_body:
    MOV   R1, [BP+2]          ; Load argument

    ;; === PRIMITIVE CHECKS FIRST (exact value matches) ===
    MOV   R6, R1
    IEQ   R6, BOXED_NIL
    JT    R6, __tostring_nil
    MOV   R6, R1
    IEQ   R6, BOXED_FALSE
    JT    R6, __tostring_false
    MOV   R6, R1
    IEQ   R6, BOXED_TRUE
    JT    R6, __tostring_true

    ;; === STRING CHECKS ===
    ;; Pass through ROM Strings unchanged
    MOV   R3, R1
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_ROMSTRING
    JT    R3, __tostring_passthrough

    ;; RAM strings: MUST have tag=BOXED_RAMSTRING AND payload >= 4
    MOV   R3, R1
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_RAMSTRING
    JF    R3, __tostring_check_other  ; Not RAM string → check other types

    MOV   R4, R1
    AND   R4, BOXED_PAYLOAD
    ILT   R4, 4
    JT    R4, __tostring_check_other  ; Payload < 4 → not a valid RAM string
    JMP   __tostring_passthrough      ; Valid RAM string → pass through

__tostring_check_other:
    ;; Check for Table
    MOV   R3, R1
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_TABLE
    JT    R3, __tostring_table

    ;; Check for Function
    MOV   R3, R1
    AND   R3, BOXED_DATA
    IEQ   R3, BOXED_FUNCTION
    JT    R3, __tostring_function

    ;; --- Fall through: it's a float. Dispatch to the correct ftoa ---
    ;; --- variant based on the mode this entry point selected.     ---
    MOV   R6, R5
    IEQ   R6, 1
    JT    R6, __tostring_use_scratch_a
    MOV   R6, R5
    IEQ   R6, 2
    JT    R6, __tostring_use_scratch_b

    ;; mode 0: normal malloc'd, persistent buffer
    PUSH  R1
    MOV   R0, -1
    PUSH  R0             ; default precision (6 digits, or omitted if whole)
    CALL  __builtin_ftoa
    IADD  SP, 2
    JMP   __tostring_float_done

__tostring_use_scratch_a:
    PUSH  R1
    MOV   R0, -1
    PUSH  R0
    CALL  __builtin_ftoa_scratch_a
    IADD  SP, 2
    JMP   __tostring_float_done

__tostring_use_scratch_b:
    PUSH  R1
    MOV   R0, -1
    PUSH  R0
    CALL  __builtin_ftoa_scratch_b
    IADD  SP, 2
    ;; falls straight through

__tostring_float_done:
    OR    R0, BOXED_RAMSTRING
    JMP   __tostring_done

__tostring_nil:
    MOV   R0, __const_str_nil
    OR    R0, BOXED_ROMSTRING
    JMP   __tostring_done

__tostring_false:
    MOV   R0, __const_str_false
    OR    R0, BOXED_ROMSTRING
    JMP   __tostring_done

__tostring_true:
    MOV   R0, __const_str_true
    OR    R0, BOXED_ROMSTRING
    JMP   __tostring_done

__tostring_passthrough:
    MOV   R0, R1
    MOV   SP, BP
    POP   BP
    RET  

__tostring_table:
    MOV   R0, R1                 ; a metatable's __tostring answers first
    MOV   R1, __mm_str_tostring
    OR    R1, BOXED_ROMSTRING
    CALL  __table_unary_meta
    JF    R1, __tostring_table_plain
    MOV   SP, BP
    POP   BP
    RET  
__tostring_table_plain:
    MOV   R0, __const_str_table  ; Load result directly
    OR    R0, BOXED_ROMSTRING
    MOV   SP, BP                 ; Restore stack
    POP   BP
    RET                                 ; Return to caller

__tostring_function:
    MOV   R0, __const_str_function  ; Load result directly
    OR    R0, BOXED_ROMSTRING       ; FIXED: was BOXED_FUNCTION
    MOV   SP, BP                 ; Restore stack
    POP   BP
    RET                                 ; Return to caller

__tostring_done:
    MOV   SP, BP
    POP   BP
    RET  

;; ---------------------------------------------------------------------------
;; Built-in: Float to ASCII (Full Floating Point Support)
;; Incoming Stack: [BP+3] = Raw IEEE754 Float (value to convert)
;;                 [BP+2] = Precision (raw hardware integer). Pass -1 for
;;                          "default" behavior (existing tostring() behavior):
;;                          6 fractional digits, but the decimal point and all
;;                          fractional digits are omitted entirely when the
;;                          value is a whole number. Pass 0..N for an explicit
;;                          precision (printf "%.Nf" semantics): the value is
;;                          ROUNDED (not truncated) to N fractional digits,
;;                          the decimal point + digits are always printed
;;                          unless N==0, and rounding correctly carries into
;;                          the integer part (e.g. ftoa(9.999, 2) -> "10.00").
;;                          Precision is clamped to a max of 17.
;; Returns: R0 = Raw Heap Pointer to null-terminated ASCII string
;; Registers: R0-R13 (R14/BP and R15/SP preserved)
;;
;; This allocates a FRESH 48-word heap block on every call (the unused
;; tail is given back at __ftoa_terminate, so the string keeps only its
;; length + 1 words) -- correct and necessary when the resulting string genuinely becomes a
;; Lua value the program may keep (e.g. tostring()'s return value). Where
;; the result is instead immediately copied elsewhere or displayed and
;; never needed again, use __builtin_ftoa_scratch_a or _scratch_b below
;; instead -- see their own header comments for the rationale.
;; ---------------------------------------------------------------------------
__builtin_ftoa:
    PUSH  BP
    MOV   BP, SP

    ;; --- Allocate buffer ---
    ;; 48 words: sign + integer digits + '.' + up to 17 (clamped) frac digits
    ;; + null, with headroom. (Was 32; bumped since precision can now be large.)
    MOV   R0, 48
    PUSH  R0
    CALL  __malloc
    IADD  SP, 1

    MOV   R4, R0
    IEQ   R4, 0
    JT    R4, __oom_handler

    MOV   R2, R0                 ; R2 = locked-in base pointer
    JMP   __ftoa_shared_body

;; ---------------------------------------------------------------------------
;; Built-in: Float to ASCII, SHARED SCRATCH variant "A".
;;
;; Use instead of __builtin_ftoa wherever the resulting string is
;; immediately consumed (copied elsewhere, or displayed) and never needs
;; to survive as an independent, addressable Lua value in its own right.
;; Currently used by: string.format()'s numeric specifiers, print()'s
;; implicit number-to-string coercion, and __builtin_strcat's LEFT-operand
;; coercion. Each of these only ever needs ONE buffer alive at a time --
;; every result is fully copied out or displayed before the next coercion
;; can happen -- so sharing this one buffer across all three is safe.
;;
;; Costs exactly one 48-word allocation for the ENTIRE run of the cart --
;; made once, on the first call, and reused forever after -- instead of a
;; fresh 48-word block that becomes permanently unreachable garbage on
;; every single call. This runtime has no garbage collector, so that
;; memory could never be reclaimed any other way: a HUD that calls
;; string.format() or print() with a number once per frame (completely
;; ordinary for a TIC-80 cart) would otherwise exhaust available RAM
;; within minutes of continuous play.
;;
;; Incoming Stack / Returns / Registers: identical to __builtin_ftoa,
;; EXCEPT the returned pointer is the SAME shared buffer every time -- the
;; caller must finish using it (copy it out, or display it) before this
;; routine (or its indirect callers, e.g. __builtin_tostring_scratch_a) is
;; called again.
;; ---------------------------------------------------------------------------
__builtin_ftoa_scratch_a:
    PUSH  BP
    MOV   BP, SP

    MOV   R0, [FTOA_SCRATCH_PTR_A]
    IEQ   R0, 0
    JF    R0, __ftoa_scratch_a_have_buffer

    ;; First call ever: allocate the shared buffer once, exactly as
    ;; __builtin_ftoa does, and cache its address for every future call.
    MOV   R0, 48
    PUSH  R0
    CALL  __malloc_owned
    IADD  SP, 1

    MOV   R4, R0
    IEQ   R4, 0
    JT    R4, __oom_handler

    MOV   [FTOA_SCRATCH_PTR_A], R0

__ftoa_scratch_a_have_buffer:
    MOV   R2, [FTOA_SCRATCH_PTR_A]
    JMP   __ftoa_shared_body

;; ---------------------------------------------------------------------------
;; Built-in: Float to ASCII, SHARED SCRATCH variant "B" -- a SECOND,
;; independent scratch buffer.
;;
;; Exists only because __builtin_strcat needs two coerced operands to
;; remain valid simultaneously: strcat measures BOTH operand lengths
;; before allocating its own final buffer, so if both sides need
;; coercing, the left-coerced string (built via scratch buffer "A") must
;; remain valid while the right side is being coerced too -- reusing
;; buffer "A" for the right side as well would silently overwrite the
;; left operand's still-needed content. Used ONLY by __builtin_strcat's
;; RIGHT-operand coercion.
;;
;; Otherwise identical in every respect to __builtin_ftoa_scratch_a.
;; ---------------------------------------------------------------------------
__builtin_ftoa_scratch_b:
    PUSH  BP
    MOV   BP, SP

    MOV   R0, [FTOA_SCRATCH_PTR_B]
    IEQ   R0, 0
    JF    R0, __ftoa_scratch_b_have_buffer

    MOV   R0, 48
    PUSH  R0
    CALL  __malloc_owned
    IADD  SP, 1

    MOV   R4, R0
    IEQ   R4, 0
    JT    R4, __oom_handler

    MOV   [FTOA_SCRATCH_PTR_B], R0

__ftoa_scratch_b_have_buffer:
    MOV   R2, [FTOA_SCRATCH_PTR_B]
    ;; falls straight through into the shared body below

;; ===========================================================================
;; Shared conversion body -- reached from all three entry points above via
;; JMP/fallthrough, each having set R2 to that variant's buffer base
;; pointer first. Everything from here down is UNCHANGED from the
;; original __builtin_ftoa's own conversion algorithm.
;; ===========================================================================
__ftoa_shared_body:
    MOV   R9, R2                 ; R9 = write head

    MOV   R3, [BP+3]             ; R3 = value
    MOV   R8, [BP+2]             ; R8 = requested precision (-1 = default)

    ;; --- Clamp precision to 17 so a pathological caller can't overflow the buffer ---
    MOV   R4, R8
    INE   R4, -1
    JF    R4, __ftoa_precision_clamped   ; precision == -1 -> nothing to clamp
    MOV   R4, R8
    IGT   R4, 17
    JF    R4, __ftoa_precision_clamped   ; precision <= 17 -> nothing to clamp
    MOV   R8, 17
__ftoa_precision_clamped:

    ;; --- Sign ---
    MOV   R4, R3
    FLT   R4, 0.0
    JF    R4, __ftoa_positive
    MOV   R5, 45                 ; ASCII '-'
    MOV   [R9], R5
    IADD  R9, 1
    FABS  R3
    JMP   __ftoa_extract_int
__ftoa_positive:
__ftoa_extract_int:
    MOV   R4, R3
    CFI   R4                     ; truncate toward zero
    MOV   R7, R4                 ; R7 = integer part (may still be bumped by rounding)

    MOV   R6, R3
    CFI   R6
    CIF   R6
    MOV   R5, R3
    FSUB  R5, R6                 ; R5 = fractional part (0 <= R5 < 1)

    ;; --- Decide effective precision ---
    MOV   R12, R8                ; R12 = effective precision digit count
    MOV   R4, R8
    INE   R4, -1
    JT    R4, __ftoa_precision_explicit

    ;; --- Default mode: 6 digits, but omit '.' entirely if negligible ---
    MOV   R12, 6
    MOV   R6, R5
    MOV   R4, 0.000001
    FLT   R6, R4
    JF    R6, __ftoa_scale_and_round     ; fraction not negligible -> format it
    JMP   __ftoa_write_int_only           ; whole number in default mode -> skip '.'

__ftoa_precision_explicit:
    MOV   R4, R12
    IEQ   R4, 0
    JF    R4, __ftoa_scale_and_round
    ;; precision == 0: round to nearest integer, no '.' at all (printf %.0f)
    MOV   R6, R5
    MOV   R4, 0.5
    FLT   R6, R4
    JT    R6, __ftoa_write_int_only       ; frac < 0.5, no rounding needed
    IADD  R7, 1                            ; round the integer part up
    JMP   __ftoa_write_int_only

    ;; ==========================================================
    ;; Scale fraction by 10^precision and round-half-up
    ;; ==========================================================
__ftoa_scale_and_round:
    MOV   R6, 1.0                ; R6 = running power-of-ten (float)
    MOV   R13, 1                  ; R13 = running power-of-ten (integer)
    MOV   R4, R12                 ; R4 = countdown
__ftoa_pow10_loop:
    MOV   R11, R4                 ; compare a COPY -- IEQ is destructive and R4 must survive
    IEQ   R11, 0
    JT    R11, __ftoa_pow10_done
    MOV   R10, 10.0
    FMUL  R6, R10
    MOV   R10, 10
    IMUL  R13, R10
    IADD  R4, -1
    JMP   __ftoa_pow10_loop
__ftoa_pow10_done:

    MOV   R4, R5
    FMUL  R4, R6                  ; R4 = frac * 10^precision
    MOV   R10, 0.5
    FADD  R4, R10                 ; round-half-up
    CFI   R4                      ; R4 = rounded fractional digits (integer)

    ;; --- Carry: rounding pushed the fraction up to a whole unit ---
    MOV   R6, R4
    IGE   R6, R13
    JF    R6, __ftoa_push_frac
    IADD  R7, 1                   ; carry into the integer part
    MOV   R4, 0                   ; fractional digits reset to zero
__ftoa_push_frac:
    PUSH  R4                      ; save rounded fractional digits across int-write
    PUSH  R12                     ; save precision digit count across int-write
    MOV   R4, 1
    PUSH  R4                      ; has_fraction = 1
    JMP   __ftoa_write_int_common

__ftoa_write_int_only:
    MOV   R4, 0
    PUSH  R4                      ; dummy fractional digits (unused)
    PUSH  R4                      ; dummy precision (unused)
    PUSH  R4                      ; has_fraction = 0
    JMP   __ftoa_write_int_common

    ;; ==========================================================
    ;; Shared: write integer digits (destroys R7; R4/R5/R6/R10-R13 free
    ;; to use as scratch here, since the real fraction data is on the stack)
    ;; ==========================================================
__ftoa_write_int_common:
    MOV   R6, R7
    INE   R6, 0
    JT    R6, __ftoa_int_nonzero

    MOV   R6, 48                  ; ASCII '0'
    MOV   [R9], R6
    IADD  R9, 1
    JMP   __ftoa_int_digits_done

__ftoa_int_nonzero:
    MOV   R6, R9                  ; R6 = start of integer digits (for reversal)
__ftoa_int_loop:
    MOV   R5, R7
    INE   R5, 0
    JF    R5, __ftoa_reverse_int

    MOV   R5, R7
    IMOD  R5, 10
    IADD  R5, 48
    MOV   [R9], R5
    IADD  R9, 1
    IDIV  R7, 10
    JMP   __ftoa_int_loop

__ftoa_reverse_int:
    MOV   R10, R6
    MOV   R11, R9
    ISUB  R11, 1
__ftoa_reverse_int_loop:
    MOV   R5, R10
    IGE   R5, R11
    JT    R5, __ftoa_int_digits_done

    MOV   R12, [R10]
    MOV   R13, [R11]
    MOV   [R10], R13
    MOV   [R11], R12

    IADD  R10, 1
    ISUB  R11, 1
    JMP   __ftoa_reverse_int_loop
__ftoa_int_digits_done:

    ;; --- Restore the fraction data, decide whether it's needed ---
    POP   R6                      ; has_fraction flag
    POP   R12                     ; precision digit count
    POP   R4                      ; rounded fractional digits
    INE   R6, 0
    JF    R6, __ftoa_done         ; has_fraction == 0 -> done, no '.' at all

    ;; --- Write decimal point ---
    MOV   R6, 46                  ; ASCII '.'
    MOV   [R9], R6
    IADD  R9, 1

    ;; --- Write exactly R12 fractional digits (LSB-first, then reverse) ---
    MOV   R1, R9                  ; R1 = start of fractional digits (for reversal)
    MOV   R6, R12                 ; R6 = digit countdown
__ftoa_extract_frac:
    MOV   R11, R6                 ; compare a COPY -- IEQ is destructive and R6 must survive
    IEQ   R11, 0
    JT    R11, __ftoa_reverse_frac

    MOV   R10, R4
    IMOD  R10, 10
    IADD  R10, 48
    MOV   [R9], R10
    IADD  R9, 1
    IDIV  R4, 10
    ISUB  R6, 1
    JMP   __ftoa_extract_frac

__ftoa_reverse_frac:
    MOV   R10, R1
    MOV   R11, R9
    ISUB  R11, 1
__ftoa_reverse_frac_loop:
    MOV   R5, R10
    IGE   R5, R11
    JT    R5, __ftoa_done

    MOV   R12, [R10]
    MOV   R13, [R11]
    MOV   [R10], R13
    MOV   [R11], R12

    IADD  R10, 1
    ISUB  R11, 1
    JMP   __ftoa_reverse_frac_loop

__ftoa_done:
    ;; Default mode (precision -1) formats like Lua's %.14g as far as float32
    ;; allows: no trailing zeros ("0.5", not "0.500000"; "2.25", not
    ;; "2.250000"), and no '.' when rounding left nothing after it. Only
    ;; applied when a '.' was actually written, so "100" keeps its zeros.
    MOV   R10, [BP+2]
    IEQ   R10, -1
    JF    R10, __ftoa_terminate
    MOV   R10, R2
__ftoa_find_dot:
    MOV   R11, R10
    IGE   R11, R9
    JT    R11, __ftoa_terminate       ; no '.' -> nothing to trim
    MOV   R11, [R10]
    IEQ   R11, 46
    JT    R11, __ftoa_trim_zeros
    IADD  R10, 1
    JMP   __ftoa_find_dot
__ftoa_trim_zeros:
    MOV   R10, R9
    ISUB  R10, 1                      ; last written char
    MOV   R11, [R10]
    IEQ   R11, 48                     ; '0'?
    JF    R11, __ftoa_trim_dot
    MOV   R9, R10
    JMP   __ftoa_trim_zeros
__ftoa_trim_dot:
    MOV   R11, [R10]
    IEQ   R11, 46                     ; bare '.' left?
    JF    R11, __ftoa_terminate
    MOV   R9, R10
__ftoa_terminate:
    MOV   R10, 0
    MOV   [R9], R10               ; null terminator

    ;; A fresh buffer (__builtin_ftoa: tostring() and friends, not the two
    ;; shared scratch buffers) gives back what the text did not use -- 48
    ;; words were taken for the longest possible text, "12.5" needs 5. Was
    ;; 48 words of garbage on every tostring(number).
    MOV   R10, [FTOA_SCRATCH_PTR_A]
    IEQ   R10, R2
    JT    R10, __ftoa_tail_done
    MOV   R10, [FTOA_SCRATCH_PTR_B]
    IEQ   R10, R2
    JT    R10, __ftoa_tail_done
    MOV   R10, R9
    IADD  R10, 1                  ; R10 = first unused word
    MOV   R11, R2
    IADD  R11, 48                 ; R11 = end of the buffer
    MOV   R12, [HEAP_POINTER]
    IEQ   R12, R11
    JF    R12, __ftoa_free_tail
    MOV   [HEAP_POINTER], R10     ; the newest block: just lower the heap top
    JMP   __ftoa_tail_done
__ftoa_free_tail:
    ISUB  R11, R10                ; it came from a free list: free the tail
    PUSH  R10
    PUSH  R11
    CALL  __mfree
    IADD  SP, 2
__ftoa_tail_done:
    MOV   R0, R2                  ; return base pointer
    MOV   SP, BP
    POP   BP
    RET  

;; ---------------------------------------------------------------------------
;; __builtin_string_to_number(v): Lua tonumber(v), single-argument form.
;; Incoming Stack: [BP+2] = v (any boxed Lua value)
;; Returns: R0 = boxed result -- v unchanged if it was already a number,
;; the parsed number if v was a string that parses cleanly as one of this
;; language's own numeric-literal forms (decimal with optional fraction,
;; leading-dot decimal, 0x/0X hex integer -- the SAME set the lexer
;; itself accepts, nothing more), or BOXED_NIL for anything else
;; (non-string/non-number input, or a string with leftover non-whitespace
;; garbage after the number).
;;
;; SCOPE: no exponent notation, no explicit-base second argument, no
;; fractional/exponent hex ("0x1p4") -- matches the lexer's own grammar.
;; ---------------------------------------------------------------------------
    ;@fn __builtin_string_to_number clobbers=R0-R8
__builtin_string_to_number:
    PUSH  BP
    MOV   BP, SP

    MOV   R0, [BP+2]

    ;; --- Already a number? Return unchanged. A genuine Lua float never
    ;; matches the NaN-tag pattern every non-number value is built from. ---
    MOV   R1, R0
    AND   R1, NAN_VALUE
    IEQ   R1, NAN_VALUE
    JF    R1, __ton_already_number

    ;; --- Not a number. Must be a real STRING to proceed. ---
    MOV   R1, R0
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_ROMSTRING
    JT    R1, __ton_is_string

    MOV   R1, R0
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_RAMSTRING
    JF    R1, __ton_not_convertible

    MOV   R1, R0
    AND   R1, BOXED_PAYLOAD
    ILT   R1, 4
    JT    R1, __ton_not_convertible

__ton_is_string:
    CALL  __unbox_string          ; R0 = raw char pointer

__ton_skip_leading_ws:
    MOV   R1, [R0]
    MOV   R2, R1
    IEQ   R2, 32                  ; ' '
    JT    R2, __ton_ws_leading_advance
    MOV   R2, R1
    IEQ   R2, 9                    ; '\t'
    JT    R2, __ton_ws_leading_advance
    MOV   R2, R1
    IEQ   R2, 13                    ; '\r'
    JT    R2, __ton_ws_leading_advance
    MOV   R2, R1
    IEQ   R2, 10                     ; '\n'
    JF    R2, __ton_check_sign
__ton_ws_leading_advance:
    IADD  R0, 1
    JMP   __ton_skip_leading_ws

    ;; --- Optional leading sign ---
__ton_check_sign:
    MOV   R3, 0                   ; R3 = is_negative flag
    MOV   R1, [R0]
    MOV   R2, R1
    IEQ   R2, 45                    ; '-'
    JT    R2, __ton_sign_negative
    MOV   R2, R1
    IEQ   R2, 43                    ; '+'
    JF    R2, __ton_check_hex_prefix
    IADD  R0, 1
    JMP   __ton_check_hex_prefix
__ton_sign_negative:
    MOV   R3, 1
    IADD  R0, 1

    ;; --- Optional "0x"/"0X" prefix -> integer hex path ---
__ton_check_hex_prefix:
    MOV   R1, [R0]
    MOV   R2, R1
    IEQ   R2, 48                    ; '0'
    JF    R2, __ton_decimal
    MOV   R1, [R0+1]
    MOV   R2, R1
    IEQ   R2, 120                    ; 'x'
    JT    R2, __ton_hex_start
    MOV   R2, R1
    IEQ   R2, 88                      ; 'X'
    JF    R2, __ton_decimal
__ton_hex_start:
    IADD  R0, 2
    MOV   R4, 0                       ; R4 = accumulated value (float)
    MOV   R5, 0                        ; R5 = digit-seen count
__ton_hex_digit_loop:
    MOV   R1, [R0]

    MOV   R2, R1
    ISUB  R2, 48
    MOV   R6, R2
    ILT   R6, 0
    JT    R6, __ton_hex_try_upper
    MOV   R6, R2
    IGT   R6, 9
    JT    R6, __ton_hex_try_upper
    JMP   __ton_hex_digit_value_ready

__ton_hex_try_upper:
    MOV   R2, R1
    ISUB  R2, 65                 ; 'A'
    MOV   R6, R2
    ILT   R6, 0
    JT    R6, __ton_hex_try_lower
    MOV   R6, R2
    IGT   R6, 5
    JT    R6, __ton_hex_try_lower
    IADD  R2, 10
    JMP   __ton_hex_digit_value_ready

__ton_hex_try_lower:
    MOV   R2, R1
    ISUB  R2, 97                  ; 'a'
    MOV   R6, R2
    ILT   R6, 0
    JT    R6, __ton_hex_digit_loop_done
    MOV   R6, R2
    IGT   R6, 5
    JT    R6, __ton_hex_digit_loop_done
    IADD  R2, 10

__ton_hex_digit_value_ready:
    CIF   R2
    MOV   R7, 16.0
    FMUL  R4, R7
    FADD  R4, R2
    IADD  R5, 1
    IADD  R0, 1
    JMP   __ton_hex_digit_loop

__ton_hex_digit_loop_done:
    MOV   R6, R5
    IEQ   R6, 0
    JT    R6, __ton_fail            ; "0x" with no digits after -> malformed
    JMP   __ton_finish_check_trailing

    ;; --- Decimal path: optional integer part, optional fractional part ---
__ton_decimal:
    MOV   R4, 0                     ; R4 = accumulated value (float)
    MOV   R5, 0                      ; R5 = digit-seen count (int + frac combined)
__ton_decimal_int_loop:
    MOV   R1, [R0]
    MOV   R2, R1
    ISUB  R2, 48
    MOV   R6, R2
    ILT   R6, 0
    JT    R6, __ton_decimal_int_done
    MOV   R6, R2
    IGT   R6, 9
    JT    R6, __ton_decimal_int_done

    CIF   R2
    MOV   R7, 10.0
    FMUL  R4, R7
    FADD  R4, R2
    IADD  R5, 1
    IADD  R0, 1
    JMP   __ton_decimal_int_loop

__ton_decimal_int_done:
    MOV   R1, [R0]
    MOV   R2, R1
    IEQ   R2, 46                    ; '.'
    JF    R2, __ton_decimal_done

    IADD  R0, 1
    MOV   R8, 10.0                    ; R8 = running divisor
__ton_decimal_frac_loop:
    MOV   R1, [R0]
    MOV   R2, R1
    ISUB  R2, 48
    MOV   R6, R2
    ILT   R6, 0
    JT    R6, __ton_decimal_done
    MOV   R6, R2
    IGT   R6, 9
    JT    R6, __ton_decimal_done

    CIF   R2
    MOV   R7, R2
    FDIV  R7, R8
    FADD  R4, R7
    MOV   R7, 10.0
    FMUL  R8, R7
    IADD  R5, 1
    IADD  R0, 1
    JMP   __ton_decimal_frac_loop

__ton_decimal_done:
    MOV   R6, R5
    IEQ   R6, 0
    JT    R6, __ton_fail             ; no digits at all -- bare sign/whitespace/empty

    ;; --- Shared tail: skip trailing whitespace, confirm clean end-of-string ---
__ton_finish_check_trailing:
__ton_skip_trailing_ws:
    MOV   R1, [R0]
    MOV   R2, R1
    IEQ   R2, 32
    JT    R2, __ton_ws_trailing_advance
    MOV   R2, R1
    IEQ   R2, 9
    JT    R2, __ton_ws_trailing_advance
    MOV   R2, R1
    IEQ   R2, 13
    JT    R2, __ton_ws_trailing_advance
    MOV   R2, R1
    IEQ   R2, 10
    JF    R2, __ton_check_terminator
__ton_ws_trailing_advance:
    IADD  R0, 1
    JMP   __ton_skip_trailing_ws

__ton_check_terminator:
    MOV   R1, [R0]
    MOV   R2, R1
    IEQ   R2, 0
    JF    R2, __ton_fail             ; leftover garbage after the number

    MOV   R6, R3
    IEQ   R6, 0
    JT    R6, __ton_return_positive
    MOV   R7, -1.0
    FMUL  R4, R7
__ton_return_positive:
    MOV   R0, R4
    MOV   SP, BP
    POP   BP
    RET  

__ton_fail:
__ton_not_convertible:
    MOV   R0, BOXED_NIL
    MOV   SP, BP
    POP   BP
    RET  

__ton_already_number:
    MOV   SP, BP
    POP   BP
    RET  

;; ===========================================================================
;; Built-in: string.sub(s, i [, j])
;; Incoming Stack: [BP+2] = string, [BP+3] = start index i (1-based Lua
;;                 float, may be negative -- negative counts from the end),
;;                 [BP+4] = end index j (same rules), or BOXED_NIL to
;;                 default to the end of the string (Lua's j = -1).
;; Returns: R0 = new string (boxed RAM string). Out-of-range indices are
;;          clamped, not errors, matching Lua semantics. i > j (after
;;          normalization) returns an empty string.
;; Clobbers: R0-R8
;; ===========================================================================
    ;@fn __builtin_string_sub clobbers=R0-R8
__builtin_string_sub:
    PUSH  BP
    MOV   BP, SP

    ;; --- Step 1: Unbox string, compute length ---
    MOV   R0, [BP+2]
    CALL  __unbox_string
    MOV   R1, R0               ; R1 = unboxed string pointer (persist)

    PUSH  R1
    MOV   R0, [BP+2]           ; Arg 1: the BOXED string (NOT the pre-unboxed
    PUSH  R0                   ; pointer in R1 -- see string_len's header)
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R4, R0
    CFI   R4                   ; R4 = length (integer)
    POP   R1                   ; restore string pointer

    ;; --- Step 2: Load & normalize start index i (required, 1-based) ---
    MOV   R6, [BP+3]
    CFI   R6                   ; R6 = i (raw integer, may be negative or 0)

    MOV   R5, R6
    ILT   R5, 0
    JF    R5, __string_sub_i_norm_done
    MOV   R5, R4
    IADD  R5, R6
    IADD  R5, 1
    MOV   R6, R5
__string_sub_i_norm_done:
    MOV   R5, R6
    ILT   R5, 1
    JF    R5, __string_sub_j_load
    MOV   R6, 1

    ;; --- Step 3: Load & normalize end index j (optional, defaults to len) ---
__string_sub_j_load:
    MOV   R7, [BP+4]
    MOV   R5, R7
    IEQ   R5, BOXED_NIL
    JT    R5, __string_sub_j_default

    MOV   R7, [BP+4]            ; reload -- IEQ above only clobbered R5
    CFI   R7

    MOV   R5, R7
    ILT   R5, 0
    JF    R5, __string_sub_j_clamp
    MOV   R5, R4
    IADD  R5, R7
    IADD  R5, 1
    MOV   R7, R5
    JMP   __string_sub_j_clamp

__string_sub_j_default:
    MOV   R7, R4

__string_sub_j_clamp:
    MOV   R5, R7
    IGT   R5, R4
    JF    R5, __string_sub_range_check
    MOV   R7, R4

    ;; --- Step 4: If i > j after normalization, result is empty ---
__string_sub_range_check:
    MOV   R5, R6
    IGT   R5, R7
    JT    R5, __string_sub_empty

    ;; --- Step 5: Allocate result buffer and copy [i-1, j-1] inclusive ---
    MOV   R8, R7
    ISUB  R8, R6
    IADD  R8, 1                 ; R8 = count of chars to copy = j - i + 1
    MOV   R2, R8
    IADD  R2, 1                 ; +1 for null terminator

    ;; __malloc clobbers R0-R3 and R6. R1 (string pointer) and R6 (start
    ;; index) are both read again after this call, so both are preserved.
    PUSH  R1
    PUSH  R6
    PUSH  R2
    CALL  __malloc
    IADD  SP, 1
    MOV   R3, R0                 ; R3 = destination heap pointer
    POP   R6                     ; restore start index
    POP   R1                     ; restore string pointer

    ;; OOM check via scratch register R2 -- R2 is free here (its only
    ;; earlier use was as the malloc size argument, already consumed by
    ;; the call above). R3 must stay untouched: "MOV R5, R3" below needs
    ;; the real heap pointer, not a 0/1 comparison result.
    MOV   R2, R3
    IEQ   R2, 0
    JT    R2, __string_sub_oom

    MOV   R2, R1                 ; R2 = read pointer = string base + (i-1)
    IADD  R2, R6
    ISUB  R2, 1

    MOV   R5, R3                 ; R5 = write pointer

__string_sub_copy_loop:
    MOV   R6, R8                 ; scratch copy -- IEQ is destructive
    IEQ   R6, 0
    JT    R6, __string_sub_copy_done
    MOV   R6, [R2]
    MOV   [R5], R6
    IADD  R2, 1
    IADD  R5, 1
    ISUB  R8, 1
    JMP   __string_sub_copy_loop

__string_sub_copy_done:
    MOV   R6, 0
    MOV   [R5], R6                ; null terminator
    MOV   R0, R3
    OR    R0, BOXED_RAMSTRING
    JMP   __string_sub_done

__string_sub_empty:
    ;; No registers need to survive the CALL itself, but R3 (the heap
    ;; pointer) IS needed after the OOM check below -- same fix applies.
    MOV   R3, 1
    PUSH  R3
    CALL  __malloc
    IADD  SP, 1
    MOV   R3, R0

    MOV   R2, R3
    IEQ   R2, 0
    JT    R2, __string_sub_oom

    MOV   R6, 0
    MOV   [R3], R6
    MOV   R0, R3
    OR    R0, BOXED_RAMSTRING
    JMP   __string_sub_done

__string_sub_oom:
    MOV   R0, BOXED_NIL

__string_sub_done:
    MOV   SP, BP
    POP   BP
    RET  


;; ===========================================================================
;; Built-in: string.upper(s)
;; Incoming Stack: [BP+2] = string
;; Returns: R0 = new string (boxed RAM string), same length as input, with
;;          ASCII 'a'-'z' converted to 'A'-'Z'. Non-letter bytes pass
;;          through unchanged.
;; Clobbers: R0-R6
;; ===========================================================================
    ;@fn __builtin_string_upper clobbers=R0-R6
__builtin_string_upper:
    PUSH  BP
    MOV   BP, SP

    MOV   R0, [BP+2]
    CALL  __unbox_string
    MOV   R1, R0                ; R1 = source string pointer (persist)

    PUSH  R1
    MOV   R0, [BP+2]           ; Arg 1: the BOXED string (NOT the pre-unboxed
    PUSH  R0                   ; pointer in R1 -- see string_len's header)
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R4, R0
    CFI   R4
    POP   R1

    MOV   R2, R4
    IADD  R2, 1

    ;; __malloc clobbers R0-R3 and R6. R1 (source pointer) is read again
    ;; after this call, so it's preserved.
    PUSH  R1
    PUSH  R2
    CALL  __malloc
    IADD  SP, 1
    MOV   R3, R0                 ; R3 = destination heap pointer
    POP   R1                     ; restore source pointer

    ;; OOM check via scratch register R6 -- R6 is unused until inside the
    ;; loop below, so it's free here. R3 must stay untouched: "MOV R5, R3"
    ;; below needs the real heap pointer.
    MOV   R6, R3
    IEQ   R6, 0
    JT    R6, __string_upper_oom

    MOV   R2, R1                 ; R2 = read pointer
    MOV   R5, R3                 ; R5 = write pointer

__string_upper_loop:
    MOV   R0, [R2]
    MOV   R6, R0
    IEQ   R6, 0
    JT    R6, __string_upper_done_copy

    MOV   R6, R0
    ILT   R6, 97
    JT    R6, __string_upper_write
    MOV   R6, R0
    IGT   R6, 122
    JT    R6, __string_upper_write

    ISUB  R0, 32

__string_upper_write:
    MOV   [R5], R0
    IADD  R2, 1
    IADD  R5, 1
    JMP   __string_upper_loop

__string_upper_done_copy:
    MOV   R0, 0
    MOV   [R5], R0
    MOV   R0, R3
    OR    R0, BOXED_RAMSTRING
    JMP   __string_upper_finish

__string_upper_oom:
    MOV   R0, BOXED_NIL

__string_upper_finish:
    MOV   SP, BP
    POP   BP
    RET  


;; ===========================================================================
;; Built-in: string.lower(s)
;; Incoming Stack: [BP+2] = string
;; Returns: R0 = new string (boxed RAM string), same length as input, with
;;          ASCII 'A'-'Z' converted to 'a'-'z'. Non-letter bytes pass
;;          through unchanged.
;; Clobbers: R0-R6
;; ===========================================================================
    ;@fn __builtin_string_lower clobbers=R0-R6
__builtin_string_lower:
    PUSH  BP
    MOV   BP, SP

    MOV   R0, [BP+2]
    CALL  __unbox_string
    MOV   R1, R0

    PUSH  R1
    MOV   R0, [BP+2]           ; Arg 1: the BOXED string (NOT the pre-unboxed
    PUSH  R0                   ; pointer in R1 -- see string_len's header)
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R4, R0
    CFI   R4
    POP   R1

    MOV   R2, R4
    IADD  R2, 1

    PUSH  R1
    PUSH  R2
    CALL  __malloc
    IADD  SP, 1
    MOV   R3, R0
    POP   R1

    ;; Same fix as string.upper -- scratch register R6 for the OOM check.
    MOV   R6, R3
    IEQ   R6, 0
    JT    R6, __string_lower_oom

    MOV   R2, R1
    MOV   R5, R3

__string_lower_loop:
    MOV   R0, [R2]
    MOV   R6, R0
    IEQ   R6, 0
    JT    R6, __string_lower_done_copy

    MOV   R6, R0
    ILT   R6, 65
    JT    R6, __string_lower_write
    MOV   R6, R0
    IGT   R6, 90
    JT    R6, __string_lower_write

    IADD  R0, 32

__string_lower_write:
    MOV   [R5], R0
    IADD  R2, 1
    IADD  R5, 1
    JMP   __string_lower_loop

__string_lower_done_copy:
    MOV   R0, 0
    MOV   [R5], R0
    MOV   R0, R3
    OR    R0, BOXED_RAMSTRING
    JMP   __string_lower_finish

__string_lower_oom:
    MOV   R0, BOXED_NIL

__string_lower_finish:
    MOV   SP, BP
    POP   BP
    RET  


;; ===========================================================================
;; Built-in: string.rep(s, n)
;; Incoming Stack: [BP+2] = string, [BP+3] = repeat count n (Lua float)
;; Returns: R0 = new string (boxed RAM string) = s repeated n times.
;;          n <= 0, or an empty source string, both yield "".
;; Clobbers: R0-R7
;; ===========================================================================
    ;@fn __builtin_string_rep clobbers=R0-R7
__builtin_string_rep:
    PUSH  BP
    MOV   BP, SP

    MOV   R0, [BP+2]
    CALL  __unbox_string
    MOV   R1, R0                ; R1 = source string pointer (persist)

    PUSH  R1
    MOV   R0, [BP+2]           ; Arg 1: the BOXED string (NOT the pre-unboxed
    PUSH  R0                   ; pointer in R1 -- see string_len's header)
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R4, R0
    CFI   R4
    POP   R1

    MOV   R6, [BP+3]
    CFI   R6

    MOV   R5, R6
    IGT   R5, 0
    JF    R5, __string_rep_empty
    MOV   R5, R4
    IEQ   R5, 0
    JT    R5, __string_rep_empty

    MOV   R7, R4
    IMUL  R7, R6

    MOV   R2, R7
    IADD  R2, 1

    ;; __malloc clobbers R0-R3 and R6. Both R1 (source pointer) and R6
    ;; (repeat count n) are read again after this call, so both are
    ;; preserved.
    PUSH  R1
    PUSH  R6
    PUSH  R2
    CALL  __malloc
    IADD  SP, 1
    MOV   R3, R0                 ; R3 = destination heap pointer
    POP   R6                     ; restore repeat count
    POP   R1                     ; restore source pointer

    ;; OOM check via scratch register R2 -- free here (its only earlier
    ;; use was as the malloc size argument, already consumed). R3 must
    ;; stay untouched: "MOV R5, R3" below needs the real heap pointer.
    MOV   R2, R3
    IEQ   R2, 0
    JT    R2, __string_rep_oom

    MOV   R5, R3                 ; R5 = write pointer

__string_rep_outer_loop:
    MOV   R2, R6                 ; scratch copy of remaining repeat count
    IEQ   R2, 0
    JT    R2, __string_rep_done_copy

    MOV   R0, R1                 ; R0 = read pointer, reset to source start

;; Register note: R6 is NOT available as scratch here -- it holds the
;; remaining repeat count (n) and is live across every inner-loop
;; iteration, read again at __string_rep_inner_done ("ISUB R6, 1"). R4 is
;; used instead: it held the source string length earlier in the routine
;; (for the total-length multiply, before the __malloc call) and is never
;; read again after that, so it's genuinely free here.

__string_rep_inner_loop:
    MOV   R2, [R0]
    ;; FIXED: scratch copy (R4) for the nil-check, instead of testing R2
    ;; directly. R4 is free here (only used earlier for source length,
    ;; already consumed by the total-length calculation before the
    ;; __malloc call). R6 is NOT available -- it holds the repeat count,
    ;; live across every iteration of this loop.
    MOV   R4, R2
    IEQ   R4, 0
    JT    R4, __string_rep_inner_done
    MOV   [R5], R2
    IADD  R0, 1
    IADD  R5, 1
    JMP   __string_rep_inner_loop

__string_rep_inner_done:
    ISUB  R6, 1
    JMP   __string_rep_outer_loop

__string_rep_done_copy:
    MOV   R2, 0
    MOV   [R5], R2                ; null terminator
    MOV   R0, R3
    OR    R0, BOXED_RAMSTRING
    JMP   __string_rep_finish

__string_rep_empty:
    ;; R3 (heap pointer) is needed after the OOM check below.
    MOV   R3, 1
    PUSH  R3
    CALL  __malloc
    IADD  SP, 1
    MOV   R3, R0

    MOV   R2, R3
    IEQ   R2, 0
    JT    R2, __string_rep_oom

    MOV   R2, 0
    MOV   [R3], R2
    MOV   R0, R3
    OR    R0, BOXED_RAMSTRING
    JMP   __string_rep_finish

__string_rep_oom:
    MOV   R0, BOXED_NIL

__string_rep_finish:
    MOV   SP, BP
    POP   BP
    RET  


;; ===========================================================================
;; Built-in: string.reverse(s)
;; Incoming Stack: [BP+2] = string
;; Returns: R0 = new string (boxed RAM string) with byte order reversed.
;; Clobbers: R0-R6
;; ===========================================================================
    ;@fn __builtin_string_reverse clobbers=R0-R6
__builtin_string_reverse:
    PUSH  BP
    MOV   BP, SP

    MOV   R0, [BP+2]
    CALL  __unbox_string
    MOV   R1, R0                ; R1 = source string pointer (persist)

    PUSH  R1
    MOV   R0, [BP+2]           ; Arg 1: the BOXED string (NOT the pre-unboxed
    PUSH  R0                   ; pointer in R1 -- see string_len's header)
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R4, R0
    CFI   R4
    POP   R1

    MOV   R2, R4
    IADD  R2, 1

    ;; __malloc clobbers R0-R3 and R6. R1 (source pointer) is read again
    ;; after this call, so it's preserved. R4 (length) is also read
    ;; again, but R4 is NOT in __malloc's clobber set, so it needs no
    ;; protection.
    PUSH  R1
    PUSH  R2
    CALL  __malloc
    IADD  SP, 1
    MOV   R3, R0                 ; R3 = destination heap pointer
    POP   R1                     ; restore source pointer

    ;; OOM check via scratch register R2 -- free here (reassigned fresh
    ;; immediately after anyway, on the very next line that matters). R3
    ;; must stay untouched: "MOV R6, R3" below needs the real heap
    ;; pointer.
    MOV   R2, R3
    IEQ   R2, 0
    JT    R2, __string_reverse_oom

    ;; write destination front-to-back from source back-to-front:
    ;; dest[k] = src[len-1-k]
    MOV   R5, R1
    IADD  R5, R4
    ISUB  R5, 1                  ; R5 = pointer to LAST char of source
    MOV   R6, R3                 ; R6 = write pointer (dest, forward)
    MOV   R2, R4                 ; R2 = remaining count

__string_reverse_loop:
    MOV   R0, R2
    IEQ   R0, 0
    JT    R0, __string_reverse_done_copy

    MOV   R0, [R5]
    MOV   [R6], R0
    ISUB  R5, 1
    IADD  R6, 1
    ISUB  R2, 1
    JMP   __string_reverse_loop

__string_reverse_done_copy:
    MOV   R0, 0
    MOV   [R6], R0                ; null terminator
    MOV   R0, R3
    OR    R0, BOXED_RAMSTRING
    JMP   __string_reverse_finish

__string_reverse_oom:
    MOV   R0, BOXED_NIL

__string_reverse_finish:
    MOV   SP, BP
    POP   BP
    RET  


;; ===========================================================================
;; Built-in: string.find(s, pattern) -- PLAIN SUBSTRING SEARCH ONLY
;; No Lua pattern-matching support (no magic characters interpreted; the
;; second argument is always a literal substring). No init/plain-flag
;; arguments. Only the start index is returned (no end index, no captures)
;; -- real Lua's find() returns two values here.
;; Incoming Stack: [BP+2] = string s, [BP+3] = substring to find
;; Returns: R0 = 1-based start index of the first match (as a Lua float),
;;          or BOXED_NIL if not found. An empty needle matches at index 1.
;; Clobbers: R0-R9
;; ===========================================================================
    ;@fn __builtin_string_find clobbers=R0-R9
__builtin_string_find:
    PUSH  BP
    MOV   BP, SP

    ;; Haystack pointer stored directly in R5 (not R1) -- __unbox_string's
    ;; own first instruction is "MOV R1, R0", so it would clobber R1 on
    ;; the second call below if the haystack pointer were stored there.
    ;; R5 is untouched by __unbox_string.
    MOV   R0, [BP+2]
    CALL  __unbox_string
    MOV   R5, R0                 ; R5 = haystack pointer (persist)

    MOV   R0, [BP+3]
    CALL  __unbox_string
    MOV   R2, R0                 ; R2 = needle pointer

    ;; Empty needle matches at position 1. (This IEQ is a fresh
    ;; loop-terminator check on a just-loaded byte, not an OOM check on a
    ;; value that needs to survive -- no bug here.)
    MOV   R3, [R2]
    IEQ   R3, 0
    JT    R3, __string_find_match_at_start

    MOV   R8, 1                  ; R8 = 1-based index of R5 within haystack

__string_find_outer:
    MOV   R3, [R5]
    IEQ   R3, 0
    JT    R3, __string_find_not_found

    MOV   R6, R5                 ; R6 = inner haystack cursor
    MOV   R7, R2                 ; R7 = inner needle cursor

__string_find_inner:
    MOV   R3, [R7]
    MOV   R9, R3
    IEQ   R9, 0
    JT    R9, __string_find_matched

    MOV   R4, [R6]
    MOV   R9, R4
    IEQ   R9, 0
    JT    R9, __string_find_advance_outer

    MOV   R9, R3
    INE   R9, R4
    JT    R9, __string_find_advance_outer

    IADD  R6, 1
    IADD  R7, 1
    JMP   __string_find_inner

__string_find_advance_outer:
    IADD  R5, 1
    IADD  R8, 1
    JMP   __string_find_outer

__string_find_matched:
    MOV   R0, R8
    CIF   R0
    JMP   __string_find_done

__string_find_match_at_start:
    MOV   R0, 1
    CIF   R0
    JMP   __string_find_done

__string_find_not_found:
    MOV   R0, BOXED_NIL

__string_find_done:
    MOV   SP, BP
    POP   BP
    RET  


;; ===========================================================================
;; Built-in: string.gsub(s, pattern, repl) -- PLAIN SUBSTITUTION ONLY
;; No Lua pattern-matching support. No init/n-limit arguments. Only the
;; resulting string is returned (real Lua's gsub also returns a
;; substitution count as a second value). An empty pattern is treated as
;; "no matches" (s returned unchanged) rather than Lua's zero-width
;; match-between-every-character semantics, to avoid an infinite loop.
;; Incoming Stack: [BP+2] = string s, [BP+3] = pattern, [BP+4] = repl
;; Returns: R0 = new string (boxed RAM string)
;; Clobbers: R0-R13
;;
;; Register map (held constant across both passes):
;;   R7  = s pointer (unboxed)          R3 = len(s)
;;   R8  = pattern pointer (unboxed)    R4 = len(pattern)
;;   R9  = repl pointer (unboxed)       R5 = len(repl)
;;   R6  = match count (Pass 1) / free scratch after Pass 1's use is done
;;   R13 = destination heap pointer
;; Everything else (R0-R2, R10-R12) is scratch, reused freely.
;; ===========================================================================
__builtin_string_gsub:
    PUSH  BP
    MOV   BP, SP

    MOV   R0, [BP+2]
    CALL  __unbox_string
    MOV   R7, R0                 ; R7 = s pointer (persist)

    MOV   R0, [BP+3]
    CALL  __unbox_string
    MOV   R8, R0                 ; R8 = pattern pointer (persist)

    MOV   R0, [BP+4]
    CALL  __unbox_string
    MOV   R9, R0                 ; R9 = repl pointer (persist)

    MOV   R0, [BP+2]           ; Arg 1: the BOXED string s (NOT the
    PUSH  R0                   ; pre-unboxed R7 -- see string_len's header)
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R3, R0
    CFI   R3                     ; R3 = len(s)

    MOV   R0, [BP+3]           ; Arg 1: the BOXED pattern (NOT R8)
    PUSH  R0
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R4, R0
    CFI   R4                     ; R4 = len(pattern)

    MOV   R1, R4
    IEQ   R1, 0
    JT    R1, __string_gsub_no_match_copy

    MOV   R0, [BP+4]           ; Arg 1: the BOXED repl (NOT R9)
    PUSH  R0
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R5, R0
    CFI   R5                     ; R5 = len(repl)

    ;; --- Pass 1: count non-overlapping matches ---
    MOV   R0, R7
    MOV   R6, 0                  ; R6 = match count

__string_gsub_count_loop:
    MOV   R1, [R0]
    IEQ   R1, 0
    JT    R1, __string_gsub_count_done

    MOV   R10, R0
    MOV   R11, R8

__string_gsub_count_inner:
    MOV   R1, [R11]
    MOV   R2, R1
    IEQ   R2, 0
    JT    R2, __string_gsub_count_hit

    MOV   R12, [R10]
    MOV   R2, R12
    IEQ   R2, 0
    JT    R2, __string_gsub_count_advance

    MOV   R2, R1
    INE   R2, R12
    JT    R2, __string_gsub_count_advance

    IADD  R10, 1
    IADD  R11, 1
    JMP   __string_gsub_count_inner

__string_gsub_count_hit:
    IADD  R6, 1
    IADD  R0, R4
    JMP   __string_gsub_count_loop

__string_gsub_count_advance:
    IADD  R0, 1
    JMP   __string_gsub_count_loop

__string_gsub_count_done:
    MOV   R1, R6
    IEQ   R1, 0
    JT    R1, __string_gsub_no_match_copy

    MOV   R1, R5
    ISUB  R1, R4
    IMUL  R1, R6
    MOV   R2, R3
    IADD  R2, R1
    IADD  R2, 1
    PUSH  R2
    CALL  __malloc
    IADD  SP, 1
    MOV   R13, R0                ; R13 = destination heap pointer (persist)

    ;; FIXED: OOM check via scratch register R6 -- Pass 1's use of R6 (the
    ;; match count) is over by this point, and nothing in Pass 2 below
    ;; reads it, so it's free. R13 must stay untouched: "MOV R12, R13"
    ;; below needs the real heap pointer.
    MOV   R6, R13
    IEQ   R6, 0
    JT    R6, __string_gsub_oom

    ;; --- Pass 2: copy, substituting each match ---
    MOV   R0, R7
    MOV   R12, R13

__string_gsub_copy_loop:
    MOV   R1, [R0]
    IEQ   R1, 0
    JT    R1, __string_gsub_copy_done

    MOV   R10, R0
    MOV   R11, R8

__string_gsub_copy_inner:
    MOV   R1, [R11]
    MOV   R2, R1
    IEQ   R2, 0
    JT    R2, __string_gsub_copy_hit

    MOV   R1, [R10]
    MOV   R2, R1
    IEQ   R2, 0
    JT    R2, __string_gsub_copy_advance

    MOV   R2, [R11]
    INE   R2, R1
    JT    R2, __string_gsub_copy_advance

    IADD  R10, 1
    IADD  R11, 1
    JMP   __string_gsub_copy_inner

__string_gsub_copy_hit:
    MOV   R10, R9

;; Register note: R2 is free here -- by the time this loop runs, the
;; matching-inner-loop code that also uses R2 as scratch has already
;; exited (this label is only reached via that loop's own JT branch), and
;; nothing in this loop or after it depends on R2's prior value.

__string_gsub_copy_write_repl:
    MOV   R1, [R10]
    ;; FIXED: scratch copy (R2) for the nil-check, instead of testing R1
    ;; directly. R2 is free here -- see note above.
    MOV   R2, R1
    IEQ   R2, 0
    JT    R2, __string_gsub_copy_hit_done
    MOV   [R12], R1
    IADD  R10, 1
    IADD  R12, 1
    JMP   __string_gsub_copy_write_repl
__string_gsub_copy_hit_done:
    IADD  R0, R4
    JMP   __string_gsub_copy_loop

__string_gsub_copy_advance:
    MOV   R1, [R0]
    MOV   [R12], R1
    IADD  R0, 1
    IADD  R12, 1
    JMP   __string_gsub_copy_loop

__string_gsub_copy_done:
    MOV   R1, 0
    MOV   [R12], R1
    MOV   R0, R13
    OR    R0, BOXED_RAMSTRING
    JMP   __string_gsub_finish

__string_gsub_no_match_copy:
    MOV   R0, [BP+2]
    CALL  __unbox_string
    MOV   R7, R0

    MOV   R0, [BP+2]           ; Arg 1: the BOXED string (NOT the
    PUSH  R0                   ; pre-unboxed R7 -- see string_len's header)
    CALL  __builtin_string_len
    IADD  SP, 1
    MOV   R3, R0
    CFI   R3

    MOV   R1, R3
    IADD  R1, 1
    PUSH  R1
    CALL  __malloc
    IADD  SP, 1
    MOV   R13, R0

    ;; FIXED: OOM check via scratch register R6 -- free in this path too
    ;; (nothing here uses R6 at all). R13 must stay untouched: "MOV R12,
    ;; R13" below needs the real heap pointer.
    MOV   R6, R13
    IEQ   R6, 0
    JT    R6, __string_gsub_oom

    MOV   R0, R7
    MOV   R12, R13
__string_gsub_plain_copy_loop:
    MOV   R1, [R0]
    MOV   [R12], R1
    IEQ   R1, 0
    JT    R1, __string_gsub_plain_copy_done
    IADD  R0, 1
    IADD  R12, 1
    JMP   __string_gsub_plain_copy_loop
__string_gsub_plain_copy_done:
    MOV   R0, R13
    OR    R0, BOXED_RAMSTRING
    JMP   __string_gsub_finish

__string_gsub_oom:
    MOV   R0, BOXED_NIL

__string_gsub_finish:
    MOV   SP, BP
    POP   BP
    RET  

;; ===========================================================================
;; String methods: s:name(...) support
;; ---------------------------------------------------------------------------
;; __builtin_string_method_lookup: [BP+2] = key -> R0 = boxed function for
;; a known string-library name, or BOXED_NIL. Called by __builtin_table_get
;; when the "table" is a string. Saves everything but R0.
;;
;; __strmeth_*: Lua-ABI wrappers ([BP+2] = self string, [BP+3].. = args;
;; the compiler NIL-pads method calls to these names, see
;; string_method_arity() in function.c) that forward to the existing
;; __builtin_string_* routines, which take the same [BP+2].. layout.
;; format() is variadic and is not offered as a method.
;; ===========================================================================
__strmeth_name_len:
    string "len"
__strmeth_name_sub:
    string "sub"
__strmeth_name_upper:
    string "upper"
__strmeth_name_lower:
    string "lower"
__strmeth_name_rep:
    string "rep"
__strmeth_name_byte:
    string "byte"
__strmeth_name_find:
    string "find"
__strmeth_name_reverse:
    string "reverse"
__strmeth_name_gsub:
    string "gsub"

    ;@fn __builtin_string_method_lookup clobbers=R0,R3-R4
__builtin_string_method_lookup:
    PUSH  BP
    MOV   BP, SP
    PUSH  R1
    PUSH  R2
    MOV   R1, __strmeth_name_len
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_len
    MOV   R0, __strmeth_len
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_len:
    MOV   R1, __strmeth_name_sub
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_sub
    MOV   R0, __strmeth_sub
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_sub:
    MOV   R1, __strmeth_name_upper
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_upper
    MOV   R0, __strmeth_upper
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_upper:
    MOV   R1, __strmeth_name_lower
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_lower
    MOV   R0, __strmeth_lower
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_lower:
    MOV   R1, __strmeth_name_rep
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_rep
    MOV   R0, __strmeth_rep
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_rep:
    MOV   R1, __strmeth_name_byte
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_byte
    MOV   R0, __strmeth_byte
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_byte:
    MOV   R1, __strmeth_name_find
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_find
    MOV   R0, __strmeth_find
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_find:
    MOV   R1, __strmeth_name_reverse
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_reverse
    MOV   R0, __strmeth_reverse
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_reverse:
    MOV   R1, __strmeth_name_gsub
    CALL  __strmeth_key_is
    JF    R0, __strmeth_try_after_gsub
    MOV   R0, __strmeth_gsub
    OR    R0, BOXED_FUNCTION
    JMP   __strmeth_lookup_done
__strmeth_try_after_gsub:
    MOV   R0, BOXED_NIL
__strmeth_lookup_done:
    POP   R2
    POP   R1
    MOV   SP, BP
    POP   BP
    RET  

;; __strmeth_key_is (internal): R1 = raw ROM address of a name; compares it
;; with the lookup key at [BP+2] of the CALLER's frame -> R0 = 1 / 0
    ;@fn __strmeth_key_is clobbers=R0-R4
__strmeth_key_is:
    OR    R1, BOXED_ROMSTRING
    MOV   R2, [BP+2]
    PUSH  R2                      ; left  -> [BP+3]
    PUSH  R1                      ; right -> [BP+2]
    CALL  __builtin_eq
    IADD  SP, 2
    IEQ   R0, BOXED_TRUE
    RET  

__strmeth_len:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_len
    MOV   SP, BP
    POP   BP
    RET  
__strmeth_upper:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_upper
    MOV   SP, BP
    POP   BP
    RET  
__strmeth_lower:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_lower
    MOV   SP, BP
    POP   BP
    RET  
__strmeth_reverse:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_reverse
    MOV   SP, BP
    POP   BP
    RET  
__strmeth_rep:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+3]
    PUSH  R0
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_rep
    MOV   SP, BP
    POP   BP
    RET  
__strmeth_find:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+3]
    PUSH  R0
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_find
    MOV   SP, BP
    POP   BP
    RET  
__strmeth_sub:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+4]
    PUSH  R0
    MOV   R0, [BP+3]
    PUSH  R0
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_sub
    MOV   SP, BP
    POP   BP
    RET  
__strmeth_byte:
__strfn_byte:
    ;; string.byte as a function value / s:byte(i, j): called through
    ;; __builtin_exec with R13 = argument count. Missing arguments are nil
    ;; (the stack past the real arguments is garbage). Returns the Lua
    ;; multi-value form: R0/R2/R3 + MV_BUF, [RET_COUNT] = j - i + 1.
    PUSH  BP
    MOV   BP, SP
    MOV   R1, R13                 ; argument count
    MOV   R4, BOXED_NIL           ; j
    MOV   R5, BOXED_NIL           ; i
    MOV   R6, R1
    IGT   R6, 2
    JF    R6, __strfn_byte_noj
    MOV   R4, [BP+4]
__strfn_byte_noj:
    MOV   R6, R1
    IGT   R6, 1
    JF    R6, __strfn_byte_noi
    MOV   R5, [BP+3]
__strfn_byte_noi:
    MOV   R0, [BP+2]
    PUSH  R0
    PUSH  R5
    PUSH  R4
    CALL  __mv_string_byte
    IADD  SP, 3
    MOV   R6, MV_BUF
    MOV   R0, [R6]
    MOV   R2, [R6+1]
    MOV   R3, [R6+2]
    MOV   R1, [RET_COUNT]
    MOV   R4, R1
    IGT   R4, 0
    JT    R4, __strfn_byte_has0
    MOV   R0, BOXED_NIL
__strfn_byte_has0:
    MOV   R4, R1
    IGT   R4, 1
    JT    R4, __strfn_byte_has1
    MOV   R2, BOXED_NIL
__strfn_byte_has1:
    IGT   R1, 2
    JT    R1, __strfn_byte_has2
    MOV   R3, BOXED_NIL
__strfn_byte_has2:
    MOV   SP, BP
    POP   BP
    RET  

;; __mv_string_byte(s, i, j): [BP+4] = s, [BP+3] = i, [BP+2] = j (nil: i = 1,
;; j = i). Lua semantics: negative indices count from the end, ranges clamp
;; to the string. The bytes go to MV_BUF, [RET_COUNT] = how many (<= MV_MAX).
    ;@fn __mv_string_byte clobbers=R0-R6
__mv_string_byte:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+4]
    MOV   R1, R0
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_ROMSTRING
    JT    R1, __mvsb_isstr
    MOV   R1, R0
    AND   R1, BOXED_DATA
    IEQ   R1, BOXED_RAMSTRING
    JF    R1, __mvsb_none
__mvsb_isstr:
    CALL  __unbox_string          ; R0 = address (clobbers R1)
    MOV   R1, R0                  ; R1 = base
    CALL  __str_length            ; R4 = length
    MOV   R2, [BP+3]              ; i
    MOV   R0, R2
    IEQ   R0, BOXED_NIL
    JF    R0, __mvsb_have_i
    MOV   R2, 1.0
__mvsb_have_i:
    FLR   R2
    CFI   R2
    MOV   R0, R2
    ILT   R0, 0
    JF    R0, __mvsb_i_pos
    IADD  R2, R4
    IADD  R2, 1                   ; negative: from the end
__mvsb_i_pos:
    MOV   R0, R2
    ILT   R0, 1
    JF    R0, __mvsb_i_ok
    MOV   R2, 1
__mvsb_i_ok:
    MOV   R3, [BP+2]              ; j
    MOV   R0, R3
    IEQ   R0, BOXED_NIL
    JF    R0, __mvsb_have_j
    MOV   R3, R2                  ; j defaults to i
    JMP   __mvsb_j_pos
__mvsb_have_j:
    FLR   R3
    CFI   R3
    MOV   R0, R3
    ILT   R0, 0
    JF    R0, __mvsb_j_pos
    IADD  R3, R4
    IADD  R3, 1
__mvsb_j_pos:
    MOV   R0, R3
    IGT   R0, R4
    JF    R0, __mvsb_j_done
    MOV   R3, R4                  ; clamp to the length
__mvsb_j_done:
    ISUB  R3, R2
    IADD  R3, 1                   ; count = j - i + 1
    MOV   R0, R3
    ILT   R0, 0
    JF    R0, __mvsb_cnt_pos
    MOV   R3, 0
__mvsb_cnt_pos:
    IMIN  R3, MV_MAX
    MOV   [RET_COUNT], R3
    ISUB  R2, 1
    IADD  R1, R2                  ; first byte's address
    MOV   R5, MV_BUF
__mvsb_loop:
    JF    R3, __mvsb_done
    MOV   R0, [R1]
    MOV   R6, R0
    IEQ   R6, 256                 ; the stored form of a NUL byte
    JF    R6, __mvsb_nonul
    MOV   R0, 0
__mvsb_nonul:
    CIF   R0
    MOV   [R5], R0
    IADD  R1, 1
    IADD  R5, 1
    ISUB  R3, 1
    JMP   __mvsb_loop
__mvsb_none:
    MOV   R0, 0
    MOV   [RET_COUNT], R0
__mvsb_done:
    MOV   SP, BP
    POP   BP
    RET  
__strmeth_gsub:
    PUSH  BP
    MOV   BP, SP
    MOV   R0, [BP+4]
    PUSH  R0
    MOV   R0, [BP+3]
    PUSH  R0
    MOV   R0, [BP+2]
    PUSH  R0
    CALL  __builtin_string_gsub
    MOV   SP, BP
    POP   BP
    RET  

;; ---------------------------------------------------------------------------
;; __arith_coerce: R0 = an arithmetic operand that is not a number (the
;; compiler only calls this for NaN-boxed values). A numeric string becomes
;; its number, as Lua and PICO-8 do ("12" + 1 == 13, ("0x".."ff") + 0 ==
;; 255); anything else is returned unchanged. Preserves R1-R13.
;; ---------------------------------------------------------------------------
    ;@fn __arith_coerce clobbers=R0
__arith_coerce:
    PUSH  R1
    PUSH  R2
    PUSH  R3
    PUSH  R4
    PUSH  R5
    PUSH  R6
    PUSH  R7
    PUSH  R8
    PUSH  R9
    PUSH  R10
    PUSH  R11
    PUSH  R12
    PUSH  R13
    PUSH  R0
    PUSH  R0
    CALL  __builtin_string_to_number
    IADD  SP, 1
    POP   R1                      ; the original value
    MOV   R2, R0
    IEQ   R2, BOXED_NIL
    JF    R2, __arith_coerce_done
    MOV   R0, R1                  ; not a numeric string: unchanged
__arith_coerce_done:
    POP   R13
    POP   R12
    POP   R11
    POP   R10
    POP   R9
    POP   R8
    POP   R7
    POP   R6
    POP   R5
    POP   R4
    POP   R3
    POP   R2
    POP   R1
    RET  
;; ===========================================================================
;; SECTION: PRINT OPERATIONS
;; ===========================================================================

;; ---------------------------------------------------------------------------
;; Built-in: Print to Screen at Position (x, y) with Split-Tag Coercion
;; Incoming Stack: [BP+4] = X Coordinate (integer)
;;                 [BP+3] = Y Coordinate (integer)
;;                 [BP+2] = Target Value (tagged)
;; ---------------------------------------------------------------------------
__builtin_print:
    PUSH  BP
    MOV   BP, SP

    ;; 1. Initialize GPU Texture/Region state
    IN    R5, GPU_SelectedTexture ; Save current texture
    PUSH  R5
    IN    R6, GPU_SelectedRegion  ; Save current region
    PUSH  R6
    OUT   GPU_SelectedTexture, -1 ; Set BIOS font texture

    ;; 2. Load Parameters
    MOV   R1, [BP+4]          ; R1 = X Pixel Coordinate (Integer)
    MOV   R2, [BP+3]          ; R2 = Y Pixel Coordinate (Integer)
    MOV   R3, [BP+2]          ; R3 = Target Value to Print

__print_check_tag:
    ;; 3. SAFETY COERCION LAYER: Check for ROM vs RAM String tags
    MOV   R4, R3              ; Copy target value to scratch register R4
    AND   R4, BOXED_DATA      ; Isolate upper 10 bits (Tag)

    IEQ   R4, BOXED_ROMSTRING      ; Is it a ROM String Literal?
    JT    R4, __print_unbox_rom

    MOV   R4, R3              ; Copy target value to scratch register R4
    AND   R4, BOXED_DATA      ; Isolate upper 10 bits (Tag)

    ;; Check if it's a RAM Heap String (Tag 0xFFC0xxxx with address >= 4)
    IEQ   R4, BOXED_RAMSTRING ; Does it have the RAM String / Primitive tag?
    JF    R4, __print_coerce  ; If neither string tag, coerce!

    ;; It is BOXED_DATA. Make sure it's not Nil (0), False (1), or True (2)!
    MOV   R4, R3
    AND   R4, BOXED_PAYLOAD      ; Isolate payload
    ILT   R4, 4               ; Is payload < 4 (Nil/False/True)?
    JT    R4, __print_coerce  ; If < 4, it's a boolean/nil -> coerce!

__print_unbox_ram:
    ;; 4a. Unbox RAM String: Keep raw 22-bit heap address (4MW limit)
    AND   R3, BOXED_PAYLOAD      ; Isolate 22-bit raw RAM heap pointer
    JMP   __print_dispatch

__print_unbox_rom:
    ;; 4b. Unbox ROM String: Isolate offset and add ROM page bit
    AND   R3, BOXED_PAYLOAD      ; Isolate up to 27-bit raw ROM offset
    OR    R3, V32_CART_PAGE      ; Restore Vircon32 CART page bit

__print_dispatch:
    ;; 5. Dispatch Unboxed Pointer to BIOS
    PUSH  R3                  ; Push Unboxed Raw String Pointer
    PUSH  R2                  ; Push Y Coordinate
    PUSH  R1                  ; Push X Coordinate
    CALL  __bios_print_text   ; Draw the string directly to the GPU screen
    IADD  SP, 3               ; Clean up arguments from stack

    ;; 6. Restore previous GPU texture and region
    POP   R6
    POP   R5
    OUT   GPU_SelectedTexture, R5 ; Restore previous texture
    OUT   GPU_SelectedRegion, R6  ; Restore previous region

    MOV   SP, BP
    POP   BP
    RET  

__print_coerce:
    PUSH  R6                  ; Save GPU_SelectedRegion
    PUSH  R5                  ; Save GPU_SelectedTexture
    PUSH  R2                  ; Preserve Y coordinate
    PUSH  R1                  ; Preserve X coordinate
    PUSH  R3                  ; Push non-string value as argument
    CALL  __builtin_tostring_scratch_a  ; R0 = Tagged String result.
                                          ; Was __builtin_tostring: the
                                          ; coerced string is drawn to the
                                          ; GPU by __bios_print_text right
                                          ; below and never referenced
                                          ; again, so it never needs its
                                          ; own permanent allocation. Only
                                          ; ONE buffer is ever needed here
                                          ; -- print() coerces and draws
                                          ; one value at a time -- so "A"
                                          ; alone (shared with
                                          ; string.format()'s numeric
                                          ; specifiers) is safe.

    POP   R3                  ; Discard the argument (was pushed before CALL)
    POP   R1                  ; Restore X
    POP   R2                  ; Restore Y
    POP   R5                  ; Restore GPU_SelectedTexture
    POP   R6                  ; Restore GPU_SelectedRegion
    MOV   R3, R0              ; Move result to R3
    JMP   __print_check_tag

;; ---------------------------------------------------------------------------
;; __print_string: print() for a value that is already a boxed string (ROM or
;; RAM string), with the stack arguments of __builtin_print. It shares
;; __builtin_print's tail but skips the coercion, so the panic screens that
;; only show fixed messages (__panic_with_message, __oom_handler, the arena
;; escape screen) do not pull tostring()/ftoa() -- and through them the table
;; and string libraries -- into every program (runtime trimming, rtrim.c).
;; Incoming Stack: [BP+4] = X, [BP+3] = Y, [BP+2] = boxed string
;; ---------------------------------------------------------------------------
    ;@fn __print_string clobbers=R1-R7
__print_string:
    PUSH  BP
    MOV   BP, SP
    IN    R5, GPU_SelectedTexture ; the frame __print_dispatch unwinds:
    PUSH  R5                      ; saved texture, then saved region
    IN    R6, GPU_SelectedRegion
    PUSH  R6
    OUT   GPU_SelectedTexture, -1 ; BIOS font texture
    MOV   R1, [BP+4]              ; X
    MOV   R2, [BP+3]              ; Y
    MOV   R3, [BP+2]              ; the boxed string
    MOV   R4, R3
    AND   R4, BOXED_DATA
    IEQ   R4, BOXED_ROMSTRING
    JT    R4, __print_unbox_rom
    JMP   __print_unbox_ram

;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; __bios_print_text: Displays ASCII string content to the GPU screen 
;;
;;     Incoming Stack: [BP+2] = X
;;                     [BP+3] = Y
;;                     [BP+4] = Unboxed Heap String Pointer 
;;
    ;@fn __bios_print_text clobbers=R1-R7
__bios_print_text:
    PUSH  BP
    MOV   BP, SP

    ;; Load Parameters from Stack 
    MOV   R1, [BP+2]              ; R1 = X Pixel Coordinate (Integer) 
    MOV   R2, [BP+3]              ; R2 = Y Pixel Coordinate (Integer) 
    MOV   R3, [BP+4]              ; R3 = Heap Offset to unboxed ASCII String

    ;; TIC-80 print() with a scale / small font: draw each glyph zoomed and
    ;; advance by __print_ex_adv (float pixels). Off (0) for every other print.
    ;; (the flag is nil-initialised like every global, which is NOT 0: only an
    ;; explicit raw 1, stored by TIC-80's print(), turns the zoomed path on)
    MOV   R4, [var_PRINT_EX_ON]
    IEQ   R4, 1
    JF    R4, __bios_print_loop
    MOV   R6, [var_PRINT_EX_SX]
    OUT   GPU_DrawingScaleX, R6
    MOV   R6, [var_PRINT_EX_SY]
    OUT   GPU_DrawingScaleY, R6
    MOV   R6, 0.0
    OUT   GPU_DrawingAngle, R6
    MOV   R7, [var_PRINT_EX_ADV]
    CIF   R1                      ; R1 = float x, advanced by R7 per glyph
__bios_print_xloop:
    MOV   R4, [R3]
    MOV   R5, R4
    IEQ   R5, 256
    JF    R5, __bios_print_xglyph
    MOV   R4, 32
__bios_print_xglyph:
    OUT   GPU_SelectedRegion, R4
    IEQ   R4, 0
    JT    R4, __bios_print_done
    MOV   R5, R1
    FLR   R5
    CFI   R5
    OUT   GPU_DrawingPointX, R5
    OUT   GPU_DrawingPointY, R2
    OUT   GPU_Command, GPUCommand_DrawRegionZoomed
    IADD  R3, 1
    FADD  R1, R7
    JMP   __bios_print_xloop

__bios_print_loop:
    MOV   R4, [R3]                ; Read character from string memory 
    MOV   R5, R4
    IEQ   R5, 256                 ; a NUL byte (string.char(0)): draws nothing
    JF    R5, __bios_print_glyph
    MOV   R4, 32
__bios_print_glyph:
    OUT   GPU_SelectedRegion, R4  ; set character to display 
    IEQ   R4, 0                   ; Check for null terminator 
    JT    R4, __bios_print_done

    ;; Display character to screen 
    OUT   GPU_DrawingPointX, R1   ; display at X 
    OUT   GPU_DrawingPointY, R2   ; display at Y 
    OUT   GPU_Command, GPUCommand_DrawRegion ; display to screen 
         
    ;; Advance to next character and increment X coordinate 
    IADD  R3, 1                   ; Next char word in memory 
    IADD  R1, 10                  ; Advance X by font width (e.g., 10 pixels) 
    JMP   __bios_print_loop

__bios_print_done:

    MOV   SP, BP
    POP   BP
    RET  

;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;;
;; SECTION: ROM DATA & STRING CONSTANTS
;;
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

__const_str_nil:
    string "nil"

__const_str_empty:
    string ""

__const_str_boolean:
    string "boolean"

__const_str_false:
    string "false"

__const_str_true:
    string "true"

__const_str_string:
    string "string"

__const_str_number:
    string "number"

__const_str_table:
    string "table"

__const_str_function:
    string "function"

__const_str_panic_banner:
    string "V32LUA PANIC"

__const_str_err_call_nil:
    string "RUNTIME ERROR: ATTEMPT TO CALL A NON-FUNCTION VALUE"

__const_str_err_not_table:
    string "RUNTIME ERROR: ATTEMPT TO INDEX A NON-TABLE VALUE"

__const_str_err_for_initial:
    string "RUNTIME ERROR: 'FOR' INITIAL VALUE MUST BE A NUMBER"

__const_str_err_for_limit:
    string "RUNTIME ERROR: 'FOR' LIMIT MUST BE A NUMBER"

__const_str_err_for_step:
    string "RUNTIME ERROR: 'FOR' STEP MUST BE A NUMBER"

__const_str_err_oom:
    string "RUNTIME ERROR: OUT OF MEMORY -- HEAP WORDS USED:"

__const_str_err_rom_code:
    string "CART ERROR: PROGRAM CODE EXCEEDS 2M ROM WORDS"

__const_str_err_rom_data:
    string "CART ERROR: PROGRAM DATA EXCEEDS 4M ROM WORDS"

__const_str_err_bad_memcard_title:
    string "RUNTIME ERROR: memcard.title() MUST BE STRING OR INDEXED TABLE"

__const_str_pause:
    string "- PAUSED -"

;; ===========================================================================
;; Math Constants for Lua Library
;; ===========================================================================

;; ===========================================================================
;; Mathematical constants used by various math functions.
;; Each constant is defined as a float value for use in computations.
;; ===========================================================================
__const_math_pi:
    float 3.141592653589793   ; PI constant
__const_math_e:
    float 2.718281828459045   ; Euler's number (e)
__const_math_pi_over_2:
    float 1.570796326794897   ; PI/2 (90 degrees in radians)
__const_math_sqrt2_over_2:
    float 0.707106781186547   ; sqrt(2)/2

;; For math.huge: use maximum representable float value
;; IEEE 754 single precision max: approximately 3.4028235e+38
;; Represented as decimal: 340282356791093500000000000000000000000.0 is too large
;; Using a practical large value that fits in 32-bit float:
__const_math_huge:
    float 3402823466385288.0   ; Maximum finite single-precision float

;; ===========================================================================

;; --- every global starts as nil ---
__globals_to_nil:
    MOV  R0, BOXED_NIL
    MOV  [var_PRINT_EX_ON], R0
    MOV  [var_PRINT_EX_SX], R0
    MOV  [var_PRINT_EX_SY], R0
    MOV  [var_PRINT_EX_ADV], R0
    MOV  [var_r_p01], R0
    MOV  [var_r_p02], R0
    MOV  [var_r_p03], R0
    MOV  [var_r_p04], R0
    MOV  [var_r_p05], R0
    MOV  [var_r_p06], R0
    MOV  [var_r_p07], R0
    MOV  [var_r_p08], R0
    MOV  [var_r_p09], R0
    MOV  [var_g], R0
    MOV  [var_h], R0
    MOV  [var_s], R0
    RET

__v32lua_code_end:

;; =========================================================
;; Read-Only String Data Section
;; =========================================================
;; --- Cart Title (Vircon32 memory card formatting, max 20 chars) ---
__cart_title:
    string "directed"


__string_pool_start:
__string_pool_end:
    integer 0

__v32lua_rom_end:
