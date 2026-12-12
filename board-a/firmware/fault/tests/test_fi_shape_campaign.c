#include "fi_shape_campaign.h"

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
    value.delta_code = -331;
    value.delay_us = 351u;
    value.offset_us = -60;
    value.width_us = 198u;
    value.gap_us = 150u;
    value.pulse_count = 3u;
    value.interval_us = 250u;
    value.burst_count = 2u;
    value.lease_ms = 100u;
    value.max_lateness_us = 10u;
    return value;
}

static int convert(void *context, uint32_t code, uint32_t *compare)
{
    const uint32_t *limit = (const uint32_t *)context;

    if (limit == NULL || compare == NULL || code > *limit)
        return 0;
    *compare = code * 2u;
    return 1;
}

static void check_kind(struct fi_shape_spec *spec)
{
    struct fi_capability profile;
    struct fi_plan plan;
    struct fi_us_schedule scratch;
    struct fi_shape_campaign_compares result;
    uint32_t events;
    uint32_t limit;
    uint32_t index;

    profile = capability();
    limit = 4094u;
    assert(fi_shape_compile(spec, &profile, &plan, &events) == FI_OK);
    (void)memset(&result, 0xa5, sizeof result);
    assert(fi_shape_campaign_matches_spec(spec, &profile, &plan) == FI_OK);
    assert(fi_shape_campaign_candidate_check(&scratch, &plan, &profile, 10000u, convert, &limit,
                                             &result) == FI_OK);
    assert(result.baseline == 4096u);
    assert(result.point_count == plan.point_count);
    assert(result.event_count == events);
    for (index = 0u; index < plan.point_count; ++index)
        assert(result.points[index] == (uint32_t)(plan.baseline + plan.points[index].delta) * 2u);
    assert(fi_shape_campaign_compare_table(&plan, convert, &limit, &result) == FI_OK);
    assert(result.point_count == plan.point_count);

    /* A changed limit must reject before any of the compare table is
       published to the interrupt handler. */
    (void)memset(&result, 0xa5, sizeof result);
    limit = 2048u;
    if (spec->delta_code > 0)
    {
        assert(fi_shape_campaign_candidate_check(&scratch, &plan, &profile, 10000u, convert, &limit,
                                                 &result) == FI_ERR_RANGE);
        assert(result.point_count == 0xa5a5a5a5u);
    }
    limit = 4094u;
    assert(fi_shape_campaign_candidate_check(&scratch, &plan, &profile, 11000u, convert, &limit,
                                             &result) == FI_ERR_RANGE);
    assert(result.point_count == 0xa5a5a5a5u);
    plan.point_count = FI_MAX_POINTS + 1u;
    assert(fi_shape_campaign_compare_table(&plan, convert, &limit, &result) == FI_ERR_MODE);
    assert(result.point_count == 0xa5a5a5a5u);
}

static void all_shapes_and_geometry(void)
{
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    uint32_t events;

    spec = rectangle();
    check_kind(&spec);
    spec.delta_code = 331;
    check_kind(&spec);
    spec.delta_code = -331;

    spec.kind = (uint32_t)FI_SHAPE_RAMP;
    spec.steps = 3u;
    spec.width_us = 240u;
    check_kind(&spec);

    spec.kind = (uint32_t)FI_SHAPE_TRIANGLE;
    spec.steps = 2u;
    check_kind(&spec);

    spec.kind = (uint32_t)FI_SHAPE_PIECEWISE;
    spec.steps = 0u;
    spec.anchor_count = 3u;
    spec.anchors[0].at_us = 0u;
    spec.anchors[0].delta_code = 0;
    spec.anchors[1].at_us = 80u;
    spec.anchors[1].delta_code = 80;
    spec.anchors[2].at_us = 160u;
    spec.anchors[2].delta_code = 0;
    check_kind(&spec);

    profile = capability();
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    plan.points[1].at_ns += 1000u;
    assert(fi_shape_campaign_matches_spec(&spec, &profile, &plan) == FI_ERR_SHAPE);
}

static void swept_candidate_and_axis_bounds(void)
{
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    struct fi_sweep_axis axis;
    uint32_t events;

    spec = rectangle();
    profile = capability();
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    (void)memset(&axis, 0, sizeof axis);
    axis.field = (uint32_t)FI_SWEEP_BASELINE;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 1);
    axis.field = (uint32_t)FI_SWEEP_DELAY_NS;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 1);
    axis.field = (uint32_t)FI_SWEEP_OFFSET_NS;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 1);
    axis.field = (uint32_t)FI_SWEEP_INTERVAL_NS;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 1);
    axis.field = (uint32_t)FI_SWEEP_COUNT;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 1);
    axis.field = (uint32_t)FI_SWEEP_LEASE_NS;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 1);
    axis.field = (uint32_t)FI_SWEEP_PERIOD_NS;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 0);
    axis.field = (uint32_t)FI_SWEEP_POINT_DELTA;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 0);
    spec.pulse_count = 1u;
    assert(fi_shape_campaign_axis_supported(&spec, &axis) == 1);

    spec = rectangle();
    plan.baseline = 2050;
    plan.delay_ns = 360000u;
    plan.offset_ns = -50000;
    plan.interval_ns = 300000u;
    plan.count = 3u;
    assert(fi_shape_campaign_matches_spec(&spec, &profile, &plan) == FI_OK);
    plan.count = 1u;
    assert(fi_shape_campaign_matches_spec(&spec, &profile, &plan) != FI_OK);
}

static void journal_capacity(void)
{
    assert(fi_shape_campaign_ram_admit(128u, 0u, 100u, 13u) == 1);
    assert(fi_shape_campaign_ram_admit(128u, 0u, 100u, 14u) == 0);
    assert(fi_shape_campaign_ram_admit(128u, 1u, 100u, 1u) == 0);
    assert(fi_shape_campaign_ram_admit(128u, 0u, 127u, 1u) == 0);
    assert(fi_shape_campaign_ram_admit(129u, 0u, 1u, 1u) == 0);
    assert(fi_shape_campaign_ram_admit(128u, 0u, 126u, 1u) == 0);
}

static void maximum_event_budget(void)
{
    struct fi_shape_spec spec;
    struct fi_capability profile;
    struct fi_plan plan;
    struct fi_us_schedule scratch;
    struct fi_shape_campaign_compares result;
    uint32_t events;
    uint32_t limit;

    spec = rectangle();
    spec.width_us = 40u;
    spec.gap_us = 20u;
    spec.pulse_count = 16u;
    spec.interval_us = 20u;
    spec.burst_count = 4u;
    profile = capability();
    limit = 4094u;
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_OK);
    assert(plan.point_count == 31u);
    assert(events == 128u);
    assert(fi_shape_campaign_candidate_check(&scratch, &plan, &profile, 10000u, convert, &limit,
                                             &result) == FI_OK);
    assert(result.event_count == 128u);
    spec.burst_count = 5u;
    assert(fi_shape_compile(&spec, &profile, &plan, &events) == FI_ERR_SHAPE);
}

int main(void)
{
    all_shapes_and_geometry();
    swept_candidate_and_axis_bounds();
    journal_capacity();
    maximum_event_budget();
    (void)puts("fi_shape_campaign: pass");
    return 0;
}
