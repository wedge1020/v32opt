;@hints 1 abi=caller-save
; program start section
  call __function_main
  hlt

; location of global variables
  %ifndef global_g
  %define global_g 1
  %endif
  %ifndef global_out
  %define global_out 65
  %endif

;@fn __function_leaf noinline leaf escapes=none clobbers=R0
__function_leaf:
  push BP
  mov BP, SP
  mov R0, [BP+2]
  imul R0, 3
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_work noinline escapes=none clobbers=R0-R2
__function_work:
  push BP
  mov BP, SP
  isub SP, 5
  mov R0, 0
  mov [BP-1], R0
  mov R0, 0
  mov [BP-2], R0
.for_1_start:
  mov R0, [BP-2]
  mov R1, [BP+2]
  ilt R0, R1
  jf R0, .for_1_end
  mov R0, [BP-1]
  mov R1, global_g
  mov R2, [BP-2]
  iadd R1, R2
  mov R1, [R1]
  mov [BP-3], R0
  mov [BP-4], R1
  mov R2, [BP-2]
  mov [SP], R2
  call __function_leaf
  mov R2, R0
  mov R0, [BP-3]
  mov R1, [BP-4]
  iadd R1, R2
  iadd R0, R1
  mov [BP-1], R0
.for_1_continue:
  mov R0, [BP-2]
  mov R1, R0
  iadd R1, 1
  mov [BP-2], R1
  jmp .for_1_start
.for_1_end:
  mov R0, [BP-1]
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_main escapes=none clobbers=R0-R2
__function_main:
  push BP
  mov BP, SP
  isub SP, 5
  mov R0, 0
  mov [BP-1], R0
  mov R0, 1
  mov [BP-2], R0
  mov R0, 0
  mov [BP-3], R0
.for_2_start:
  mov R0, [BP-3]
  ilt R0, 64
  jf R0, .for_2_end
  mov R0, [BP-3]
  mov R1, global_g
  mov R2, [BP-3]
  iadd R1, R2
  mov [R1], R0
.for_2_continue:
  mov R0, [BP-3]
  mov R1, R0
  iadd R1, 1
  mov [BP-3], R1
  jmp .for_2_start
.for_2_end:
  mov R0, 0
  mov [BP-3], R0
.for_3_start:
  mov R0, [BP-3]
  ilt R0, 40
  jf R0, .for_3_end
  mov R0, [BP-1]
  mov [BP-4], R0
  mov R1, [BP-3]
  mov [SP], R1
  call __function_work
  mov R1, R0
  mov R0, [BP-4]
  iadd R0, R1
  mov [BP-1], R0
  mov R0, [BP-2]
  mov R1, [BP-1]
  iadd R0, R1
  mov [BP-2], R0
.for_3_continue:
  mov R0, [BP-3]
  mov R1, R0
  iadd R1, 1
  mov [BP-3], R1
  jmp .for_3_start
.for_3_end:
  mov R0, [BP-1]
  mov R1, [BP-2]
  iadd R0, R1
  mov [global_out], R0
  mov R0, 0
.return:
  mov SP, BP
  pop BP
  ret

