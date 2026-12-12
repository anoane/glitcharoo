#ifndef BOARD_A_FAULT_FI_STM32_HRTIM_PERIOD_DMA_H
#define BOARD_A_FAULT_FI_STM32_HRTIM_PERIOD_DMA_H

#include "fi_hrtim_period_dma.h"

#include <stdint.h>

#define FI_STM32_HRTIM_DMA_CHANNEL 4u
#define FI_STM32_HRTIM_DMA_REQUEST 96u
#define FI_STM32_HRTIM_DMA_TRIGGER_COUNT 256u
#define FI_STM32_HRTIM_DMA_MIN_PER 4096u
#define FI_STM32_HRTIM_DMA_WATCHDOG_MS 10u

enum fi_stm32_hrtim_period_dma_result
{
    FI_STM32_HRTIM_DMA_IDLE = 0,
    FI_STM32_HRTIM_DMA_RUNNING = 1,
    FI_STM32_HRTIM_DMA_COMPLETE = 2,
    FI_STM32_HRTIM_DMA_CANCELLED = 3,
    FI_STM32_HRTIM_DMA_ERROR = 4
};

struct fi_stm32_hrtim_period_dma
{
    struct fi_hrtim_period_dma *burst;
    struct fi_hrtim_period_dma *prepared_burst;
    uint32_t prepared_generation;
    uint32_t prepared_transfer_count;
    uint32_t prepared_final_period;
    uint32_t prepared_first_compare;
    uint32_t prepared_post_compare;
    uint32_t prepared_carrier_period;
    uint32_t started_ms;
    uint32_t saved_cmp2;
    uint32_t saved_dier;
    uint32_t dma_remaining;
    enum fi_stm32_hrtim_period_dma_result result;
};

/* Validate all compare words outside PRIMASK before the trigger-critical arm.
 * After prepare, the caller must keep the static burst immutable until arm or
 * explicitly prepare again. No ISR may write this burst. A successful compile
 * changes its generation, so a recompile cannot reuse stale preparation. */
int fi_stm32_hrtim_period_dma_prepare(struct fi_stm32_hrtim_period_dma *adapter,
                                      struct fi_hrtim_period_dma *burst);

/* Board A only. The caller must guarantee exclusive ownership of Timer A
 * CMP1, PA8, PA9, and DMA1 Channel 4 until completion. The adapter checks
 * live register state under PRIMASK, but it cannot prevent another command
 * from writing CMP1 or a prepared DMA buffer after the guard.
 * The burst object must remain in ordinary 0x20000000..0x20017fff SRAM.
 * Arming is conditional on the existing PA9 gate being high and TA1 disabled.
 * Preparation is single-use. First/last carrier phase is provisional until
 * measured on the rig. */
int fi_stm32_hrtim_period_dma_arm(struct fi_stm32_hrtim_period_dma *adapter,
                                  struct fi_hrtim_period_dma *burst, uint32_t now_ms);

/* Connect DMA1_Channel4_IRQHandler to irq. Any terminal path gates TA1 and
 * TA2 first, then disables DMA before clearing the HRTIM DMA request. */
void fi_stm32_hrtim_period_dma_irq(struct fi_stm32_hrtim_period_dma *adapter);
void fi_stm32_hrtim_period_dma_cancel(struct fi_stm32_hrtim_period_dma *adapter);
/* Call from Board A's 1 ms tick. This is a serviced software watchdog. */
void fi_stm32_hrtim_period_dma_watchdog(struct fi_stm32_hrtim_period_dma *adapter, uint32_t now_ms);

#endif
