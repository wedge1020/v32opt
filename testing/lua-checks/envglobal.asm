;; --- Global Variable RAM Map ---
%define  V32_CART_PAGE            0x20000000
%define  NAN_VALUE                0x7F000000 ; --int: the tag of a boxed value (AND BOXED_TESTMASK)
%define  BOXED_TESTMASK           0xFF000000 ; --int: isolates the tag byte
%define  BOXED_CATEGORY           0x00800000 ; RAM(1), ROM(0)
%define  BOXED_TYPE               0x00400000 ; TABLE/FUNCTION (0), STRING (1)
%define  BOXED_DATA               0xFFC00000 ; common bitmask to indicate boxed data
%define  BOXED_FUNCTION           0x7F000000 ; boxed lua function (ROM)
%define  BOXED_ROMSTRING          0x7F400000 ; boxed lua string literal (ROM)
%define  BOXED_TABLE              0x7F800000 ; boxed lua table (RAM)
%define  BOXED_RAMSTRING          0x7FC00000 ; starting at offset 4
%define  BOXED_NIL                0x7FC00000
%define  BOXED_FALSE              0x7FC00001
%define  BOXED_BOOLEAN            0x7FC00001
%define  BOXED_TRUE               0x7FC00002
%define  BOXED_TOMBSTONE          0x7FC00003 ; future feature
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
%define  func_upto10              0x0000007B
%define  var_number_g             0x0000007C
%define  var_t                    0x0000007D
%define  func_main                0x0000007E
%define  var_number_r2            0x0000007F
%define  FREE_MASK                0x00000080
%define  FREE_BINS                0x00000081
%define  HEAP_START               0x00000097

;; Highest used global RAM address: 0x00000096
;; Dynamic heap will start at runtime address: 0x00000097


    ;@hints 1 abi=caller-save lang=lua num=int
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
    JMP   __upto10_skip
__function_upto10:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 19 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    MOV   R1, 0
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; init local 't'
    MOV   R1, 10
    MOV   [BP - 2], R1 ; Save loop limit to stack
    MOV   R1, 1 ; Default step = 1
    MOV   [BP - 3], R1 ; Save loop step to stack
    MOV   R1, 1
    MOV   [BP - 4], R1 ; Save loop control counter to stack
    MOV   [BP - 5], R1 ; init local 'i'
    ;@loop kind=for counter=-4 limit=-2 step=-3 var=-5 stepval=1 from=1 to=10
__upto10_for_start_0:
    MOV   R1, [BP - 4]
    MOV   R3, R1 ; preserve control value -- FGT/FLT below is destructive
    MOV   R2, [BP - 2]
    IGT   R1, R2 ; Check if control is past the limit (exit condition)
    JT    R1, __upto10_for_end_0 ; Jump to end if loop condition fails
    MOV   [BP - 5], R3 ; init local 'i'
    MOV   R1, [BP - 5] ; load 'i'
    IADD  R1, 1
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_number_g], R1 ; store 'number_g'
    MOV   R2, __string_0
    OR    R2, BOXED_ROMSTRING ; Box as ROM String
    PUSH  R2 ; _ENV value
    MOV   R2, __string_1
    OR    R2, BOXED_ROMSTRING ; Box as ROM String
    PUSH  R2 ; _ENV key (global name)
    CALL  __builtin_env_set
    IADD  SP, 2
    MOV   R1, [BP - 1] ; load 't'
    PUSH  R1 ; spill left operand (protect across possible nested CALL in right operand)
    MOV   R2, [var_number_g] ; load 'number_g'
    POP   R1 ; reload spilled left operand
    MOV   R0, R2
    AND   R0, BOXED_TESTMASK
    IEQ   R0, NAN_VALUE ; not a number?
    JF    R0, __upto10_num_1
    ;@cold {
    MOV   R0, R2
    CALL  __arith_coerce ; a numeric string -> its number
    MOV   R2, R0
    ;@cold }
__upto10_num_1:
    IADD  R1, R2
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [BP - 1], R1 ; store 't'
    MOV   R1, [BP - 4]
    MOV   R2, [BP - 3]
    IADD  R1, R2 ; control += step
    MOV   [BP - 4], R1 ; Save incremented control counter
    JMP   __upto10_for_start_0 ; Loop back to condition
__upto10_for_end_0:
    MOV   R1, [BP - 1] ; load 't'
    PUSH  R1 ; spill return value 0 (protect across later nested CALLs)
    POP   R0 ; restore return value 0
    MOV   R1, 1
    MOV   [RET_COUNT], R1 ; number of values returned
    JMP   __upto10_return
    ; --- Re-establish Nil for IMPLICIT (fall-through) return ---
    MOV   R0, BOXED_NIL ; implicit return: fell off the end without 'return'
    MOV   R1, 0
    MOV   [RET_COUNT], R1 ; no values returned
__upto10_return:
    MOV   SP, BP
    POP   BP
    RET  

    ;@fn __function_upto10 escapes=none
    ;@fn __function_upto10 returns=1
__upto10_skip:
    JMP   __main_skip
__function_main:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 14 ; Reserve stack for locals + spills
    ; --- Default implicit return value(s): nil until overwritten ---
    MOV   R0, BOXED_NIL
    CALL  __function_upto10 ; direct call (known function)
    MOV   R1, R0 ; Store return value
    PUSH  R1 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R1 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [var_number_r2], R1 ; store 'number_r2'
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
    ISUB  SP, 14 ; Reserve stack for top-level locals + spills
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
    MOV   [var_number_g], R0 ; nil-init global 'number_g'
    MOV   [var_t], R0 ; nil-init global 't'
    MOV   [var_number_r2], R0 ; nil-init global 'number_r2'
    ;; Load and box address of the mangled function
    MOV   R2, __function_main
    OR    R2, BOXED_FUNCTION ; Box as Function
    PUSH  R2 ; Pass 1: hold evaluated RHS value #0 until all targets are known
    POP   R2 ; Pass 2: retrieve evaluated RHS value for target #0
    MOV   [func_main], R2 ; store 'main'
    MOV   SP, BP
    POP   BP
    RET  
