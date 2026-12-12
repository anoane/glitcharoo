/* Host-side register model: a frozen cycle counter and ADC EOC must not hang. */
#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define BSP_H
#define HCLK_HZ 170000000u
#define ADC_CR_ADEN 0x01u
#define ADC_CR_ADSTART 0x02u
#define ADC_CR_ADSTP 0x04u
#define ADC_CR_DEEPPWD 0x08u
#define ADC_CR_ADVREGEN 0x10u
#define ADC_CR_ADCAL 0x20u
/* In the mock, the write-one-to-clear flags remain clear while EOC stalls. */
#define ADC_ISR_EOC 0u
#define ADC_ISR_EOS 0u
#define ADC_ISR_OVR 0u
#define ADC_ISR_ADRDY 0x08u
#define ADC_SQR1_SQ1_Pos 0u
#define RCC_AHB2ENR_ADC12EN 0x01u
#define RCC_AHB2ENR_ADC345EN 0x02u
#define ADC_CCR_CKMODE_0 0x01u
#define ADC_CCR_CKMODE_1 0x02u
#define ADC_CCR_VREFEN 0x04u
#define ADC_CCR_VSENSESEL 0x08u

typedef struct
{
    volatile uint32_t CR;
    volatile uint32_t ISR;
    volatile uint32_t CFGR;
    volatile uint32_t SMPR1;
    volatile uint32_t SMPR2;
    volatile uint32_t SQR1;
    volatile uint32_t DR;
} ADC_TypeDef;
typedef struct
{
    volatile uint32_t CYCCNT;
} DWT_TypeDef;
typedef struct
{
    volatile uint32_t AHB2ENR;
} RCC_TypeDef;
typedef struct
{
    volatile uint32_t CCR;
} ADC_Common_TypeDef;
typedef struct
{
    int32_t min;
    int32_t mean;
    int32_t max;
    int32_t mid_ppm;
    int32_t p1;
    int32_t p99;
} adc_stat_t;

static ADC_TypeDef adc1_registers;
static ADC_TypeDef adc2_registers;
static ADC_TypeDef adc3_registers;
static DWT_TypeDef dwt_registers;
static RCC_TypeDef rcc_registers;
static ADC_Common_TypeDef adc12_common_registers;
static ADC_Common_TypeDef adc345_common_registers;

#define ADC1 (&adc1_registers)
#define ADC2 (&adc2_registers)
#define ADC3 (&adc3_registers)
#define DWT (&dwt_registers)
#define RCC (&rcc_registers)
#define ADC12_COMMON (&adc12_common_registers)
#define ADC345_COMMON (&adc345_common_registers)

void delay_us(uint32_t duration_us)
{
    (void)duration_us;
}

uint64_t udiv64(uint64_t numerator, uint32_t denominator)
{
    return numerator / denominator;
}

int adc_conv_checked(ADC_TypeDef *adc, int channel, int sample_time, uint32_t *code);

#include "../adc.c"

int main(void)
{
    uint32_t code;
    adc_stat_t statistics;

    adc_ready = 1;
    vdda = 3300u;
    ADC1->CR = ADC_CR_ADEN;
    code = 123u;
    assert(adc_conv_checked(ADC1, 3, 3, &code) == 0);
    assert(code == 0u);
    assert(adc_healthy() == 0);
    assert(adc_vdda_last() == 0u);
    assert((ADC1->CR & ADC_CR_ADSTP) != 0u);

    adc_ready = 1;
    vdda = 3300u;
    ADC1->CR = 0u;
    code = 123u;
    assert(adc_conv_checked(ADC1, 3, 3, &code) == 0);
    assert(code == 0u);
    assert(adc_healthy() == 0);

    adc_ready = 1;
    vdda = 3300u;
    ADC1->CR = ADC_CR_ADEN;
    code = 123u;
    assert(adc_conv_checked(ADC1, 19, 3, &code) == 0);
    assert(code == 0u);
    assert(adc_healthy() == 1);

    adc_ready = 0;
    vdda = 0u;
    assert(adc_stats_smp(ADC1, 3, 1, 3, &statistics) == 0);
    assert(adc_init() == 0);
    assert(adc_healthy() == 0);
    return 0;
}
