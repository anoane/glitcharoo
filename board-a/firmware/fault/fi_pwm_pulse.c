#include "fi_pwm_pulse.h"

#include <stddef.h>

int fi_pwm_pulse_prepare(struct fi_pwm_pulse *pulse, const struct fi_plan *plan,
                         const struct fi_capability *capability)
{
    const struct fi_pwm_pulse empty = {0};

    if ((pulse == NULL) || (plan == NULL) || (capability == NULL))
    {
        return 0;
    }
    *pulse = empty;
    if ((plan->mode != (uint32_t)FI_MODE_PWM_DUTY) ||
        (plan->trigger != (uint32_t)FI_TRIGGER_TIMER) || (capability->quantum_ns != 1000000u) ||
        (plan->lease_ns % 1000000u != 0u) ||
        (fi_cursor_init(&pulse->cursor, plan, capability) != FI_OK) ||
        (pulse->cursor.end_ns + 1000000u > plan->lease_ns) ||
        (fi_cursor_next(&pulse->cursor, &pulse->next) != 1))
    {
        return 0;
    }
    pulse->prepared = 1;
    return 1;
}

int fi_pwm_pulse_begin(struct fi_pwm_pulse *pulse, uint32_t now_ms)
{
    if ((pulse == NULL) || (pulse->prepared == 0) || (pulse->active != 0))
    {
        return 0;
    }
    /* A timer boundary is the time origin; UART command latency is excluded. */
    pulse->start_ms = now_ms + 1u;
    pulse->active = 1;
    return 1;
}

enum fi_pwm_pulse_step fi_pwm_pulse_tick(struct fi_pwm_pulse *pulse, uint32_t now_ms,
                                         int32_t *duty_code)
{
    uint32_t elapsed;
    uint32_t event_ms;
    int result;

    if ((pulse == NULL) || (duty_code == NULL) || (pulse->active == 0))
    {
        return FI_PWM_PULSE_FAULT;
    }
    if ((int32_t)(now_ms - pulse->start_ms) < 0)
    {
        return FI_PWM_PULSE_WAIT;
    }
    elapsed = now_ms - pulse->start_ms;
    event_ms = pulse->next.at_ns / 1000000u;
    if (elapsed < event_ms)
    {
        return FI_PWM_PULSE_WAIT;
    }
    if ((elapsed - event_ms > 1u) || (elapsed >= pulse->cursor.plan.lease_ns / 1000000u))
    {
        pulse->error = 1u;
        pulse->active = 0;
        return FI_PWM_PULSE_FAULT;
    }
    *duty_code = pulse->next.value;
    pulse->events++;
    result = fi_cursor_next(&pulse->cursor, &pulse->next);
    if (result < 0)
    {
        pulse->error = 2u;
        pulse->active = 0;
        return FI_PWM_PULSE_FAULT;
    }
    if (result == 0)
    {
        pulse->active = 0;
        return FI_PWM_PULSE_DONE;
    }
    return FI_PWM_PULSE_APPLY;
}

void fi_pwm_pulse_cancel(struct fi_pwm_pulse *pulse)
{
    if (pulse != NULL)
    {
        pulse->active = 0;
    }
}
