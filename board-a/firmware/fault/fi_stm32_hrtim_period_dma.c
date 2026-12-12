/* Method credit: kate-land/ga100vfi, commit b71e3990cc652a07cdbb5c6d1192e3e8116692d2.
 * Rewritten STM32G474 HRTIM/DMA adapter for Board A's existing PA8/PA9 path.
 * MIT permission notice: ../../../third_party/attribution/kate-land-ga100vfi.LICENSE.
 */
#include "fi_stm32_hrtim_period_dma.h"
#include "fi_hrtim_period_dma.h"

#if defined(FI_STM32_HRTIM_DMA_TEST)
#include "tests/fi_stm32_hrtim_period_dma_fake.h"
#else
#include "stm32g4xx.h"
#endif

#include <stddef.h>
#include <stdint.h>

#define FI_STM32_HRTIM_DMA_SRAM_START 0x20000000u
#define FI_STM32_HRTIM_DMA_SRAM_END 0x20018000u
#define FI_STM32_HRTIM_DMA_REQ_MASK 0x7FFF0000u
#define FI_STM32_HRTIM_DMA_AF13_PAIR 0xDDu

#define FI_HRTIM_TIMER_A (HRTIM1->sTimerxRegs[0])

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_STM32_HRTIM_DMA_REQUEST == 96u, "G474 Timer A DMAMUX request changed");
_Static_assert(FI_STM32_HRTIM_DMA_CHANNEL == 4u, "DMA channel changed");
#endif

static int fi_stm32_hrtim_dma_sram_ok(const struct fi_hrtim_period_dma *burst)
{
#if defined(FI_STM32_HRTIM_DMA_TEST)
    return burst != NULL;
#else
    uintptr_t begin;
    uintptr_t end;

    begin = (uintptr_t)&burst->dma_compares[0];
    end = begin + ((uintptr_t)burst->transfer_count) * sizeof(burst->dma_compares[0]);
    return (begin >= FI_STM32_HRTIM_DMA_SRAM_START) && (end <= FI_STM32_HRTIM_DMA_SRAM_END) &&
           (end > begin);
#endif
}

static int fi_stm32_hrtim_dma_plan_ready(const struct fi_hrtim_period_dma *burst)
{
    uint32_t index;

    if ((burst == NULL) || (burst->state != FI_HRTIM_DMA_READY) || (burst->generation == 0u) ||
        (burst->transfer_count != burst->final_period + 1u) || (burst->final_period == 0u) ||
        (burst->final_period > FI_HRTIM_PERIOD_DMA_MAX_PERIODS) ||
        (burst->carrier_period < FI_STM32_HRTIM_DMA_MIN_PER) ||
        (fi_stm32_hrtim_dma_sram_ok(burst) == 0))
    {
        return 0;
    }
    if ((burst->first_compare < FI_HRTIM_PERIOD_SEQUENCE_MARGIN) ||
        (burst->first_compare > burst->carrier_period - FI_HRTIM_PERIOD_SEQUENCE_MARGIN) ||
        (burst->post_compare < FI_HRTIM_PERIOD_SEQUENCE_MARGIN) ||
        (burst->post_compare > burst->carrier_period - FI_HRTIM_PERIOD_SEQUENCE_MARGIN) ||
        (burst->dma_compares[burst->final_period - 1u] != burst->post_compare) ||
        (burst->dma_compares[burst->final_period] != burst->post_compare))
    {
        return 0;
    }
    for (index = 0u; index < burst->transfer_count; ++index)
    {
        if ((burst->dma_compares[index] < FI_HRTIM_PERIOD_SEQUENCE_MARGIN) ||
            (burst->dma_compares[index] > burst->carrier_period - FI_HRTIM_PERIOD_SEQUENCE_MARGIN))
        {
            return 0;
        }
    }
    return 1;
}

/* Fixed-size live owner checks stay under PRIMASK; the O(periods) compare
 * scan runs in prepare, before the trigger-critical interval. */
