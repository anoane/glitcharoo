#include "fi_stm32_dac.h"

#include "stm32g4xx.h"

#include <stdint.h>

#define FI_DAC_PA4_SHIFT 8u

int fi_stm32_dac_enabled(void)
{
    return (DAC1->CR & DAC_CR_EN1) != 0u;
}

uint32_t fi_stm32_dac_code(void)
{
    return DAC1->DOR1 & 0x0FFFu;
}

int fi_stm32_dac_enable(uint32_t code)
{
    if (code > 4095u)
    {
        return 0;
    }
    RCC->AHB2ENR |= RCC_AHB2ENR_DAC1EN | RCC_AHB2ENR_GPIOAEN;
    (void)RCC->AHB2ENR;
    DAC1->CR &= ~DAC_CR_EN1;
    DAC1->MCR &= ~DAC_MCR_MODE1;
    GPIOA->PUPDR &= ~(3u << FI_DAC_PA4_SHIFT);
    GPIOA->MODER |= 3u << FI_DAC_PA4_SHIFT;
    DAC1->DHR12R1 = code;
    DAC1->CR |= DAC_CR_EN1;
    DAC1->DHR12R1 = code;
    return 1;
}

int fi_stm32_dac_write(uint32_t code)
{
    if ((code > 4095u) || (fi_stm32_dac_enabled() == 0))
    {
        return 0;
    }
    DAC1->DHR12R1 = code;
    return 1;
}

void fi_stm32_dac_disable(void)
{
    DAC1->CR &= ~DAC_CR_EN1;
    DAC1->DHR12R1 = 0u;
}
