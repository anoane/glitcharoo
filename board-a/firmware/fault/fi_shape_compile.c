#include "fi_shape_compile.h"

#include "fi_stm32_us_executor.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_SHAPE_MAX_EVENTS >= FI_MAX_POINTS + 1u, "event budget too small");
#endif

static enum fi_result fi_shape_append(struct fi_plan *plan, uint64_t at_us, int64_t delta)
{
    struct fi_point *point;

    if (plan->point_count >= FI_MAX_POINTS)
    {
        return FI_ERR_SHAPE;
    }
    if ((at_us > (UINT32_MAX / FI_US_SCHEDULE_QUANTUM_NS)) || (delta < INT32_MIN) ||
        (delta > INT32_MAX))
    {
        return FI_ERR_OVERFLOW;
    }
    point = &plan->points[plan->point_count];
    point->at_ns = (uint32_t)at_us * FI_US_SCHEDULE_QUANTUM_NS;
    point->delta = (int32_t)delta;
    plan->point_count++;
    return FI_OK;
}

/* Integer interpolation rounds a half code away from zero. The bounded
   operands cannot approach INT64_MIN, so negation is defined. */
static int32_t fi_shape_interpolate(int32_t delta, uint32_t numerator,
                                    const struct fi_shape_spec *spec)
{
    int64_t scaled;
    uint64_t magnitude;
    uint64_t rounded;

    scaled = (int64_t)delta * (int64_t)numerator;
    magnitude = (uint64_t)((scaled < 0) ? -scaled : scaled);
    rounded = (magnitude + (spec->steps / 2u)) / spec->steps;
    return (scaled < 0) ? -(int32_t)rounded : (int32_t)rounded;
}

static enum fi_result fi_shape_append_pulse(struct fi_plan *plan, const struct fi_shape_spec *spec,
                                            uint64_t origin_us)
{
    enum fi_result result;
    uint32_t index;
    uint32_t quantum_us;
    uint32_t fraction;

    if (spec->kind == (uint32_t)FI_SHAPE_RECTANGLE)
    {
        return fi_shape_append(plan, origin_us, spec->delta_code);
    }
    if (spec->kind == (uint32_t)FI_SHAPE_RAMP)
    {
        quantum_us = spec->width_us / spec->steps;
        for (index = 1u; index <= spec->steps; ++index)
        {
            result = fi_shape_append(plan, origin_us + ((uint64_t)index - 1u) * quantum_us,
                                     fi_shape_interpolate(spec->delta_code, index, spec));
            if (result != FI_OK)
            {
                return result;
            }
        }
        return FI_OK;
    }
    if (spec->kind == (uint32_t)FI_SHAPE_TRIANGLE)
    {
        quantum_us = spec->width_us / (2u * spec->steps);
        result = fi_shape_append(plan, origin_us, 0);
        if (result != FI_OK)
        {
            return result;
        }
        for (index = 1u; index < (2u * spec->steps); ++index)
        {
            fraction = (index <= spec->steps) ? index : ((2u * spec->steps) - index);
            result = fi_shape_append(plan, origin_us + (uint64_t)index * quantum_us,
                                     fi_shape_interpolate(spec->delta_code, fraction, spec));
            if (result != FI_OK)
            {
                return result;
            }
        }
        return FI_OK;
    }
    for (index = 0u; index < spec->anchor_count; ++index)
    {
        result = fi_shape_append(plan, origin_us + spec->anchors[index].at_us,
                                 (int64_t)spec->delta_code + spec->anchors[index].delta_code);
        if (result != FI_OK)
        {
            return result;
        }
    }
    return FI_OK;
}

static enum fi_result fi_shape_valid_shape(const struct fi_shape_spec *spec, uint32_t min_dwell_us)
{
    uint32_t divisor;
    uint32_t index;
    uint32_t previous;
    uint32_t amplitude;

    if ((spec->kind < (uint32_t)FI_SHAPE_RECTANGLE) || (spec->kind > (uint32_t)FI_SHAPE_PIECEWISE))
    {
        return FI_ERR_SHAPE;
    }
    if (spec->kind == (uint32_t)FI_SHAPE_PIECEWISE)
    {
        if ((spec->steps != 0u) || (spec->anchor_count == 0u) ||
            (spec->anchor_count > FI_SHAPE_MAX_ANCHORS) || (spec->anchors[0].at_us != 0u))
        {
            return FI_ERR_SHAPE;
        }
        previous = 0u;
        for (index = 0u; index < spec->anchor_count; ++index)
        {
            if ((spec->anchors[index].at_us >= spec->width_us) ||
                ((index > 0u) && ((spec->anchors[index].at_us <= previous) ||
                                  ((spec->anchors[index].at_us - previous) < min_dwell_us))))
            {
                return FI_ERR_SHAPE;
            }
            previous = spec->anchors[index].at_us;
        }
        return ((spec->width_us - previous) < min_dwell_us) ? FI_ERR_SHAPE : FI_OK;
    }
    if ((spec->anchor_count != 0u) || (spec->delta_code == 0))
    {
        return FI_ERR_SHAPE;
    }
    if (spec->kind == (uint32_t)FI_SHAPE_RECTANGLE)
    {
        return (spec->steps == 0u) ? FI_OK : FI_ERR_SHAPE;
    }
    if ((spec->steps < 2u) || (spec->steps > FI_SHAPE_MAX_STEPS))
    {
        return FI_ERR_SHAPE;
    }
    amplitude = (uint32_t)((spec->delta_code < 0) ? -(int64_t)spec->delta_code : spec->delta_code);
    if (amplitude < spec->steps)
    {
        return FI_ERR_SHAPE;
    }
    divisor = (spec->kind == (uint32_t)FI_SHAPE_RAMP) ? spec->steps : (2u * spec->steps);
    if (((spec->width_us % divisor) != 0u) || ((spec->width_us / divisor) < min_dwell_us))
    {
        return FI_ERR_QUANTIZATION;
    }
    return FI_OK;
}

