#include "fi_shape_sweep.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const struct fi_shape_sweep_ram_budget ram64 = {128u, 0u, 64u};
static const struct fi_shape_sweep_ram_budget ram124 = {128u, 0u, 124u};
static const struct fi_shape_sweep_ram_budget ram36 = {128u, 0u, 36u};
static const struct fi_shape_sweep_ram_budget ram38 = {128u, 0u, 38u};
static const struct fi_shape_sweep_ram_budget ram49 = {128u, 0u, 49u};
static const struct fi_shape_sweep_ram_budget ram50 = {128u, 0u, 50u};
static const struct fi_shape_sweep_ram_budget ram_used = {128u, 1u, 64u};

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
    value.max_lateness_us = 9u;
    return value;
}

static struct fi_shape_sweep_axis axis(uint32_t field, uint32_t anchor_index, int64_t first,
                                       int64_t step, uint32_t choices)
{
    struct fi_shape_sweep_axis value;

    value.field = field;
    value.anchor_index = anchor_index;
    value.first = first;
    value.step = step;
    value.choices = choices;
    return value;
}

static void count_progress(void *context)
{
    uint32_t *count = (uint32_t *)context;

    ++*count;
}

static void progress_stops_at_rejected_candidate(void)
{
    struct fi_shape_spec base = rectangle();
    struct fi_capability profile = capability();
    struct fi_shape_sweep sweep;
    struct fi_shape_sweep_axis varying;
    uint32_t count = 0u;

    varying = axis(FI_SHAPE_SWEEP_WIDTH_US, 0u, 198, 2, 2u);
    assert(fi_shape_sweep_init_progress(&sweep, &base, &profile, &varying, 1u, &ram64,
                                        count_progress, &count) == FI_SHAPE_SWEEP_OK);
    assert(count == 2u);
    varying = axis(FI_SHAPE_SWEEP_DELTA_CODE, 0u, -331, -1500, 3u);
    count = 0u;
    assert(fi_shape_sweep_init_progress(&sweep, &base, &profile, &varying, 1u, &ram64,
                                        count_progress, &count) == FI_SHAPE_SWEEP_BAD_CANDIDATE);
    assert(count == 3u);
}

static void width_gap_and_order(void)
{
    struct fi_shape_spec base;
    struct fi_capability profile;
    struct fi_shape_sweep sweep;
    struct fi_shape_sweep_candidate candidate;
    struct fi_shape_sweep_axis axes[2];
    uint32_t index;

    base = rectangle();
    profile = capability();
    axes[0] = axis(FI_SHAPE_SWEEP_WIDTH_US, 0u, 198, 2, 2u);
    axes[1] = axis(FI_SHAPE_SWEEP_GAP_US, 0u, 150, 10, 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 2u, &ram64) == FI_SHAPE_SWEEP_OK);
    assert(sweep.total == 4u);
    for (index = 0u; index < 4u; ++index)
    {
        assert(fi_shape_sweep_get(&sweep, index, &candidate) == FI_SHAPE_SWEEP_OK);
        assert(candidate.spec.width_us == 198u + 2u * (index % 2u));
        assert(candidate.spec.gap_us == 150u + 10u * (index / 2u));
        assert(candidate.plan.points[0].at_ns == 0u);
        assert(candidate.plan.points[1].at_ns == candidate.spec.width_us * 1000u);
        assert(candidate.event_count == 12u);
        assert(candidate.plan.count == 2u);
    }
}

static void all_scalar_axes(void)
{
    struct fi_shape_spec base;
    struct fi_capability profile;
    struct fi_shape_sweep sweep;
    struct fi_shape_sweep_candidate candidate;
    struct fi_shape_sweep_axis axes[8];

    base = rectangle();
    profile = capability();
    axes[0] = axis(FI_SHAPE_SWEEP_BASELINE_CODE, 0u, 2048, 0, 1u);
    axes[1] = axis(FI_SHAPE_SWEEP_DELTA_CODE, 0u, -331, 0, 1u);
    axes[2] = axis(FI_SHAPE_SWEEP_DELAY_US, 0u, 351, 0, 1u);
    axes[3] = axis(FI_SHAPE_SWEEP_OFFSET_US, 0u, -60, 0, 1u);
    axes[4] = axis(FI_SHAPE_SWEEP_WIDTH_US, 0u, 198, 0, 1u);
    axes[5] = axis(FI_SHAPE_SWEEP_GAP_US, 0u, 150, 0, 1u);
    axes[6] = axis(FI_SHAPE_SWEEP_PULSE_COUNT, 0u, 3, 0, 1u);
    axes[7] = axis(FI_SHAPE_SWEEP_INTERVAL_US, 0u, 250, 0, 1u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 8u, &ram64) == FI_SHAPE_SWEEP_OK);
    assert(fi_shape_sweep_get(&sweep, 0u, &candidate) == FI_SHAPE_SWEEP_OK);
    assert(candidate.plan.delay_ns == 351000u);
    assert(candidate.plan.offset_ns == -60000);
    assert(candidate.plan.points[0].delta == -331);

    axes[0] = axis(FI_SHAPE_SWEEP_BURST_COUNT, 0u, 2, 1, 2u);
    axes[1] = axis(FI_SHAPE_SWEEP_LEASE_MS, 0u, 100, 1, 2u);
    axes[2] = axis(FI_SHAPE_SWEEP_MAX_LATENESS_US, 0u, 9, 1, 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 3u, &ram64) == FI_SHAPE_SWEEP_OK);
    assert(sweep.total == 8u);
    assert(fi_shape_sweep_get(&sweep, 7u, &candidate) == FI_SHAPE_SWEEP_OK);
    assert(candidate.spec.burst_count == 3u);
    assert(candidate.spec.lease_ms == 101u);
    assert(candidate.spec.max_lateness_us == 10u);
    assert(candidate.event_count == 18u);
}

