#include "bsp.h"
static COMP_TypeDef *const C[8] = {0, COMP1, COMP2, COMP3, COMP4, COMP5, COMP6, COMP7};
/* plus inputs used (INPSEL = 0): COMP1 PA1, COMP2 PA7, COMP3 PA0, COMP4 PB0, COMP5 PB13, COMP6
 * PB11, COMP7 PB14 */
void comp_set(int n, int sel)
{
    if (C[n]->CSR & COMP_CSR_LOCK)
        return;
    if (sel < 0)
    {
        C[n]->CSR = 0;
        return;
    }
    C[n]->CSR = ((uint32_t)sel << COMP_CSR_INMSEL_Pos) | COMP_CSR_SCALEN | COMP_CSR_BRGEN |
                (1u << COMP_CSR_HYST_Pos); /* 10 mV hysteresis */
    C[n]->CSR |= COMP_CSR_EN;
    delay_us(200); /* scaler and comparator start-up */
}
int comp_out(int n)
{
    return (C[n]->CSR & COMP_CSR_VALUE) ? 1 : 0;
}
/* A threshold in millivolts for COMP1 (minus input = DAC3 channel 1) or COMP2 (DAC3 channel 2).
 * DAC3 has no pin. */
void comp_thr(int n, int32_t sel)
{
    uint32_t code;
    uint32_t supply_mv;
    if (sel <= 3 || n > 2)
    {
        comp_set(n, (int)sel);
        return;
    }
    supply_mv = adc_vdda_mv();
    if (supply_mv == 0u)
        return;
    RCC->AHB2ENR |= RCC_AHB2ENR_DAC3EN;
    (void)RCC->AHB2ENR;
    if ((DAC3->CR & (DAC_CR_EN1 | DAC_CR_EN2)) != (DAC_CR_EN1 | DAC_CR_EN2))
    {
        DAC3->CR = 0;
        DAC3->MCR = DAC_MCR_HFSEL_1 | (3u << DAC_MCR_MODE1_Pos) |
                    (3u << DAC_MCR_MODE2_Pos); /* to the chip's own parts only, no buffer */
        DAC3->CR = DAC_CR_EN1 | DAC_CR_EN2;
        delay_us(50);
    }
    code = (uint32_t)sel * 4095u / supply_mv;
    if (code > 4095u)
        code = 4095u;
    if (n == 1)
        DAC3->DHR12R1 = code;
    else
        DAC3->DHR12R2 = code;
    if (C[n]->CSR & COMP_CSR_LOCK)
        return;
    C[n]->CSR = COMP_CSR_INMSEL_2 | (1u << COMP_CSR_HYST_Pos);
    C[n]->CSR |= COMP_CSR_EN;
    delay_us(200);
}
int sel_ok(int32_t s)
{
    return (s >= 0 && s <= 3) || (s >= 100 && s <= 3200);
}
