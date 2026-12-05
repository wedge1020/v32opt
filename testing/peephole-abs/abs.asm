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
  call __function_fire_ilt
  mov [8194], R2
  mov [8195], R3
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
  call __function_fire_jt
  mov [8210], R2
  mov [8211], R3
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
  call __function_fire_min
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
  call __function_fire_frame
  mov [8240], R0
  mov [8241], R1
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
  call __function_keep_bool
  mov [8258], R2
  mov [8259], R3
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
  call __function_keep_float
  mov [8274], R2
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
  call __function_keep_frame_live
  mov [8288], R0
  mov [8289], R1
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
  call __function_keep_other
  mov [8306], R2
  mov [8307], R3
  mov SP, BP
  pop BP
  ret

__function_fire_ilt:
  mov R2, -9
  mov R3, R2
  ilt R3, 0
  jf R3, _a
  isgn R2
_a:
  mov R3, 0
  ret

__function_fire_jt:
  mov R2, -9
  mov R2, R3
  ige R3, 0
  jt R3, _b
  imul R2, -1
_b:
  mov R3, 0
  ret

__function_fire_min:
  mov R2, 0x80000000
  mov R3, R2
  ile R3, 0
  jf R3, _c
  isgn R2
_c:
  mov R3, 0
  ret

__function_fire_frame:
  push BP
  mov BP, SP
  mov R0, [BP+2]
  ilt R0, 0
  jf R0, _d
  mov R1, [BP+2]
  isgn R1
  mov [BP+2], R1
_d:
  mov R1, 0
  mov R0, [BP+2]
  mov SP, BP
  pop BP
  ret

__function_keep_bool:
  mov R2, -9
  mov R3, R2
  ilt R3, 0
  jf R3, _e
  isgn R2
_e:
  ret

__function_keep_float:
  mov R2, -2.5
  mov R3, R2
  flt R3, 0.0
  jf R3, _f
  fsgn R2
_f:
  mov R3, 0
  ret

__function_keep_frame_live:
  push BP
  mov BP, SP
  mov R0, [BP+2]
  ilt R0, 0
  jf R0, _g
  mov R1, [BP+2]
  isgn R1
  mov [BP+2], R1
_g:
  mov R0, [BP+2]
  mov SP, BP
  pop BP
  ret

__function_keep_other:
  mov R2, -9
  mov R3, R4
  ilt R3, 0
  jf R3, _h
  isgn R2
_h:
  mov R3, 0
  ret

