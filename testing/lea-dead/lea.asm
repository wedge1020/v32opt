;@hints 1 abi=caller-save
; Two loops that can be partially unrolled only if R0, the test's scratch register, is dead at the
; loop's end. In fire_lea the code after the loop overwrites R0 with a LEA: that is a write without
; a read. In keep_lea the LEA reads R0, so R0 is live.
  mov BP, 0x003FFFFF
  mov SP, 0x003FFFFF
  call __function_fire_lea
  mov [0x1000], R0
  call __function_keep_lea
  mov [0x1001], R0
  hlt

;@fn __function_fire_lea returns=1 escapes=-1
__function_fire_lea:
  push BP
  mov BP, SP
  isub SP, 2
  mov R2, 0
  mov R3, 0
__for_1_start:
  mov R0, R3
  ilt R0, 40
  jf R0, __for_1_end
  iadd R2, R3
__for_1_continue:
  iadd R3, 1
  jmp __for_1_start
__for_1_end:
  lea R0, [BP-1]
  mov [R0], R2
  mov R0, [BP-1]
  mov SP, BP
  pop BP
  ret

;@fn __function_keep_lea returns=1 escapes=none
__function_keep_lea:
  push BP
  mov BP, SP
  mov R2, 0
  mov R3, 0
__for_2_start:
  mov R0, R3
  ilt R0, 40
  jf R0, __for_2_end
  iadd R2, R3
__for_2_continue:
  iadd R3, 1
  jmp __for_2_start
__for_2_end:
  lea R0, [R0+7]
  iadd R0, R2
  mov SP, BP
  pop BP
  ret
