#include "fi_shape_sweep.h"

#include "fi_config.h"
#include "fi_shape_campaign.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_SHAPE_SWEEP_MAX_AXES <= 8u, "shape sweep axis budget changed");
_Static_assert((uint32_t)FI_SHAPE_SWEEP_ANCHOR_DELTA_CODE == FI_SHAPE_SWEEP_FIELD_COUNT,
               "shape sweep field table changed");
#endif

static int fi_shape_sweep_bounds(uint32_t field, int64_t *minimum, int64_t *maximum)
{
    static const int32_t minima[FI_SHAPE_SWEEP_FIELD_COUNT] = {
        1, 1, -4095, 0, -58000, 40, 0, 1, 0, 1, 100, 0, 0, 0, 0, -4095};
    static const int32_t maxima[FI_SHAPE_SWEEP_FIELD_COUNT] = {
        4, 4094, 4095, 58000, 58000, 10000, 10000, 16, 10000, 8, 1000, 10, 8, 8, 10000, 4095};
    uint32_t index;

    if ((field < (uint32_t)FI_SHAPE_SWEEP_KIND) || (field > FI_SHAPE_SWEEP_FIELD_COUNT) ||
        (minimum == NULL) || (maximum == NULL))
    {
        return 0;
    }
    index = field - (uint32_t)FI_SHAPE_SWEEP_KIND;
    *minimum = minima[index];
    *maximum = maxima[index];
    return 1;
}

static int fi_shape_sweep_axis_valid(const struct fi_shape_sweep_axis *axis)
{
    int64_t minimum;
    int64_t maximum;
    int64_t span;
    uint32_t anchor_field;

    if ((axis == NULL) || (axis->choices == 0u) || (axis->choices > FI_SHAPE_SWEEP_MAX_CHOICES) ||
        (fi_shape_sweep_bounds(axis->field, &minimum, &maximum) == 0))
    {
        return 0;
    }
    anchor_field = ((axis->field == (uint32_t)FI_SHAPE_SWEEP_ANCHOR_AT_US) ||
                    (axis->field == (uint32_t)FI_SHAPE_SWEEP_ANCHOR_DELTA_CODE))
                       ? 1u
                       : 0u;
    if (((anchor_field != 0u) && (axis->anchor_index >= FI_SHAPE_MAX_ANCHORS)) ||
        ((anchor_field == 0u) && (axis->anchor_index != 0u)) || (axis->first < minimum) ||
        (axis->first > maximum) || ((axis->choices > 1u) && (axis->step == 0)))
    {
        return 0;
    }
    if (axis->choices == 1u)
    {
        return axis->step == 0;
    }
    span = (int64_t)axis->choices;
    span -= 1;
    if (axis->step > 0)
    {
        return axis->step <= (maximum - axis->first) / span;
    }
    return axis->step >= (minimum - axis->first) / span;
}

int fi_shape_sweep_axis_check(const struct fi_shape_sweep_axis *axis)
{
    return fi_shape_sweep_axis_valid(axis);
}

static int fi_shape_sweep_apply(struct fi_shape_spec *spec, const struct fi_shape_sweep_axis *axis,
                                uint32_t choice)
{
    int64_t value;

    if ((spec == NULL) || (fi_shape_sweep_axis_valid(axis) == 0) || (choice >= axis->choices))
    {
        return 0;
    }
    /* axis_valid bounds the endpoint before this signed multiplication. */
    value = axis->first + (axis->step * (int64_t)choice);
    switch (axis->field)
    {
        case FI_SHAPE_SWEEP_KIND:
            spec->kind = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_BASELINE_CODE:
            spec->baseline_code = (int32_t)value;
            break;
        case FI_SHAPE_SWEEP_DELTA_CODE:
            spec->delta_code = (int32_t)value;
            break;
        case FI_SHAPE_SWEEP_DELAY_US:
            spec->delay_us = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_OFFSET_US:
            spec->offset_us = (int32_t)value;
            break;
        case FI_SHAPE_SWEEP_WIDTH_US:
            spec->width_us = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_GAP_US:
            spec->gap_us = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_PULSE_COUNT:
            spec->pulse_count = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_INTERVAL_US:
            spec->interval_us = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_BURST_COUNT:
            spec->burst_count = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_LEASE_MS:
            spec->lease_ms = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_MAX_LATENESS_US:
            spec->max_lateness_us = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_STEPS:
            spec->steps = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_ANCHOR_COUNT:
            spec->anchor_count = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_ANCHOR_AT_US:
            spec->anchors[axis->anchor_index].at_us = (uint32_t)value;
            break;
        case FI_SHAPE_SWEEP_ANCHOR_DELTA_CODE:
            spec->anchors[axis->anchor_index].delta_code = (int32_t)value;
            break;
        default:
            return 0;
    }
    return 1;
}

