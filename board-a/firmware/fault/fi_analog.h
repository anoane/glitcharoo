#ifndef BOARD_A_FAULT_FI_ANALOG_H
#define BOARD_A_FAULT_FI_ANALOG_H

#include <stdint.h>

#define FI_ANALOG_MAX_DELAY_SAMPLES 64u
#define FI_ANALOG_Q16_ONE 65536u

enum fi_analog_status
{
    FI_ANALOG_OK = 0,
    FI_ANALOG_NULL = 1,
    FI_ANALOG_PROFILE = 2,
    FI_ANALOG_INPUT = 3,
    FI_ANALOG_OUTPUT = 4
};

struct fi_analog_profile
{
    uint32_t vdda_mv;
    uint32_t divider_num;
    uint32_t divider_den;
    uint32_t source_min_mv;
    uint32_t source_max_mv;
    uint32_t output_min_mv;
    uint32_t output_max_mv;
    uint32_t baseline_mv;
    uint32_t gain_q16;
    int32_t offset_mv;
    uint32_t slew_mv_per_sample;
    uint32_t delay_samples;
};

struct fi_analog_output
{
    uint32_t source_mv;
    uint32_t commanded_mv;
    uint32_t dac_code;
    uint32_t valid;
    uint32_t slew_limited;
};

struct fi_analog_state
{
    struct fi_analog_profile profile;
    uint32_t delayed_mv[FI_ANALOG_MAX_DELAY_SAMPLES];
    uint32_t filled;
    uint32_t read_index;
    uint32_t last_output_mv;
    uint32_t ready;
};

/* Codes describe the commanded PA4 voltage. The analog driver must still
   enforce output limits and measure the actual voltage under load. */
enum fi_analog_status fi_analog_init(struct fi_analog_state *state,
                                     const struct fi_analog_profile *profile);
enum fi_analog_status fi_analog_push(struct fi_analog_state *state, uint32_t adc_code,
                                     struct fi_analog_output *output);
void fi_analog_reset(struct fi_analog_state *state);

#endif
