/* STM32F205RC application (src/bootshare.h):
 *   0x08010000  192 KB application: vectors, header at +0x200, code, CRC-32 trailer
 * Sectors 1-3 (0x08004000-0x0800FFFF) hold the data (settings.c). The top 16 bytes of RAM hold the
 * bootloader request word, the stack starts below them. */
ENTRY(Reset_Handler)
MEMORY {
    FLASH (rx)  : ORIGIN = 0x08010000, LENGTH = 192K
    RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 96K - 16
}
_estack = ORIGIN(RAM) + LENGTH(RAM);

SECTIONS {
    .isr_vector : { KEEP(*(.isr_vector)) . = 0x200; KEEP(*(.app_header)) } > FLASH
    .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
    .ARM.exidx : { *(.ARM.exidx*) . = ALIGN(4); } > FLASH
    _sidata = LOADADDR(.data);
    .data : { _sdata = .; *(.data*) *(.ramfunc*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
    _app_end = LOADADDR(.data) + SIZEOF(.data);     /* the CRC-32 trailer goes here */
    .bss  : { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
    end = _ebss;   /* heap start for newlib _sbrk (used by snprintf) */
}
