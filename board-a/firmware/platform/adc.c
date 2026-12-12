#include "bsp.h"
#include <limits.h>

#define VREFINT_CAL (*(const uint16_t *)0x1FFF75AAu)
#define ADC_WAIT_CYCLES (HCLK_HZ / 100u)
#define ADC_MAX_POLLS 1000000u

static volatile uint32_t vdda;
static volatile int adc_ready;

static int adc_delay_us(uint32_t duration_us)
{
    uint32_t started = DWT->CYCCNT;
    uint32_t polls = 0u;
    uint32_t cycles = duration_us * (HCLK_HZ / 1000000u);

    while ((uint32_t)(DWT->CYCCNT - started) < cycles)
    {
        if (++polls >= ADC_MAX_POLLS)
            return 0;
    }
    return 1;
}

static int adc_wait(const volatile uint32_t *reg, uint32_t mask, int set)
{
    uint32_t started = DWT->CYCCNT;
    uint32_t polls = 0u;

    while (((*reg & mask) != 0u) != (set != 0))
    {
        if ((uint32_t)(DWT->CYCCNT - started) >= ADC_WAIT_CYCLES || ++polls >= ADC_MAX_POLLS)
            return 0;
    }
    return 1;
}

static int one_adc(ADC_TypeDef *a)
{
    a->CR &= ~ADC_CR_DEEPPWD;
    a->CR |= ADC_CR_ADVREGEN;
    if (!adc_delay_us(50u))
        return 0;
    a->CR |= ADC_CR_ADCAL;
    if (!adc_wait(&a->CR, ADC_CR_ADCAL, 0))
        return 0;
    if (!adc_delay_us(5u))
        return 0;
    a->ISR = ADC_ISR_ADRDY;
    a->CR |= ADC_CR_ADEN;
    if (!adc_wait(&a->ISR, ADC_ISR_ADRDY, 1))
        return 0;
    a->CFGR = 0u;
    return 1;
}

int adc_healthy(void)
{
    return adc_ready;
}

uint32_t adc_conv(ADC_TypeDef *a, int ch, int smp)
{
    uint32_t code;

    return adc_conv_checked(a, ch, smp, &code) ? code : UINT32_MAX;
}

int adc_conv_checked(ADC_TypeDef *a, int ch, int smp, uint32_t *code)
{
    uint32_t started;
    uint32_t polls;

    if (code != 0)
        *code = 0u;
    if (a == 0 || code == 0 || !adc_ready || ch < 0 || ch > 18 || smp < 0 || smp > 7)
        return 0;
    if ((a->CR & ADC_CR_ADEN) == 0u)
    {
        adc_ready = 0;
        vdda = 0u;
        return 0;
    }
    if (ch < 10)
        a->SMPR1 = (uint32_t)smp << (3u * (uint32_t)ch);
    else
        a->SMPR2 = (uint32_t)smp << (3u * (uint32_t)(ch - 10));
    a->SQR1 = (uint32_t)ch << ADC_SQR1_SQ1_Pos;
    a->ISR = ADC_ISR_EOC | ADC_ISR_EOS | ADC_ISR_OVR;
    a->CR |= ADC_CR_ADSTART;
    started = DWT->CYCCNT;
    polls = 0u;
    while ((a->ISR & ADC_ISR_EOC) == 0u)
    {
        if ((a->ISR & ADC_ISR_OVR) != 0u || (uint32_t)(DWT->CYCCNT - started) >= HCLK_HZ / 1000u ||
            ++polls >= 100000u)
        {
            a->CR |= ADC_CR_ADSTP;
            adc_ready = 0;
            vdda = 0u;
            return 0;
        }
    }
    *code = a->DR;
    if (*code > 4095u)
    {
        adc_ready = 0;
        vdda = 0u;
        return 0;
    }
    return 1;
}

uint32_t adc_vdda_last(void)
{
    return adc_ready ? vdda : 0u;
}

uint32_t adc_vdda_mv(void)
{
    uint32_t s = 0;
    uint32_t code;
    int i;

    if (!adc_ready)
        return 0u;
    for (i = 0; i < 16; i++)
    {
        if (!adc_conv_checked(ADC1, 18, 6, &code))
            return 0u;
        s += code;
    }
    if (s == 0u)
    {
        adc_ready = 0;
        vdda = 0u;
        return 0u;
    }
    vdda = (uint32_t)udiv64((uint64_t)3000u * VREFINT_CAL * 16u, s);
    return vdda;
}

