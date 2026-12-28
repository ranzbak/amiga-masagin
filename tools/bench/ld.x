SECTIONS {                                      /* the bench's registers are at $F100 */
  . = 0;
  .vec : { KEEP(*(.vectors)) }
  .text 0x10000 + OFF : SUBALIGN(4) { *(.text*) }              /* OFF: AmigaDOS loads code at a multiple of 8, not of 16 */
  .data : { *(.rodata*) *(.data*) }
  . = 0x40000;
  .bss (NOLOAD) : { *(.bss*) *(COMMON) }
  /DISCARD/ : { *(.comment) *(.note*) }
}
