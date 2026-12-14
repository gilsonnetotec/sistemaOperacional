.set MAGIC, 0x1badb002
.set FLAGS, (1 << 0 | 1 << 1)
.set CHECKSUM, -(MAGIC + FLAGS)
.set CODE64, 0x08
.set DATA64, 0x10
.set PAGE_SIZE, 4096
.set BOOT_MAP_SIZE, 8 * 1024 * 1024

.section .multiboot,"a"
.balign 4
.long MAGIC, FLAGS, CHECKSUM

.section .text.boot,"ax"
.code32
.global loader
.extern kmain

loader:
  cli
  cld
  mov %ebx, %esi
  mov %eax, %ebp

  mov $0x80000000, %eax
  cpuid
  cmp $0x80000001, %eax
  jb unsupported_cpu
  mov $0x80000001, %eax
  cpuid
  test $(1 << 29), %edx
  jz unsupported_cpu
  mov %edx, %ebx
  and $(1 << 20), %ebx

  # Map the first 8 MiB, including VGA, the kernel, and the boot stack.
  mov $(pdpt + 3), %eax
  mov %eax, pml4
  mov $(page_directory + 3), %eax
  mov %eax, pdpt
  mov $(page_tables + 3), %eax
  mov %eax, page_directory
  mov $(page_tables + PAGE_SIZE + 3), %eax
  mov %eax, page_directory + 8
  mov $(page_tables + 2 * PAGE_SIZE + 3), %eax
  mov %eax, page_directory + 16
  mov $(page_tables + 3 * PAGE_SIZE + 3), %eax
  mov %eax, page_directory + 24

  xor %ecx, %ecx
  mov $page_tables, %edi
.map_page:
  mov %ecx, %eax
  or $3, %eax
  xor %edx, %edx
  test %ebx, %ebx
  jz .permissions
  mov $0x80000000, %edx
.permissions:
  cmp $__text_start, %ecx
  jb .store_page
  cmp $__rodata_start, %ecx
  jae .read_only
  xor %edx, %edx
.read_only:
  cmp $__data_start, %ecx
  jae .store_page
  and $~2, %eax
.store_page:
  mov %eax, (%edi)
  mov %edx, 4(%edi)
  add $8, %edi
  add $PAGE_SIZE, %ecx
  cmp $BOOT_MAP_SIZE, %ecx
  jb .map_page

  lgdt gdt_pointer
  mov %cr4, %eax
  or $(1 << 5), %eax
  mov %eax, %cr4
  mov $pml4, %eax
  mov %eax, %cr3

  mov $0xc0000080, %ecx
  rdmsr
  or $(1 << 8), %eax
  test %ebx, %ebx
  jz .enable_efer
  or $(1 << 11), %eax
.enable_efer:
  wrmsr
  mov %cr0, %eax
  or $((1 << 31) | (1 << 16)), %eax
  mov %eax, %cr0
  ljmp $CODE64, $long_mode

unsupported_cpu:
  mov $cpu_message, %esi
  mov $0xb8000, %edi
  mov $0x07, %ah
.print_error:
  lodsb
  test %al, %al
  jz .stop32
  stosw
  jmp .print_error
.stop32:
  hlt
  jmp .stop32

.code64
long_mode:
  mov $DATA64, %ax
  mov %ax, %ds
  mov %ax, %es
  mov %ax, %ss
  xor %eax, %eax
  mov %ax, %fs
  mov %ax, %gs
  lea kernel_stack(%rip), %rsp
  # The compiler runtime archives may use SSE2 on the primary CPU.
  mov %cr0, %rax
  and $~((1 << 2) | (1 << 3)), %rax
  or $(1 << 1), %rax
  mov %rax, %cr0
  mov %cr4, %rax
  or $((1 << 9) | (1 << 10)), %rax
  mov %rax, %cr4
  fninit
  ldmxcsr default_mxcsr(%rip)

  mov %esi, %edi
  mov %ebp, %esi
  xor %ebp, %ebp
  call kmain
.stop64:
  cli
  hlt
  jmp .stop64

.section .rodata.boot,"a"
.balign 8
gdt:
  .quad 0
  .quad 0x00af9b000000ffff
  .quad 0x00cf93000000ffff
gdt_pointer:
  .word . - gdt - 1
  .long gdt
.balign 4
default_mxcsr:
  .long 0x1f80
cpu_message:
  .asciz "GJ-TEC-OS requer um processador x86-64."

.section .bss.boot,"aw",@nobits
.balign PAGE_SIZE
pml4:
  .skip PAGE_SIZE
pdpt:
  .skip PAGE_SIZE
page_directory:
  .skip PAGE_SIZE
page_tables:
  .skip 4 * PAGE_SIZE
.balign 16
  .skip 2 * 1024 * 1024
kernel_stack:

.section .note.GNU-stack,"",@progbits
