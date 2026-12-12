#include "fi_plan.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_capability pwm_capability(void)
{
    struct fi_capability capability;

    (void)memset(&capability, 0, sizeof(capability));
    capability.mode = (uint32_t)FI_MODE_PWM_DUTY;
    capability.quantum_ns = 100u;
    capability.min_dwell_ns = 500u;
    capability.max_delay_ns = 1000000u;
    capability.max_period_ns = 1000000u;
    capability.max_count = 1000u;
    capability.max_total_ns = 100000000u;
    capability.value_min = 128;
    capability.value_max = 3967;
    capability.allow_negative_offset = 1u;
    return capability;
}

static struct fi_plan pwm_plan(void)
{
    struct fi_plan plan;

    (void)memset(&plan, 0, sizeof(plan));
    plan.version = FI_PLAN_VERSION;
    plan.mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan.trigger = (uint32_t)FI_TRIGGER_PWM_EDGE;
    plan.baseline = 2048;
    plan.delay_ns = 500u;
    plan.period_ns = 3000u;
    plan.interval_ns = 1000u;
    plan.count = 3u;
    plan.lease_ns = 20000u;
    plan.point_count = 3u;
    plan.points[0].at_ns = 0u;
    plan.points[0].delta = -100;
    plan.points[1].at_ns = 1000u;
    plan.points[1].delta = 100;
    plan.points[2].at_ns = 2000u;
    plan.points[2].delta = -50;
    return plan;
}

static void valid_sequence(void)
{
    struct fi_capability capability;
    struct fi_plan plan;
    struct fi_cursor cursor;
    struct fi_event event;
    uint32_t start;
    uint32_t end;
    uint32_t prior;
    uint32_t count;
    int result;

    capability = pwm_capability();
    plan = pwm_plan();
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_OK);
    assert(start == 500u);
    assert(end == 11500u);
    assert(fi_cursor_init(&cursor, &plan, &capability) == FI_OK);
    plan.points[0].delta = 2000;
    prior = 0u;
    count = 0u;
    while ((result = fi_cursor_next(&cursor, &event)) > 0)
    {
        assert(event.at_ns >= prior);
        assert(event.at_ns <= end);
        assert(event.repetition == count / 4u);
        if ((count % 4u) == 0u)
        {
            assert(event.value == 1948);
            assert(event.kind == (uint32_t)FI_EVENT_APPLY);
        }
        if ((count % 4u) == 3u)
        {
            assert(event.value == 2048);
            assert(event.kind == (uint32_t)FI_EVENT_RESTORE);
        }
        prior = event.at_ns;
        count += 1u;
    }
    assert(result == 0);
    assert(count == 12u);
    assert(prior == end);
}

static void rejected_plans(void)
{
    struct fi_capability capability;
    struct fi_plan plan;
    struct fi_cursor cursor;
    struct fi_event event;
    uint32_t start;
    uint32_t end;

    capability = pwm_capability();
    plan = pwm_plan();
    assert(fi_plan_validate(NULL, &capability, &start, &end) == FI_ERR_POINTER);
    plan.version = 2u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_VERSION);
    plan = pwm_plan();
    plan.mode = (uint32_t)FI_MODE_PMBUS;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_MODE);
    plan = pwm_plan();
    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_OK);
    plan = pwm_plan();
    plan.trigger = (uint32_t)FI_TRIGGER_RULE + 1u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_TRIGGER);
    plan = pwm_plan();
    plan.trigger = 99u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_TRIGGER);
    plan = pwm_plan();
    plan.delay_ns = 501u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_QUANTIZATION);
    plan = pwm_plan();
    plan.points[1].at_ns = 100u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_SHAPE);
    plan = pwm_plan();
    plan.points[2].at_ns = 500u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_SHAPE);
    plan = pwm_plan();
    plan.points[2].delta = 3000;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_RANGE);
    plan = pwm_plan();
    plan.lease_ns = 11000u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_LEASE);
    plan = pwm_plan();
    plan.count = 0u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_RANGE);
    plan = pwm_plan();
    plan.offset_ns = -100;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_TRIGGER);
    plan = pwm_plan();
    plan.trigger = (uint32_t)FI_TRIGGER_SELF_RESET;
    plan.offset_ns = -100;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_OK);
    assert(start == 400u);
    plan.offset_ns = INT32_MIN;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_RANGE);
    plan = pwm_plan();
    plan.delay_ns = 1000000u;
    plan.offset_ns = INT32_MAX;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_QUANTIZATION);
    plan.offset_ns = 2147483600;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_LEASE);
    plan = pwm_plan();
    assert(fi_cursor_init(&cursor, &plan, &capability) == FI_OK);
    plan.version = 2u;
    assert(fi_cursor_init(&cursor, &plan, &capability) == FI_ERR_VERSION);
    assert(fi_cursor_next(&cursor, &event) == -1);
    plan = pwm_plan();
    capability.quantum_ns = 1u;
    capability.min_dwell_ns = 1u;
    capability.max_period_ns = UINT32_MAX;
    capability.max_count = UINT32_MAX;
    capability.max_total_ns = UINT32_MAX;
    plan.delay_ns = 0u;
    plan.period_ns = UINT32_MAX;
    plan.interval_ns = UINT32_MAX;
    plan.count = UINT32_MAX;
    plan.lease_ns = UINT32_MAX;
    plan.point_count = 1u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_OVERFLOW);
}

