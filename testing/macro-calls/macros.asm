; macros.asm - v32opt must treat a macro call as unknown code (testing/macro-calls/run.sh).
; The draw/lose code is brkC's _draw_hud and the end of its _play: v32opt -O2 deleted the loads
; before the SYS3/SYS5 calls and the reload after SYS2, because it took the call lines for data.
%include "syscalls.inc"

%define LOGP        0x100
%define SCORE       0x101
%define LEVEL       0x102
%define LIVES       0x103
%define PX          0x104
%define PW          0x105
%define SYS_SOUND   0x0202          ; the low byte is the number of arguments
%define SYS_NUMBER  0x0303
%define SYS_RECT    0x0505

; a macro defined here: its body is preprocessor text, which v32opt leaves as written
%macro STORE 2
    mov   R0, %2
    mov   R1, R1
    mov   [%1], R0
%endmacro

    mov   BP, 0x003FFFFF
    mov   SP, 0x003FFFFF
    mov   R0, 0x200
    mov   [LOGP], R0
    mov   R0, 1234
    mov   [SCORE], R0
    mov   R0, 7
    mov   [LEVEL], R0
    mov   R0, 3
    mov   [LIVES], R0
    mov   R0, 50
    mov   [PX], R0
    mov   R0, 40
    mov   [PW], R0
    call  _draw_hud
    call  _lose_life
    mov   [0x110], R0
    call  _named_regs
    call  _local_macro
    call  _rep_block
    hlt

_draw_hud:
    mov   R1, [SCORE]
    SYS3  SYS_NUMBER, 20, 0, R1
    mov   R1, [LEVEL]
    SYS3  SYS_NUMBER, 320, 0, R1
    mov   R1, [LIVES]
    SYS3  SYS_NUMBER, 600, 0, R1
    mov   R1, [PX]
    mov   R2, [PW]
    SYS5  SYS_RECT, R1, 440, R2, 8, 255
    ret

_lose_life:
    mov   R0, [LIVES]
    isub  R0, 1
    imax  R0, 0
    mov   [LIVES], R0
    SYS2  SYS_SOUND, 3, 4
    mov   R0, [LIVES]
    ret

; macros that use registers they do not name
_named_regs:
    mov   R2, 77
    LOG_R2
    mov   R3, 5
    GET_R3
    mov   [0x111], R3
    ret

_local_macro:
    STORE 0x113, 21
    ret

; a %rep block runs its body three times
_rep_block:
    mov   R1, 0
%rep 3
    iadd  R1, 1
%endrep
    mov   [0x112], R1
    ret

; _syscall: logs the call number (R0) and its arguments, the low byte of R0 of them
_syscall:
    push  R1
    push  R2
    push  R3
    mov   R1, [LOGP]
    mov   [R1], R0
    iadd  R1, 1
    mov   R2, R0
    and   R2, 255
    mov   R3, SP
    iadd  R3, 4
_syscall_next:
    mov   R0, R2
    jf    R0, _syscall_done
    mov   R0, [R3]
    mov   [R1], R0
    iadd  R1, 1
    iadd  R3, 1
    isub  R2, 1
    jmp   _syscall_next
_syscall_done:
    mov   [LOGP], R1
    pop   R3
    pop   R2
    pop   R1
    mov   R0, 0
    ret

; _log: logs R0
_log:
    push  R1
    mov   R1, [LOGP]
    mov   [R1], R0
    iadd  R1, 1
    mov   [LOGP], R1
    pop   R1
    ret
