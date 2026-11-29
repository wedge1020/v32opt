; dce-reach: the program entry is whatever the code says, not a name. The start is the LABELLED "_start:", the
; entry is "_main:" (neither is "__function_main"), and "_main" is the only caller of __function_fill and
; __function_checksum (that is chapter 16's trap.asm, in small). Both must stay (dce:6 used to delete them
; and the cart called code that was gone). __function_dead, named by nothing, must still go.
; RAM[200] is 6 (2 + 4)
_start:
  call _main
  hlt
_main:
  call __function_fill
  call __function_checksum
  mov [200], R0
_idle:
  ret
__function_fill:
  mov R0, 2
  ret
__function_checksum:
  iadd R0, 4
  ret
__function_dead:
  mov R0, 99
  ret
