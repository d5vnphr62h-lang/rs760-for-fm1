/* Isolated code/data layout for the PCM portability probe only.
 * This is not a firmware image layout and must never be flashed. */
ENTRY(s760_target_probe)
MEMORY {
  flash (rx) : ORIGIN = 0x02000120, LENGTH = 0x10000
  ram (rwx) : ORIGIN = 0x01C40000, LENGTH = 0x10000
}
SECTIONS {
  .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > flash
  .data : ALIGN(4) { *(.data*) . = ALIGN(4); } > ram AT> flash
  .bss (NOLOAD) : ALIGN(4) { *(.bss*) *(COMMON) . = ALIGN(4); } > ram
}