static int fi_stm32_hrtim_dma_peripheral_ready(const struct fi_hrtim_period_dma *burst)
{
    uint32_t timer_config;
    uint32_t pin_modes;
    uint32_t pin_functions;

    if (((RCC->APB2ENR & RCC_APB2ENR_HRTIM1EN) == 0u) ||
        ((RCC->AHB1ENR & (RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN)) !=
         (RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN)) ||
        ((HRTIM1->sCommonRegs.ISR & HRTIM_ISR_DLLRDY) == 0u) ||
        ((HRTIM1->sCommonRegs.ISR & (HRTIM_ISR_FLT5 | HRTIM_ISR_FLT6 | HRTIM_ISR_SYSFLT)) != 0u) ||
        ((HRTIM1->sMasterRegs.MCR & HRTIM_MCR_TACEN) == 0u) ||
        ((HRTIM1->sCommonRegs.CR1 & HRTIM_CR1_TAUDIS) != 0u))
    {
        return 0;
    }
    timer_config = FI_HRTIM_TIMER_A.TIMxCR;
    if (((timer_config & (HRTIM_TIMCR_CONT | HRTIM_TIMCR_PREEN | HRTIM_TIMCR_TRSTU)) !=
         (HRTIM_TIMCR_CONT | HRTIM_TIMCR_PREEN | HRTIM_TIMCR_TRSTU)) ||
        ((timer_config & HRTIM_TIMCR_UPDGAT) != 0u) ||
        (FI_HRTIM_TIMER_A.PERxR != burst->carrier_period) ||
        (FI_HRTIM_TIMER_A.SETx1R != HRTIM_SET1R_PER) ||
        (FI_HRTIM_TIMER_A.RSTx1R != HRTIM_RST1R_CMP1) ||
        ((FI_HRTIM_TIMER_A.TIMxDIER & FI_STM32_HRTIM_DMA_REQ_MASK) != 0u) ||
        (FI_HRTIM_TIMER_A.CMP2xR != 0u))
    {
        return 0;
    }
    if (((HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) != 0u) ||
        ((HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) == 0u) ||
        ((FI_HRTIM_TIMER_A.OUTxR & (HRTIM_OUTR_POL2 | HRTIM_OUTR_FAULT2_1)) !=
         (HRTIM_OUTR_POL2 | HRTIM_OUTR_FAULT2_1)) ||
        ((GPIOA->IDR & (1u << 9u)) == 0u) || (DMA1_Channel4->CCR != 0u) ||
        (DMAMUX1_Channel3->CCR != 0u))
    {
        return 0;
    }
    pin_modes = (GPIOA->MODER >> 16u) & 0xFu;
    pin_functions = GPIOA->AFR[1] & 0xFFu;
    if ((pin_modes != 0xAu) || (pin_functions != FI_STM32_HRTIM_DMA_AF13_PAIR))
    {
        return 0;
    }
    return 1;
}

int fi_stm32_hrtim_period_dma_prepare(struct fi_stm32_hrtim_period_dma *adapter,
                                      struct fi_hrtim_period_dma *burst)
{
    if ((adapter == NULL) || (adapter->result == FI_STM32_HRTIM_DMA_RUNNING))
    {
        return 0;
    }
    adapter->prepared_generation = 0u;
    adapter->prepared_burst = NULL;
    if (fi_stm32_hrtim_dma_plan_ready(burst) == 0)
    {
        return 0;
    }
    adapter->prepared_burst = burst;
    adapter->prepared_transfer_count = burst->transfer_count;
    adapter->prepared_final_period = burst->final_period;
    adapter->prepared_first_compare = burst->first_compare;
    adapter->prepared_post_compare = burst->post_compare;
    adapter->prepared_carrier_period = burst->carrier_period;
    adapter->prepared_generation = burst->generation;
    return 1;
}

static int fi_stm32_hrtim_dma_prepared(const struct fi_stm32_hrtim_period_dma *adapter,
                                       const struct fi_hrtim_period_dma *burst)
{
    if ((adapter->prepared_generation == 0u) || (adapter->prepared_burst != burst) ||
        (burst->state != FI_HRTIM_DMA_READY) ||
        (burst->generation != adapter->prepared_generation) ||
        (burst->transfer_count != adapter->prepared_transfer_count) ||
        (burst->final_period != adapter->prepared_final_period) ||
        (burst->first_compare != adapter->prepared_first_compare) ||
        (burst->post_compare != adapter->prepared_post_compare) ||
        (burst->carrier_period != adapter->prepared_carrier_period))
    {
        return 0;
    }
    return (burst->dma_compares[burst->final_period - 1u] == burst->post_compare) &&
           (burst->dma_compares[burst->final_period] == burst->post_compare);
}

