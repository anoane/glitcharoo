#include "fi_pmbus_tick_plan.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_PMBUS_TICK_PLAN_TICKS_PER_US == 170u, "CPU timer quantum changed");
#endif

static uint64_t fi_pmbus_tick_magnitude_i64(int64_t value)
{
    return (uint64_t)(value < 0 ? -value : value);
}

enum fi_pmbus_tick_plan_result
fi_pmbus_tick_quantize(const struct fi_pmbus_tick_quantize_request *request,
                       struct fi_pmbus_tick_offset *offset)
{
    uint64_t magnitude_ps;
    uint64_t magnitude_ticks;
    int64_t signed_ticks;
    int64_t error_numerator_ps;

    if ((request == NULL) || (offset == NULL))
    {
        return FI_PMBUS_TICK_PLAN_NULL;
    }
    magnitude_ps = fi_pmbus_tick_magnitude_i64((int64_t)request->requested_ps);
    if ((magnitude_ps > FI_PMBUS_TICK_PLAN_MAX_FINE_PS) ||
        (request->maximum_error_ps > FI_PMBUS_TICK_PLAN_MAX_ERROR_PS))
    {
        return FI_PMBUS_TICK_PLAN_RANGE;
    }
    if (request->requested_ps < 0)
    {
        /* ceil(-x) = -floor(x), independent of signed-division rounding. */
        magnitude_ticks =
            (magnitude_ps * FI_PMBUS_TICK_PLAN_TICKS_PER_US) / FI_PMBUS_TICK_PLAN_PS_PER_US;
        signed_ticks = -(int64_t)magnitude_ticks;
    }
    else
    {
        magnitude_ticks =
            (magnitude_ps * FI_PMBUS_TICK_PLAN_TICKS_PER_US + (FI_PMBUS_TICK_PLAN_PS_PER_US - 1u)) /
            FI_PMBUS_TICK_PLAN_PS_PER_US;
        signed_ticks = (int64_t)magnitude_ticks;
    }
    error_numerator_ps = signed_ticks * FI_PMBUS_TICK_PLAN_PS_PER_US -
                         ((int64_t)request->requested_ps) * FI_PMBUS_TICK_PLAN_TICKS_PER_US;
    if (fi_pmbus_tick_magnitude_i64(error_numerator_ps) >
        ((uint64_t)request->maximum_error_ps) * FI_PMBUS_TICK_PLAN_TICKS_PER_US)
    {
        return FI_PMBUS_TICK_PLAN_QUANTIZATION;
    }
    offset->requested_ps = request->requested_ps;
    offset->ticks = (int32_t)signed_ticks;
    offset->error_numerator_ps = error_numerator_ps;
    offset->maximum_error_ps = request->maximum_error_ps;
    return FI_PMBUS_TICK_PLAN_OK;
}

enum fi_pmbus_tick_plan_result
fi_pmbus_tick_compile(const struct fi_pmbus_us_plan *microsecond_plan,
                      const struct fi_pmbus_tick_offset *fine,
                      struct fi_pmbus_tick_timeline *timeline)
{
    uint32_t index;
    int64_t previous;
    struct fi_pmbus_tick_offset canonical;
    struct fi_pmbus_tick_quantize_request request;

    if ((microsecond_plan == NULL) || (fine == NULL) || (timeline == NULL))
    {
        return FI_PMBUS_TICK_PLAN_NULL;
    }
    if ((microsecond_plan->count == 0u) || (microsecond_plan->count > FI_PMBUS_US_MAX_EVENTS) ||
        (microsecond_plan->trigger_due_us > FI_PMBUS_US_MAX_LEASE_US) ||
        (fi_pmbus_tick_magnitude_i64((int64_t)fine->requested_ps) > FI_PMBUS_TICK_PLAN_MAX_FINE_PS))
    {
        return FI_PMBUS_TICK_PLAN_RANGE;
    }
    request.requested_ps = fine->requested_ps;
    request.maximum_error_ps = fine->maximum_error_ps;
    if ((fi_pmbus_tick_quantize(&request, &canonical) != FI_PMBUS_TICK_PLAN_OK) ||
        (canonical.ticks != fine->ticks) ||
        (canonical.error_numerator_ps != fine->error_numerator_ps) ||
        (canonical.maximum_error_ps != fine->maximum_error_ps))
    {
        return FI_PMBUS_TICK_PLAN_QUANTIZATION;
    }
    timeline->count = 0u;
    previous = -1;
    for (index = 0u; index < microsecond_plan->count; ++index)
    {
        int64_t at_ticks;

        if (microsecond_plan->events[index].due_us > FI_PMBUS_US_MAX_LEASE_US)
        {
            return FI_PMBUS_TICK_PLAN_RANGE;
        }
        at_ticks =
            ((int64_t)microsecond_plan->events[index].due_us) * FI_PMBUS_TICK_PLAN_TICKS_PER_US +
            (int64_t)fine->ticks;
        if ((index != 0u) && (at_ticks <= previous))
        {
            return FI_PMBUS_TICK_PLAN_SEQUENCE;
        }
        timeline->event_due_ticks[index] = at_ticks;
        previous = at_ticks;
    }
    timeline->trigger_due_ticks =
        ((int64_t)microsecond_plan->trigger_due_us) * FI_PMBUS_TICK_PLAN_TICKS_PER_US +
        (int64_t)fine->ticks;
    timeline->fine = *fine;
    timeline->count = microsecond_plan->count;
    return FI_PMBUS_TICK_PLAN_OK;
}
