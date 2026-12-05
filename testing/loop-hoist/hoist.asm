  call __function_main
  hlt

__function_main:
  push BP
  mov BP, SP
  isub SP, 2
  mov R0, -7
  mov [SP], R0
  mov R0, 5
  mov [SP+1], R0
  mov R1, 4
  mov R2, 7
  mov R3, 10
  mov R4, 13
  mov R5, 16
  mov R6, 19
  mov R7, 22
  mov R8, 25
  mov R9, 28
  mov R10, 31
  call __function_fire_move
  mov [8193], R1
  mov R0, -7
  mov [SP], R0
  mov R0, 5
  mov [SP+1], R0
  mov R1, 4
  mov R2, 7
  mov R3, 10
  mov R4, 13
  mov R5, 16
  mov R6, 19
  mov R7, 22
  mov R8, 25
  mov R9, 28
  mov R10, 31
  call __function_fire_fold
  mov [8209], R1
  mov [8210], R2
  mov R0, -7
  mov [SP], R0
  mov R0, 5
  mov [SP+1], R0
  mov R1, 4
  mov R2, 7
  mov R3, 10
  mov R4, 13
  mov R5, 16
  mov R6, 19
  mov R7, 22
  mov R8, 25
  mov R9, 28
  mov R10, 31
  call __function_fire_copy
  mov [8225], R1
  mov [8226], R2
  mov [8227], R3
  mov R0, -7
  mov [SP], R0
  mov R0, 5
  mov [SP+1], R0
  mov R1, 4
  mov R2, 7
  mov R3, 10
  mov R4, 13
  mov R5, 16
  mov R6, 19
  mov R7, 22
  mov R8, 25
  mov R9, 28
  mov R10, 31
  call __function_keep_store
  mov [8241], R1
  mov [8242], R2
  mov R0, -7
  mov [SP], R0
  mov R0, 5
  mov [SP+1], R0
  mov R1, 4
  mov R2, 7
  mov R3, 10
  mov R4, 13
  mov R5, 16
  mov R6, 19
  mov R7, 22
  mov R8, 25
  mov R9, 28
  mov R10, 31
  call __function_keep_div
  mov [8257], R1
  mov [8258], R2
  mov R0, -7
  mov [SP], R0
  mov R0, 5
  mov [SP+1], R0
  mov R1, 4
  mov R2, 7
  mov R3, 10
  mov R4, 13
  mov R5, 16
  mov R6, 19
  mov R7, 22
  mov R8, 25
  mov R9, 28
  mov R10, 31
  call __function_keep_zero
  mov [8273], R1
  mov [8275], R3
  mov R0, -7
  mov [SP], R0
  mov R0, 5
  mov [SP+1], R0
  mov R1, 4
  mov R2, 7
  mov R3, 10
  mov R4, 13
  mov R5, 16
  mov R6, 19
  mov R7, 22
  mov R8, 25
  mov R9, 28
  mov R10, 31
  call __function_keep_call
  mov [8289], R1
  mov [8291], R3
  mov R0, -7
  mov [SP], R0
  mov R0, 5
  mov [SP+1], R0
  mov R1, 4
  mov R2, 7
  mov R3, 10
  mov R4, 13
  mov R5, 16
  mov R6, 19
  mov R7, 22
  mov R8, 25
  mov R9, 28
  mov R10, 31
  call __function_leaf
  mov SP, BP
  pop BP
  ret

__function_fire_move:
  push BP
  mov BP, SP
  mov R9, 0
_a_loop:
  mov R10, R9
  ilt R10, 4
  jf R10, _a_end
  mov R3, 40
  imul R3, 3
  iadd R1, R3
  iadd R9, 1
  jmp _a_loop
_a_end:
  mov SP, BP
  pop BP
  ret

__function_fire_fold:
  push BP
  mov BP, SP
  mov R9, 0
_b_loop:
  mov R10, R9
  ilt R10, 4
  jf R10, _b_end
  mov R2, [BP+2]
  iadd R1, R2
  mov R2, R1
  iadd R9, 1
  jmp _b_loop
_b_end:
  mov SP, BP
  pop BP
  ret

__function_fire_copy:
  push BP
  mov BP, SP
  mov R9, 0
_c_loop:
  mov R10, R9
  ilt R10, 4
  jf R10, _c_end
  mov R2, R4
  imul R2, 7
  iadd R1, R2
  iadd R2, R1
  mov R3, R2
  iadd R9, 1
  jmp _c_loop
_c_end:
  mov SP, BP
  pop BP
  ret

__function_keep_store:
  push BP
  mov BP, SP
  mov R9, 0
_d_loop:
  mov R10, R9
  ilt R10, 4
  jf R10, _d_end
  mov R2, [BP+2]
  iadd R1, R2
  mov [BP+2], R1
  mov R2, 0
  iadd R9, 1
  jmp _d_loop
_d_end:
  mov SP, BP
  pop BP
  ret

__function_keep_div:
  push BP
  mov BP, SP
  mov R9, 0
_e_loop:
  mov R10, R9
  ilt R10, 0
  jf R10, _e_end
  mov R2, R4
  idiv R2, R5
  iadd R1, R2
  mov R2, 0
  iadd R9, 1
  jmp _e_loop
_e_end:
  mov SP, BP
  pop BP
  ret

__function_keep_zero:
  push BP
  mov BP, SP
  mov R9, 0
_f_loop:
  mov R10, R9
  ilt R10, 0
  jf R10, _f_end
  mov R3, 40
  iadd R1, 1
  iadd R9, 1
  jmp _f_loop
_f_end:
  mov SP, BP
  pop BP
  ret

__function_keep_call:
  push BP
  mov BP, SP
  mov R9, 0
_g_loop:
  mov R10, R9
  ilt R10, 3
  jf R10, _g_end
  mov R3, 40
  call __function_leaf
  iadd R1, R3
  iadd R9, 1
  jmp _g_loop
_g_end:
  mov SP, BP
  pop BP
  ret

__function_leaf:
  ret

