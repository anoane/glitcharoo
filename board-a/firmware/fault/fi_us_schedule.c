#include "fi_us_schedule.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_US_SCHEDULE_QUANTUM_NS == 1000u, "microsecond quantum changed");
#endif

enum fi_result fi_us_schedule_prepare(struct fi_us_schedule *schedule, const struct fi_plan *plan,
                                      const struct fi_capability *capability,
                                      uint32_t max_lateness_ns)
{
    struct fi_plan normalized;
    enum fi_result result;
    uint64_t magnitude;
    int next;

    if (schedule == NULL)
        return FI_ERR_POINTER;
    schedule->max_lateness_ns = 0u;
    schedule->last_elapsed_ns = 0u;
    schedule->emitted = 0u;
    schedule->state = (uint32_t)FI_US_SCHEDULE_EMPTY;
    if (plan == NULL || capability == NULL)
        return FI_ERR_POINTER;
    if (plan->mode != (uint32_t)FI_MODE_PWM_DUTY)
        return FI_ERR_MODE;
    if (capability->mode != (uint32_t)FI_MODE_PWM_DUTY ||
        capability->quantum_ns != FI_US_SCHEDULE_QUANTUM_NS ||
        capability->min_dwell_ns < FI_US_SCHEDULE_QUANTUM_NS ||
        capability->min_dwell_ns % FI_US_SCHEDULE_QUANTUM_NS != 0u)
        return FI_ERR_CAPABILITY;
    if (plan->count == 0u || plan->count > FI_US_SCHEDULE_MAX_COUNT)
        return FI_ERR_RANGE;
    if (plan->delay_ns > capability->max_delay_ns)
        return FI_ERR_RANGE;
    if (max_lateness_ns >= capability->min_dwell_ns ||
        max_lateness_ns % FI_US_SCHEDULE_QUANTUM_NS != 0u)
        return FI_ERR_QUANTIZATION;
    normalized = *plan;
    if (plan->offset_ns < 0)
    {
        if (capability->allow_negative_offset == 0u)
        {
            return FI_ERR_CAPABILITY;
        }
        /* TIMER is the explicit direct-start development mode. SELF_RESET
           and RULE are the generic plan's admitted observed origins. Do not
           erase a negative offset before checking its trigger class. */
        if (plan->trigger != (uint32_t)FI_TRIGGER_TIMER &&
            plan->trigger != (uint32_t)FI_TRIGGER_SELF_RESET &&
            plan->trigger != (uint32_t)FI_TRIGGER_RULE)
        {
            return FI_ERR_TRIGGER;
        }
        magnitude = (uint64_t)(-(int64_t)plan->offset_ns);
        if (magnitude > (uint64_t)plan->delay_ns)
        {
            return FI_ERR_RANGE;
        }
        if (magnitude % FI_US_SCHEDULE_QUANTUM_NS != 0u)
        {
            return FI_ERR_QUANTIZATION;
        }
        normalized.delay_ns = plan->delay_ns - (uint32_t)magnitude;
        normalized.offset_ns = 0;
    }
    result = fi_cursor_init(&schedule->cursor, &normalized, capability);
    if (result != FI_OK)
        return result;
    if ((uint64_t)schedule->cursor.end_ns + max_lateness_ns + FI_US_SCHEDULE_QUANTUM_NS >
        (uint64_t)plan->lease_ns)
        return FI_ERR_LEASE;
    next = fi_cursor_next(&schedule->cursor, &schedule->pending);
    if (next != 1)
        return FI_ERR_SHAPE;
    schedule->max_lateness_ns = max_lateness_ns;
    schedule->state = (uint32_t)FI_US_SCHEDULE_READY;
    return FI_OK;
}

int fi_us_schedule_begin(struct fi_us_schedule *schedule)
{
    if (schedule == NULL || schedule->state != (uint32_t)FI_US_SCHEDULE_READY)
        return 0;
    schedule->state = (uint32_t)FI_US_SCHEDULE_ACTIVE;
    return 1;
}

int fi_us_schedule_due_ns(const struct fi_us_schedule *schedule, uint32_t *due_ns)
{
    if (schedule == NULL || due_ns == NULL || schedule->state != (uint32_t)FI_US_SCHEDULE_ACTIVE)
        return 0;
    *due_ns = schedule->pending.at_ns;
    return 1;
}

enum fi_us_schedule_step fi_us_schedule_poll(struct fi_us_schedule *schedule, uint32_t elapsed_ns,
                                             struct fi_event *event)
{
    int next;

    if (schedule == NULL)
        return FI_US_SCHEDULE_FAULT;
    if (event == NULL)
    {
        schedule->state = (uint32_t)FI_US_SCHEDULE_FAILED;
        return FI_US_SCHEDULE_FAULT;
    }
    if (schedule->state == (uint32_t)FI_US_SCHEDULE_CANCELLED)
        return FI_US_SCHEDULE_STOPPED;
    if (schedule->state == (uint32_t)FI_US_SCHEDULE_FAILED)
        return FI_US_SCHEDULE_FAULT;
    if (schedule->state != (uint32_t)FI_US_SCHEDULE_ACTIVE)
        return FI_US_SCHEDULE_IDLE;
    if (elapsed_ns < schedule->last_elapsed_ns || elapsed_ns >= schedule->cursor.plan.lease_ns)
    {
        schedule->state = (uint32_t)FI_US_SCHEDULE_FAILED;
        return FI_US_SCHEDULE_MISSED;
    }
    schedule->last_elapsed_ns = elapsed_ns;
    if (elapsed_ns < schedule->pending.at_ns)
        return FI_US_SCHEDULE_WAIT;
    if (elapsed_ns - schedule->pending.at_ns > schedule->max_lateness_ns)
    {
        schedule->state = (uint32_t)FI_US_SCHEDULE_FAILED;
        return FI_US_SCHEDULE_MISSED;
    }
    *event = schedule->pending;
    schedule->emitted++;
    next = fi_cursor_next(&schedule->cursor, &schedule->pending);
    if (next < 0)
    {
        schedule->state = (uint32_t)FI_US_SCHEDULE_FAILED;
        return FI_US_SCHEDULE_FAULT;
    }
    if (next == 0)
    {
        schedule->state = (uint32_t)FI_US_SCHEDULE_COMPLETE;
        return FI_US_SCHEDULE_DONE;
    }
    return FI_US_SCHEDULE_EVENT;
}

void fi_us_schedule_cancel(struct fi_us_schedule *schedule)
{
    if (schedule != NULL && (schedule->state == (uint32_t)FI_US_SCHEDULE_READY ||
                             schedule->state == (uint32_t)FI_US_SCHEDULE_ACTIVE))
        schedule->state = (uint32_t)FI_US_SCHEDULE_CANCELLED;
}