static void deterministic_valid_cases(void)
{
    struct fi_capability capability;
    struct fi_plan plan;
    struct fi_cursor cursor;
    struct fi_event event;
    uint32_t seed;
    uint32_t index;
    uint32_t last;
    uint32_t n;
    int result;

    capability = pwm_capability();
    seed = 0x12345678u;
    for (index = 0u; index < 1000u; ++index)
    {
        seed = (seed * 1664525u) + 1013904223u;
        plan = pwm_plan();
        plan.delay_ns = (seed % 5000u) * 100u;
        plan.count = 1u + ((seed >> 8u) % 20u);
        plan.interval_ns = 500u + (((seed >> 16u) % 20u) * 100u);
        plan.lease_ns = 100000000u;
        assert(fi_cursor_init(&cursor, &plan, &capability) == FI_OK);
        last = 0u;
        n = 0u;
        while ((result = fi_cursor_next(&cursor, &event)) > 0)
        {
            assert(event.at_ns >= last);
            assert(event.at_ns <= cursor.end_ns);
            assert(event.value >= capability.value_min);
            assert(event.value <= capability.value_max);
            last = event.at_ns;
            n += 1u;
        }
        assert(result == 0);
        assert(n == plan.count * (plan.point_count + 1u));
        assert(last == cursor.end_ns);
    }
}

static void rule_trigger_negative_offset(void)
{
    struct fi_capability capability;
    struct fi_plan plan;
    struct fi_cursor cursor;
    struct fi_event event;
    uint32_t start;
    uint32_t end;

    capability = pwm_capability();
    capability.quantum_ns = 1000u;
    capability.min_dwell_ns = 20000u;
    plan = pwm_plan();
    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    plan.delay_ns = 351000u;
    plan.offset_ns = -60000;
    plan.period_ns = 198000u;
    plan.interval_ns = 150000u;
    plan.count = 3u;
    plan.lease_ns = 100000000u;
    plan.point_count = 1u;
    plan.points[0].delta = -331;
    plan.points[1].at_ns = 0u;
    plan.points[1].delta = 0;
    plan.points[2].at_ns = 0u;
    plan.points[2].delta = 0;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_OK);
    assert(start == 291000u && end == 1185000u);
    assert(fi_cursor_init(&cursor, &plan, &capability) == FI_OK);
    assert(fi_cursor_next(&cursor, &event) == 1);
    assert(event.at_ns == 291000u && event.value == 1717);
    capability.allow_negative_offset = 0u;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_TRIGGER);
    capability.allow_negative_offset = 1u;
    plan.offset_ns = -352000;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_RANGE);
    plan.offset_ns = -60500;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_RANGE);
    plan.offset_ns = -60000;
    plan.trigger = (uint32_t)FI_TRIGGER_PWM_EDGE;
    assert(fi_plan_validate(&plan, &capability, &start, &end) == FI_ERR_TRIGGER);
}

int main(void)
{
    valid_sequence();
    rejected_plans();
    deterministic_valid_cases();
    rule_trigger_negative_offset();
    (void)puts("fi_plan C89 tests passed");
    return 0;
}
