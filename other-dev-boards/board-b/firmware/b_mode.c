#include "b_mode.h"

int b_source_is_passive(const struct b_source_state *state)
{
    if (state == 0)
    {
        return 0;
    }
    return state->gpu_high_impedance && state->gpu_pin_analog && state->dac_s_off &&
           state->dac_g_off && state->dac_pins_analog && state->dac_modulation_off &&
           state->edge_capture_off && state->adc_log_off && state->latency_timer_off;
}

int b_source_is_driving(const struct b_source_state *state)
{
    if (state == 0)
    {
        return 1;
    }
    return !state->gpu_high_impedance || !state->gpu_pin_analog || !state->dac_s_off ||
           !state->dac_g_off || !state->dac_pins_analog || !state->dac_modulation_off ||
           !state->latency_timer_off;
}

int b_acquisition_blocks_source(int running, int terminal_pending)
{
    return running || terminal_pending;
}

static int same(const char *left, const char *right)
{
    while (*left != 0 && *left == *right)
    {
        ++left;
        ++right;
    }
    return *left == *right;
}

int b_command_requires_source_lease(const char *const *args, int count)
{
    if (args == 0 || count < 1)
    {
        return 0;
    }
    if (same(args[0], "GPU") && count >= 2)
    {
        if (same(args[1], "BLIP") || same(args[1], "GAP"))
        {
            return 1;
        }
        return same(args[1], "OUT") && count >= 3 && !same(args[2], "Z");
    }
    if (same(args[0], "DAC") && count >= 3 && (same(args[1], "S") || same(args[1], "G")))
    {
        if (same(args[2], "MOD"))
        {
            return count >= 4 && !same(args[3], "OFF");
        }
        return !same(args[2], "OFF");
    }
    return same(args[0], "SWEEP") || same(args[0], "LAT");
}
