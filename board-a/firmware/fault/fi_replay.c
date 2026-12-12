#include "fi_replay.h"

#include <stddef.h>
#include <stdint.h>

enum fi_replay_status fi_replay_build(const struct fi_pwm_capture *capture,
                                      const struct fi_replay_limits *limits,
                                      const struct fi_plan *template_plan,
                                      const struct fi_capability *template_capability,
                                      struct fi_plan *plan, struct fi_capability *capability,
                                      uint32_t *hrtim_period)
{
    uint64_t mean_period;
    uint64_t baseline;
    uint32_t period;
    uint32_t start;
    uint32_t end;

    if ((capture == NULL) || (limits == NULL) || (template_plan == NULL) ||
        (template_capability == NULL) || (plan == NULL) || (capability == NULL) ||
        (hrtim_period == NULL))
    {
        return FI_REPLAY_NULL;
    }
    if ((capture->periods < 8u) || (capture->periods > 4096u) || (capture->missing_edges != 0u) ||
        (capture->extra_edges != 0u) || (capture->overrun != 0u) ||
        (capture->period_sum_ticks == 0u) ||
        (capture->high_sum_ticks >= capture->period_sum_ticks) ||
        (capture->period_min_ticks > capture->period_max_ticks) ||
        (capture->high_min_ticks > capture->high_max_ticks) || (capture->high_min_ticks == 0u) ||
        (capture->high_max_ticks >= capture->period_min_ticks) ||
        (capture->period_sum_ticks < ((uint64_t)capture->periods * capture->period_min_ticks)) ||
        (capture->period_sum_ticks > ((uint64_t)capture->periods * capture->period_max_ticks)) ||
        (capture->high_sum_ticks < ((uint64_t)capture->periods * capture->high_min_ticks)) ||
        (capture->high_sum_ticks > ((uint64_t)capture->periods * capture->high_max_ticks)))
    {
        return FI_REPLAY_CAPTURE;
    }
    if ((limits->minimum_period_ticks < 8u) ||
        (limits->minimum_period_ticks > limits->maximum_period_ticks) ||
        (limits->maximum_period_ticks > 2047u) || (limits->minimum_compare < 96u) ||
        (limits->margin_compare < limits->minimum_compare) ||
        (template_plan->mode != (uint32_t)FI_MODE_PWM_REPLAY) ||
        (template_capability->mode != (uint32_t)FI_MODE_PWM_REPLAY) ||
        (template_plan->baseline != 0))
    {
        return FI_REPLAY_RANGE;
    }
    if (((capture->period_max_ticks - capture->period_min_ticks) >
         limits->maximum_period_spread_ticks) ||
        ((capture->high_max_ticks - capture->high_min_ticks) > limits->maximum_high_spread_ticks))
    {
        return FI_REPLAY_UNSTABLE;
    }
    mean_period = (capture->period_sum_ticks + (capture->periods / 2u)) / capture->periods;
    if ((mean_period < limits->minimum_period_ticks) ||
        (mean_period > limits->maximum_period_ticks))
    {
        return FI_REPLAY_RANGE;
    }
    period = (uint32_t)mean_period * 32u;
    if (period <= (2u * limits->margin_compare))
    {
        return FI_REPLAY_RANGE;
    }
    baseline = ((capture->high_sum_ticks * period) + (capture->period_sum_ticks / 2u)) /
               capture->period_sum_ticks;
    if ((baseline < limits->minimum_compare) ||
        (baseline > (uint64_t)(period - limits->margin_compare)))
    {
        return FI_REPLAY_RANGE;
    }
    *plan = *template_plan;
    *capability = *template_capability;
    plan->baseline = (int32_t)baseline;
    capability->value_min = (int32_t)limits->minimum_compare;
    capability->value_max = (int32_t)(period - limits->margin_compare);
    if (fi_plan_validate(plan, capability, &start, &end) != FI_OK)
    {
        return FI_REPLAY_PLAN;
    }
    *hrtim_period = period;
    return FI_REPLAY_OK;
}