static void fi_stm32_hrtim_dma_finish(struct fi_stm32_hrtim_period_dma *adapter,
                                      enum fi_stm32_hrtim_period_dma_result result)
{
    struct fi_hrtim_period_dma *burst;

    if ((adapter == NULL) || (adapter->result != FI_STM32_HRTIM_DMA_RUNNING))
    {
        return;
    }
    burst = adapter->burst;
    /* ODISR kills both outputs without waiting for a preload update. PA9 is
     * active low, so its inactive/fault state is high. */
    HRTIM1->sCommonRegs.ODISR = HRTIM_ODISR_TA1ODIS | HRTIM_ODISR_TA2ODIS;
    DMA1_Channel4->CCR = 0u;
    adapter->dma_remaining = DMA1_Channel4->CNDTR;
    FI_HRTIM_TIMER_A.TIMxDIER = adapter->saved_dier;
    FI_HRTIM_TIMER_A.SETx2R = 0u;
    FI_HRTIM_TIMER_A.RSTx2R = HRTIM_RST2R_SRT;
    FI_HRTIM_TIMER_A.CMP2xR = adapter->saved_cmp2;
    FI_HRTIM_TIMER_A.CMP1xR = burst->post_compare;
    HRTIM1->sCommonRegs.CR2 = HRTIM_CR2_TASWU;
    DMAMUX1_Channel3->CCR = 0u;
    DMA1->IFCR = DMA_IFCR_CGIF4;
    NVIC_DisableIRQ(DMA1_Channel4_IRQn);
    NVIC_ClearPendingIRQ(DMA1_Channel4_IRQn);
    if (result == FI_STM32_HRTIM_DMA_COMPLETE)
    {
        burst->state = FI_HRTIM_DMA_DONE;
    }
    else if (result == FI_STM32_HRTIM_DMA_CANCELLED)
    {
        burst->state = FI_HRTIM_DMA_STOPPED;
    }
    else
    {
        burst->state = FI_HRTIM_DMA_FAULT;
    }
    adapter->prepared_generation = 0u;
    adapter->prepared_burst = NULL;
    adapter->result = result;
}

int fi_stm32_hrtim_period_dma_arm(struct fi_stm32_hrtim_period_dma *adapter,
                                  struct fi_hrtim_period_dma *burst, uint32_t now_ms)
{
    uint32_t interrupt_state;
    uint32_t dma_config;

    if ((adapter == NULL) || (burst == NULL) || (fi_stm32_hrtim_dma_prepared(adapter, burst) == 0))
    {
        return 0;
    }
    interrupt_state = __get_PRIMASK();
    __disable_irq();
    if ((adapter->result == FI_STM32_HRTIM_DMA_RUNNING) ||
        (fi_stm32_hrtim_dma_prepared(adapter, burst) == 0) ||
        (fi_stm32_hrtim_dma_peripheral_ready(burst) == 0))
    {
        __set_PRIMASK(interrupt_state);
        return 0;
    }
    adapter->burst = burst;
    adapter->started_ms = now_ms;
    adapter->saved_cmp2 = FI_HRTIM_TIMER_A.CMP2xR;
    adapter->saved_dier = FI_HRTIM_TIMER_A.TIMxDIER;
    adapter->dma_remaining = burst->transfer_count;

    HRTIM1->sCommonRegs.CR1 |= HRTIM_CR1_TAUDIS;
    FI_HRTIM_TIMER_A.CMP1xR = burst->first_compare;
    FI_HRTIM_TIMER_A.CMP2xR = FI_STM32_HRTIM_DMA_TRIGGER_COUNT;
    FI_HRTIM_TIMER_A.SETx2R = HRTIM_SET2R_PER;
    FI_HRTIM_TIMER_A.RSTx2R = 0u;
    FI_HRTIM_TIMER_A.TIMxDIER = adapter->saved_dier | HRTIM_TIMDIER_CMP2DE;