enum fi_result fi_shape_compile(const struct fi_shape_spec *spec,
                                const struct fi_capability *capability, struct fi_plan *out_plan,
                                uint32_t *event_count)
{
    struct fi_plan candidate = {0};
    struct fi_us_schedule checked;
    enum fi_result result;
    uint32_t index;
    uint32_t min_dwell_us;
    uint64_t period_us;
    uint64_t origin_us;
    uint64_t total_events;

    if ((spec == NULL) || (capability == NULL) || (out_plan == NULL) || (event_count == NULL))
    {
        return FI_ERR_POINTER;
    }
    if ((capability->mode != (uint32_t)FI_MODE_PWM_DUTY) ||
        (capability->quantum_ns != FI_US_SCHEDULE_QUANTUM_NS) ||
        (capability->min_dwell_ns < FI_STM32_US_MIN_DWELL_NS) ||
        ((capability->min_dwell_ns % FI_US_SCHEDULE_QUANTUM_NS) != 0u) ||
        (capability->value_min < 0) || (capability->value_max > 4095) ||
        (capability->value_min > capability->value_max))
    {
        return FI_ERR_CAPABILITY;
    }
    min_dwell_us = capability->min_dwell_ns / FI_US_SCHEDULE_QUANTUM_NS;
    if ((spec->trigger != (uint32_t)FI_TRIGGER_RULE) &&
        (spec->trigger != (uint32_t)FI_TRIGGER_TIMER))
    {
        return FI_ERR_TRIGGER;
    }
    if ((spec->baseline_code < capability->value_min) ||
        (spec->baseline_code > capability->value_max) || (spec->delta_code < -4095) ||
        (spec->delta_code > 4095) || (spec->delay_us > 58000u) || (spec->offset_us < -58000) ||
        (spec->offset_us > 58000) || (spec->width_us < 40u) || (spec->width_us > 10000u) ||
        (spec->gap_us > 10000u) || (spec->interval_us > 10000u) || (spec->pulse_count == 0u) ||
        (spec->pulse_count > FI_SHAPE_MAX_PULSES) || (spec->burst_count == 0u) ||
        (spec->burst_count > FI_SHAPE_MAX_BURSTS) || (spec->lease_ms < 100u) ||
        (spec->lease_ms > 1000u) ||
        (spec->max_lateness_us > (FI_STM32_US_MAX_LATENESS_NS / FI_US_SCHEDULE_QUANTUM_NS)))
    {
        return FI_ERR_RANGE;
    }
    if (((spec->pulse_count == 1u) && (spec->gap_us != 0u)) ||
        ((spec->pulse_count > 1u) && (spec->gap_us < min_dwell_us)) ||
        ((spec->burst_count == 1u) && (spec->interval_us != 0u)) ||
        ((spec->burst_count > 1u) && (spec->interval_us < min_dwell_us)))
    {
        return FI_ERR_SHAPE;
    }
    result = fi_shape_valid_shape(spec, min_dwell_us);
    if (result != FI_OK)
    {
        return result;
    }
    period_us = ((uint64_t)spec->pulse_count * spec->width_us) +
                (((uint64_t)spec->pulse_count - 1u) * spec->gap_us);
    if (period_us > (FI_STM32_US_MAX_SHOT_NS / FI_US_SCHEDULE_QUANTUM_NS))
    {
        return FI_ERR_RANGE;
    }
    candidate.version = FI_PLAN_VERSION;
    candidate.mode = (uint32_t)FI_MODE_PWM_DUTY;
    candidate.trigger = spec->trigger;
    candidate.baseline = spec->baseline_code;
    candidate.offset_ns = spec->offset_us * (int32_t)FI_US_SCHEDULE_QUANTUM_NS;
    candidate.delay_ns = spec->delay_us * FI_US_SCHEDULE_QUANTUM_NS;
    candidate.period_ns = (uint32_t)period_us * FI_US_SCHEDULE_QUANTUM_NS;
    candidate.interval_ns = spec->interval_us * FI_US_SCHEDULE_QUANTUM_NS;
    candidate.count = spec->burst_count;
    candidate.lease_ns = spec->lease_ms * 1000000u;
    for (index = 0u; index < spec->pulse_count; ++index)
    {
        origin_us = (uint64_t)index * ((uint64_t)spec->width_us + spec->gap_us);
        result = fi_shape_append_pulse(&candidate, spec, origin_us);
        if (result != FI_OK)
        {
            return result;
        }
        if ((index + 1u) < spec->pulse_count)
        {
            result = fi_shape_append(&candidate, origin_us + spec->width_us, 0);
            if (result != FI_OK)
            {
                return result;
            }
        }
    }
    total_events = (uint64_t)(candidate.point_count + 1u) * spec->burst_count;
    if (total_events > FI_SHAPE_MAX_EVENTS)
    {
        return FI_ERR_SHAPE;
    }
    result = fi_us_schedule_prepare(&checked, &candidate, capability,
                                    spec->max_lateness_us * FI_US_SCHEDULE_QUANTUM_NS);
    if (result != FI_OK)
    {
        return result;
    }
    if ((checked.pending.at_ns < FI_STM32_US_MIN_FIRST_NS) ||
        (checked.cursor.end_ns > FI_STM32_US_MAX_SHOT_NS))
    {
        return FI_ERR_RANGE;
    }
    *out_plan = candidate;
    *event_count = (uint32_t)total_events;
    return FI_OK;
}
