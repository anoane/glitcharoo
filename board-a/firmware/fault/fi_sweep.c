#include "fi_sweep.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

static int fi_axis_valid(const struct fi_sweep_axis *axis, const struct fi_plan *base)
{
    uint32_t field;

    if ((axis->choices == 0u) || (axis->choices > FI_SWEEP_MAX_SHOTS) ||
        ((axis->choices > 1u) && (axis->step == 0)) || (axis->first < -(int64_t)UINT32_MAX) ||
        (axis->first > (int64_t)UINT32_MAX) || (axis->step < -(int64_t)UINT32_MAX) ||
        (axis->step > (int64_t)UINT32_MAX))
    {
        return 0;
    }
    field = axis->field;
    if ((field < (uint32_t)FI_SWEEP_BASELINE) || (field > (uint32_t)FI_SWEEP_POINT_DELTA))
    {
        return 0;
    }
    if ((field == (uint32_t)FI_SWEEP_POINT_AT_NS) || (field == (uint32_t)FI_SWEEP_POINT_DELTA))
    {
        return (base->point_count <= FI_MAX_POINTS) && (axis->point_index < base->point_count);
    }
    return axis->point_index == 0u;
}

static int fi_apply_axis(struct fi_plan *plan, const struct fi_sweep_axis *axis, uint32_t choice)
{
    int64_t value;

    value = axis->first + (axis->step * (int64_t)choice);
    if ((axis->field == (uint32_t)FI_SWEEP_BASELINE) ||
        (axis->field == (uint32_t)FI_SWEEP_OFFSET_NS) ||
        (axis->field == (uint32_t)FI_SWEEP_POINT_DELTA))
    {
        if ((value < INT32_MIN) || (value > INT32_MAX))
        {
            return 0;
        }
    }
    else if ((value < 0) || (value > UINT32_MAX))
    {
        return 0;
    }
    switch (axis->field)
    {
        case FI_SWEEP_BASELINE:
            plan->baseline = (int32_t)value;
            break;
        case FI_SWEEP_DELAY_NS:
            plan->delay_ns = (uint32_t)value;
            break;
        case FI_SWEEP_OFFSET_NS:
            plan->offset_ns = (int32_t)value;
            break;
        case FI_SWEEP_PERIOD_NS:
            plan->period_ns = (uint32_t)value;
            break;
        case FI_SWEEP_INTERVAL_NS:
            plan->interval_ns = (uint32_t)value;
            break;
        case FI_SWEEP_COUNT:
            plan->count = (uint32_t)value;
            break;
        case FI_SWEEP_LEASE_NS:
            plan->lease_ns = (uint32_t)value;
            break;
        case FI_SWEEP_POINT_AT_NS:
            plan->points[axis->point_index].at_ns = (uint32_t)value;
            break;
        case FI_SWEEP_POINT_DELTA:
            plan->points[axis->point_index].delta = (int32_t)value;
            break;
        default:
            return 0;
    }
    return 1;
}

enum fi_sweep_result fi_sweep_get(const struct fi_sweep *sweep, uint32_t index,
                                  struct fi_plan *plan)
{
    uint32_t axis_index;
    uint32_t start;
    uint32_t end;

    if ((sweep == NULL) || (plan == NULL))
    {
        return FI_SWEEP_NULL;
    }
    if ((sweep->total == 0u) || (index >= sweep->total) || (sweep->axis_count > FI_SWEEP_MAX_AXES))
    {
        return FI_SWEEP_INDEX;
    }
    *plan = sweep->base;
    for (axis_index = 0u; axis_index < sweep->axis_count; ++axis_index)
    {
        uint32_t choice;

        if (fi_axis_valid(&sweep->axes[axis_index], &sweep->base) == 0)
        {
            return FI_SWEEP_BAD_PLAN;
        }
        choice = index % sweep->axes[axis_index].choices;
        index /= sweep->axes[axis_index].choices;
        if (fi_apply_axis(plan, &sweep->axes[axis_index], choice) == 0)
        {
            return FI_SWEEP_BAD_PLAN;
        }
    }
    if (fi_plan_validate(plan, &sweep->capability, &start, &end) != FI_OK)
    {
        return FI_SWEEP_BAD_PLAN;
    }
    return FI_SWEEP_OK;
}

enum fi_sweep_result fi_sweep_init(struct fi_sweep *sweep, const struct fi_plan *base,
                                   const struct fi_capability *capability,
                                   const struct fi_sweep_axis *axes, uint32_t axis_count)
{
    uint32_t index;
    uint32_t other;
    uint32_t total;
    struct fi_plan candidate;

    if ((sweep == NULL) || (base == NULL) || (capability == NULL) ||
        ((axis_count != 0u) && (axes == NULL)))
    {
        return FI_SWEEP_NULL;
    }
    sweep->total = 0u;
    if (axis_count > FI_SWEEP_MAX_AXES)
    {
        return FI_SWEEP_INVALID;
    }
    sweep->base = *base;
    sweep->capability = *capability;
    sweep->axis_count = axis_count;
    total = 1u;
    for (index = 0u; index < axis_count; ++index)
    {
        if (fi_axis_valid(&axes[index], base) == 0)
        {
            return FI_SWEEP_INVALID;
        }
        for (other = 0u; other < index; ++other)
        {
            if ((axes[index].field == axes[other].field) &&
                (axes[index].point_index == axes[other].point_index))
            {
                return FI_SWEEP_INVALID;
            }
        }
        if (total > FI_SWEEP_MAX_SHOTS / axes[index].choices)
        {
            return FI_SWEEP_TOO_LARGE;
        }
        total *= axes[index].choices;
        sweep->axes[index] = axes[index];
    }
    sweep->total = total;
    for (index = 0u; index < total; ++index)
    {
        if (fi_sweep_get(sweep, index, &candidate) != FI_SWEEP_OK)
        {
            sweep->total = 0u;
            return FI_SWEEP_BAD_PLAN;
        }
    }
    return FI_SWEEP_OK;
}
