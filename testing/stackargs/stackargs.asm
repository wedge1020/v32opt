;@hints 1 abi=caller-save
; program start section
  ; the globals start at zero, whatever the BIOS left in RAM
  mov CR, 55
  mov DR, 1
  mov SR, 0
  sets
  call __global_scope_initialization
  call __function_main
  push R0
  call __function_v32_main_exit
  hlt

; location of global variables
  %ifndef global_a
  %define global_a 1
  %endif
  %ifndef global_top
  %define global_top 14
  %endif
  %ifndef global_failed
  %define global_failed 18
  %endif
  %ifndef global_result
  %define global_result 4096
  %endif
  %ifndef global_ops
  %define global_ops 19
  %endif
  %ifndef global_exit_fns_s4
  %define global_exit_fns_s4 21
  %endif
  %ifndef global_n_exit_fns_s4
  %define global_n_exit_fns_s4 53
  %endif
  %ifndef global___v32_exit_status
  %define global___v32_exit_status 54
  %endif
  %ifndef global_handler_s7
  %define global_handler_s7 55
  %endif

__global_scope_initialization:
  push BP
  mov BP, SP
  mov SR, __init_global_a
  mov DR, global_a
  mov CR, 13
  movs
  mov R0, __function_twice
  mov [global_ops], R0
  mov R0, __function_plus3
  mov [%eval(global_ops+1)], R0
  mov SP, BP
  pop BP
  ret

;@fn __function_fail cold noreturn returns=0 escapes=none
__function_fail:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 2
  mov R0, [BP+2]
  mov [global_failed], R0
  mov R0, global_top
  mov [SP], R0
  mov R0, 1
  mov [SP+1], R0
  call __function_longjmp
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_sort returns=0 escapes=none clobbers=R0-R2
__function_sort:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 7
  mov R0, 1
  mov [BP-1], R0
.for_1_start:
  mov R0, [BP-1]
  mov R1, [BP+2]
  mov R1, [R1]
  ilt R0, R1
  jf R0, .for_1_end
  mov R0, [BP+2]
  mov [BP-4], R0
  mov R0, [BP-1]
  mov [BP-5], R0
  mov R0, [BP-5]
  xor R0, 0x80000000
  mov R1, [BP-4]
  mov R1, [R1]
  xor R1, 0x80000000
  ige R0, R1
  jf R0, .if_2_end
  mov R0, [BP-5]
  mov [SP], R0
  call __function_fail
.if_2_end:
  mov R0, [BP-4]
  lea R0, [R0+1]
  mov R1, [BP-5]
  iadd R0, R1
  mov R0, [R0]
  mov [BP-3], R0
  mov R0, [BP-1]
  mov [BP-2], R0
.for_3_start:
  mov R0, [BP-2]
  igt R0, 0
  jf R0, .for_3_end
  mov R0, [BP+2]
  mov [BP-4], R0
  mov R0, [BP-2]
  isub R0, 1
  mov [BP-5], R0
  mov R0, [BP-5]
  xor R0, 0x80000000
  mov R1, [BP-4]
  mov R1, [R1]
  xor R1, 0x80000000
  ige R0, R1
  jf R0, .if_4_end
  mov R0, [BP-5]
  mov [SP], R0
  call __function_fail
.if_4_end:
  mov R0, [BP-4]
  lea R0, [R0+1]
  mov R1, [BP-5]
  iadd R0, R1
  mov R0, [R0]
  mov R1, [BP-3]
  igt R0, R1
  jf R0, .for_3_end
  mov R0, [BP+2]
  mov [BP-4], R0
  mov R0, [BP-2]
  isub R0, 1
  mov [BP-5], R0
  mov R0, [BP-5]
  xor R0, 0x80000000
  mov R1, [BP-4]
  mov R1, [R1]
  xor R1, 0x80000000
  ige R0, R1
  jf R0, .if_6_end
  mov R0, [BP-5]
  mov [SP], R0
  call __function_fail
.if_6_end:
  mov R0, [BP-4]
  lea R0, [R0+1]
  mov R1, [BP-5]
  iadd R0, R1
  mov R0, [R0]
  mov R1, [BP+2]
  mov [BP-4], R1
  mov R1, [BP-2]
  mov [BP-5], R1
  mov R1, [BP-5]
  xor R1, 0x80000000
  mov R2, [BP-4]
  mov R2, [R2]
  xor R2, 0x80000000
  ige R1, R2
  jf R1, .if_5_end
  mov [BP-6], R0
  mov R1, [BP-5]
  mov [SP], R1
  call __function_fail
  mov R1, R0
  mov R0, [BP-6]
.if_5_end:
  mov R1, [BP-4]
  lea R1, [R1+1]
  mov R2, [BP-5]
  iadd R1, R2
  mov [R1], R0
.for_3_continue:
  mov R0, [BP-2]
  mov R1, R0
  isub R1, 1
  mov [BP-2], R1
  jmp .for_3_start
