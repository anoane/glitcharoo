#include "fi_shape_compile.h"
#include "fi_us_schedule.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_capability capability(void)
{
    struct fi_capability value;

    (void)memset(&value, 0, sizeof value);
    value.mode = (uint32_t)FI_MODE_PWM_DUTY;
    value.quantum_ns = 1000u;
    value.min_dwell_ns = 20000u;
    value.max_delay_ns = 58000000u;
    value.max_period_ns = 59000000u;
    value.max_count = 8u;
    value.max_total_ns = 59000000u;
    value.value_min = 1;
    value.value_max = 4094;
    value.allow_negative_offset = 1u;
    return value;
}

static struct fi_shape_spec rectangle(void)
{
    struct fi_shape_spec value;

    (void)memset(&value, 0, sizeof value);
    value.kind = (uint32_t)FI_SHAPE_RECTANGLE;
    value.trigger = (uint32_t)FI_TRIGGER_RULE;
    value.baseline_code = 2048;
    value.delta_code = 331;
    value.delay_us = 351u;
    value.offset_us = -60;
    value.width_us = 198u;
    value.gap_us = 150u;
    value.pulse_count = 3u;
    value.burst_count = 1u;
    value.lease_ms = 100u;
    value.max_lateness_us = 10u;
    return value;
}

static void check_events(const struct fi_plan *plan, uint32_t count, const uint32_t *times_us,
                         const int32_t *codes, const uint32_t *kinds)
{
    struct fi_capability profile;
    struct fi_us_schedule schedule;
    struct fi_event event;
    enum fi_us_schedule_step state;
    uint32_t index;
    uint32_t due_ns;

    profile = capability();
    assert(fi_us_schedule_prepare(&schedule, plan, &profile, 10000u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule) == 1);
    for (index = 0u; index < count; ++index)
    {
        assert(fi_us_schedule_due_ns(&schedule, &due_ns) == 1);
        assert(due_ns == times_us[index] * 1000u);
        state = fi_us_schedule_poll(&schedule, due_ns, &event);
        assert(state == (index + 1u == count ? FI_US_SCHEDULE_DONE : FI_US_SCHEDULE_EVENT));
        assert(event.at_ns == due_ns);
        assert(event.value == codes[index]);
        assert(event.kind == kinds[index]);
    }
    assert(schedule.emitted == count);
    assert(schedule.state == (uint32_t)FI_US_SCHEDULE_COMPLETE);
}

static void rectangular_three_pulses(void)
{
    static const uint32_t times[6] = {291u, 489u, 639u, 837u, 987u, 1185u};
    static const int32_t codes[6] = {2379, 2048, 2379, 2048, 2379, 2048};
    static const uint32_t kinds[6] = {FI_EVENT_APPLY, FI_EVENT_APPLY, FI_EVENT_APPLY,
                                      FI_EVENT_APPLY, FI_EVENT_APPLY, FI_EVENT_RESTORE};
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    uint32_t events;

    spec = rectangle();
    profile = capability();
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    assert(events == 6u);
    assert(plan.point_count == 5u);
    assert(plan.count == 1u);
    assert(plan.period_ns == 894000u);
    assert(plan.interval_ns == 0u);
    check_events(&plan, events, times, codes, kinds);
}

static void rounded_ramp(void)
{
    static const uint32_t times[5] = {200u, 250u, 300u, 350u, 400u};
    static const int32_t codes[5] = {2073, 2098, 2123, 2148, 2048};
    static const uint32_t kinds[5] = {FI_EVENT_APPLY, FI_EVENT_APPLY, FI_EVENT_APPLY,
                                      FI_EVENT_APPLY, FI_EVENT_RESTORE};
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    uint32_t events;

    spec = rectangle();
    spec.kind = (uint32_t)FI_SHAPE_RAMP;
    spec.delay_us = 200u;
    spec.offset_us = 0;
    spec.delta_code = 100;
    spec.width_us = 200u;
    spec.gap_us = 0u;
    spec.pulse_count = 1u;
    spec.steps = 4u;
    profile = capability();
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    assert(events == 5u);
    check_events(&plan, events, times, codes, kinds);
    spec.delta_code = -7;
    spec.steps = 2u;
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    assert(plan.points[0].delta == -4);
    assert(plan.points[1].delta == -7);
}

