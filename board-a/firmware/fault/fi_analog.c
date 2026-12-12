#include "fi_analog.h"

#include <stddef.h>
#include <stdint.h>

static uint32_t fi_div_round(uint64_t numerator, uint32_t denominator)
{
    return (uint32_t)((numerator + ((uint64_t)denominator / 2u)) / denominator);
}

void fi_analog_reset(struct fi_analog_state *state)
{
    if (state != NULL)
    {
        state->filled = 0u;
        state->read_index = 0u;
        state->last_output_mv = state->profile.baseline_mv;
    }
}

enum fi_analog_status fi_analog_init(struct fi_analog_state *state,
                                     const struct fi_analog_profile *profile)
{
    uint64_t full_scale;

    if ((state == NULL) || (profile == NULL))
    {
        return FI_ANALOG_NULL;
    }
    state->ready = 0u;
    if ((profile->vdda_mv < 1800u) || (profile->vdda_mv > 3600u) || (profile->divider_num == 0u) ||
        (profile->divider_num > 8u) || (profile->divider_den == 0u) ||
        (profile->divider_den > 8u) || (profile->source_min_mv > profile->source_max_mv) ||
        (profile->output_min_mv > profile->output_max_mv) ||
        (profile->output_max_mv > profile->vdda_mv) ||
        (profile->baseline_mv < profile->output_min_mv) ||
        (profile->baseline_mv > profile->output_max_mv) ||
        (profile->gain_q16 > (2u * FI_ANALOG_Q16_ONE)) || (profile->offset_mv < -28800) ||
        (profile->offset_mv > 28800) || (profile->slew_mv_per_sample > profile->vdda_mv) ||
        (profile->delay_samples > FI_ANALOG_MAX_DELAY_SAMPLES))
    {
        return FI_ANALOG_PROFILE;
    }
    full_scale = ((uint64_t)profile->vdda_mv * profile->divider_num) / profile->divider_den;
    if (profile->source_max_mv > full_scale)
    {
        return FI_ANALOG_PROFILE;
    }
    state->profile = *profile;
    fi_analog_reset(state);
    state->ready = 1u;
    return FI_ANALOG_OK;
}

enum fi_analog_status fi_analog_push(struct fi_analog_state *state, uint32_t adc_code,
                                     struct fi_analog_output *output)
{
    const struct fi_analog_profile *profile;
    uint64_t numerator;
    uint32_t denominator;
    uint32_t source_mv;
    int64_t desired_mv;
    uint32_t commanded_mv;
    uint32_t slew;

    if ((state == NULL) || (output == NULL))
    {
        return FI_ANALOG_NULL;
    }
    if (state->ready == 0u)
    {
        return FI_ANALOG_PROFILE;
    }
    if (adc_code > 4095u)
    {
        return FI_ANALOG_INPUT;
    }
    profile = &state->profile;
    numerator = (uint64_t)adc_code * profile->vdda_mv * profile->divider_num;
    denominator = 4095u * profile->divider_den;
    source_mv = fi_div_round(numerator, denominator);
    if ((source_mv < profile->source_min_mv) || (source_mv > profile->source_max_mv))
    {
        return FI_ANALOG_INPUT;
    }
    desired_mv = (int64_t)fi_div_round((uint64_t)source_mv * profile->gain_q16, FI_ANALOG_Q16_ONE) +
                 profile->offset_mv;
    if ((desired_mv < (int64_t)profile->output_min_mv) ||
        (desired_mv > (int64_t)profile->output_max_mv))
    {
        return FI_ANALOG_OUTPUT;
    }
    commanded_mv = (uint32_t)desired_mv;
    output->source_mv = source_mv;
    output->valid = 1u;
    output->slew_limited = 0u;
    if (profile->delay_samples != 0u)
    {
        if (state->filled < profile->delay_samples)
        {
            state->delayed_mv[state->filled] = commanded_mv;
            state->filled += 1u;
            commanded_mv = profile->baseline_mv;
            output->valid = 0u;
        }
        else
        {
            slew = state->delayed_mv[state->read_index];
            state->delayed_mv[state->read_index] = commanded_mv;
            commanded_mv = slew;
            state->read_index += 1u;
            if (state->read_index == profile->delay_samples)
            {
                state->read_index = 0u;
            }
        }
    }
    slew = profile->slew_mv_per_sample;
    if ((output->valid != 0u) && (slew != 0u))
    {
        if ((commanded_mv > state->last_output_mv) && (commanded_mv - state->last_output_mv > slew))
        {
            commanded_mv = state->last_output_mv + slew;
            output->slew_limited = 1u;
        }
        else if ((commanded_mv < state->last_output_mv) &&
                 (state->last_output_mv - commanded_mv > slew))
        {
            commanded_mv = state->last_output_mv - slew;
            output->slew_limited = 1u;
        }
    }
    output->commanded_mv = commanded_mv;
    output->dac_code = fi_div_round((uint64_t)commanded_mv * 4095u, profile->vdda_mv);
    state->last_output_mv = commanded_mv;
    return FI_ANALOG_OK;
}
