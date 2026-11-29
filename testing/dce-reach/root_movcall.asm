; dce-reach: __function_cb is reached only through "mov R0, __function_cb" + "call R0" in code under
; the labelled entry "_start:" (no __function_ main anywhere). __function_dead comes first in the file
; and goes. RAM[200] is 9.
_start:
  mov R0, __function_cb
  call R0
  mov [200], R0
  hlt
__function_dead:
  mov R0, 99
  ret
__function_cb:
  mov R0, 9
  ret
