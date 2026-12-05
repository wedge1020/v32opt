; Data in the middle of a function, with code of the same function after it, reached through
; a register: the range must not end at the data (the code after it reads the same frame
; word), so nothing here is promoted.
  call __function_pick
  hlt

__function_pick:
  push BP
  mov BP, SP
  isub SP, 1
  mov R0, 5
  mov [BP-1], R0
  mov R1, [_where]
  jmp R1
_where:
  pointer _case
_case:
  mov R0, [BP-1]
  iadd R0, 1
  mov [0x1000], R0
  mov SP, BP
  pop BP
  ret