.for_3_end:
  mov R0, [BP-3]
  mov R1, [BP+2]
  mov [BP-4], R1
  mov R1, [BP-2]
  mov [BP-5], R1
  mov R1, [BP-5]
  xor R1, 0x80000000
  mov R2, [BP-4]
  mov R2, [R2]
  xor R2, 0x80000000
  ige R1, R2
  jf R1, .if_7_end
  mov [BP-6], R0
  mov R1, [BP-5]
  mov [SP], R1
  call __function_fail
  mov R1, R0
  mov R0, [BP-6]
.if_7_end:
  mov R1, [BP-4]
  lea R1, [R1+1]
  mov R2, [BP-5]
  iadd R1, R2
  mov [R1], R0
.for_1_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_1_start
.for_1_end:
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_twice leaf escapes=none clobbers=R0-R1
__function_twice:
  push BP  ;@stackargs
  mov BP, SP
  mov R0, 2
  mov R1, [BP+2]
  imul R0, R1
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_plus3 leaf escapes=none clobbers=R0
__function_plus3:
  push BP  ;@stackargs
  mov BP, SP
  mov R0, [BP+2]
  iadd R0, 3
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_step escapes=none
__function_step:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 1
  mov R0, [BP+2]
  mov R1, R0
  ilt R1, 0
  jt R1, .case_15
  mov R1, R0
  igt R1, 5
  jt R1, .case_15
  mov R1, .jtab_0
  iadd R1, R0
  mov R1, [R1]
  jmp R1
.jtab_0:
  pointer .case_9
  pointer .case_10
  pointer .case_11
  pointer .case_12
  pointer .case_13
  pointer .case_14
.case_9:
  mov R0, [BP+3]
  iadd R0, 1
  jmp .return
.case_10:
  mov R0, [BP+3]
  imul R0, 3
  jmp .return
.case_11:
  mov R0, [global_ops]
  mov R1, [BP+3]
  mov [SP], R1
  call R0  ;@stackargs
  jmp .return
.case_12:
  mov R0, [%eval(global_ops+1)]
  mov R1, [BP+3]
  mov [SP], R1
  call R0  ;@stackargs
  jmp .return
.case_13:
  mov R0, [BP+3]
  isub R0, 7
  jmp .return
.case_14:
  mov R0, [BP+3]
  xor R0, 5
  jmp .return
.case_15:
  mov R0, [BP+3]
  jmp .return
.switch_8_end:
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_sum escapes=none
__function_sum:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 7
  mov R0, 0
  mov [BP-2], R0
  mov R0, 0
  mov [BP-1], R0
.for_16_start:
  mov R0, [BP-1]
  mov R1, [BP+3]
  ilt R0, R1
  jf R0, .for_16_end
  mov R0, [BP-2]
  mov R1, [BP+2]
  mov [BP-3], R1
  mov R1, [BP-1]
  mov [BP-4], R1
  mov R1, [BP-4]
  xor R1, 0x80000000
  mov R2, [BP-3]
  mov R2, [R2]
  xor R2, 0x80000000
  ige R1, R2
  jf R1, .if_17_end
  mov [BP-5], R0
  mov R1, [BP-4]
  mov [SP], R1
  call __function_fail
  mov R1, R0
  mov R0, [BP-5]
.if_17_end:
  mov R1, [BP-3]
  lea R1, [R1+1]
  mov R2, [BP-4]
  iadd R1, R2
  mov R1, [R1]
  mov R2, [BP-1]
  iadd R2, 1
  imul R1, R2
  iadd R0, R1
  mov [BP-2], R0
.for_16_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_16_start
.for_16_end:
  mov R0, 0
  mov [BP-1], R0
.for_18_start:
  mov R0, [BP-1]
  ilt R0, 8
  jf R0, .for_18_end
  mov R0, [BP-1]
  mov [SP], R0
  mov R0, [BP-2]
  mov [SP+1], R0
  call __function_step
  imod R0, 10007
  mov [BP-2], R0
.for_18_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_18_start
.for_18_end:
  mov R0, [BP-2]
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_main escapes=all
__function_main:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 3
  mov R0, global_top
  mov [SP], R0
  call __function_setjmp
  jt R0, .if_19_else
  mov R0, global_a
  mov [SP], R0
  call __function_sort
  mov R0, 0
  mov [BP-1], R0
.for_20_start:
  mov R0, [BP-1]
  mov R1, [global_a]
  ilt R0, R1
  jf R0, .for_20_end
  mov R0, %eval(global_a+1)
  mov R1, [BP-1]
  iadd R0, R1
  mov R0, [R0]
  mov R1, global_result
  mov R2, [BP-1]
  iadd R1, R2
  mov [R1], R0
.for_20_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_20_start
.for_20_end:
  mov R0, global_a
  mov [SP], R0
  mov R0, 12
  mov [SP+1], R0
  call __function_sum
  mov [%eval(global_result+12)], R0
  mov R0, global_a
  mov [SP], R0
  mov R0, 13
  mov [SP+1], R0
  call __function_sum
  mov [%eval(global_result+14)], R0
  jmp .if_19_end
.if_19_else:
  mov R0, [global_failed]
  mov [%eval(global_result+13)], R0
