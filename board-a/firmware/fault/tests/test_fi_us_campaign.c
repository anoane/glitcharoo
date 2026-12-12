#include "fi_us_campaign.h"
#include "fi_sweep.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_capability capability(void)
{
    struct fi_capability cap;

    (void)memset(&cap, 0, sizeof cap);
    cap.mode = (uint32_t)FI_MODE_PWM_DUTY;
    cap.quantum_ns = FI_US_SCHEDULE_QUANTUM_NS;
    cap.min_dwell_ns = FI_STM32_US_MIN_DWELL_NS;
    cap.max_delay_ns = FI_STM32_US_MAX_SHOT_NS;
    cap.max_period_ns = FI_STM32_US_MAX_SHOT_NS;
    cap.max_count = FI_US_SCHEDULE_MAX_COUNT;
    cap.max_total_ns = FI_STM32_US_MAX_SHOT_NS;
    cap.value_min = 1;
    cap.value_max = 4094;
    cap.allow_negative_offset = 1u;
    return cap;
}

static void exact_units_and_rejection(void)
{
    int32_t values[7] = {2048, 331, 351, 198, 150, 3, 100};
    struct fi_plan plan;
    struct fi_us_schedule scratch;
    struct fi_capability cap = capability();
    struct fi_plan before;

    assert(fi_us_campaign_plan_from_values(values, &plan) == 1);
    assert(plan.trigger == (uint32_t)FI_TRIGGER_RULE);
    assert(plan.baseline == 2048 && plan.points[0].delta == 331);
    assert(plan.delay_ns == 351000u && plan.period_ns == 198000u);
    assert(plan.interval_ns == 150000u && plan.lease_ns == 100000000u);
    plan.offset_ns = -60000;
    assert(fi_us_campaign_candidate_check(&scratch, &plan, &cap) == FI_OK);
    assert(scratch.pending.at_ns == 291000u && scratch.cursor.end_ns == 1185000u);
    assert(scratch.state == (uint32_t)FI_US_SCHEDULE_READY);

    before = plan;
    values[3] = 19;
    assert(fi_us_campaign_plan_from_values(values, &plan) == 0);
    assert(memcmp(&plan, &before, sizeof plan) == 0);
    values[3] = 198;
    values[1] = -4094;
    assert(fi_us_campaign_plan_from_values(values, &plan) == 0);
    values[1] = 331;
    assert(fi_us_campaign_plan_from_values(NULL, &plan) == 0);
    assert(fi_us_campaign_plan_from_values(values, NULL) == 0);

    plan = before;
    plan.offset_ns = -352000;
    assert(fi_us_campaign_candidate_check(&scratch, &plan, &cap) != FI_OK);
    plan = before;
    plan.delay_ns = 100000u;
    plan.offset_ns = -1000;
    assert(fi_us_campaign_candidate_check(&scratch, &plan, &cap) == FI_ERR_RANGE);
    plan = before;
    plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    assert(fi_us_campaign_candidate_check(&scratch, &plan, &cap) == FI_ERR_MODE);
    plan = before;
    plan.point_count = 2u;
    assert(fi_us_campaign_candidate_check(&scratch, &plan, &cap) == FI_ERR_MODE);
    plan = before;
    plan.lease_ns = 99000000u;
    assert(fi_us_campaign_candidate_check(&scratch, &plan, &cap) == FI_ERR_LEASE);
    plan = before;
    cap.allow_negative_offset = 0u;
    assert(fi_us_campaign_candidate_check(&scratch, &plan, &cap) == FI_ERR_CAPABILITY);
    assert(fi_us_campaign_candidate_check(NULL, &plan, &cap) == FI_ERR_POINTER);
}

static void four_candidate_timing_and_delta_sweep(void)
{
    int32_t values[7] = {2048, 331, 351, 198, 150, 3, 100};
    struct fi_plan plan;
    struct fi_plan candidate;
    struct fi_sweep_axis axes[2];
    struct fi_sweep sweep;
    struct fi_us_schedule scratch;
    struct fi_capability cap = capability();
    uint32_t index;

    assert(fi_us_campaign_plan_from_values(values, &plan) == 1);
    plan.offset_ns = -60000;
    (void)memset(axes, 0, sizeof axes);
    axes[0].field = (uint32_t)FI_SWEEP_DELAY_NS;
    axes[0].first = 351000;
    axes[0].step = 10000;
    axes[0].choices = 2u;
    axes[1].field = (uint32_t)FI_SWEEP_POINT_DELTA;
    axes[1].first = 331;
    axes[1].step = -662;
    axes[1].choices = 2u;
    assert(fi_sweep_init(&sweep, &plan, &cap, axes, 2u) == FI_SWEEP_OK);
    assert(sweep.total == 4u);
    for (index = 0u; index < 4u; ++index)
    {
        assert(fi_sweep_get(&sweep, index, &candidate) == FI_SWEEP_OK);
        assert(fi_us_campaign_candidate_check(&scratch, &candidate, &cap) == FI_OK);
        assert(scratch.pending.at_ns == (index % 2u == 0u ? 291000u : 301000u));
        assert(candidate.points[0].delta == (index < 2u ? 331 : -331));
    }
}

