#ifndef CONNECTED_B_V61_MODE_H
#define CONNECTED_B_V61_MODE_H

#include <stdint.h>

/* A passive capture may not share PA4 with DAC S or PA5 with DAC G. */
struct b_source_state
{
    uint8_t gpu_high_impedance;
    uint8_t gpu_pin_analog;
    uint8_t dac_s_off;
    uint8_t dac_g_off;
    uint8_t dac_pins_analog;
    uint8_t dac_modulation_off;
    uint8_t edge_capture_off;
    uint8_t adc_log_off;
    uint8_t latency_timer_off;
};

int b_source_is_passive(const struct b_source_state *state);
int b_source_is_driving(const struct b_source_state *state);
int b_acquisition_blocks_source(int running, int terminal_pending);
int b_command_requires_source_lease(const char *const *args, int count);

#endif