.if_19_end:
  mov R0, 99
  mov [%eval(global_result+15)], R0
  mov R0, 0
.return:
  mov SP, BP
  pop BP
  ret

__function_v32_main_exit:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 1
  mov R0, [BP+2]
  mov [SP], R0
  call __function_exit
.return:
  mov SP, BP
  pop BP
  ret

__function_setjmp:
  mov R1, [SP+1]
  mov [R1], BP
  mov R2, SP
  iadd R2, 1
  mov [R1+1], R2
  mov R3, [SP]
  mov [R1+2], R3
  mov R0, 0
  ret

__function_longjmp:
  mov R1, [SP+1]
  mov R0, [SP+2]
  mov R2, R0
  ieq R2, 0
  iadd R0, R2
  mov BP, [R1]
  mov SP, [R1+1]
  mov R3, [R1+2]
  jmp R3

__function_exit:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 1
  mov R0, [BP+2]
  mov [global___v32_exit_status], R0
.for_72_start:
  mov R0, [global_n_exit_fns_s4]
  jf R0, .for_72_end
  mov R0, global_exit_fns_s4
  mov R1, [global_n_exit_fns_s4]
  isub R1, 1
  mov [global_n_exit_fns_s4], R1
  iadd R0, R1
  mov R0, [R0]
  call R0  ;@stackargs
.for_72_continue:
  jmp .for_72_start
.for_72_end:
  mov R0, [BP+2]
  mov [SP], R0
  call __function__Exit
.return:
  mov SP, BP
  pop BP
  ret

__function__Exit:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 4
  mov R0, [BP+2]
  mov [global___v32_exit_status], R0
  call __function___v32_have_kernel
  jf R0, .if_70_end
  mov R0, 2
  mov [SP], R0
  mov R0, [BP+2]
  mov [SP+1], R0
  mov R0, 0
  mov [SP+2], R0
  mov R0, 0
  mov [SP+3], R0
  call __function___v32_syscall
.if_70_end:
.for_71_start:
  hlt
.for_71_continue:
  jmp .for_71_start
.for_71_end:
.return:
  mov SP, BP
  pop BP
  ret

__function_gate_call_s7:
  push BP  ;@stackargs
  mov BP, SP
  MOV R1, [BP+5]
  PUSH R1
  MOV R1, [BP+4]
  PUSH R1
  MOV R1, [BP+3]
  PUSH R1
  MOV R1, [BP+2]
  PUSH R1
  MOV R1, [4194241]
  CALL R1
  IADD SP, 4
.return:
  mov SP, BP
  pop BP
  ret

;@fn __function_gate_cell_s7 clobbers=R0
__function_gate_cell_s7:
  push BP  ;@stackargs
  mov BP, SP
  MOV R0, [4194241]
.return:
  mov SP, BP
  pop BP
  ret

__function_stack_pointer_s7:
  push BP  ;@stackargs
  mov BP, SP
  MOV R0, SP
.return:
  mov SP, BP
  pop BP
  ret

__function___v32_have_kernel:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 2
  mov R0, [global_handler_s7]
  jf R0, .if_1_end
  mov R0, 1
  jmp .return
.if_1_end:
  call __function_gate_cell_s7
  mov [BP-1], R0
  mov R0, [BP-1]
  ieq R0, 0
  jt R0, .skip_0
  mov R0, [BP-1]
  ige R0, 1048576
  jf R0, .if_2_end
  mov R0, [BP-1]
  ilt R0, 1572864
  jf R0, .if_2_end
.skip_0:
  mov R0, 0
  jmp .return
.if_2_end:
  call __function_stack_pointer_s7
  mov [BP-2], R0
  mov R0, [BP-2]
  ige R0, 1048576
  jf R0, .and_end_1
  mov R0, [BP-2]
  ile R0, 1572864
.and_end_1:
.return:
  mov SP, BP
  pop BP
  ret

__function___v32_syscall:
  push BP  ;@stackargs
  mov BP, SP
  isub SP, 4
  mov R0, [global_handler_s7]
  jf R0, .if_3_end
  mov R0, [global_handler_s7]
  mov R1, [BP+2]
  mov [SP], R1
  mov R1, [BP+3]
  mov [SP+1], R1
  mov R1, [BP+4]
  mov [SP+2], R1
  mov R1, [BP+5]
  mov [SP+3], R1
  call R0  ;@stackargs
  jmp .return
.if_3_end:
  call __function___v32_have_kernel
  jt R0, .if_4_end
  mov R0, -38
  jmp .return
.if_4_end:
  mov R0, [BP+2]
  mov [SP], R0
  mov R0, [BP+3]
  mov [SP+1], R0
  mov R0, [BP+4]
  mov [SP+2], R0
  mov R0, [BP+5]
  mov [SP+3], R0
  call __function_gate_call_s7
.return:
  mov SP, BP
  pop BP
  ret

; read-only data
__init_global_a:
  integer 0x0000000C, 0x00000005, 0x00000003, 0x00000009, 0x00000001, 0x0000000C, 0x00000007, 0x00000002
  integer 0x00000008, 0x0000000B, 0x00000004, 0x0000000A, 0x00000006