static void seeded_admission(void)
{
    uint32_t seed = 0x5ca1ab1eu;
    uint32_t index;
    int32_t values[7];
    struct fi_plan plan;
    struct fi_us_schedule scratch;
    struct fi_capability cap = capability();

    for (index = 0u; index < 1024u; ++index)
    {
        seed = seed * 1664525u + 1013904223u;
        values[0] = 1700 + (int32_t)(seed % 600u);
        values[1] = (int32_t)(seed % 601u) - 300;
        values[2] = 200 + (int32_t)(seed % 2000u);
        values[3] = 40 + (int32_t)(seed % 400u);
        values[4] = 20 + (int32_t)(seed % 200u);
        values[5] = 1 + (int32_t)(seed % 4u);
        values[6] = 100;
        assert(fi_us_campaign_plan_from_values(values, &plan) == 1);
        plan.offset_ns = -(int32_t)((seed % 100u) * 1000u);
        assert(fi_us_campaign_candidate_check(&scratch, &plan, &cap) == FI_OK);
        assert(scratch.pending.at_ns >= FI_STM32_US_MIN_FIRST_NS);
        assert(scratch.cursor.end_ns <= FI_STM32_US_MAX_SHOT_NS);
    }
}

static void bounded_match_handoff(void)
{
    uint32_t phase_us;
    uint32_t crossovers = 0u;

    assert(fi_us_campaign_match_fresh(42u, 42u, 100000u, 108500u, 170u) == 1);
    assert(fi_us_campaign_match_fresh(42u, 43u, 100000u, 108500u, 170u) == 1);
    assert(fi_us_campaign_match_fresh(42u, 43u, UINT32_MAX - 100u, 8399u, 170u) == 1);
    assert(fi_us_campaign_match_fresh(42u, 44u, 100000u, 108500u, 170u) == 0);
    assert(fi_us_campaign_match_fresh(42u, 43u, 100000u, 142501u, 170u) == 0);
    assert(fi_us_campaign_match_fresh(42u, 43u, 100000u, 108500u, 0u) == 0);
    /* A 50 us handoff overlaps a 1 ms SysTick at 50 of 1000 uniformly
       distributed phases. Both same-tick and rollover cases are admitted. */
    for (phase_us = 0u; phase_us < 1000u; ++phase_us)
    {
        uint32_t tick = phase_us >= 950u ? 43u : 42u;

        if (tick != 42u)
        {
            crossovers++;
        }
        assert(fi_us_campaign_match_fresh(42u, tick, 100000u, 108500u, 170u) == 1);
    }
    assert(crossovers == 50u);
}

static void external_response_admission(void)
{
    struct fi_predicate predicate;
    struct fi_response_spec spec;

    (void)memset(&predicate, 0, sizeof predicate);
    (void)memset(&spec, 0, sizeof spec);
    predicate.kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    predicate.mask = FI_RESPONSE_RESULT_MATCH_BIT;
    predicate.expected = (int32_t)FI_RESPONSE_RESULT_MATCH_BIT;
    spec.node_count = 1u;
    spec.window_start_ms = 0u;
    spec.window_end_ms = 4u;
    spec.timeout_ms = 5u;
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[0].lower = 900;
    spec.nodes[0].upper = 1100;
    assert(fi_us_campaign_response_allowed(1, &predicate, &spec) == 1);
    predicate.minimum = 1;
    assert(fi_us_campaign_response_allowed(1, &predicate, &spec) == 0);
    predicate.minimum = 0;
    predicate.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
    assert(fi_us_campaign_response_allowed(1, &predicate, &spec) == 0);
    predicate.kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_ELAPSED_RANGE;
    spec.nodes[0].lower = 1;
    spec.nodes[0].upper = 3;
    assert(fi_us_campaign_response_allowed(1, &predicate, &spec) == 0);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[0].lower = 900;
    spec.nodes[0].upper = 1100;
    assert(fi_us_campaign_response_allowed(0, &predicate, &spec) == 0);
    assert(fi_us_campaign_response_allowed(1, NULL, &spec) == 0);
}

int main(void)
{
    exact_units_and_rejection();
    four_candidate_timing_and_delta_sweep();
    seeded_admission();
    bounded_match_handoff();
    external_response_admission();
    (void)puts("fi_us_campaign C89 tests passed");
    return 0;
}
