#include "fi_us_schedule.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_capability pwm_capability(void)
{
    struct fi_capability capability;

    (void)memset(&capability, 0, sizeof capability);
    capability.mode = (uint32_t)FI_MODE_PWM_DUTY;
    capability.quantum_ns = FI_US_SCHEDULE_QUANTUM_NS;
    capability.min_dwell_ns = 10000u;
    capability.max_delay_ns = 4000000000u;
    capability.max_period_ns = 4000000000u;
    capability.max_count = FI_US_SCHEDULE_MAX_COUNT;
    capability.max_total_ns = 4000000000u;
    capability.value_min = 1;
    capability.value_max = 4094;
    capability.allow_negative_offset = 1u;
    return capability;
}

static struct fi_plan three_pulses(void)
{
    struct fi_plan plan;

    (void)memset(&plan, 0, sizeof plan);
    plan.version = FI_PLAN_VERSION;
    plan.mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    plan.baseline = 2048;
    plan.offset_ns = -60000;
    plan.delay_ns = 351000u;
    plan.period_ns = 198000u;
    plan.interval_ns = 150000u;
    plan.count = 3u;
    plan.lease_ns = 2000000u;
    plan.point_count = 1u;
    plan.points[0].delta = -331;
    return plan;
}

static void example_schedule(void)
{
    static const uint32_t expected_us[6] = {291u, 489u, 639u, 837u, 987u, 1185u};
    struct fi_capability capability = pwm_capability();
    struct fi_plan plan = three_pulses();
    struct fi_us_schedule schedule;
    struct fi_event event;
    uint32_t due;
    uint32_t index;
    enum fi_us_schedule_step step;

    /* A negative offset shifts the nominal delay; it is not pre-trigger output. */
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
    assert(schedule.state == (uint32_t)FI_US_SCHEDULE_READY);
    assert(fi_us_schedule_begin(&schedule));
    for (index = 0u; index < 6u; ++index)
    {
        assert(fi_us_schedule_due_ns(&schedule, &due));
        assert(due == expected_us[index] * 1000u);
        assert(fi_us_schedule_poll(&schedule, due - 1u, &event) == FI_US_SCHEDULE_WAIT);
        step = fi_us_schedule_poll(&schedule, due, &event);
        assert(step == (index == 5u ? FI_US_SCHEDULE_DONE : FI_US_SCHEDULE_EVENT));
        assert(event.at_ns == due);
        assert(event.repetition == index / 2u);
        assert(event.kind ==
               (index % 2u == 0u ? (uint32_t)FI_EVENT_APPLY : (uint32_t)FI_EVENT_RESTORE));
        assert(event.value == (index % 2u == 0u ? 1717 : 2048));
    }
    assert(schedule.emitted == 6u);
    assert(schedule.state == (uint32_t)FI_US_SCHEDULE_COMPLETE);
    assert(!fi_us_schedule_due_ns(&schedule, &due));
    assert(!fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_poll(&schedule, 1185000u, &event) == FI_US_SCHEDULE_IDLE);
}

static void signed_offset_and_rejections(void)
{
    struct fi_capability capability = pwm_capability();
    struct fi_plan plan = three_pulses();
    struct fi_us_schedule schedule;
    uint32_t due;

    assert(fi_us_schedule_prepare(NULL, &plan, &capability, 0u) == FI_ERR_POINTER);
    assert(fi_us_schedule_prepare(&schedule, NULL, &capability, 0u) == FI_ERR_POINTER);
    assert(fi_us_schedule_prepare(&schedule, &plan, NULL, 0u) == FI_ERR_POINTER);
    capability.allow_negative_offset = 0u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_CAPABILITY);
    capability = pwm_capability();
    capability.quantum_ns = 1000000u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_CAPABILITY);
    capability = pwm_capability();
    capability.min_dwell_ns = 500u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_CAPABILITY);
    capability = pwm_capability();
    plan.mode = (uint32_t)FI_MODE_SENSE_DAC;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_MODE);
    plan = three_pulses();
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1001u) == FI_ERR_QUANTIZATION);
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 10000u) == FI_ERR_QUANTIZATION);
    plan = three_pulses();
    plan.offset_ns = 60000;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_due_ns(&schedule, &due) && due == 411000u);
    plan = three_pulses();
    plan.offset_ns = -60001;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_QUANTIZATION);
    plan.offset_ns = -352000;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_RANGE);
    plan.offset_ns = INT32_MIN;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_RANGE);
    plan = three_pulses();
    capability.max_delay_ns = 300000u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_RANGE);
    capability = pwm_capability();
    plan = three_pulses();
    plan.delay_ns = 351500u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_QUANTIZATION);
    plan = three_pulses();
    plan.count = 65u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_RANGE);
    plan.count = 0u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_RANGE);
    plan = three_pulses();
    plan.point_count = 0u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_SHAPE);
    plan = three_pulses();
    plan.points[0].delta = -2048;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_RANGE);
    plan = three_pulses();
    plan.lease_ns = 1186000u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_ERR_LEASE);
    plan = three_pulses();
    plan.lease_ns = 1187000u;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
}