static void symmetric_triangle(void)
{
    static const uint32_t times[7] = {200u, 220u, 240u, 260u, 280u, 300u, 320u};
    static const int32_t codes[7] = {1000, 1020, 1040, 1060, 1040, 1020, 1000};
    static const uint32_t kinds[7] = {FI_EVENT_APPLY,  FI_EVENT_APPLY, FI_EVENT_APPLY,
                                      FI_EVENT_APPLY,  FI_EVENT_APPLY, FI_EVENT_APPLY,
                                      FI_EVENT_RESTORE};
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    uint32_t events;

    spec = rectangle();
    spec.kind = (uint32_t)FI_SHAPE_TRIANGLE;
    spec.baseline_code = 1000;
    spec.delta_code = 60;
    spec.delay_us = 200u;
    spec.offset_us = 0;
    spec.width_us = 120u;
    spec.gap_us = 0u;
    spec.pulse_count = 1u;
    spec.steps = 3u;
    profile = capability();
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    assert(events == 7u);
    check_events(&plan, events, times, codes, kinds);
}

static void piecewise_two_bursts(void)
{
    static const uint32_t times[12] = {200u, 240u, 280u, 300u, 340u, 380u,
                                       420u, 460u, 500u, 520u, 560u, 600u};
    static const int32_t codes[12] = {2080, 1980, 2000, 2080, 1980, 2000,
                                      2080, 1980, 2000, 2080, 1980, 2000};
    static const uint32_t kinds[12] = {FI_EVENT_APPLY, FI_EVENT_APPLY, FI_EVENT_APPLY,
                                       FI_EVENT_APPLY, FI_EVENT_APPLY, FI_EVENT_RESTORE,
                                       FI_EVENT_APPLY, FI_EVENT_APPLY, FI_EVENT_APPLY,
                                       FI_EVENT_APPLY, FI_EVENT_APPLY, FI_EVENT_RESTORE};
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    uint32_t events;

    spec = rectangle();
    spec.kind = (uint32_t)FI_SHAPE_PIECEWISE;
    spec.baseline_code = 2000;
    spec.delta_code = -20;
    spec.delay_us = 200u;
    spec.offset_us = 0;
    spec.width_us = 80u;
    spec.gap_us = 20u;
    spec.pulse_count = 2u;
    spec.interval_us = 40u;
    spec.burst_count = 2u;
    spec.anchor_count = 2u;
    spec.anchors[0].at_us = 0u;
    spec.anchors[0].delta_code = 100;
    spec.anchors[1].at_us = 40u;
    spec.anchors[1].delta_code = 0;
    profile = capability();
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    assert(events == 12u);
    assert(plan.point_count == 5u);
    assert(plan.period_ns == 180000u);
    assert(plan.interval_ns == 40000u);
    assert(plan.count == 2u);
    check_events(&plan, events, times, codes, kinds);
}

static void reject_unsafe_configuration(void)
{
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan output;
    uint32_t events;

    spec = rectangle();
    profile = capability();
    (void)memset(&output, 0xa5, sizeof output);
    events = 0xa5a5a5a5u;
    spec.delta_code = 3000;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_RANGE);
    assert(output.version == 0xa5a5a5a5u && events == 0xa5a5a5a5u);
    spec = rectangle();
    spec.offset_us = -300;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_RANGE);
    spec = rectangle();
    spec.delay_us = 200u;
    spec.offset_us = -120;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_RANGE);
    spec = rectangle();
    spec.trigger = (uint32_t)FI_TRIGGER_TIMER;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_OK);
    assert(output.trigger == (uint32_t)FI_TRIGGER_TIMER && output.offset_ns == -60000);
    (void)memset(&output, 0xa5, sizeof output);
    events = 0xa5a5a5a5u;
    spec = rectangle();
    spec.trigger = (uint32_t)FI_TRIGGER_PWM_EDGE;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_TRIGGER);
    spec = rectangle();
    spec.pulse_count = 16u;
    spec.gap_us = 10000u;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_RANGE);
    spec = rectangle();
    spec.kind = (uint32_t)FI_SHAPE_TRIANGLE;
    spec.steps = 8u;
    spec.width_us = 320u;
    spec.pulse_count = 2u;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_SHAPE);
    spec = rectangle();
    spec.kind = (uint32_t)FI_SHAPE_RAMP;
    spec.steps = 8u;
    spec.delta_code = 7;
    spec.width_us = 160u;
    spec.pulse_count = 1u;
    spec.gap_us = 0u;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_SHAPE);
    spec = rectangle();
    spec.kind = (uint32_t)FI_SHAPE_PIECEWISE;
    spec.steps = 0u;
    spec.anchor_count = 2u;
    spec.anchors[1].at_us = 10u;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_SHAPE);
    spec = rectangle();
    spec.lease_ms = 99u;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_RANGE);
    spec = rectangle();
    profile.min_dwell_ns = 10000u;
    assert(fi_shape_compile(&spec, &profile, &output, &events) == FI_ERR_CAPABILITY);
    assert(output.version == 0xa5a5a5a5u && events == 0xa5a5a5a5u);
}

