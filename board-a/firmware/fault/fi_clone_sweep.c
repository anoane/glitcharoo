#include "fi_clone_sweep.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

static int fi_clone_sweep_axis_valid(const struct fi_clone_sweep_axis *axis)
{
    return (axis->field >= (uint32_t)FI_CLONE_SWEEP_DELTA) &&
           (axis->field <= (uint32_t)FI_CLONE_SWEEP_LEASE) && (axis->choices > 0u) &&
           (axis->choices <= FI_CLONE_SWEEP_MAX_ATTEMPTS) &&
           ((axis->choices == 1u) || (axis->step != 0));
}

static int fi_clone_sweep_apply(struct fi_clone_train_plan *plan,
                                const struct fi_clone_sweep_axis *axis, uint32_t choice)
{
    int64_t value;

    value = (int64_t)axis->first + ((int64_t)axis->step * (int64_t)choice);
    if (axis->field == (uint32_t)FI_CLONE_SWEEP_DELTA)
    {
        if ((value < INT32_MIN) || (value > INT32_MAX))
            return 0;
        plan->delta_counts = (int32_t)value;
        return 1;
    }
    if ((value < 0) || (value > UINT32_MAX))
        return 0;
    switch (axis->field)
    {
        case FI_CLONE_SWEEP_DELAY:
            plan->delay_ms = (uint32_t)value;
            break;
        case FI_CLONE_SWEEP_WIDTH:
            plan->width_ms = (uint32_t)value;
            break;
        case FI_CLONE_SWEEP_INTERVAL:
            plan->interval_ms = (uint32_t)value;
            break;
        case FI_CLONE_SWEEP_COUNT:
            plan->count = (uint32_t)value;
            break;
        case FI_CLONE_SWEEP_LEASE:
            plan->lease_ms = (uint32_t)value;
            break;
        default:
            return 0;
    }
    return 1;
}

enum fi_clone_sweep_status fi_clone_sweep_get(const struct fi_clone_sweep *sweep, uint32_t index,
                                              struct fi_clone_train_plan *plan)
{
    struct fi_clone_train prepared;
    uint32_t axis_index;
    uint32_t choice;

    if ((sweep == NULL) || (plan == NULL))
        return FI_CLONE_SWEEP_NULL;
    if ((sweep->total == 0u) || (index >= sweep->total) ||
        (sweep->axis_count > FI_CLONE_SWEEP_MAX_AXES))
        return FI_CLONE_SWEEP_INDEX;
    *plan = sweep->base;
    for (axis_index = 0u; axis_index < sweep->axis_count; ++axis_index)
    {
        if (!fi_clone_sweep_axis_valid(&sweep->axes[axis_index]))
            return FI_CLONE_SWEEP_BAD_PLAN;
        choice = index % sweep->axes[axis_index].choices;
        index /= sweep->axes[axis_index].choices;
        if (!fi_clone_sweep_apply(plan, &sweep->axes[axis_index], choice))
            return FI_CLONE_SWEEP_BAD_PLAN;
    }
    if (!fi_clone_train_prepare(&prepared, plan))
        return FI_CLONE_SWEEP_BAD_PLAN;
    return FI_CLONE_SWEEP_OK;
}

enum fi_clone_sweep_status fi_clone_sweep_init(struct fi_clone_sweep *sweep,
                                               const struct fi_clone_train_plan *base,
                                               const struct fi_clone_sweep_axis *axes,
                                               uint32_t axis_count)
{
    struct fi_clone_train_plan candidate;
    uint32_t total;
    uint32_t index;
    uint32_t other;

    if ((sweep == NULL) || (base == NULL) || ((axis_count != 0u) && (axes == NULL)))
        return FI_CLONE_SWEEP_NULL;
    sweep->total = 0u;
    if (axis_count > FI_CLONE_SWEEP_MAX_AXES)
        return FI_CLONE_SWEEP_INVALID;
    sweep->base = *base;
    sweep->axis_count = axis_count;
    total = 1u;
    for (index = 0u; index < axis_count; ++index)
    {
        if (!fi_clone_sweep_axis_valid(&axes[index]))
            return FI_CLONE_SWEEP_INVALID;
        for (other = 0u; other < index; ++other)
        {
            if (axes[index].field == axes[other].field)
                return FI_CLONE_SWEEP_INVALID;
        }
        if (total > FI_CLONE_SWEEP_MAX_ATTEMPTS / axes[index].choices)
            return FI_CLONE_SWEEP_TOO_LARGE;
        total *= axes[index].choices;
        sweep->axes[index] = axes[index];
    }
    sweep->total = total;
    for (index = 0u; index < total; ++index)
    {
        if (fi_clone_sweep_get(sweep, index, &candidate) != FI_CLONE_SWEEP_OK)
        {
            sweep->total = 0u;
            return FI_CLONE_SWEEP_BAD_PLAN;
        }
    }
    return FI_CLONE_SWEEP_OK;
}
