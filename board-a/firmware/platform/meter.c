#include "bsp.h"
/* TIM2 counts the 170 MHz clock only while the comparator output is high (gated mode): that is the time spent high.
   TIM5 counts the rising edges. The CPU cycle counter gives the length of the window.
   Version 3: open / read / close, so that LOG DUTY can read the counters in back-to-back windows without stopping them. */
static int meter_comp;
void meter_open(int comp, int32_t sel)
{
    comp_thr(comp, sel); meter_comp = comp;
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN | RCC_APB1ENR1_TIM5EN;
    TIM2->CR1 = 0; TIM5->CR1 = 0; TIM2->DIER = 0;
    TIM2->TISEL = (uint32_t)comp;                                /* tim_ti1 = comparator n, n = 1..5 */
    TIM2->CCMR1 = TIM_CCMR1_CC1S_0; TIM2->CCER = 0;
    TIM2->SMCR = TIM_SMCR_TS_2 | TIM_SMCR_TS_0 | TIM_SMCR_SMS_2 | TIM_SMCR_SMS_0;                     /* trigger TI1FP1, gated */
    TIM2->PSC = 0; TIM2->ARR = 0xFFFFFFFFu; TIM2->EGR = TIM_EGR_UG; TIM2->CNT = 0;
    TIM5->TISEL = (uint32_t)comp + 3u;                           /* on TIM5 the comparators sit three places higher */
    TIM5->CCMR1 = TIM_CCMR1_CC1S_0; TIM5->CCER = 0;
    TIM5->SMCR = TIM_SMCR_TS_2 | TIM_SMCR_TS_0 | TIM_SMCR_SMS_2 | TIM_SMCR_SMS_1 | TIM_SMCR_SMS_0;    /* external clock mode 1 */
    TIM5->PSC = 0; TIM5->ARR = 0xFFFFFFFFu; TIM5->EGR = TIM_EGR_UG; TIM5->CNT = 0;
    TIM2->CR1 = TIM_CR1_CEN; TIM5->CR1 = TIM_CR1_CEN;
    delay_us(100);
}
void meter_read(uint32_t *cycles, uint32_t *high, uint32_t *edges)
{
    __disable_irq(); *cycles = DWT->CYCCNT; *high = TIM2->CNT; *edges = TIM5->CNT; __enable_irq();
}
void meter_close(void) { TIM2->CR1 = 0; TIM5->CR1 = 0; TIM2->SMCR = 0; }
void meter_run(int comp, int32_t sel, uint32_t ms, meter_t *m)
{
    uint32_t c0, g0, e0, c1, g1, e1;
    uint32_t total, high;
    uint64_t f;
    meter_open(comp, sel);
    meter_read(&c0, &g0, &e0);
    delay_ms(ms);
    meter_read(&c1, &g1, &e1);
    meter_close();
    total = c1 - c0; high = g1 - g0;
    m->edges = e1 - e0;
    if (m->edges == 0) { m->duty_ppm = comp_out(meter_comp) ? 1000000u : 0u; m->f_mhz = 0; m->f_hz = 0; return; }
    m->duty_ppm = (uint32_t)udiv64((uint64_t)high * 1000000u, total);
    f = udiv64((uint64_t)m->edges * HCLK_HZ * 1000u, total);
    m->f_mhz = f > 0x7FFFFFFFu ? 0x7FFFFFFFu : (uint32_t)f;
    m->f_hz = (uint32_t)udiv64((uint64_t)m->edges * HCLK_HZ, total);
}