static void negative_offset_trigger_admission(void)
{
    static const uint32_t rejected[] = {
        (uint32_t)FI_TRIGGER_PWM_EDGE,  (uint32_t)FI_TRIGGER_SENSE_THRESHOLD,
        (uint32_t)FI_TRIGGER_LINE_EDGE, (uint32_t)FI_TRIGGER_TARGET_EDGE,
        (uint32_t)FI_TRIGGER_PATTERN,   UINT32_MAX};
    struct fi_capability capability = pwm_capability();
    struct fi_plan plan = three_pulses();
    struct fi_us_schedule schedule;
    uint32_t due;
    size_t index;

    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_OK);
    assert(schedule.pending.at_ns == 291000u);
    plan.trigger = (uint32_t)FI_TRIGGER_SELF_RESET;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_OK);
    assert(schedule.pending.at_ns == 291000u);
    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_OK);
    assert(schedule.pending.at_ns == 291000u);
    for (index = 0u; index < sizeof rejected / sizeof rejected[0]; ++index)
    {
        plan.trigger = rejected[index];
        assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_TRIGGER);
        assert(schedule.state == (uint32_t)FI_US_SCHEDULE_EMPTY);
        assert(schedule.emitted == 0u);
        assert(!fi_us_schedule_begin(&schedule));
        assert(!fi_us_schedule_due_ns(&schedule, &due));
    }
    plan.trigger = (uint32_t)FI_TRIGGER_PWM_EDGE;
    plan.offset_ns = 0;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_OK);
}

static void stop_and_miss(void)
{
    struct fi_capability capability = pwm_capability();
    struct fi_plan plan = three_pulses();
    struct fi_us_schedule schedule;
    struct fi_event event;
    uint32_t due;

    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
    fi_us_schedule_cancel(&schedule);
    assert(!fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_poll(&schedule, 0u, &event) == FI_US_SCHEDULE_STOPPED);
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_poll(&schedule, 291000u, &event) == FI_US_SCHEDULE_EVENT);
    fi_us_schedule_cancel(&schedule);
    assert(!fi_us_schedule_due_ns(&schedule, &due));
    assert(fi_us_schedule_poll(&schedule, 489000u, &event) == FI_US_SCHEDULE_STOPPED);
    assert(schedule.emitted == 1u);
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_poll(&schedule, 292001u, &event) == FI_US_SCHEDULE_MISSED);
    assert(schedule.emitted == 0u && schedule.state == (uint32_t)FI_US_SCHEDULE_FAILED);
    assert(fi_us_schedule_poll(&schedule, 489000u, &event) == FI_US_SCHEDULE_FAULT);
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_poll(&schedule, 290000u, &event) == FI_US_SCHEDULE_WAIT);
    assert(fi_us_schedule_poll(&schedule, 289000u, &event) == FI_US_SCHEDULE_MISSED);
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_poll(&schedule, plan.lease_ns, &event) == FI_US_SCHEDULE_MISSED);
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_prepare(&schedule, NULL, &capability, 0u) == FI_ERR_POINTER);
    assert(schedule.state == (uint32_t)FI_US_SCHEDULE_EMPTY);
    assert(fi_us_schedule_poll(&schedule, 291000u, &event) == FI_US_SCHEDULE_IDLE);
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 1000u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule));
    assert(fi_us_schedule_poll(&schedule, 291000u, NULL) == FI_US_SCHEDULE_FAULT);
    assert(schedule.state == (uint32_t)FI_US_SCHEDULE_FAILED);
}

static void maximum_shape_and_overflow(void)
{
    struct fi_capability capability = pwm_capability();
    struct fi_plan plan = three_pulses();
    struct fi_us_schedule schedule;
    struct fi_event event;
    uint32_t index;
    uint32_t due;
    uint32_t count;
    enum fi_us_schedule_step step;

    capability.min_dwell_ns = 1000u;
    plan.offset_ns = 0;
    plan.delay_ns = 0u;
    plan.period_ns = 32000u;
    plan.interval_ns = 1000u;
    plan.count = 64u;
    plan.lease_ns = 3000000u;
    plan.point_count = FI_MAX_POINTS;
    for (index = 0u; index < FI_MAX_POINTS; ++index)
    {
        plan.points[index].at_ns = index * 1000u;
        plan.points[index].delta = -100;
    }
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule));
    count = 0u;
    do
    {
        assert(fi_us_schedule_due_ns(&schedule, &due));
        step = fi_us_schedule_poll(&schedule, due, &event);
        assert(step == FI_US_SCHEDULE_EVENT || step == FI_US_SCHEDULE_DONE);
        assert(event.at_ns == due);
        ++count;
    } while (step != FI_US_SCHEDULE_DONE);
    assert(count == 64u * (FI_MAX_POINTS + 1u));
    assert(schedule.emitted == count);
    assert(event.at_ns == 2111000u);

    capability.max_total_ns = UINT32_MAX;
    capability.max_period_ns = UINT32_MAX;
    plan = three_pulses();
    plan.offset_ns = 0;
    plan.delay_ns = 0u;
    plan.period_ns = 4000000000u;
    plan.interval_ns = 4000000000u;
    plan.count = 64u;
    plan.lease_ns = UINT32_MAX;
    assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 0u) == FI_ERR_OVERFLOW);
}