static void shapes_and_anchors(void)
{
    struct fi_shape_spec base;
    struct fi_capability profile;
    struct fi_shape_sweep sweep;
    struct fi_shape_sweep_candidate candidate;
    struct fi_shape_sweep_axis axes[3];

    base = rectangle();
    profile = capability();
    base.kind = (uint32_t)FI_SHAPE_RAMP;
    base.steps = 2u;
    base.width_us = 240u;
    axes[0] = axis(FI_SHAPE_SWEEP_KIND, 0u, FI_SHAPE_RAMP, 1, 2u);
    axes[1] = axis(FI_SHAPE_SWEEP_STEPS, 0u, 2, 0, 1u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 2u, &ram64) == FI_SHAPE_SWEEP_OK);
    assert(fi_shape_sweep_get(&sweep, 0u, &candidate) == FI_SHAPE_SWEEP_OK);
    assert(candidate.spec.kind == (uint32_t)FI_SHAPE_RAMP);
    assert(fi_shape_sweep_get(&sweep, 1u, &candidate) == FI_SHAPE_SWEEP_OK);
    assert(candidate.spec.kind == (uint32_t)FI_SHAPE_TRIANGLE);
    assert(candidate.plan.point_count > base.pulse_count);

    base.kind = (uint32_t)FI_SHAPE_PIECEWISE;
    base.steps = 0u;
    base.anchor_count = 3u;
    base.anchors[0].at_us = 0u;
    base.anchors[1].at_us = 80u;
    base.anchors[1].delta_code = 80;
    base.anchors[2].at_us = 160u;
    axes[0] = axis(FI_SHAPE_SWEEP_ANCHOR_AT_US, 1u, 80, 20, 2u);
    axes[1] = axis(FI_SHAPE_SWEEP_ANCHOR_DELTA_CODE, 1u, 80, -20, 2u);
    axes[2] = axis(FI_SHAPE_SWEEP_ANCHOR_COUNT, 0u, 3, 0, 1u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 3u, &ram64) == FI_SHAPE_SWEEP_OK);
    assert(fi_shape_sweep_get(&sweep, 3u, &candidate) == FI_SHAPE_SWEEP_OK);
    assert(candidate.spec.anchors[1].at_us == 100u);
    assert(candidate.spec.anchors[1].delta_code == 60);
    assert(candidate.plan.points[1].at_ns == 100000u);
    assert(candidate.plan.points[1].delta == -271);

    axes[0] = axis(FI_SHAPE_SWEEP_ANCHOR_COUNT, 0u, 2, 1, 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 1u, &ram64) == FI_SHAPE_SWEEP_OK);
    assert(fi_shape_sweep_get(&sweep, 0u, &candidate) == FI_SHAPE_SWEEP_OK);
    assert(candidate.spec.anchor_count == 2u);
    assert(fi_shape_sweep_get(&sweep, 1u, &candidate) == FI_SHAPE_SWEEP_OK);
    assert(candidate.spec.anchor_count == 3u);
}

