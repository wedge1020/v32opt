; syscalls.inc - system-call macros in the style of brkC's lib/syscall.inc (testing/macro-calls).
; v32opt reads only the file it is given, so it never sees these bodies: each SYSn line is
; unknown code to it, which may read and write every register.
%macro SYS2 3
    isub  SP, 2
    mov   R0, %2
    mov   [SP], R0
    mov   R0, %3
    mov   [SP+1], R0
    mov   R0, %1
    call  _syscall
    iadd  SP, 2
%endmacro

%macro SYS3 4
    isub  SP, 3
    mov   R0, %2
    mov   [SP], R0
    mov   R0, %3
    mov   [SP+1], R0
    mov   R0, %4
    mov   [SP+2], R0
    mov   R0, %1
    call  _syscall
    iadd  SP, 3
%endmacro

%macro SYS5 6
    isub  SP, 5
    mov   R0, %2
    mov   [SP], R0
    mov   R0, %3
    mov   [SP+1], R0
    mov   R0, %4
    mov   [SP+2], R0
    mov   R0, %5
    mov   [SP+3], R0
    mov   R0, %6
    mov   [SP+4], R0
    mov   R0, %1
    call  _syscall
    iadd  SP, 5
%endmacro

; logs R2, a register the call does not name
%macro LOG_R2 0
    mov   R0, R2
    call  _log
%endmacro

; sets R3, a register the call does not name
%macro GET_R3 0
    mov   R3, 99
%endmacro
