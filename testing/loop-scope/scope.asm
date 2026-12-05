; scope.asm: loops whose start label is a plain one while their exit label is a
; '.local' one (v32as scopes a local label to the plain label before it). A
; label added inside such a scope, or a loop label taken away, would leave the
; exit unreachable by name and the output would not assemble.
;
;   mixed_up      plain start, local exit, constant trip count (unroll, partial, invert)
;   mixed_short   the same with few trips (full unrolling)
;   plain         plain labels only: the loop passes still work on it
;   local         local labels only: the same
  mov BP, 0x003FFFFF
  mov SP, 0x003FFFFF
  call __function_main
  hlt

__function_main:
  call __function_mixed_up
  mov [0x1000], R0
  call __function_mixed_short
  mov [0x1001], R0
  call __function_plain
  mov [0x1002], R0
  call __function_local
  mov [0x1003], R0
  ret

__function_mixed_up:
  mov R1, 0
  mov R2, 0
_up_loop:
  mov R0, R1
  ilt R0, 64
  jf R0, .up_end
  iadd R2, R1
  iadd R1, 1
  jmp _up_loop
.up_end:
  mov R0, R2
  ret

__function_mixed_short:
  mov R1, 0
  mov R2, 0
_short_loop:
  mov R0, R1
  ilt R0, 4
  jf R0, .short_end
  iadd R2, R1
  iadd R1, 1
  jmp _short_loop
.short_end:
  mov R0, R2
  ret

__function_plain:
  mov R1, 0
  mov R2, 0
_plain_loop:
  mov R0, R1
  ilt R0, 64
  jf R0, _plain_end
  iadd R2, R1
  iadd R1, 1
  jmp _plain_loop
_plain_end:
  mov R0, R2
  ret

__function_local:
  mov R1, 0
  mov R2, 0
.local_loop:
  mov R0, R1
  ilt R0, 64
  jf R0, .local_end
  iadd R2, R1
  iadd R1, 1
  jmp .local_loop
.local_end:
  mov R0, R2
  ret