static void schedule_fails_closed(void)
{
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    struct fi_us_schedule schedule;
    struct fi_event event;
    uint32_t events;

    spec = rectangle();
    profile = capability();
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    assert(fi_us_schedule_prepare(&schedule, &plan, &profile, 10000u) == FI_OK);
    assert(fi_us_schedule_begin(&schedule) == 1);
    assert(fi_us_schedule_poll(&schedule, 302000u, &event) == FI_US_SCHEDULE_MISSED);
    assert(schedule.state == (uint32_t)FI_US_SCHEDULE_FAILED);
    assert(fi_us_schedule_prepare(&schedule, &plan, &profile, 10000u) == FI_OK);
    fi_us_schedule_cancel(&schedule);
    assert(fi_us_schedule_begin(&schedule) == 0);
    assert(fi_us_schedule_poll(&schedule, 0u, &event) == FI_US_SCHEDULE_STOPPED);
}

static void finite_shape_matrix(void)
{
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    struct fi_cursor cursor;
    struct fi_event event;
    enum fi_result result;
    uint32_t events;
    uint32_t shape;
    uint32_t steps;
    uint32_t pulses;
    uint32_t bursts;
    uint32_t polarity;
    uint32_t emitted;
    uint32_t previous_ns;
    uint32_t accepted;

    profile = capability();
    accepted = 0u;
    for (shape = (uint32_t)FI_SHAPE_RAMP; shape <= (uint32_t)FI_SHAPE_TRIANGLE; ++shape)
    {
        for (steps = 2u; steps <= FI_SHAPE_MAX_STEPS; ++steps)
        {
            for (pulses = 1u; pulses <= 3u; ++pulses)
            {
                for (bursts = 1u; bursts <= 4u; ++bursts)
                {
                    for (polarity = 0u; polarity < 2u; ++polarity)
                    {
                        spec = rectangle();
                        spec.kind = shape;
                        spec.steps = steps;
                        spec.delta_code = polarity == 0u ? 100 : -100;
                        spec.delay_us = 200u;
                        spec.offset_us = 0;
                        spec.width_us =
                            (shape == (uint32_t)FI_SHAPE_RAMP ? steps : 2u * steps) * 20u;
                        spec.pulse_count = pulses;
                        spec.gap_us = pulses == 1u ? 0u : 20u;
                        spec.burst_count = bursts;
                        spec.interval_us = bursts == 1u ? 0u : 20u;
                        result = fi_shape_compile(&spec, &profile, &plan, &events);
                        if (result == FI_ERR_SHAPE)
                        {
                            continue;
                        }
                        assert(result == FI_OK);
                        assert(fi_cursor_init(&cursor, &plan, &profile) == FI_OK);
                        emitted = 0u;
                        previous_ns = 0u;
                        while (fi_cursor_next(&cursor, &event) == 1)
                        {
                            assert(event.at_ns > previous_ns);
                            assert(event.value >= profile.value_min);
                            assert(event.value <= profile.value_max);
                            previous_ns = event.at_ns;
                            ++emitted;
                        }
                        assert(emitted == events);
                        assert(event.value == spec.baseline_code);
                        ++accepted;
                    }
                }
            }
        }
    }
    assert(accepted > 100u);
}

int main(void)
{
    rectangular_three_pulses();
    rounded_ramp();
    symmetric_triangle();
    piecewise_two_bursts();
    reject_unsafe_configuration();
    schedule_fails_closed();
    finite_shape_matrix();
    puts("fi_shape_compile: passed");
    return 0;
}