static void fail_closed_admission(void)
{
    struct fi_shape_spec base;
    struct fi_capability profile;
    struct fi_shape_sweep sweep;
    struct fi_shape_sweep snapshot;
    struct fi_shape_sweep_candidate candidate;
    struct fi_shape_sweep_candidate candidate_snapshot;
    struct fi_shape_sweep_axis axes[2];
    int64_t maximum_i64;

    base = rectangle();
    profile = capability();
    (void)memset(&sweep, 0xa5, sizeof sweep);
    snapshot = sweep;
    axes[0] = axis(FI_SHAPE_SWEEP_PULSE_COUNT, 0u, 1, 1, 3u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 1u, &ram64) ==
           FI_SHAPE_SWEEP_BAD_CANDIDATE);
    assert(memcmp(&sweep, &snapshot, sizeof sweep) == 0);
    axes[0] = axis(FI_SHAPE_SWEEP_WIDTH_US, 0u, 198, 2, 2u);
    axes[1] = axes[0];
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 2u, &ram64) ==
           FI_SHAPE_SWEEP_INVALID);
    assert(memcmp(&sweep, &snapshot, sizeof sweep) == 0);
    axes[1] = axis(FI_SHAPE_SWEEP_GAP_US, 0u, 150, 10, 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 2u, &ram124) ==
           FI_SHAPE_SWEEP_NO_LOG_SPACE);
    assert(memcmp(&sweep, &snapshot, sizeof sweep) == 0);
    axes[0] = axis(FI_SHAPE_SWEEP_DELAY_US, 0u, 0, 1, 32u);
    axes[1] = axis(FI_SHAPE_SWEEP_OFFSET_US, 0u, 0, 1, 32u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 2u, &ram64) ==
           FI_SHAPE_SWEEP_TOO_LARGE);
    assert(memcmp(&sweep, &snapshot, sizeof sweep) == 0);
    maximum_i64 = (int64_t)(~(uint64_t)0 >> 1u);
    axes[0] = axis(FI_SHAPE_SWEEP_WIDTH_US, 0u, 198, maximum_i64, 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 1u, &ram64) ==
           FI_SHAPE_SWEEP_INVALID);
    axes[0] = axis(FI_SHAPE_SWEEP_OFFSET_US, 0u, -60, -maximum_i64 - 1, 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 1u, &ram64) ==
           FI_SHAPE_SWEEP_INVALID);
    axes[0] = axis(FI_SHAPE_SWEEP_ANCHOR_AT_US, 7u, 0, 0, 1u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 1u, &ram64) ==
           FI_SHAPE_SWEEP_BAD_CANDIDATE);
    base.trigger = (uint32_t)FI_TRIGGER_TIMER;
    assert(fi_shape_sweep_init(&sweep, &base, &profile, NULL, 0u, &ram64) ==
           FI_SHAPE_SWEEP_INVALID);

    base = rectangle();
    axes[0] = axis(FI_SHAPE_SWEEP_WIDTH_US, 0u, 198, 2, 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 1u, &ram64) == FI_SHAPE_SWEEP_OK);
    (void)memset(&candidate, 0xa5, sizeof candidate);
    candidate_snapshot = candidate;
    assert(fi_shape_sweep_get(&sweep, 2u, &candidate) == FI_SHAPE_SWEEP_INDEX);
    assert(memcmp(&candidate, &candidate_snapshot, sizeof candidate) == 0);
    sweep.axes[0].choices = 0u;
    assert(fi_shape_sweep_get(&sweep, 0u, &candidate) == FI_SHAPE_SWEEP_BAD_CANDIDATE);
    assert(memcmp(&candidate, &candidate_snapshot, sizeof candidate) == 0);
    sweep.axes[0].choices = 3u;
    assert(fi_shape_sweep_get(&sweep, 0u, &candidate) == FI_SHAPE_SWEEP_BAD_CANDIDATE);
    assert(memcmp(&candidate, &candidate_snapshot, sizeof candidate) == 0);
    axes[1] = axis(FI_SHAPE_SWEEP_GAP_US, 0u, 150, 10, 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, axes, 2u, &ram64) == FI_SHAPE_SWEEP_OK);
    sweep.axes[1] = sweep.axes[0];
    assert(fi_shape_sweep_get(&sweep, 0u, &candidate) == FI_SHAPE_SWEEP_BAD_CANDIDATE);
    assert(memcmp(&candidate, &candidate_snapshot, sizeof candidate) == 0);
}

static void grown_geometry_reserves_more_log(void)
{
    struct fi_shape_spec base;
    struct fi_capability profile;
    struct fi_shape_sweep sweep;
    struct fi_shape_sweep_axis kind;

    base = rectangle();
    profile = capability();
    base.kind = (uint32_t)FI_SHAPE_RAMP;
    base.steps = 2u;
    base.width_us = 240u;
    kind = axis(FI_SHAPE_SWEEP_KIND, 0u, FI_SHAPE_RAMP, 1, 2u);
    /* A three-pulse ramp has eight points; the triangle has fourteen.
       The base-only lower bound is 32 records, the swept bound is 38. */
    assert(fi_shape_sweep_init(&sweep, &base, &profile, &kind, 1u, &ram36) ==
           FI_SHAPE_SWEEP_NO_LOG_SPACE);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, &kind, 1u, &ram38) == FI_SHAPE_SWEEP_OK);
    assert(sweep.total == 2u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, &kind, 1u, &ram_used) ==
           FI_SHAPE_SWEEP_NO_LOG_SPACE);

    /* A larger staged base must be serialized even when every axis choice
       overrides it with a smaller emitted plan. */
    base.steps = 8u;
    kind = axis(FI_SHAPE_SWEEP_STEPS, 0u, 2, 0, 1u);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, &kind, 1u, &ram49) ==
           FI_SHAPE_SWEEP_NO_LOG_SPACE);
    assert(fi_shape_sweep_init(&sweep, &base, &profile, &kind, 1u, &ram50) == FI_SHAPE_SWEEP_OK);
}

int main(void)
{
    progress_stops_at_rejected_candidate();
    width_gap_and_order();
    all_scalar_axes();
    shapes_and_anchors();
    fail_closed_admission();
    grown_geometry_reserves_more_log();
    (void)puts("fi_shape_sweep: pass");
    return 0;
}
