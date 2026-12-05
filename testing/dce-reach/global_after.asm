; global_after.asm: an exported function whose "global" line stands next to it, after
; another dead function, not at the top of the file. Nothing here calls it: another object does.
__function_main:
  mov R0, 0
  ret

__function_unused:
  ret

global __function_exported
__function_exported:
  mov R0, 1
  ret
