#include "fi_hrtim_period_dma.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static struct fi_hrtim_period_plan test_plan(void)
{
    struct fi_hrtim_period_plan plan;

    (void)memset(&plan, 0, sizeof(plan));
    plan.carrier_period = 8059u;
    plan.compare_limit_low = 96u;
    plan.compare_limit_high = 7963u;
    plan.minimum_code = 128u;
    plan.maximum_code = 3967u;
    plan.background_code = 2048u;
    plan.post_code = 2048u;
    plan.lease_periods = 12u;
    plan.step_count = 2u;
    plan.steps[0].start_period = 0u;
    plan.steps[0].end_period = 4u;
    plan.steps[0].duty_code = 1900u;
    plan.steps[1].start_period = 4u;
    plan.steps[1].end_period = 8u;
    plan.steps[1].duty_code = 2200u;
    return plan;
}

static void test_exact_periods(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    struct fi_hrtim_period_dma dma;
    uint32_t i;

    plan = test_plan();
    (void)memset(&sequence, 0, sizeof(sequence));
    (void)memset(&dma, 0, sizeof(dma));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 1);
    assert(dma.state == FI_HRTIM_DMA_READY);
    assert(dma.generation != 0u);
    assert(dma.first_compare == sequence.step_compares[0]);
    assert(dma.transfer_count == 9u);
    assert(dma.final_period == 8u);
    assert(dma.carrier_period == 8059u);
    for (i = 0u; i < 3u; ++i)
    {
        assert(dma.dma_compares[i] == sequence.step_compares[0]);
    }
    for (i = 3u; i < 7u; ++i)
    {
        assert(dma.dma_compares[i] == sequence.step_compares[1]);
    }
    assert(dma.dma_compares[7] == sequence.post_compare);
    assert(dma.dma_compares[8] == sequence.post_compare);
}

static void test_short_and_limit(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    struct fi_hrtim_period_dma dma;

    plan = test_plan();
    plan.step_count = 1u;
    plan.steps[0].end_period = 1u;
    plan.lease_periods = 3u;
    (void)memset(&sequence, 0, sizeof(sequence));
    (void)memset(&dma, 0, sizeof(dma));
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 1);
    assert(dma.transfer_count == 2u);
    assert(dma.generation != 0u);
    assert(dma.dma_compares[0] == sequence.post_compare);
    assert(dma.dma_compares[1] == sequence.post_compare);

    plan.steps[0].end_period = FI_HRTIM_PERIOD_DMA_MAX_PERIODS;
    plan.lease_periods = FI_HRTIM_PERIOD_DMA_MAX_PERIODS + 2u;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 1);
    assert(dma.transfer_count == FI_HRTIM_PERIOD_DMA_MAX_PERIODS + 1u);
    assert(dma.generation != 0u);
    assert(dma.dma_compares[FI_HRTIM_PERIOD_DMA_MAX_PERIODS - 2u] == sequence.step_compares[0]);
    assert(dma.dma_compares[FI_HRTIM_PERIOD_DMA_MAX_PERIODS - 1u] == sequence.post_compare);
    assert(dma.dma_compares[FI_HRTIM_PERIOD_DMA_MAX_PERIODS] == sequence.post_compare);

    plan.steps[0].end_period = FI_HRTIM_PERIOD_DMA_MAX_PERIODS + 1u;
    plan.lease_periods = FI_HRTIM_PERIOD_DMA_MAX_PERIODS + 3u;
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 0);
    assert(dma.state == FI_HRTIM_DMA_EMPTY);
    assert(dma.generation == 0u);
}

static void test_refusals(void)
{
    struct fi_hrtim_period_plan plan;
    struct fi_hrtim_period_sequence sequence;
    struct fi_hrtim_period_dma dma;

    plan = test_plan();
    (void)memset(&sequence, 0, sizeof(sequence));
    (void)memset(&dma, 0, sizeof(dma));
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 0);
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    dma.state = FI_HRTIM_DMA_ACTIVE;
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 0);
    dma.state = FI_HRTIM_DMA_EMPTY;

    sequence.step_compares[1]++;
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 0);
    assert(dma.state == FI_HRTIM_DMA_EMPTY);
    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    sequence.post_compare++;
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 0);

    assert(fi_hrtim_period_sequence_prepare(&sequence, &plan) == 1);
    sequence.plan.lease_periods = sequence.plan.steps[1].end_period + 1u;
    assert(fi_hrtim_period_dma_compile(&dma, &sequence) == 0);
    assert(fi_hrtim_period_dma_compile(NULL, &sequence) == 0);
    assert(fi_hrtim_period_dma_compile(&dma, NULL) == 0);
}

int main(void)
{
    test_exact_periods();
    test_short_and_limit();
    test_refusals();
    return 0;
}