;; runtime trimmed to what this program reaches: 101 of 866 routines/labels, 655 of 6987 lines (--no-runtime-trim keeps it all)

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
;; Out-Of-Memory Handler: Safely halts execution when memory is exhausted
;; ---------------------------------------------------------------------------
__oom_handler:
    PUSH  BP
    MOV   BP, SP
    ISUB  SP, 1

    MOV   R0, [HEAP_POINTER]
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
    AND   R3, BOXED_TESTMASK       ; exponent all ones = NaN-boxed (not a number);
    IEQ   R3, NAN_VALUE       ; (BOXED_DATA caught every float >= 2.0 or < 0)
    JF    R3, __eq_check_right_number

    ;; Left is tagged, so not a number - check if it's a string
    JMP   __eq_check_left_string

__eq_check_right_number:
    MOV   R3, R2
    AND   R3, BOXED_TESTMASK       ; exponent all ones = NaN-boxed (not a number);
    IEQ   R3, NAN_VALUE       ; (BOXED_DATA caught every float >= 2.0 or < 0)
    JF    R3, __eq_both_numbers

    ;; Right is tagged, left is not - different types, not equal
    JMP   __eq_return_false

__eq_both_numbers:
    ;; Both operands are raw floats - use float equality
    IEQ   R1, R2 ; --int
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
    AND   R1, BOXED_TESTMASK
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
    MOV   R7, 16 ; --int
    IMUL  R4, R7 ; --int
    IADD  R4, R2 ; --int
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

    MOV   R7, 10 ; --int
    IMUL  R4, R7 ; --int
    IADD  R4, R2 ; --int
    IADD  R5, 1
    IADD  R0, 1
    JMP   __ton_decimal_int_loop

__ton_decimal_int_done:
    MOV   R1, [R0]
    MOV   R2, R1
    IEQ   R2, 46                    ; '.'
    JF    R2, __ton_decimal_done

    IADD  R0, 1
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

    MOV   R7, R2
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
    ISGN  R4 ; --int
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


;; --- _ENV: global name table (9 globals) ---
__env_table:
    integer 9
    pointer __env_name_0
    integer 0x00000003
    pointer __env_name_1
    integer 0x00000004
    pointer __env_name_2
    integer 0x00000005
    pointer __env_name_3
    integer 0x00000006
    pointer __env_name_4
    integer 0x0000007B
    pointer __env_name_5
    integer 0x0000007C
    pointer __env_name_6
    integer 0x0000007D
    pointer __env_name_7
    integer 0x0000007E
    pointer __env_name_8
    integer 0x0000007F
__env_name_0:
    string "PRINT_EX_ON"
__env_name_1:
    string "PRINT_EX_SX"
__env_name_2:
    string "PRINT_EX_SY"
__env_name_3:
    string "PRINT_EX_ADV"
__env_name_4:
    string "upto10"
__env_name_5:
    string "number_g"
__env_name_6:
    string "t"
__env_name_7:
    string "main"
__env_name_8:
    string "number_r2"
;; __env_find: R1 = boxed key -> R2 = global's RAM address, or -1
__env_find:
    PUSH  R3
    PUSH  R4
    PUSH  R5
    MOV   R3, __env_table
    MOV   R4, [R3]
    IADD  R3, 1
__env_find_loop:
    MOV   R5, R4
    ILE   R5, 0
    JT    R5, __env_find_none
    MOV   R5, [R3]
    OR    R5, BOXED_ROMSTRING
    PUSH  R3
    PUSH  R4
    PUSH  R1
    PUSH  R1
    PUSH  R5
    CALL  __builtin_eq
    IADD  SP, 2
    POP   R1
    POP   R4
    POP   R3
    IEQ   R0, BOXED_TRUE
    JT    R0, __env_find_hit
    IADD  R3, 2
    ISUB  R4, 1
    JMP   __env_find_loop
__env_find_hit:
    MOV   R2, [R3+1]
    JMP   __env_find_done
__env_find_none:
    MOV   R2, -1
__env_find_done:
    POP   R5
    POP   R4
    POP   R3
    RET
;; __builtin_env_set(key, value): assigns an existing global by name
;; (a name the program never uses as a global has no slot: ignored)
__builtin_env_set:
    PUSH  BP
    MOV   BP, SP
    PUSH  R1
    PUSH  R2
    MOV   R1, [BP+2]
    CALL  __env_find
    MOV   R1, R2
    ILT   R1, 0
    JT    R1, __env_set_done
    MOV   R1, [BP+3]
    MOV   [R2], R1
__env_set_done:
    MOV   R0, BOXED_NIL
    POP   R2
    POP   R1
    MOV   SP, BP
    POP   BP
    RET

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
    MOV  [var_number_g], R0
    MOV  [var_t], R0
    MOV  [var_number_r2], R0
    RET

__v32lua_code_end:

;; =========================================================
;; Read-Only String Data Section
;; =========================================================
;; --- Cart Title (Vircon32 memory card formatting, max 20 chars) ---
__cart_title:
    string "e"


__string_pool_start:

; --- String Literal Allocations ---
    integer 0xF5CB42BE
__string_1:
    string "number_g"

    integer 0x300CA0D0
__string_0:
    string "5"

__string_pool_end:
    integer 0

__v32lua_rom_end:
