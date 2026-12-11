.section .text
.code64
.extern cpu_fault

# Normalize the CPU frame to [vector, error code, RIP, ...].
.macro fault vector
fault_\vector:
  .if (\vector != 8 && \vector != 10 && \vector != 11 && \vector != 12 && \vector != 13 && \vector != 14 && \vector != 17 && \vector != 21 && \vector != 29 && \vector != 30)
    pushq $0
  .endif
  pushq $\vector
  jmp fault_common
.endm

.irp vector,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  fault \vector
.endr

fault_common:
  cld
  mov 0(%rsp), %rdi
  mov 8(%rsp), %rsi
  mov 16(%rsp), %rdx
  mov %cr2, %rcx
  and $-16, %rsp
  call cpu_fault
1:
  cli
  hlt
  jmp 1b

.section .rodata
.balign 8
.global cpu_fault_stubs
cpu_fault_stubs:
.irp vector,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
  .quad fault_\vector
.endr

.section .note.GNU-stack,"",@progbits