    DMA1_Channel4->CCR = 0u;
    DMA1->IFCR = DMA_IFCR_CGIF4;
    DMAMUX1_Channel3->CCR = FI_STM32_HRTIM_DMA_REQUEST;
    DMA1_Channel4->CPAR = (uint32_t)(uintptr_t)&FI_HRTIM_TIMER_A.CMP1xR;
    DMA1_Channel4->CMAR = (uint32_t)(uintptr_t)&burst->dma_compares[0];
    DMA1_Channel4->CNDTR = burst->transfer_count;
    dma_config = DMA_CCR_DIR | DMA_CCR_MINC | DMA_CCR_PSIZE_1 | DMA_CCR_MSIZE_1 | DMA_CCR_PL_1 |
                 DMA_CCR_TCIE | DMA_CCR_TEIE;
    NVIC_DisableIRQ(DMA1_Channel4_IRQn);
    NVIC_ClearPendingIRQ(DMA1_Channel4_IRQn);
    NVIC_SetPriority(DMA1_Channel4_IRQn, 0u);
    NVIC_EnableIRQ(DMA1_Channel4_IRQn);
    __DSB();
    DMA1_Channel4->CCR = dma_config | DMA_CCR_EN;
    adapter->result = FI_STM32_HRTIM_DMA_RUNNING;
    adapter->prepared_generation = 0u;
    adapter->prepared_burst = NULL;
    burst->state = FI_HRTIM_DMA_ACTIVE;
    HRTIM1->sCommonRegs.CR1 &= ~HRTIM_CR1_TAUDIS;
    HRTIM1->sCommonRegs.OENR |= HRTIM_OENR_TA1OEN;
    __set_PRIMASK(interrupt_state);
    return 1;
}

void fi_stm32_hrtim_period_dma_irq(struct fi_stm32_hrtim_period_dma *adapter)
{
    uint32_t flags;

    if ((adapter == NULL) || (adapter->result != FI_STM32_HRTIM_DMA_RUNNING))
    {
        DMA1->IFCR = DMA_IFCR_CGIF4;
        return;
    }
    flags = DMA1->ISR;
    if ((flags & DMA_ISR_TEIF4) != 0u)
    {
        fi_stm32_hrtim_dma_finish(adapter, FI_STM32_HRTIM_DMA_ERROR);
    }
    else if ((flags & DMA_ISR_TCIF4) != 0u)
    {
        fi_stm32_hrtim_dma_finish(adapter, FI_STM32_HRTIM_DMA_COMPLETE);
    }
}

void fi_stm32_hrtim_period_dma_cancel(struct fi_stm32_hrtim_period_dma *adapter)
{
    uint32_t interrupt_state;

    if ((adapter == NULL) || (adapter->result != FI_STM32_HRTIM_DMA_RUNNING))
    {
        return;
    }
    interrupt_state = __get_PRIMASK();
    __disable_irq();
    fi_stm32_hrtim_dma_finish(adapter, FI_STM32_HRTIM_DMA_CANCELLED);
    __set_PRIMASK(interrupt_state);
}

void fi_stm32_hrtim_period_dma_watchdog(struct fi_stm32_hrtim_period_dma *adapter, uint32_t now_ms)
{
    uint32_t interrupt_state;

    if ((adapter == NULL) || (adapter->result != FI_STM32_HRTIM_DMA_RUNNING))
    {
        return;
    }
    interrupt_state = __get_PRIMASK();
    __disable_irq();
    if ((DMA1->ISR & (DMA_ISR_TCIF4 | DMA_ISR_TEIF4)) != 0u)
    {
        fi_stm32_hrtim_period_dma_irq(adapter);
    }
    if (adapter->result != FI_STM32_HRTIM_DMA_RUNNING)
    {
        __set_PRIMASK(interrupt_state);
        return;
    }
    if (((uint32_t)(now_ms - adapter->started_ms) >= FI_STM32_HRTIM_DMA_WATCHDOG_MS) ||
        ((HRTIM1->sCommonRegs.ISR & (HRTIM_ISR_FLT5 | HRTIM_ISR_FLT6 | HRTIM_ISR_SYSFLT)) != 0u) ||
        ((HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA1OEN) == 0u) ||
        ((HRTIM1->sCommonRegs.OENR & HRTIM_OENR_TA2OEN) == 0u) ||
        ((DMA1_Channel4->CCR & DMA_CCR_EN) == 0u))
    {
        fi_stm32_hrtim_dma_finish(adapter, FI_STM32_HRTIM_DMA_ERROR);
    }
    __set_PRIMASK(interrupt_state);
}
