/* STM32G474CE: last 64 KB reserved exclusively for append-only journal. */
ENTRY(Reset_Handler)
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 448K
  JOURNAL (r): ORIGIN = 0x08070000, LENGTH = 64K
  RAM (rwx)   : ORIGIN = 0x20000000, LENGTH = 96K
  CCM (rwx)   : ORIGIN = 0x10000000, LENGTH = 32K
}
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS
{
  .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
  .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .ARM.exidx : { *(.ARM.exidx*) } > FLASH
  _sidata = LOADADDR(.data);
  .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  _siccm = LOADADDR(.ccm);
  .ccm : { . = ALIGN(4); _sccm = .; *(.ccm*) . = ALIGN(4); _eccm = .; } > CCM AT > FLASH
  .bss : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  .noinit (NOLOAD) : { . = ALIGN(4); *(.noinit*) . = ALIGN(4); _enoinit = .; } > RAM
  _eimage = LOADADDR(.ccm) + SIZEOF(.ccm);
  ASSERT(_eimage <= ORIGIN(JOURNAL), "Board A image overlaps journal")
  ASSERT(_enoinit + 6144 <= _estack, "Board A SRAM stack reserve below 6144 bytes")
  /DISCARD/ : { *(.comment) *(.note*) *(.ARM.attributes) }
}
