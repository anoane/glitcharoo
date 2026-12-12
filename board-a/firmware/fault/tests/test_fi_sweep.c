#include "fi_sweep.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void fixture(struct fi_plan *plan, struct fi_capability *capability)
{
    (void)memset(plan, 0, sizeof(*plan));
    (void)memset(capability, 0, sizeof(*capability));
    plan->version = FI_PLAN_VERSION;
    plan->mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan->trigger = (uint32_t)FI_TRIGGER_TIMER;
    plan->baseline = 2048;
    plan->delay_ns = 1000u;
    plan->period_ns = 2000u;
    plan->interval_ns = 1000u;
    plan->count = 1u;
    plan->lease_ns = 100000u;
    plan->point_count = 1u;
    plan->points[0].delta = -50;
    capability->mode = plan->mode;
    capability->quantum_ns = 100u;
    capability->min_dwell_ns = 100u;
    capability->max_delay_ns = 10000u;
    capability->max_period_ns = 10000u;
    capability->max_count = 20u;
    capability->max_total_ns = 100000u;
    capability->value_min = 128;
    capability->value_max = 3967;
}

static void valid_grid(void)
{
    struct fi_plan plan;
    struct fi_capability capability;
    struct fi_sweep_axis axes[2];
    struct fi_sweep sweep;
    struct fi_plan candidate;

    fixture(&plan, &capability);
    (void)memset(axes, 0, sizeof(axes));
    axes[0].field = (uint32_t)FI_SWEEP_DELAY_NS;
    axes[0].first = 1000;
    axes[0].step = 100;
    axes[0].choices = 3u;
    axes[1].field = (uint32_t)FI_SWEEP_POINT_DELTA;
    axes[1].first = -50;
    axes[1].step = -50;
    axes[1].choices = 2u;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 2u) == FI_SWEEP_OK);
    assert(sweep.total == 6u);
    assert(fi_sweep_get(&sweep, 0u, &candidate) == FI_SWEEP_OK);
    assert(candidate.delay_ns == 1000u);
    assert(candidate.points[0].delta == -50);
    assert(fi_sweep_get(&sweep, 4u, &candidate) == FI_SWEEP_OK);
    assert(candidate.delay_ns == 1100u);
    assert(candidate.points[0].delta == -100);
    assert(fi_sweep_get(&sweep, 6u, &candidate) == FI_SWEEP_INDEX);
}

static void rejected_grids(void)
{
    struct fi_plan plan;
    struct fi_capability capability;
    struct fi_sweep_axis axes[2];
    struct fi_sweep sweep;

    fixture(&plan, &capability);
    (void)memset(axes, 0, sizeof(axes));
    axes[0].field = (uint32_t)FI_SWEEP_POINT_DELTA;
    axes[0].first = 0;
    axes[0].step = 100;
    axes[0].choices = 2u;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 1u) == FI_SWEEP_OK);
    axes[0].first = 1900;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 1u) == FI_SWEEP_BAD_PLAN);
    assert(sweep.total == 0u);
    axes[0].first = 0;
    axes[0].choices = 501u;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 1u) == FI_SWEEP_INVALID);
    axes[0].choices = 250u;
    axes[1] = axes[0];
    axes[1].field = (uint32_t)FI_SWEEP_DELAY_NS;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 2u) == FI_SWEEP_TOO_LARGE);
    axes[0].choices = 2u;
    axes[1] = axes[0];
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 2u) == FI_SWEEP_INVALID);
    axes[0].point_index = 1u;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 1u) == FI_SWEEP_INVALID);
    plan.point_count = FI_MAX_POINTS + 1u;
    axes[0].point_index = FI_MAX_POINTS;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 1u) == FI_SWEEP_INVALID);
    plan.point_count = 1u;
    axes[0].point_index = 0u;
    axes[0].step = 0;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 1u) == FI_SWEEP_INVALID);
    assert(fi_sweep_init(&sweep, &plan, &capability, NULL, 0u) == FI_SWEEP_OK);
    assert(sweep.total == 1u);
}

