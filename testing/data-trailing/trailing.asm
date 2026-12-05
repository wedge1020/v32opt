; A function followed by its table, as hand-written assembly lays them out: the loop's
; frame words must still be promoted.
  call __function_main
  hlt

__function_main:
  call __function_sum
  mov [0x1000], R0
  ret

__function_sum:
  push BP
  mov BP, SP
  isub SP, 2
  mov R0, 0
  mov [BP-1], R0
  mov [BP-2], R0
__sum_start:
  mov R0, [BP-2]
  ilt R0, 4
  jf R0, __sum_end
  mov R0, _table
  mov R1, [BP-2]
  iadd R0, R1
  mov R0, [R0]
  mov R1, [BP-1]
  iadd R1, R0
  mov [BP-1], R1
  mov R0, [BP-2]
  iadd R0, 1
  mov [BP-2], R0
  jmp __sum_start
__sum_end:
  mov R0, [BP-1]
  mov SP, BP
  pop BP
  ret

_table:
  integer 3, 5, 7, 11
_more:
  integer 13
