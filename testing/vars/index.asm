;@hints 1 abi=caller-save
;@lang c
;@src -
;@var result loc=global_result type=int
;@var hits loc=global_hits type=int[16]
; program start section
  call __function_main
  hlt

; location of global variables
  %ifndef global_result
  %define global_result 1
  %endif
  %ifndef global_hits
  %define global_hits 2
  %endif

;@fn __function_weight lines=5..8 leaf escapes=none clobbers=R0
__function_weight:
;@src index.c:5
  push BP
  mov BP, SP
;@var value loc=BP+2 type=int
;@src index.c:7
  mov R0, [BP+2]
  imul R0, 3
  iadd R0, 1
;@src index.c:8
.return:
  mov SP, BP
  pop BP
  ret

;@src -
;@fn __function_tally lines=10..18 escapes=none clobbers=R0-R2
__function_tally:
;@src index.c:10
  push BP
  mov BP, SP
  isub SP, 4
;@var bonus loc=BP+2 type=int
;@var total loc=BP-1 type=int
;@src index.c:12
  mov R0, [BP+2]
  mov [BP-1], R0
;@src index.c:13
;@scope {
;@var i loc=BP-2 type=int
  mov R0, 0
  mov [BP-2], R0
.for_1_start:
  mov R0, [BP-2]
  ilt R0, 16
  jf R0, .for_1_end
;@src index.c:15
  mov R0, [BP-1]
  mov [BP-3], R0
  mov R1, global_hits
  mov R2, [BP-2]
  iadd R1, R2
  mov R1, [R1]
  mov [SP], R1
  call __function_weight
  mov R1, R0
  mov R0, [BP-3]
  iadd R0, R1
  mov [BP-1], R0
.for_1_continue:
  mov R0, [BP-2]
  mov R1, R0
  iadd R1, 1
  mov [BP-2], R1
  jmp .for_1_start
.for_1_end:
;@scope }
;@src index.c:17
  mov R0, [BP-1]
;@src index.c:18
.return:
  mov SP, BP
  pop BP
  ret

;@src -
;@fn __function_reset lines=20..24 leaf returns=0 escapes=none clobbers=R0-R2
__function_reset:
;@src index.c:20
  push BP
  mov BP, SP
  isub SP, 1
;@src index.c:22
;@scope {
;@var k loc=BP-1 type=int
  mov R0, 0
  mov [BP-1], R0
.for_2_start:
  mov R0, [BP-1]
  ilt R0, 4
  jf R0, .for_2_end
;@src index.c:23
  mov R0, 0
  mov R1, global_hits
  mov R2, [BP-1]
  iadd R1, R2
  mov [R1], R0
.for_2_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_2_start
.for_2_end:
;@scope }
;@src index.c:24
.return:
  mov SP, BP
  pop BP
  ret

;@src -
;@fn __function_main lines=26..32 returns=0 escapes=none clobbers=R0-R2
__function_main:
;@src index.c:26
  push BP
  mov BP, SP
  isub SP, 2
;@src index.c:28
  call __function_reset
;@src index.c:29
;@scope {
;@var n loc=BP-1 type=int
  mov R0, 0
  mov [BP-1], R0
.for_3_start:
  mov R0, [BP-1]
  ilt R0, 16
  jf R0, .for_3_end
;@src index.c:30
  mov R0, [BP-1]
  mov R1, global_hits
  mov R2, [BP-1]
  iadd R1, R2
  mov [R1], R0
.for_3_continue:
  mov R0, [BP-1]
  mov R1, R0
  iadd R1, 1
  mov [BP-1], R1
  jmp .for_3_start
.for_3_end:
;@scope }
;@src index.c:31
  mov R0, 100
  mov [SP], R0
  call __function_tally
  mov [global_result], R0
;@src index.c:32
.return:
  mov SP, BP
  pop BP
  ret

;@src -
