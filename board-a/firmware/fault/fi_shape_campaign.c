#include "fi_shape_campaign.h"

#include "fi_stm32_us_executor.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_SHAPE_MAX_EVENTS >= FI_MAX_POINTS + 1u, "shape event capacity changed");
#endif

enum fi_result
fi_shape_campaign_candidate_check(struct fi_us_schedule *scratch, const struct fi_plan *plan,
                                  const struct fi_capability *capability, uint32_t max_lateness_ns,
                                  fi_shape_campaign_compare_fn convert, void *context,
                                  struct fi_shape_campaign_compares *out)
{
    enum fi_result result;

    if (scratch == NULL || plan == NULL || capability == NULL || convert == NULL || out == NULL)
        return FI_ERR_POINTER;
    if (plan->mode != (uint32_t)FI_MODE_PWM_DUTY || plan->trigger != (uint32_t)FI_TRIGGER_RULE ||
        plan->point_count == 0u || plan->point_count > FI_MAX_POINTS || plan->points[0].at_ns != 0u)
        return FI_ERR_MODE;
    if (plan->count == 0u || plan->count > FI_SHAPE_MAX_BURSTS ||
        (plan->point_count + 1u) > FI_SHAPE_MAX_EVENTS / plan->count)
        return FI_ERR_SHAPE;
    if (plan->lease_ns < 100000000u || plan->lease_ns > 1000000000u ||
        plan->lease_ns % 1000000u != 0u)
        return FI_ERR_LEASE;
    if (max_lateness_ns > FI_STM32_US_MAX_LATENESS_NS)
        return FI_ERR_RANGE;
    result = fi_us_schedule_prepare(scratch, plan, capability, max_lateness_ns);
    if (result != FI_OK)
        return result;
    if (scratch->pending.at_ns < FI_STM32_US_MIN_FIRST_NS ||
        scratch->cursor.end_ns > FI_STM32_US_MAX_SHOT_NS)
        return FI_ERR_RANGE;
    return fi_shape_campaign_compare_table(plan, convert, context, out);
}

enum fi_result fi_shape_campaign_compare_table(const struct fi_plan *plan,
                                               fi_shape_campaign_compare_fn convert, void *context,
                                               struct fi_shape_campaign_compares *out)
{
    struct fi_shape_campaign_compares candidate = {0};
    int64_t duty;
    uint32_t index;

    if (plan == NULL || convert == NULL || out == NULL)
        return FI_ERR_POINTER;
    if (plan->mode != (uint32_t)FI_MODE_PWM_DUTY || plan->trigger != (uint32_t)FI_TRIGGER_RULE ||
        plan->point_count == 0u || plan->point_count > FI_MAX_POINTS || plan->points[0].at_ns != 0u)
        return FI_ERR_MODE;
    if (plan->count == 0u || plan->count > FI_SHAPE_MAX_BURSTS ||
        (plan->point_count + 1u) > FI_SHAPE_MAX_EVENTS / plan->count)
        return FI_ERR_SHAPE;
    if (plan->baseline < 1 || plan->baseline > 4094 ||
        !convert(context, (uint32_t)plan->baseline, &candidate.baseline))
        return FI_ERR_RANGE;
    for (index = 0u; index < plan->point_count; ++index)
    {
        duty = (int64_t)plan->baseline + (int64_t)plan->points[index].delta;
        if (duty < 1 || duty > 4094 || !convert(context, (uint32_t)duty, &candidate.points[index]))
            return FI_ERR_RANGE;
    }
    candidate.point_count = plan->point_count;
    candidate.event_count = (plan->point_count + 1u) * plan->count;
    *out = candidate;
    return FI_OK;
}

int fi_shape_campaign_axis_supported(const struct fi_shape_spec *spec,
                                     const struct fi_sweep_axis *axis)
{
    if (spec == NULL || axis == NULL)
        return 0;
    if (axis->field == (uint32_t)FI_SWEEP_BASELINE || axis->field == (uint32_t)FI_SWEEP_DELAY_NS ||
        axis->field == (uint32_t)FI_SWEEP_OFFSET_NS ||
        axis->field == (uint32_t)FI_SWEEP_INTERVAL_NS || axis->field == (uint32_t)FI_SWEEP_COUNT ||
        axis->field == (uint32_t)FI_SWEEP_LEASE_NS)
        return axis->point_index == 0u;
    return axis->field == (uint32_t)FI_SWEEP_POINT_DELTA && axis->point_index == 0u &&
           spec->kind == (uint32_t)FI_SHAPE_RECTANGLE && spec->pulse_count == 1u;
}

enum fi_result fi_shape_campaign_matches_spec(const struct fi_shape_spec *base_spec,
                                              const struct fi_capability *capability,
                                              const struct fi_plan *candidate)
{
    struct fi_shape_spec adjusted;
    struct fi_plan expected;
    enum fi_result result;
    uint32_t events;
    uint32_t index;

    if (base_spec == NULL || capability == NULL || candidate == NULL)
        return FI_ERR_POINTER;
    if (candidate->delay_ns % FI_US_SCHEDULE_QUANTUM_NS != 0u ||
        candidate->offset_ns % (int32_t)FI_US_SCHEDULE_QUANTUM_NS != 0 ||
        candidate->interval_ns % FI_US_SCHEDULE_QUANTUM_NS != 0u ||
        candidate->lease_ns % 1000000u != 0u)
        return FI_ERR_QUANTIZATION;
    adjusted = *base_spec;
    adjusted.baseline_code = candidate->baseline;
    adjusted.delay_us = candidate->delay_ns / FI_US_SCHEDULE_QUANTUM_NS;
    adjusted.offset_us = candidate->offset_ns / (int32_t)FI_US_SCHEDULE_QUANTUM_NS;
    adjusted.interval_us = candidate->interval_ns / FI_US_SCHEDULE_QUANTUM_NS;
    adjusted.burst_count = candidate->count;
    adjusted.lease_ms = candidate->lease_ns / 1000000u;
    if (adjusted.kind == (uint32_t)FI_SHAPE_RECTANGLE && adjusted.pulse_count == 1u &&
        candidate->point_count == 1u)
        adjusted.delta_code = candidate->points[0].delta;
    result = fi_shape_compile(&adjusted, capability, &expected, &events);
    if (result != FI_OK)
        return result;
    if (candidate->version != expected.version || candidate->mode != expected.mode ||
        candidate->trigger != expected.trigger || candidate->baseline != expected.baseline ||
        candidate->offset_ns != expected.offset_ns || candidate->delay_ns != expected.delay_ns ||
        candidate->period_ns != expected.period_ns ||
        candidate->interval_ns != expected.interval_ns || candidate->count != expected.count ||
        candidate->lease_ns != expected.lease_ns || candidate->point_count != expected.point_count)
        return FI_ERR_SHAPE;
    for (index = 0u; index < expected.point_count; ++index)
    {
        if (candidate->points[index].at_ns != expected.points[index].at_ns ||
            candidate->points[index].delta != expected.points[index].delta)
            return FI_ERR_SHAPE;
    }
    return FI_OK;
}

int fi_shape_campaign_ram_admit(uint32_t capacity, uint32_t used, uint32_t config_records,
                                uint32_t attempts)
{
    if (capacity < 5u || capacity > 128u || used != 0u || config_records == 0u || attempts == 0u ||
        config_records > capacity - 2u)
        return 0;
    return attempts <= (capacity - config_records - 2u) / 2u;
}
