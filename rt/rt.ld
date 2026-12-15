/* RT build: app in XIP flash behind Bafang's updater, data and stack in DTCM (as Bafang's app). */
MEMORY {
    FLASH (rx)  : ORIGIN = 0x60080000, LENGTH = 0x36480   /* no larger than Bafang's own image */
    DTCM  (rwx) : ORIGIN = 0x20000000, LENGTH = 128K
}
_estack = ORIGIN(DTCM) + LENGTH(DTCM);

SECTIONS {
    .text : {
        KEEP(*(.isr_vector))
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH
    .ARM.exidx : { *(.ARM.exidx*) } > FLASH
    _sidata = LOADADDR(.data);
    .data : {
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > DTCM AT > FLASH
    .bss (NOLOAD) : {
        _sbss = .;
        *(.bss*) *(COMMON)
        . = ALIGN(4);
        _ebss = .;
        end = .;
    } > DTCM
    _image_end = LOADADDR(.data) + SIZEOF(.data);
}
