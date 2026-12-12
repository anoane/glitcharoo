#include "fi_pmbus_tick_plan.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static enum fi_pmbus_tick_plan_result test_quantize(int32_t requested_ps, uint32_t maximum_error_ps,
                                                    struct fi_pmbus_tick_offset *offset)
{
    struct fi_pmbus_tick_quantize_request request;

    request.requested_ps = requested_ps;
    request.maximum_error_ps = maximum_error_ps;
    return fi_pmbus_tick_quantize(&request, offset);
}

static void test_fine_offset_quantization(void)
{
    struct fi_pmbus_tick_offset offset;

    assert(test_quantize(351000, 2000u, &offset) == FI_PMBUS_TICK_PLAN_OK);
    assert(offset.ticks == 60);
    assert(offset.error_numerator_ps == 330000);
    assert(test_quantize(351000, 1900u, &offset) == FI_PMBUS_TICK_PLAN_QUANTIZATION);
    assert(test_quantize(-351000, 4000u, &offset) == FI_PMBUS_TICK_PLAN_OK);
    assert(offset.ticks == -59);
    assert(offset.error_numerator_ps == 670000);
    assert(test_quantize(-351000, 3900u, &offset) == FI_PMBUS_TICK_PLAN_QUANTIZATION);
    assert(test_quantize(500000, 0u, &offset) == FI_PMBUS_TICK_PLAN_OK);
    assert(offset.ticks == 85);
    assert(offset.error_numerator_ps == 0);
    assert(test_quantize(1, 0u, &offset) == FI_PMBUS_TICK_PLAN_QUANTIZATION);
    assert(test_quantize(1000000001, 5000u, &offset) == FI_PMBUS_TICK_PLAN_RANGE);
    assert(test_quantize(0, 6001u, &offset) == FI_PMBUS_TICK_PLAN_RANGE);
    assert(test_quantize(0, 0u, NULL) == FI_PMBUS_TICK_PLAN_NULL);
}

static void test_timeline_translation_and_validation(void)
{
    struct fi_pmbus_us_plan plan;
    struct fi_pmbus_tick_offset offset;
    struct fi_pmbus_tick_timeline timeline;

    (void)memset(&plan, 0, sizeof(plan));
    (void)memset(&timeline, 0, sizeof(timeline));
    plan.count = 3u;
    plan.trigger_due_us = 100u;
    plan.events[0].due_us = 0u;
    plan.events[1].due_us = 198u;
    plan.events[2].due_us = 348u;
    assert(test_quantize(351000, 2000u, &offset) == FI_PMBUS_TICK_PLAN_OK);
    assert(fi_pmbus_tick_compile(&plan, &offset, &timeline) == FI_PMBUS_TICK_PLAN_OK);
    assert(timeline.count == 3u);
    assert(timeline.event_due_ticks[0] == 60);
    assert(timeline.event_due_ticks[1] == (198 * 170 + 60));
    assert(timeline.event_due_ticks[2] == (348 * 170 + 60));
    assert(timeline.trigger_due_ticks == (100 * 170 + 60));
    offset.ticks = 61;
    offset.error_numerator_ps = 1330000;
    assert(fi_pmbus_tick_compile(&plan, &offset, &timeline) == FI_PMBUS_TICK_PLAN_QUANTIZATION);
    assert(test_quantize(351000, 2000u, &offset) == FI_PMBUS_TICK_PLAN_OK);
    plan.events[2].due_us = 198u;
    assert(fi_pmbus_tick_compile(&plan, &offset, &timeline) == FI_PMBUS_TICK_PLAN_SEQUENCE);
    plan.count = FI_PMBUS_US_MAX_EVENTS + 1u;
    assert(fi_pmbus_tick_compile(&plan, &offset, &timeline) == FI_PMBUS_TICK_PLAN_RANGE);
    assert(fi_pmbus_tick_compile(NULL, &offset, &timeline) == FI_PMBUS_TICK_PLAN_NULL);
}

int main(void)
{
    test_fine_offset_quantization();
    test_timeline_translation_and_validation();
    (void)puts("fi_pmbus_tick_plan C89 tests passed");
    return 0;
}