static void indexed_point_grid(void)
{
    struct fi_plan plan;
    struct fi_capability capability;
    struct fi_sweep_axis axes[2];
    struct fi_sweep sweep;
    struct fi_plan candidate;

    fixture(&plan, &capability);
    plan.point_count = 3u;
    plan.points[1].at_ns = 500u;
    plan.points[1].delta = 100;
    plan.points[2].at_ns = 1000u;
    plan.points[2].delta = -100;
    (void)memset(axes, 0, sizeof(axes));
    axes[0].field = (uint32_t)FI_SWEEP_POINT_DELTA;
    axes[0].point_index = 1u;
    axes[0].first = 100;
    axes[0].step = 100;
    axes[0].choices = 2u;
    axes[1].field = (uint32_t)FI_SWEEP_POINT_AT_NS;
    axes[1].point_index = 2u;
    axes[1].first = 1000;
    axes[1].step = 100;
    axes[1].choices = 2u;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 2u) == FI_SWEEP_OK);
    assert(sweep.total == 4u);
    assert(fi_sweep_get(&sweep, 3u, &candidate) == FI_SWEEP_OK);
    assert(candidate.points[0].delta == -50);
    assert(candidate.points[1].delta == 200);
    assert(candidate.points[2].at_ns == 1100u);
    axes[1].first = 400;
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 2u) == FI_SWEEP_BAD_PLAN);
    axes[1].first = 1000;
    axes[1] = axes[0];
    assert(fi_sweep_init(&sweep, &plan, &capability, axes, 2u) == FI_SWEEP_INVALID);
}

static void offset_grid(void)
{
    struct fi_plan plan;
    struct fi_capability capability;
    struct fi_sweep_axis axis;
    struct fi_sweep sweep;
    struct fi_plan candidate;
    uint32_t start;
    uint32_t end;

    fixture(&plan, &capability);
    (void)memset(&axis, 0, sizeof axis);
    axis.field = (uint32_t)FI_SWEEP_OFFSET_NS;
    axis.first = 1000;
    axis.step = 200;
    axis.choices = 3u;
    assert(fi_sweep_init(&sweep, &plan, &capability, &axis, 1u) == FI_SWEEP_OK);
    assert(fi_sweep_get(&sweep, 2u, &candidate) == FI_SWEEP_OK);
    assert(candidate.offset_ns == 1400);
    assert(fi_plan_validate(&candidate, &capability, &start, &end) == FI_OK);
    assert(start == 2400u && end == 4400u);

    axis.first = 100;
    axis.step = -100;
    assert(fi_sweep_init(&sweep, &plan, &capability, &axis, 1u) == FI_SWEEP_BAD_PLAN);
    axis.first = 1000;
    axis.step = 97000;
    axis.choices = 2u;
    assert(fi_sweep_init(&sweep, &plan, &capability, &axis, 1u) == FI_SWEEP_BAD_PLAN);
}

static void rule_negative_offset_grid(void)
{
    struct fi_plan plan;
    struct fi_capability capability;
    struct fi_sweep_axis axis;
    struct fi_sweep sweep;
    struct fi_plan candidate;
    uint32_t start;
    uint32_t end;

    fixture(&plan, &capability);
    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    capability.allow_negative_offset = 1u;
    (void)memset(&axis, 0, sizeof axis);
    axis.field = (uint32_t)FI_SWEEP_OFFSET_NS;
    axis.first = -600;
    axis.step = 100;
    axis.choices = 2u;
    assert(fi_sweep_init(&sweep, &plan, &capability, &axis, 1u) == FI_SWEEP_OK);
    assert(fi_sweep_get(&sweep, 0u, &candidate) == FI_SWEEP_OK);
    assert(fi_plan_validate(&candidate, &capability, &start, &end) == FI_OK);
    assert(start == 400u && end == 2400u);
    assert(fi_sweep_get(&sweep, 1u, &candidate) == FI_SWEEP_OK);
    assert(fi_plan_validate(&candidate, &capability, &start, &end) == FI_OK);
    assert(start == 500u && end == 2500u);
    capability.allow_negative_offset = 0u;
    assert(fi_sweep_init(&sweep, &plan, &capability, &axis, 1u) == FI_SWEEP_BAD_PLAN);
    capability.allow_negative_offset = 1u;
    axis.first = -1100;
    assert(fi_sweep_init(&sweep, &plan, &capability, &axis, 1u) == FI_SWEEP_BAD_PLAN);
}

int main(void)
{
    valid_grid();
    rejected_grids();
    indexed_point_grid();
    offset_grid();
    rule_negative_offset_grid();
    (void)puts("fi_sweep C89 tests passed");
    return 0;
}
