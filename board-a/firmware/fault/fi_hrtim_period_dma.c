/* Method credit: kate-land/ga100vfi, commit b71e3990cc652a07cdbb5c6d1192e3e8116692d2.
 * Rewritten finite HRTIM compare planner for the STM32G474 Board A.
 * MIT permission notice: ../../../third_party/attribution/kate-land-ga100vfi.LICENSE.
 */
#include "fi_hrtim_period_dma.h"
#include "fi_hrtim_period_sequence.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_HRTIM_PERIOD_DMA_MAX_PERIODS + 1u <= 65535u, "DMA transfer count exceeds CNDTR");
#endif

static uint32_t fi_hrtim_period_dma_next_generation;

int fi_hrtim_period_dma_compile(struct fi_hrtim_period_dma *dma,
                                const struct fi_hrtim_period_sequence *sequence)
{
    const struct fi_hrtim_period_plan *plan;
    uint32_t final_period;
    uint32_t period;
    uint32_t step;
    uint32_t previous_end;
    uint32_t compare;

    if ((dma == NULL) || (sequence == NULL) || (dma->state == FI_HRTIM_DMA_ACTIVE) ||
        (sequence->state != FI_HRTIM_PERIOD_READY))
    {
        return 0;
    }
    dma->state = FI_HRTIM_DMA_EMPTY;
    dma->generation = 0u;
    plan = &sequence->plan;
    if ((plan->step_count == 0u) || (plan->step_count > FI_HRTIM_PERIOD_SEQUENCE_MAX_STEPS) ||
        (plan->carrier_period < FI_HRTIM_PERIOD_SEQUENCE_MIN_PER) ||
        (plan->carrier_period > FI_HRTIM_PERIOD_SEQUENCE_MAX_PER))
    {
        return 0;
    }
    final_period = plan->steps[plan->step_count - 1u].end_period;
    if ((final_period == 0u) || (final_period > FI_HRTIM_PERIOD_DMA_MAX_PERIODS) ||
        (plan->lease_periods <= final_period + FI_HRTIM_PERIOD_DMA_TAIL_WRITES - 1u) ||
        (sequence->post_compare < FI_HRTIM_PERIOD_SEQUENCE_MARGIN) ||
        (sequence->post_compare > plan->carrier_period - FI_HRTIM_PERIOD_SEQUENCE_MARGIN))
    {
        return 0;
    }
    previous_end = 0u;
    for (step = 0u; step < plan->step_count; ++step)
    {
        if ((plan->steps[step].start_period != previous_end) ||
            (plan->steps[step].end_period <= previous_end) ||
            (plan->steps[step].end_period > final_period) ||
            (fi_hrtim_period_compare(plan, plan->steps[step].duty_code, &compare) == 0) ||
            (compare != sequence->step_compares[step]))
        {
            return 0;
        }
        previous_end = plan->steps[step].end_period;
    }
    if ((fi_hrtim_period_compare(plan, plan->post_code, &compare) == 0) ||
        (compare != sequence->post_compare))
    {
        return 0;
    }

    dma->first_compare = sequence->step_compares[0];
    step = 0u;
    for (period = 1u; period < final_period; ++period)
    {
        while (period >= plan->steps[step].end_period)
        {
            ++step;
        }
        dma->dma_compares[period - 1u] = sequence->step_compares[step];
    }
    /* Two post-code writes permit TC after the last requested step ends. */
    dma->dma_compares[final_period - 1u] = sequence->post_compare;
    dma->dma_compares[final_period] = sequence->post_compare;
    dma->transfer_count = final_period + 1u;
    dma->final_period = final_period;
    dma->post_compare = sequence->post_compare;
    dma->carrier_period = plan->carrier_period;
    if (fi_hrtim_period_dma_next_generation == UINT32_MAX)
    {
        return 0;
    }
    fi_hrtim_period_dma_next_generation++;
    dma->generation = fi_hrtim_period_dma_next_generation;
    dma->state = FI_HRTIM_DMA_READY;
    return 1;
}
