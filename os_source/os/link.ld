ENTRY(_start)
SECTIONS {
  . = 0x1000;
  .text : { *(.text.start) *(.text*) }
  .rodata : { *(.rodata*) }
  . = ALIGN(16);
  __guard_end = .;
  .data : { *(.data*) }
  . = ALIGN(16);
  __bss_start = .;
  .bss : { *(.bss*) *(COMMON) }
  . = ALIGN(16);
  __bss_end = .;
  /DISCARD/ : { *(.note*) *(.comment) *(.eh_frame) }
}