enum fi_shape_sweep_result fi_shape_sweep_get(const struct fi_shape_sweep *sweep, uint32_t index,
                                              struct fi_shape_sweep_candidate *out)
{
    struct fi_shape_sweep_candidate candidate;
    uint32_t axis_index;
    uint32_t other;
    uint32_t product;
    uint32_t remaining;

    if ((sweep == NULL) || (out == NULL))
    {
        return FI_SHAPE_SWEEP_POINTER;
    }
    if ((sweep->total == 0u) || (sweep->total > FI_SHAPE_SWEEP_MAX_CANDIDATES) ||
        (sweep->axis_count > FI_SHAPE_SWEEP_MAX_AXES) || (index >= sweep->total))
    {
        return FI_SHAPE_SWEEP_INDEX;
    }
    product = 1u;
    for (axis_index = 0u; axis_index < sweep->axis_count; ++axis_index)
    {
        if ((fi_shape_sweep_axis_valid(&sweep->axes[axis_index]) == 0) ||
            (product > (FI_SHAPE_SWEEP_MAX_CANDIDATES / sweep->axes[axis_index].choices)))
        {
            return FI_SHAPE_SWEEP_BAD_CANDIDATE;
        }
        for (other = 0u; other < axis_index; ++other)
        {
            if ((sweep->axes[axis_index].field == sweep->axes[other].field) &&
                (sweep->axes[axis_index].anchor_index == sweep->axes[other].anchor_index))
            {
                return FI_SHAPE_SWEEP_BAD_CANDIDATE;
            }
        }
        product *= sweep->axes[axis_index].choices;
    }
    if (product != sweep->total)
    {
        return FI_SHAPE_SWEEP_BAD_CANDIDATE;
    }
    candidate.spec = sweep->base;
    remaining = index;
    for (axis_index = 0u; axis_index < sweep->axis_count; ++axis_index)
    {
        uint32_t choice;

        choice = remaining % sweep->axes[axis_index].choices;
        remaining /= sweep->axes[axis_index].choices;
        if (fi_shape_sweep_apply(&candidate.spec, &sweep->axes[axis_index], choice) == 0)
        {
            return FI_SHAPE_SWEEP_BAD_CANDIDATE;
        }
    }
    if ((remaining != 0u) || (candidate.spec.trigger != (uint32_t)FI_TRIGGER_RULE))
    {
        return FI_SHAPE_SWEEP_BAD_CANDIDATE;
    }
    for (axis_index = 0u; axis_index < sweep->axis_count; ++axis_index)
    {
        if (((sweep->axes[axis_index].field == (uint32_t)FI_SHAPE_SWEEP_ANCHOR_AT_US) ||
             (sweep->axes[axis_index].field == (uint32_t)FI_SHAPE_SWEEP_ANCHOR_DELTA_CODE)) &&
            (sweep->axes[axis_index].anchor_index >= candidate.spec.anchor_count))
        {
            return FI_SHAPE_SWEEP_BAD_CANDIDATE;
        }
    }
    if (fi_shape_compile(&candidate.spec, &sweep->capability, &candidate.plan,
                         &candidate.event_count) != FI_OK)
    {
        return FI_SHAPE_SWEEP_BAD_CANDIDATE;
    }
    *out = candidate;
    return FI_SHAPE_SWEEP_OK;
}

