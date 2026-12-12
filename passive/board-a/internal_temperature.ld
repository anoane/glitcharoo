/* P1 on-chip sensor test. The complete image must fit one 2 KiB flash page. */
ENTRY(temperature_reset)
MEMORY
{
  FIRST_PAGE (rx) : ORIGIN = 0x08000000, LENGTH = 2048
  RAM (rw) : ORIGIN = 0x20000000, LENGTH = 16384
}

adc_clock = 0x4002104c;
adc_common = 0x50000308;
adc_control = 0x50000008;
adc_status = 0x50000000;
adc_sampling = 0x50000018;
adc_sequence = 0x50000030;
adc_result = 0x50000040;
tick_control = 0xe000e010;
tick_reload = 0xe000e014;
tick_current = 0xe000e018;

published_length = ORIGIN(RAM);
boot_number = ORIGIN(RAM) + 4;
boot_inverse = ORIGIN(RAM) + 8;
published_bytes = ORIGIN(RAM) + 12;

SECTIONS
{
  .vectors : {
    LONG(ORIGIN(RAM) + LENGTH(RAM))
    LONG(temperature_reset | 1)
    LONG(temperature_fault | 1) LONG(temperature_fault | 1)
    LONG(temperature_fault | 1) LONG(temperature_fault | 1)
    LONG(temperature_fault | 1) LONG(0)
    LONG(0) LONG(0) LONG(0) LONG(temperature_fault | 1)
    LONG(temperature_fault | 1) LONG(0)
    LONG(temperature_fault | 1) LONG(temperature_fault | 1)
  } > FIRST_PAGE
  .text : {
    *(.text*) *(.rodata*)
    . = ALIGN(8);
  } > FIRST_PAGE
  .unexpected : { *(.data*) *(.bss*) *(COMMON) } > RAM
  ASSERT(SIZEOF(.unexpected) == 0, "Startup has no initialized runtime")
  ASSERT(SIZEOF(.vectors) == 64, "Invalid reset vector table")
  /DISCARD/ : { *(.comment) *(.note*) }
}
