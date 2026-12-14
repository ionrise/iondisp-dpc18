MEMORY { RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 96K }
_estack = 0x20018000;
SECTIONS {
  .text : { KEEP(*(.entry)) *(.text*) *(.rodata*) } > RAM
  .data : { *(.data*) } > RAM
  .bss (NOLOAD) : { *(.bss*) *(COMMON) } > RAM
  .res 0x20010000 (NOLOAD) : { KEEP(*(.res)) } > RAM
}
