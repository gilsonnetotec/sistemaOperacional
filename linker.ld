ENTRY(loader)
OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)

PHDRS
{
  text PT_LOAD FLAGS(5);
  rodata PT_LOAD FLAGS(4);
  data PT_LOAD FLAGS(6);
  stack PT_GNU_STACK FLAGS(6);
}

SECTIONS
{
  . = 0x0100000;

  .text :
  {
    __text_start = .;
    KEEP(*(.multiboot))
    *(.text.boot)
    *(.text*)
  } :text

  .rodata ALIGN(4096) :
  {
    __rodata_start = .;
    *(.rodata*)
    *(.gcc_except_table*)
    . = ALIGN(8);
    __eh_frame_start = .;
    KEEP(*(.eh_frame))
    LONG(0)
  } :rodata

  .data ALIGN(4096) :
  {
    __data_start = .;
    start_ctors = .;
    KEEP(*(.init_array))
    KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
    end_ctors = .;
    *(.data*)
    *(.got*)
  } :data

  .bss :
  {
    *(.bss*)
    *(COMMON)
  } :data

  ASSERT(. <= 0x400000, "O kernel excede o mapa inicial de 4 MiB")

  /DISCARD/ :
  {
    *(.fini_array*)
    *(.comment)
  }
}
