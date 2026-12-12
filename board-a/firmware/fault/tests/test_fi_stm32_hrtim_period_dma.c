#include "fi_stm32_hrtim_period_dma.h"
#include "fi_stm32_hrtim_period_dma_fake.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

struct fi_fake_hrtim fi_test_hrtim;
struct fi_fake_rcc fi_test_rcc;
struct fi_fake_gpio fi_test_gpioa;
struct fi_fake_dma fi_test_dma1;
struct fi_fake_dma_channel fi_test_dma1_channel4;
struct fi_fake_dmamux_channel fi_test_dmamux1_channel3;
static uint32_t fi_test_primask;
static uint32_t fi_test_irq_enabled;
static uint32_t fi_test_disable_calls;

uint32_t __get_PRIMASK(void)
{
    return fi_test_primask;
}
void __disable_irq(void)
{
    fi_test_disable_calls++;
    fi_test_primask = 1u;
}
void __set_PRIMASK(uint32_t value)
{
    fi_test_primask = value;
}
void NVIC_DisableIRQ(int irq)
{
    assert(irq == DMA1_Channel4_IRQn);
    fi_test_irq_enabled = 0u;
}
void NVIC_ClearPendingIRQ(int irq)
{
    assert(irq == DMA1_Channel4_IRQn);
}
void NVIC_SetPriority(int irq, uint32_t priority)
{
    assert(irq == DMA1_Channel4_IRQn);
    assert(priority == 0u);
}
void NVIC_EnableIRQ(int irq)
{
    assert(irq == DMA1_Channel4_IRQn);
    fi_test_irq_enabled = 1u;
}
void __DSB(void)
{
}

static void reset_hardware(void)
{
    (void)memset(&fi_test_hrtim, 0, sizeof(fi_test_hrtim));
    (void)memset(&fi_test_rcc, 0, sizeof(fi_test_rcc));
    (void)memset(&fi_test_gpioa, 0, sizeof(fi_test_gpioa));
    (void)memset(&fi_test_dma1, 0, sizeof(fi_test_dma1));
    (void)memset(&fi_test_dma1_channel4, 0, sizeof(fi_test_dma1_channel4));
    (void)memset(&fi_test_dmamux1_channel3, 0, sizeof(fi_test_dmamux1_channel3));
    fi_test_primask = 0u;
    fi_test_irq_enabled = 0u;
    fi_test_disable_calls = 0u;
    fi_test_rcc.APB2ENR = RCC_APB2ENR_HRTIM1EN;
    fi_test_rcc.AHB1ENR = RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN;
    fi_test_hrtim.sCommonRegs.ISR = HRTIM_ISR_DLLRDY;
    fi_test_hrtim.sCommonRegs.OENR = HRTIM_OENR_TA2OEN;
    fi_test_hrtim.sMasterRegs.MCR = HRTIM_MCR_TACEN;
    fi_test_hrtim.sTimerxRegs[0].TIMxCR = HRTIM_TIMCR_CONT | HRTIM_TIMCR_PREEN | HRTIM_TIMCR_TRSTU;
    fi_test_hrtim.sTimerxRegs[0].PERxR = 8059u;
    fi_test_hrtim.sTimerxRegs[0].SETx1R = HRTIM_SET1R_PER;
    fi_test_hrtim.sTimerxRegs[0].RSTx1R = HRTIM_RST1R_CMP1;
    fi_test_hrtim.sTimerxRegs[0].OUTxR = HRTIM_OUTR_POL2 | HRTIM_OUTR_FAULT2_1;
    fi_test_gpioa.MODER = 0xAu << 16u;
    fi_test_gpioa.AFR[1] = 0xDDu;
    fi_test_gpioa.IDR = 1u << 9u;
}

static void prepare_burst(struct fi_hrtim_period_dma *burst)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;

    (void)memset(&plan, 0, sizeof(plan));
    (void)memset(&sequence, 0, sizeof(sequence));
    (void)memset(burst, 0, sizeof(*burst));
    plan.carrier_period = 8059u;
    plan.compare_limit_low = 96u;
    plan.compare_limit_high = 7963u;
    plan.minimum_code = 128u;
    plan.maximum_code = 3967u;
    plan.background_code = 2048u;
    plan.post_code = 2048u;
    plan.lease_periods = 12u;
    plan.step_count = 1u;
    plan.steps[0].start_period = 0u;
    plan.steps[0].end_period = 8u;
    plan.steps[0].duty_code = 2000u;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_dma_compile(burst, &sequence) == 1);
}

