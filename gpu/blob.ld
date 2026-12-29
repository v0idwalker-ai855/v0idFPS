SECTIONS { . = 0; .text : { *(.text.entry) *(.text*) *(.rodata*) } /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) } .bad : { *(.data*) *(.bss*) } ASSERT(SIZEOF(.bad) == 0, "data") }
