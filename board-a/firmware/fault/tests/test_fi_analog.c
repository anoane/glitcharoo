#include "fi_analog.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_analog_profile profile(void)
{
    struct fi_analog_profile result;

    (void)memset(&result, 0, sizeof(result));
    result.vdda_mv = 3300u;
    result.divider_num = 2u;
    result.divider_den = 1u;
    result.source_max_mv = 3300u;
    result.output_max_mv = 3300u;
    result.baseline_mv = 1000u;
    result.gain_q16 = FI_ANALOG_Q16_ONE;
    return result;
}

static void identity_and_offset(void)
{
    struct fi_analog_profile config;
    struct fi_analog_state state;
    struct fi_analog_output output;

    config = profile();
    assert(fi_analog_init(&state, &config) == FI_ANALOG_OK);
    assert(fi_analog_push(&state, 2047u, &output) == FI_ANALOG_OK);
    assert(output.source_mv >= 3299u);
    assert(output.source_mv <= 3300u);
    assert(output.commanded_mv == output.source_mv);
    assert(output.valid == 1u);
    assert(output.dac_code >= 4094u);
    assert(fi_analog_push(&state, 4095u, &output) == FI_ANALOG_INPUT);
    config.offset_mv = -100;
    config.source_max_mv = 6000u;
    config.output_max_mv = 3200u;
    assert(fi_analog_init(&state, &config) == FI_ANALOG_OK);
    assert(fi_analog_push(&state, 1024u, &output) == FI_ANALOG_OK);
    assert(output.commanded_mv + 100u == output.source_mv);
}

static void delay_and_slew(void)
{
    struct fi_analog_profile config;
    struct fi_analog_state state;
    struct fi_analog_output output;

    config = profile();
    config.delay_samples = 2u;
    config.slew_mv_per_sample = 100u;
    assert(fi_analog_init(&state, &config) == FI_ANALOG_OK);
    assert(fi_analog_push(&state, 500u, &output) == FI_ANALOG_OK);
    assert(output.valid == 0u);
    assert(output.commanded_mv == 1000u);
    assert(fi_analog_push(&state, 1000u, &output) == FI_ANALOG_OK);
    assert(output.valid == 0u);
    assert(fi_analog_push(&state, 1500u, &output) == FI_ANALOG_OK);
    assert(output.valid == 1u);
    assert(output.commanded_mv == 900u);
    assert(output.slew_limited == 1u);
    fi_analog_reset(&state);
    assert(state.last_output_mv == 1000u);
    assert(state.filled == 0u);
}

static void reject_invalid(void)
{
    struct fi_analog_profile config;
    struct fi_analog_state state;
    struct fi_analog_output output;

    config = profile();
    config.output_max_mv = 3500u;
    assert(fi_analog_init(&state, &config) == FI_ANALOG_PROFILE);
    assert(fi_analog_push(&state, 0u, &output) == FI_ANALOG_PROFILE);
    config = profile();
    config.offset_mv = 1000;
    assert(fi_analog_init(&state, &config) == FI_ANALOG_OK);
    assert(fi_analog_push(&state, 2047u, &output) == FI_ANALOG_OUTPUT);
    assert(fi_analog_push(NULL, 0u, &output) == FI_ANALOG_NULL);
}

int main(void)
{
    identity_and_offset();
    delay_and_slew();
    reject_invalid();
    (void)puts("fi_analog C89 tests passed");
    return 0;
}
