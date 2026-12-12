#ifndef BOARD_A_FAULT_FI_HRTIM_PERIOD_DMA_H
#define BOARD_A_FAULT_FI_HRTIM_PERIOD_DMA_H

#include "fi_hrtim_period_sequence.h"

#include <stdint.h>

/* A finite, pre-expanded burst. DMA must read this object from ordinary SRAM;
 * do not place it in STM32G4 CCM, on a short stack, or in transient storage. */
#define FI_HRTIM_PERIOD_DMA_MAX_PERIODS 1024u
#define FI_HRTIM_PERIOD_DMA_TAIL_WRITES 2u

enum fi_hrtim_period_dma_state
{
    FI_HRTIM_DMA_EMPTY = 0,
    FI_HRTIM_DMA_READY = 1,
    FI_HRTIM_DMA_ACTIVE = 2,
    FI_HRTIM_DMA_DONE = 3,
    FI_HRTIM_DMA_STOPPED = 4,
    FI_HRTIM_DMA_FAULT = 5
};

struct fi_hrtim_period_dma
{
    uint32_t first_compare;
    uint32_t dma_compares[FI_HRTIM_PERIOD_DMA_MAX_PERIODS + 1u];
    uint32_t transfer_count;
    uint32_t final_period;
    uint32_t post_compare;
    uint32_t carrier_period;
    /* Changes on every successful compile, including a recompile in place.
     * Zero means no compiled plan is available for hardware preparation. */
    uint32_t generation;
    enum fi_hrtim_period_dma_state state;
};

/* Zero-initialize the object before its first compile. The first compare
 * applies to period 0. DMA item i preloads period i+1 at the CMP2 event
 * during period i. The two final items are the post code
 * for periods final_period and final_period+1. A normal-mode DMA TC can then
 * disable the output after the final programmed period has ended. The exact
 * peripheral event ordering still requires a physical timing qualification. */
int fi_hrtim_period_dma_compile(struct fi_hrtim_period_dma *dma,
                                const struct fi_hrtim_period_sequence *sequence);

#endif
