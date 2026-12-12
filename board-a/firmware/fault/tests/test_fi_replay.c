#include "fi_replay.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void fixture(struct fi_pwm_capture *capture, struct fi_replay_limits *limits,
                    struct fi_plan *template_plan, struct fi_capability *template_capability)
{
    (void)memset(capture, 0, sizeof(*capture));
    (void)memset(limits, 0, sizeof(*limits));
    (void)memset(template_plan, 0, sizeof(*template_plan));
    (void)memset(template_capability, 0, sizeof(*template_capability));
    capture->periods = 100u;
    capture->period_sum_ticks = 25200u;
    capture->high_sum_ticks = 7560u;
    capture->period_min_ticks = 251u;
    capture->period_max_ticks = 253u;
    capture->high_min_ticks = 75u;
    capture->high_max_ticks = 76u;
    limits->minimum_period_ticks = 250u;
    limits->maximum_period_ticks = 255u;
    limits->maximum_period_spread_ticks = 3u;
    limits->maximum_high_spread_ticks = 2u;
    limits->minimum_compare = 96u;
    limits->margin_compare = 96u;
    template_plan->version = FI_PLAN_VERSION;
    template_plan->mode = (uint32_t)FI_MODE_PWM_REPLAY;
    template_plan->trigger = (uint32_t)FI_TRIGGER_PWM_EDGE;
    template_plan->delay_ns = 1000u;
    template_plan->period_ns = 1000u;
    template_plan->count = 1u;
    template_plan->lease_ns = 100000u;
    template_plan->point_count = 1u;
    template_plan->points[0].delta = 100;
    template_capability->mode = (uint32_t)FI_MODE_PWM_REPLAY;
    template_capability->quantum_ns = 100u;
    template_capability->min_dwell_ns = 100u;
    template_capability->max_delay_ns = 10000u;
    template_capability->max_period_ns = 10000u;
    template_capability->max_count = 10u;
    template_capability->max_total_ns = 100000u;
}

static void stable_replay(void)
{
    struct fi_pwm_capture capture;
    struct fi_replay_limits limits;
    struct fi_plan template_plan;
    struct fi_capability template_capability;
    struct fi_plan plan;
    struct fi_capability capability;
    uint32_t period;

    fixture(&capture, &limits, &template_plan, &template_capability);
    assert(fi_replay_build(&capture, &limits, &template_plan, &template_capability, &plan,
                           &capability, &period) == FI_REPLAY_OK);
    assert(period == 8064u);
    assert(plan.baseline == 2419);
    assert(plan.points[0].delta == 100);
    assert(capability.value_min == 96);
    assert(capability.value_max == 7968);
    capture.period_max_ticks = 260u;
    assert(fi_replay_build(&capture, &limits, &template_plan, &template_capability, &plan,
                           &capability, &period) == FI_REPLAY_UNSTABLE);
    capture.period_max_ticks = 253u;
    capture.missing_edges = 1u;
    assert(fi_replay_build(&capture, &limits, &template_plan, &template_capability, &plan,
                           &capability, &period) == FI_REPLAY_CAPTURE);
}

int main(void)
{
    stable_replay();
    (void)puts("fi_replay C89 tests passed");
    return 0;
}
