#include "fi_plan.h"

#include <stddef.h>
#include <stdint.h>

static int fi_valid_mode(uint32_t mode)
{
    return (mode >= (uint32_t)FI_MODE_PWM_DUTY) && (mode <= (uint32_t)FI_MODE_PWM_REPLAY);
}

static int fi_valid_trigger(uint32_t trigger)
{
    return (trigger >= (uint32_t)FI_TRIGGER_PWM_EDGE) && (trigger <= (uint32_t)FI_TRIGGER_RULE);
}

static int fi_quantized(uint32_t value, uint32_t quantum)
{
    return (quantum != 0u) && ((value % quantum) == 0u);
}

enum fi_result fi_plan_validate(const struct fi_plan *plan, const struct fi_capability *capability,
                                uint32_t *start_ns, uint32_t *end_ns)
{
    uint32_t start;
    uint32_t previous;
    uint32_t index;
    uint64_t magnitude;
    int64_t value;
    uint64_t total;
    uint64_t span;

    if ((plan == NULL) || (capability == NULL) || (start_ns == NULL) || (end_ns == NULL))
    {
        return FI_ERR_POINTER;
    }
    if (plan->version != FI_PLAN_VERSION)
    {
        return FI_ERR_VERSION;
    }
    if ((!fi_valid_mode(plan->mode)) || (plan->mode != capability->mode))
    {
        return FI_ERR_MODE;
    }
    if (!fi_valid_trigger(plan->trigger))
    {
        return FI_ERR_TRIGGER;
    }
    if ((capability->quantum_ns == 0u) || (capability->min_dwell_ns == 0u) ||
        (capability->max_count == 0u) || (capability->value_min > capability->value_max))
    {
        return FI_ERR_CAPABILITY;
    }
    if ((plan->delay_ns > capability->max_delay_ns) ||
        (plan->period_ns > capability->max_period_ns) ||
        (plan->period_ns < capability->min_dwell_ns) || (plan->count == 0u) ||
        (plan->count > capability->max_count) || (plan->baseline < capability->value_min) ||
        (plan->baseline > capability->value_max))
    {
        return FI_ERR_RANGE;
    }
    if ((!fi_quantized(plan->delay_ns, capability->quantum_ns)) ||
        (!fi_quantized(plan->period_ns, capability->quantum_ns)) ||
        (!fi_quantized(plan->interval_ns, capability->quantum_ns)))
    {
        return FI_ERR_QUANTIZATION;
    }
    if (plan->offset_ns < 0)
    {
        if ((capability->allow_negative_offset == 0u) ||
            ((plan->trigger != (uint32_t)FI_TRIGGER_SELF_RESET) &&
             (plan->trigger != (uint32_t)FI_TRIGGER_RULE)))
        {
            return FI_ERR_TRIGGER;
        }
        magnitude = (uint64_t)(-(int64_t)plan->offset_ns);
        if ((magnitude > (uint64_t)plan->delay_ns) || ((magnitude % capability->quantum_ns) != 0u))
        {
            return FI_ERR_RANGE;
        }
        start = plan->delay_ns - (uint32_t)magnitude;
    }
    else
    {
        if (!fi_quantized((uint32_t)plan->offset_ns, capability->quantum_ns))
        {
            return FI_ERR_QUANTIZATION;
        }
        total = (uint64_t)plan->delay_ns + (uint32_t)plan->offset_ns;
        if (total > UINT32_MAX)
        {
            return FI_ERR_OVERFLOW;
        }
        start = (uint32_t)total;
    }
    if ((plan->point_count == 0u) || (plan->point_count > FI_MAX_POINTS) ||
        (plan->points[0].at_ns != 0u))
    {
        return FI_ERR_SHAPE;
    }
    previous = 0u;
    for (index = 0u; index < plan->point_count; ++index)
    {
        if ((plan->points[index].at_ns >= plan->period_ns) ||
            (!fi_quantized(plan->points[index].at_ns, capability->quantum_ns)))
        {
            return FI_ERR_SHAPE;
        }
        if ((index > 0u) && ((plan->points[index].at_ns <= previous) ||
                             (plan->points[index].at_ns - previous < capability->min_dwell_ns)))
        {
            return FI_ERR_SHAPE;
        }
        value = (int64_t)plan->baseline + (int64_t)plan->points[index].delta;
        if ((value < (int64_t)capability->value_min) || (value > (int64_t)capability->value_max))
        {
            return FI_ERR_RANGE;
        }
        previous = plan->points[index].at_ns;
    }
    if ((plan->period_ns - previous < capability->min_dwell_ns) ||
        ((plan->count > 1u) && (plan->interval_ns < capability->min_dwell_ns)))
    {
        return FI_ERR_SHAPE;
    }
    span = (uint64_t)plan->period_ns + plan->interval_ns;
    if ((uint64_t)(plan->count - 1u) > ((~(uint64_t)0) - (uint64_t)start - plan->period_ns) / span)
    {
        return FI_ERR_OVERFLOW;
    }
    total = (uint64_t)start + ((uint64_t)(plan->count - 1u) * span) + plan->period_ns;
    if (total > UINT32_MAX)
    {
        return FI_ERR_OVERFLOW;
    }
    if ((total > capability->max_total_ns) || (total > plan->lease_ns))
    {
        return FI_ERR_LEASE;
    }
    *start_ns = start;
    *end_ns = (uint32_t)total;
    return FI_OK;
}

enum fi_result fi_cursor_init(struct fi_cursor *cursor, const struct fi_plan *plan,
                              const struct fi_capability *capability)
{
    enum fi_result result;
    uint32_t start;
    uint32_t end;

    if (cursor == NULL)
    {
        return FI_ERR_POINTER;
    }
    cursor->plan.version = 0u;
    result = fi_plan_validate(plan, capability, &start, &end);
    if (result != FI_OK)
    {
        return result;
    }
    cursor->plan = *plan;
    cursor->start_ns = start;
    cursor->end_ns = end;
    cursor->repetition = 0u;
    cursor->point_index = 0u;
    cursor->restore_next = 0u;
    return FI_OK;
}

int fi_cursor_next(struct fi_cursor *cursor, struct fi_event *event)
{
    const struct fi_plan *plan;
    uint64_t base;

    if ((cursor == NULL) || (event == NULL) || (cursor->plan.version != FI_PLAN_VERSION))
    {
        return -1;
    }
    plan = &cursor->plan;
    if (cursor->repetition >= plan->count)
    {
        return 0;
    }
    base = (uint64_t)cursor->start_ns +
           ((uint64_t)cursor->repetition * ((uint64_t)plan->period_ns + plan->interval_ns));
    event->repetition = cursor->repetition;
    if (cursor->restore_next != 0u)
    {
        event->at_ns = (uint32_t)(base + plan->period_ns);
        event->value = plan->baseline;
        event->kind = (uint32_t)FI_EVENT_RESTORE;
        event->point_index = plan->point_count;
        cursor->repetition += 1u;
        cursor->point_index = 0u;
        cursor->restore_next = 0u;
        return 1;
    }
    event->at_ns = (uint32_t)(base + plan->points[cursor->point_index].at_ns);
    event->value = plan->baseline + plan->points[cursor->point_index].delta;
    event->kind = (uint32_t)FI_EVENT_APPLY;
    event->point_index = cursor->point_index;
    cursor->point_index += 1u;
    if (cursor->point_index >= plan->point_count)
    {
        cursor->restore_next = 1u;
    }
    return 1;
}
