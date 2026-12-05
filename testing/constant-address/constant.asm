%define SLOT 0x3008
%define OTHER 0x3020
%define NEXT 0x3009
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
  call __function_fire_numbers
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
  call __function_fire_define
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
  call __function_keep_same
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
  call __function_keep_regbase
  mov [8243], R3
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
  call __function_fire_fsub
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
  call __function_keep_fzero
  mov [8273], R1
  mov [8274], R2
  mov SP, BP
  pop BP
  ret

__function_fire_numbers:
  mov [0x3000], R1
  mov [0x3001], R2
  mov R3, [0x3000]
  ret

__function_fire_define:
  mov [SLOT], R1
  mov [NEXT], R2
  mov [0x3010], R4
  mov R3, [SLOT]
  ret

__function_keep_same:
  mov [0x3020], R1
  mov [OTHER], R2
  mov R3, [0x3020]
  ret

__function_keep_regbase:
  mov R5, 0x3030
  mov [0x3030], R1
  mov [R5], R2
  mov R3, [0x3030]
  ret

__function_fire_fsub:
  mov R1, -0.0
  fsub R1, 0.0
  mov R2, 2.5
  fsub R2, 0
  ret

__function_keep_fzero:
  mov R1, -0.0
  fadd R1, 0.0
  mov R2, 0.0
  fsub R2, -0.0
  ret