int adc_init(void)
{
    adc_ready = 0;
    vdda = 0u;
    RCC->AHB2ENR |= RCC_AHB2ENR_ADC12EN | RCC_AHB2ENR_ADC345EN;
    /* clock = HCLK / 4 = 42.5 MHz. Version 3: also the path to the temperature sensor (ADC1 channel
       16), set here while the converters are still off; it costs nothing until that channel is
       converted (TEMP?, SELFTEST) */
    ADC12_COMMON->CCR = ADC_CCR_CKMODE_0 | ADC_CCR_CKMODE_1 | ADC_CCR_VREFEN | ADC_CCR_VSENSESEL;
    ADC345_COMMON->CCR = ADC_CCR_CKMODE_0 | ADC_CCR_CKMODE_1;
    if (!one_adc(ADC1) || !one_adc(ADC2) || !one_adc(ADC3))
        return 0;
    adc_ready = 1;
    return adc_vdda_mv() != 0u;
}
/* CPU-only histogram; ADC DMA uses its separate ordinary-SRAM sample buffer. */
#if defined(STM32G474xx)
#define FI_CPU_CCM __attribute__((section(".ccm.data")))
#else
#define FI_CPU_CCM
#endif
static uint32_t hist[1024] FI_CPU_CCM = {0};
#undef FI_CPU_CCM
/* 4 codes (3.2 mV) a bin: the 1st and 99th percentile */
/* Millivolts at the middle of the bin holding the zero-based sorted sample. */
static int32_t pct(uint32_t k)
{
    uint32_t c = 0;
    uint32_t b;
    for (b = 0; b < 1024u; b++)
    {
        c += hist[b];
        if (c > k)
            return (int32_t)((b * 4u + 2u) * vdda / 4095u);
    }
    return (int32_t)vdda;
}
int adc_stats_smp(ADC_TypeDef *adc, int ch, int n, int smp, adc_stat_t *o)
{
    uint32_t mn = 4095, mx = 0, mid = 0, lfsr = 0xACE1u;
    uint64_t sum = 0;
    uint32_t lo;
    uint32_t hi;
    uint32_t v;
    volatile uint32_t k;
    int b, i;
    if (o == 0 || vdda == 0u || !adc_ready)
        return 0;
    lo = 450u * 4095u / vdda;
    hi = 1350u * 4095u / vdda;
    memset(o, 0, sizeof *o);
    for (b = 0; b < 1024; b++)
        hist[b] = 0;
    if (n < 1)
        n = 1;
    /* by default 47.5 cycles for a few samples, 24.5 cycles (0.87 us a sample) for many. Measured
       on both boards (2026-12-07): 2.5 cycles read 2.4 to 3.7 % low (internal reference 1182 mV
       against 1211 mV, the 1.8 V rail 1738 mV against 1805 mV, a 3.26 V high level as 3.14 V); 6.5
       and 12.5 cycles have not settled either; from 24.5 cycles on the reading is the same. */
    if (smp < 0 || smp > 7)
        smp = n <= 64 ? 4 : 3;
    if (!adc_conv_checked(adc, ch, smp, &v))
        return 0;
    for (i = 0; i < n; i++)
    {
        if (!adc_conv_checked(adc, ch, smp, &v))
            return 0;
        if (v < mn)
            mn = v;
        if (v > mx)
            mx = v;
        if (v > lo && v < hi)
            mid++;
        sum += v;
        hist[v >> 2u]++;
        lfsr =
            (lfsr >> 1u) ^
            (-(lfsr & 1u) & 0xB400u); /* a random pause, so that sampling never locks to the PWM */
        for (k = lfsr & 63u; k; k--)
        {
        }
    }
    o->min = (int32_t)(mn * vdda / 4095u);
    o->max = (int32_t)(mx * vdda / 4095u);
    o->mean = (int32_t)udiv64(sum * vdda, 4095u * (uint32_t)n);
    o->mid_ppm = (int32_t)udiv64((uint64_t)mid * 1000000u, (uint32_t)n);
    /* the levels of a logic signal without its rare spikes: a spike after an edge is caught by a
     * few samples in a hundred */
    o->p1 = pct((uint32_t)n / 100u);
    o->p99 = pct((uint32_t)n - 1u - (uint32_t)n / 100u);
    return 1;
}
int adc_stats(ADC_TypeDef *adc, int ch, int n, adc_stat_t *o)
{
    return adc_stats_smp(adc, ch, n, -1, o);
}
