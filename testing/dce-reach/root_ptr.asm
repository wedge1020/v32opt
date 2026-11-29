; dce-reach: hand-written entry "_start:" (not a __function_ name); __function_cb is named only by a
; "pointer" table in data, which "_main" reads and calls through a register; __function_dead is named by
; nothing and must go. RAM[200] is 7.
_start:
  call _main
  hlt
_main:
  mov R3, [_table]
  call R3
  mov [200], R0
  ret
__function_cb:
  mov R0, 7
  ret
__function_dead:
  mov R0, 99
  ret
_table:
  pointer __function_cb
