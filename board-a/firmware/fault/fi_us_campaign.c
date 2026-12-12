#include "fi_us_campaign.h"

#include <stddef.h>
#include <stdint.h>

int fi_us_campaign_match_fresh(uint32_t match_tick, uint32_t current_tick, uint32_t match_cycle,
                               uint32_t current_cycle, uint32_t cycles_per_us)
{
    if (cycles_per_us == 0u || cycles_per_us > UINT32_MAX / FI_US_CAMPAIGN_MAX_HANDOFF_US ||
        (uint32_t)(current_tick - match_tick) > 1u ||
        (uint32_t)(current_cycle - match_cycle) > FI_US_CAMPAIGN_MAX_HANDOFF_US * cycles_per_us)
    {
        return 0;
    }
    return 1;
}

int fi_us_campaign_response_allowed(int response_enabled, const struct fi_predicate *predicate,
                                    const struct fi_response_spec *spec)
{
    if (response_enabled == 0 || predicate == NULL || spec == NULL ||
        predicate->kind != (uint32_t)FI_OBS_RESPONSE_RULE ||
        predicate->mask != FI_RESPONSE_RESULT_MATCH_BIT ||
        predicate->expected != (int32_t)FI_RESPONSE_RESULT_MATCH_BIT || predicate->minimum != 0 ||
        predicate->maximum != 0 || fi_response_rules_valid_sampled(spec, 1u) == 0 ||
        fi_response_rules_external_sense_guarded(spec) == 0)
    {
        return 0;
    }
    return 1;
}

int fi_us_campaign_plan_from_values(const int32_t values[7], struct fi_plan *plan)
{
    uint32_t index;

    if (values == NULL || plan == NULL || values[0] < 1 || values[0] > 4094 || values[1] < -4093 ||
        values[1] > 4093 || values[2] < 0 || values[2] > 58000 || values[3] < 20 ||
        values[3] > 10000 || values[4] < 0 || values[4] > 10000 || values[5] < 1 ||
        values[5] > 64 || values[6] < 100 || values[6] > 1000)
    {
        return 0;
    }
    plan->version = FI_PLAN_VERSION;
    plan->mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan->trigger = (uint32_t)FI_TRIGGER_RULE;
    plan->baseline = values[0];
    plan->offset_ns = 0;
    plan->delay_ns = (uint32_t)values[2] * 1000u;
    plan->period_ns = (uint32_t)values[3] * 1000u;
    plan->interval_ns = (uint32_t)values[4] * 1000u;
    plan->count = (uint32_t)values[5];
    plan->lease_ns = (uint32_t)values[6] * 1000000u;
    plan->point_count = 1u;
    for (index = 0u; index < FI_MAX_POINTS; ++index)
    {
        plan->points[index].at_ns = 0u;
        plan->points[index].delta = 0;
    }
    plan->points[0].delta = values[1];
    return 1;
}

enum fi_result fi_us_campaign_candidate_check(struct fi_us_schedule *scratch,
                                              const struct fi_plan *plan,
                                              const struct fi_capability *capability)
{
    enum fi_result result;

    if (scratch == NULL || plan == NULL || capability == NULL)
    {
        return FI_ERR_POINTER;
    }
    if (plan->mode != (uint32_t)FI_MODE_PWM_DUTY || plan->trigger != (uint32_t)FI_TRIGGER_RULE ||
        plan->point_count != 1u || plan->points[0].at_ns != 0u)
    {
        return FI_ERR_MODE;
    }
    if (plan->lease_ns < 100000000u || plan->lease_ns > 1000000000u ||
        plan->lease_ns % 1000000u != 0u)
    {
        return FI_ERR_LEASE;
    }
    if (capability->mode != (uint32_t)FI_MODE_PWM_DUTY ||
        capability->quantum_ns != FI_US_SCHEDULE_QUANTUM_NS ||
        capability->min_dwell_ns < FI_STM32_US_MIN_DWELL_NS ||
        capability->allow_negative_offset == 0u)
    {
        return FI_ERR_CAPABILITY;
    }
    result = fi_us_schedule_prepare(scratch, plan, capability, FI_STM32_US_MAX_LATENESS_NS);
    if (result != FI_OK)
    {
        return result;
    }
    if (scratch->pending.at_ns < FI_STM32_US_MIN_FIRST_NS ||
        scratch->cursor.end_ns > FI_STM32_US_MAX_SHOT_NS)
    {
        return FI_ERR_RANGE;
    }
    return FI_OK;
}
