/* The tester program of the second WeAct when the resident loader (tboot) is in front of it:
   it starts at 0x08002000 and leaves the first 16 bytes of RAM to the loader hand-over word. */
ENTRY(Reset_Handler)
MEMORY { FLASH (rx) : ORIGIN = 0x08002000, LENGTH = 240K   RAM (rwx) : ORIGIN = 0x20000010, LENGTH = 96K - 16   CCM (rwx) : ORIGIN = 0x10000000, LENGTH = 32K }
_estack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
  .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
  .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .ARM.exidx : { *(.ARM.exidx*) } > FLASH
  _sidata = LOADADDR(.data);
  .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  _siccm = LOADADDR(.ccm);
  .ccm : { . = ALIGN(4); _sccm = .; *(.ccm*) . = ALIGN(4); _eccm = .; } > CCM AT > FLASH
  .bss  : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  /* version 3: kept through a reset (the event log, health.c): never cleared by the start-up code */
  .noinit (NOLOAD) : { . = ALIGN(4); *(.noinit*) . = ALIGN(4); _enoinit = .; } > RAM
  _eimage = LOADADDR(.ccm) + SIZEOF(.ccm);       /* end of the program in flash: CRC? covers up to here */
  /DISCARD/ : { *(.comment) *(.note*) *(.ARM.attributes) }
}
