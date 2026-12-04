;@hints 1 abi=caller-save
; program start section
  call __function_main
  hlt

; location of global variables
  %ifndef global_data
  %define global_data 1
  %endif
  %ifndef global_total
  %define global_total 65
  %endif
  %ifndef global_phase
  %define global_phase 66
  %endif

;@fn __function_end_frame leaf escapes=none clobbers=none
__function_end_frame:
  push BP
  mov BP, SP
  wait
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_sum leaf escapes=none clobbers=R0-R2
__function_sum:
  push BP
  mov BP, SP
  isub SP, 2
  mov R0, 0
  mov [BP-2], R0
  mov R0, 0
  mov [BP-1], R0
.for_9_start:
  mov R0, [BP-1]
  mov R1, [BP+2]
  ilt R0, R1
  jf R0, .for_9_end
  mov R0, [BP-2]
  mov R1, global_data
  mov R2, [BP-1]
  iadd R1, R2
  mov R1, [R1]
  iadd R0, R1
  mov [BP-2], R0
.for_9_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_9_start
.for_9_end:
  mov R0, [BP-2]
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_twice leaf escapes=none clobbers=R0
__function_twice:
  push BP
  mov BP, SP
  mov R0, [BP+2]
  imul R0, 2
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_sum_twice escapes=none clobbers=R0-R2
__function_sum_twice:
  push BP
  mov BP, SP
  isub SP, 4
  mov R0, 0
  mov [BP-2], R0
  mov R0, 0
  mov [BP-1], R0
.for_10_start:
  mov R0, [BP-1]
  mov R1, [BP+2]
  ilt R0, R1
  jf R0, .for_10_end
  mov R0, [BP-2]
  mov [BP-3], R0
  mov R1, global_data
  mov R2, [BP-1]
  iadd R1, R2
  mov R1, [R1]
  mov [SP], R1
  call __function_twice
  mov R1, R0
  mov R0, [BP-3]
  iadd R0, R1
  mov [BP-2], R0
.for_10_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_10_start
.for_10_end:
  mov R0, [BP-2]
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_bump leaf escapes=none clobbers=R0-R1
__function_bump:
  push BP
  mov BP, SP
  mov R0, [BP+2]
  mov R1, [R0]
  iadd R1, 1
  mov [R0], R1
  mov R0, R1
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_escapes escapes=-2 clobbers=R0-R2
__function_escapes:
  push BP
  mov BP, SP
  isub SP, 3
  mov R0, 0
  mov [BP-2], R0
  mov R0, 0
  mov [BP-1], R0
.for_11_start:
  mov R0, [BP-1]
  mov R1, [BP+2]
  ilt R0, R1
  jf R0, .for_11_end
  mov R0, [BP-2]
  mov R1, global_data
  mov R2, [BP-1]
  iadd R1, R2
  mov R1, [R1]
  iadd R0, R1
  mov [BP-2], R0
.for_11_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_11_start
.for_11_end:
  lea R0, [BP-2]
  mov [SP], R0
  call __function_bump
  mov R0, [BP-2]
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_main escapes=none clobbers=R0-R2
__function_main:
  push BP
  mov BP, SP
  isub SP, 2
  mov R0, 0
  mov [BP-1], R0
.for_12_start:
  mov R0, [BP-1]
  ilt R0, 64
  jf R0, .for_12_end
  mov R0, [BP-1]
  mov R1, global_data
  mov R2, [BP-1]
  iadd R1, R2
  mov [R1], R0
.for_12_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_12_start
.for_12_end:
.for_13_start:
  mov R0, [global_phase]
  ieq R0, 1
  jf R0, .if_14_end
  mov R0, 64
  mov [SP], R0
  call __function_sum
  mov [global_total], R0
.if_14_end:
  mov R0, [global_phase]
  ieq R0, 2
  jf R0, .if_15_end
  mov R0, 64
  mov [SP], R0
  call __function_sum_twice
  mov [global_total], R0
.if_15_end:
  mov R0, [global_phase]
  ieq R0, 3
  jf R0, .if_16_end
  mov R0, 64
  mov [SP], R0
  call __function_escapes
  mov [global_total], R0
.if_16_end:
  mov R0, [global_phase]
  iadd R0, 1
  imod R0, 4
  mov [global_phase], R0
  call __function_end_frame
.for_13_continue:
  jmp .for_13_start
.for_13_end:
.return:
  mov SP, BP
  pop BP
  ret

