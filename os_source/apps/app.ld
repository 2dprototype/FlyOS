ENTRY(_start)
SECTIONS { . = 0x300000; .text : { *(.entry) *(.text*) *(.rodata*) *(.data*) *(.bss*) } /DISCARD/ : { *(.note*) *(.comment) *(.eh_frame) } }