static uint32_t fuzz_state = 0x7d13a5b9u;

static uint32_t fuzz_next(void)
{
    uint32_t value = fuzz_state;

    value ^= value << 13u;
    value ^= value >> 17u;
    value ^= value << 5u;
    fuzz_state = value;
    return value;
}

/* Vary every exposed timing field and the signed duty shift. This checks
   admitted schedules against independently calculated event deadlines, then
   probes the late-event fail-closed boundary on each selected case. */
static void randomized_schedule_properties(void)
{
    struct fi_capability capability = pwm_capability();
    struct fi_plan plan;
    struct fi_us_schedule schedule;
    struct fi_event event;
    enum fi_us_schedule_step step;
    uint32_t case_index;
    uint32_t repetition;
    uint32_t phase;
    uint32_t due;
    uint32_t start_us;
    uint32_t delay_us;
    uint32_t width_us;
    uint32_t gap_us;
    uint32_t offset_us;
    uint32_t expected_us;
    uint32_t jitter_us;

    capability.min_dwell_ns = 20000u;
    capability.max_delay_ns = 58000000u;
    capability.max_period_ns = 59000000u;
    capability.max_total_ns = 150000000u;
    for (case_index = 0u; case_index < 10000u; ++case_index)
    {
        (void)memset(&plan, 0, sizeof plan);
        plan.version = FI_PLAN_VERSION;
        plan.mode = (uint32_t)FI_MODE_PWM_DUTY;
        plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
        plan.baseline = (int32_t)(1u + fuzz_next() % 4094u);
        plan.points[0].delta = (1 - plan.baseline) + (int32_t)(fuzz_next() % 4094u);
        plan.point_count = 1u;
        delay_us = 100u + fuzz_next() % 5000u;
        if ((fuzz_next() & 1u) != 0u)
        {
            offset_us = fuzz_next() % (delay_us - 99u);
            plan.offset_ns = -(int32_t)(offset_us * 1000u);
            start_us = delay_us - offset_us;
        }
        else
        {
            offset_us = fuzz_next() % 2001u;
            plan.offset_ns = (int32_t)(offset_us * 1000u);
            start_us = delay_us + offset_us;
        }
        width_us = 20u + fuzz_next() % 481u;
        plan.count = 1u + fuzz_next() % FI_US_SCHEDULE_MAX_COUNT;
        gap_us = plan.count == 1u ? fuzz_next() % 501u : 20u + fuzz_next() % 481u;
        plan.delay_ns = delay_us * 1000u;
        plan.period_ns = width_us * 1000u;
        plan.interval_ns = gap_us * 1000u;
        plan.lease_ns = 150000000u;
        assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 10000u) == FI_OK);
        assert(fi_us_schedule_begin(&schedule));
        for (repetition = 0u; repetition < plan.count; ++repetition)
        {
            for (phase = 0u; phase < 2u; ++phase)
            {
                expected_us =
                    start_us + repetition * (width_us + gap_us) + (phase == 0u ? 0u : width_us);
                assert(fi_us_schedule_due_ns(&schedule, &due));
                assert(due == expected_us * 1000u);
                assert(fi_us_schedule_poll(&schedule, due - 1000u, &event) == FI_US_SCHEDULE_WAIT);
                jitter_us = fuzz_next() % 11u;
                step = fi_us_schedule_poll(&schedule, due + jitter_us * 1000u, &event);
                assert(step == (repetition + 1u == plan.count && phase == 1u
                                    ? FI_US_SCHEDULE_DONE
                                    : FI_US_SCHEDULE_EVENT));
                assert(event.at_ns == due && event.repetition == repetition);
                assert(event.kind ==
                       (phase == 0u ? (uint32_t)FI_EVENT_APPLY : (uint32_t)FI_EVENT_RESTORE));
                assert(event.value ==
                       (phase == 0u ? plan.baseline + plan.points[0].delta : plan.baseline));
            }
        }
        assert(schedule.emitted == 2u * plan.count);
        assert(schedule.state == (uint32_t)FI_US_SCHEDULE_COMPLETE);
        if (case_index % 17u == 0u)
        {
            assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 10000u) == FI_OK);
            assert(fi_us_schedule_begin(&schedule));
            assert(fi_us_schedule_due_ns(&schedule, &due));
            assert(fi_us_schedule_poll(&schedule, due + 11000u, &event) == FI_US_SCHEDULE_MISSED);
            assert(schedule.emitted == 0u);
        }
        plan.offset_ns = -(int32_t)((delay_us + 1u) * 1000u);
        assert(fi_us_schedule_prepare(&schedule, &plan, &capability, 10000u) == FI_ERR_RANGE);
    }
}

int main(void)
{
    example_schedule();
    signed_offset_and_rejections();
    negative_offset_trigger_admission();
    stop_and_miss();
    maximum_shape_and_overflow();
    randomized_schedule_properties();
    puts("microsecond PWM deadline schedule tests passed (10000 randomized cases)");
    return 0;
}
