#ifndef BOARD_A_FAULT_FI_STM32_DAC_H
#define BOARD_A_FAULT_FI_STM32_DAC_H

#include <stdint.h>

/* DAC1 channel 1 is the buffered PA4 output. This driver does not infer a
   target rail voltage or a safe external load from its register readback. */
int fi_stm32_dac_enable(uint32_t code);
int fi_stm32_dac_write(uint32_t code);
void fi_stm32_dac_disable(void);
uint32_t fi_stm32_dac_code(void);
int fi_stm32_dac_enabled(void);

#endif