static void test_arm_and_complete(void)
{
    struct fi_hrtim_period_dma burst;
    struct fi_stm32_hrtim_period_dma adapter;

    reset_hardware();
    prepare_burst(&burst);
    (void)memset(&adapter, 0, sizeof(adapter));
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 123u) == 0);
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 1);
    assert(fi_test_disable_calls == 0u);
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 123u) == 1);
    assert(fi_test_disable_calls == 1u);
    assert(adapter.result == FI_STM32_HRTIM_DMA_RUNNING);
    assert(burst.state == FI_HRTIM_DMA_ACTIVE);
    assert(fi_test_dma1_channel4.CNDTR == burst.transfer_count);
    assert((fi_test_dma1_channel4.CCR & DMA_CCR_EN) != 0u);
    assert(fi_test_dmamux1_channel3.CCR == FI_STM32_HRTIM_DMA_REQUEST);
    assert(fi_test_hrtim.sTimerxRegs[0].CMP1xR == burst.first_compare);
    assert(fi_test_hrtim.sTimerxRegs[0].CMP2xR == FI_STM32_HRTIM_DMA_TRIGGER_COUNT);
    assert(fi_test_hrtim.sTimerxRegs[0].SETx2R == HRTIM_SET2R_PER);
    assert((fi_test_hrtim.sTimerxRegs[0].TIMxDIER & HRTIM_TIMDIER_CMP2DE) != 0u);
    assert((fi_test_hrtim.sCommonRegs.CR1 & HRTIM_CR1_TAUDIS) == 0u);
    assert(fi_test_primask == 0u);
    assert(fi_test_irq_enabled == 1u);

    fi_test_dma1.ISR = DMA_ISR_TCIF4;
    fi_test_dma1_channel4.CNDTR = 0u;
    fi_stm32_hrtim_period_dma_irq(&adapter);
    assert(adapter.result == FI_STM32_HRTIM_DMA_COMPLETE);
    assert(adapter.dma_remaining == 0u);
    assert(burst.state == FI_HRTIM_DMA_DONE);
    assert(fi_test_hrtim.sCommonRegs.ODISR == (HRTIM_ODISR_TA1ODIS | HRTIM_ODISR_TA2ODIS));
    assert(fi_test_dma1_channel4.CCR == 0u);
    assert(fi_test_dmamux1_channel3.CCR == 0u);
    assert(fi_test_irq_enabled == 0u);
    assert(adapter.prepared_generation == 0u);
}

static void test_refuse_other_owners(void)
{
    struct fi_hrtim_period_dma burst;
    struct fi_stm32_hrtim_period_dma adapter;

    reset_hardware();
    prepare_burst(&burst);
    (void)memset(&adapter, 0, sizeof(adapter));
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 1);
    fi_test_dma1_channel4.CCR = DMA_CCR_EN;
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    fi_test_dma1_channel4.CCR = 0u;
    fi_test_dmamux1_channel3.CCR = 57u;
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    fi_test_dmamux1_channel3.CCR = 0u;
    fi_test_hrtim.sTimerxRegs[0].TIMxDIER = HRTIM_TIMDIER_CMP2DE;
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    fi_test_hrtim.sTimerxRegs[0].TIMxDIER = 0u;
    fi_test_hrtim.sCommonRegs.OENR |= HRTIM_OENR_TA1OEN;
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    fi_test_hrtim.sCommonRegs.OENR &= ~HRTIM_OENR_TA1OEN;
    fi_test_gpioa.IDR = 0u;
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    fi_test_gpioa.IDR = 1u << 9u;
    fi_test_gpioa.AFR[1] = 0xCCu;
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    fi_test_gpioa.AFR[1] = 0xDDu;
    fi_test_hrtim.sTimerxRegs[0].SETx1R = 0u;
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    fi_test_hrtim.sTimerxRegs[0].SETx1R = HRTIM_SET1R_PER;
    burst.dma_compares[0] = 0u;
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 0);
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    assert(adapter.result == FI_STM32_HRTIM_DMA_IDLE);
    assert(burst.state == FI_HRTIM_DMA_READY);
    assert(fi_test_primask == 0u);
}

static void test_stale_preparation(void)
{
    struct fi_hrtim_period_dma burst;
    struct fi_stm32_hrtim_period_dma adapter;
    uint32_t first_generation;

    reset_hardware();
    prepare_burst(&burst);
    (void)memset(&adapter, 0, sizeof(adapter));
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 1);
    first_generation = burst.generation;
    prepare_burst(&burst);
    assert(burst.generation != first_generation);
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    assert(fi_test_hrtim.sCommonRegs.OENR == HRTIM_OENR_TA2OEN);
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 1);
    burst.dma_compares[burst.final_period] = 0u;
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 0u) == 0);
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 0);
    assert(adapter.prepared_generation == 0u);
    assert(fi_test_hrtim.sCommonRegs.OENR == HRTIM_OENR_TA2OEN);
}

static void test_fault_and_cancel(void)
{
    struct fi_hrtim_period_dma burst;
    struct fi_stm32_hrtim_period_dma adapter;

    reset_hardware();
    prepare_burst(&burst);
    (void)memset(&adapter, 0, sizeof(adapter));
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 1);
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 100u) == 1);
    fi_test_dma1.ISR = DMA_ISR_TEIF4;
    fi_stm32_hrtim_period_dma_irq(&adapter);
    assert(adapter.result == FI_STM32_HRTIM_DMA_ERROR);
    assert(burst.state == FI_HRTIM_DMA_FAULT);

    reset_hardware();
    prepare_burst(&burst);
    (void)memset(&adapter, 0, sizeof(adapter));
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 1);
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 100u) == 1);
    fi_stm32_hrtim_period_dma_cancel(&adapter);
    assert(adapter.result == FI_STM32_HRTIM_DMA_CANCELLED);
    assert(burst.state == FI_HRTIM_DMA_STOPPED);

    reset_hardware();
    prepare_burst(&burst);
    (void)memset(&adapter, 0, sizeof(adapter));
    assert(fi_stm32_hrtim_period_dma_prepare(&adapter, &burst) == 1);
    assert(fi_stm32_hrtim_period_dma_arm(&adapter, &burst, 100u) == 1);
    fi_stm32_hrtim_period_dma_watchdog(&adapter, 109u);
    assert(adapter.result == FI_STM32_HRTIM_DMA_RUNNING);
    fi_stm32_hrtim_period_dma_watchdog(&adapter, 110u);
    assert(adapter.result == FI_STM32_HRTIM_DMA_ERROR);
}

int main(void)
{
    test_arm_and_complete();
    test_refuse_other_owners();
    test_stale_preparation();
    test_fault_and_cancel();
    return 0;
}