enum fi_shape_sweep_result
fi_shape_sweep_init_progress(struct fi_shape_sweep *out, const struct fi_shape_spec *base,
                             const struct fi_capability *capability,
                             const struct fi_shape_sweep_axis *axes, uint32_t axis_count,
                             const struct fi_shape_sweep_ram_budget *ram_budget,
                             void (*progress)(void *), void *progress_context)
{
    struct fi_shape_sweep prepared = {0};
    struct fi_shape_sweep_candidate candidate;
    uint32_t axis_index;
    uint32_t other;
    uint32_t total;
    uint32_t candidate_index;
    uint32_t maximum_points;
    uint32_t maximum_anchors;
    uint32_t minimum_config_records;

    if ((out == NULL) || (base == NULL) || (capability == NULL) || (ram_budget == NULL) ||
        ((axis_count != 0u) && (axes == NULL)))
    {
        return FI_SHAPE_SWEEP_POINTER;
    }
    if ((axis_count > FI_SHAPE_SWEEP_MAX_AXES) || (base->trigger != (uint32_t)FI_TRIGGER_RULE))
    {
        return FI_SHAPE_SWEEP_INVALID;
    }
    if (fi_shape_compile(base, capability, &candidate.plan, &candidate.event_count) != FI_OK)
    {
        return FI_SHAPE_SWEEP_INVALID;
    }
    maximum_points = candidate.plan.point_count;
    maximum_anchors = base->anchor_count;
    prepared.base = *base;
    prepared.capability = *capability;
    prepared.axis_count = axis_count;
    total = 1u;
    for (axis_index = 0u; axis_index < axis_count; ++axis_index)
    {
        if (fi_shape_sweep_axis_valid(&axes[axis_index]) == 0)
        {
            return FI_SHAPE_SWEEP_INVALID;
        }
        for (other = 0u; other < axis_index; ++other)
        {
            if ((axes[axis_index].field == axes[other].field) &&
                (axes[axis_index].anchor_index == axes[other].anchor_index))
            {
                return FI_SHAPE_SWEEP_INVALID;
            }
        }
        if (total > (FI_SHAPE_SWEEP_MAX_CANDIDATES / axes[axis_index].choices))
        {
            return FI_SHAPE_SWEEP_TOO_LARGE;
        }
        total *= axes[axis_index].choices;
        prepared.axes[axis_index] = axes[axis_index];
    }
    prepared.total = total;
    if (fi_shape_campaign_ram_admit(ram_budget->capacity, ram_budget->used,
                                    ram_budget->config_records, total) == 0)
    {
        return FI_SHAPE_SWEEP_NO_LOG_SPACE;
    }
    for (candidate_index = 0u; candidate_index < total; ++candidate_index)
    {
        if (progress != NULL)
            progress(progress_context);
        if (fi_shape_sweep_get(&prepared, candidate_index, &candidate) != FI_SHAPE_SWEEP_OK)
        {
            return FI_SHAPE_SWEEP_BAD_CANDIDATE;
        }
        if (candidate.plan.point_count > maximum_points)
        {
            maximum_points = candidate.plan.point_count;
        }
        if (candidate.spec.anchor_count > maximum_anchors)
        {
            maximum_anchors = candidate.spec.anchor_count;
        }
    }
    minimum_config_records = (axis_count > 2u) ? FI_CONFIG_EXTENDED_RECORDS : FI_CONFIG_RECORDS;
    minimum_config_records += maximum_points - 1u;
    minimum_config_records += 4u;
    minimum_config_records += maximum_anchors;
    minimum_config_records += 1u;
    if (ram_budget->config_records < minimum_config_records)
    {
        return FI_SHAPE_SWEEP_NO_LOG_SPACE;
    }
    *out = prepared;
    return FI_SHAPE_SWEEP_OK;
}

enum fi_shape_sweep_result
fi_shape_sweep_init(struct fi_shape_sweep *out, const struct fi_shape_spec *base,
                    const struct fi_capability *capability, const struct fi_shape_sweep_axis *axes,
                    uint32_t axis_count, const struct fi_shape_sweep_ram_budget *ram_budget)
{
    return fi_shape_sweep_init_progress(out, base, capability, axes, axis_count, ram_budget, NULL,
                                        NULL);
}
