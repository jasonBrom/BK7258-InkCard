ENTRY(test_reset)
MEMORY
{
    CODE (rx) : ORIGIN = 0x10000000, LENGTH = 1M
    RAM (rwx) : ORIGIN = 0x30000000, LENGTH = 32K
}
SECTIONS {
    .vectors : { KEEP(*(.vectors)) } > CODE
    .text : { *(.text*) *(.rodata*) } > CODE
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*); __exidx_end = .; } > CODE
    .data : { *(.data*) } > RAM
    .bss (NOLOAD) : { __bss_start__ = .; *(.bss*) *(COMMON) __bss_end__ = .; } > RAM
    . = ALIGN(8);
    end = .; _end = .;
    __stack = ORIGIN(RAM) + LENGTH(RAM) - 16;
}
