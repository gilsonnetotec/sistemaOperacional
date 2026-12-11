ENTRY(loader)
OUTPUT_FORMAT(elf32-i386)
OUTPUT_ARCH(i386:i386)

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
    KEEP(*(.multiboot))
    *(.text*)
  } :text

  .rodata ALIGN(4096) :
  {
    *(.rodata*)
    *(.eh_frame*)
  } :rodata

  .data ALIGN(4096) :
  {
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
  } :data

  /DISCARD/ :
  {
    *(.fini_array*)
    *(.comment)
  }
}
