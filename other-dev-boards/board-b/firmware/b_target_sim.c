#include "b_target_sim.h"

#include <stddef.h>
#include <stdint.h>

struct b_target_sim_measurement
{
    uint32_t period_ticks;
    uint32_t high_ticks;
};

static void b_target_sim_record_feed(struct b_target_sim_attempt *record,
                                     const struct b_target_sim_measurement *measurement)
{
    if (record->count == 0u)
    {
        record->period_min_ticks = measurement->period_ticks;
        record->period_max_ticks = measurement->period_ticks;
        record->high_min_ticks = measurement->high_ticks;
        record->high_max_ticks = measurement->high_ticks;
        record->period_sum_ticks = 0u;
        record->high_sum_ticks = 0u;
    }
    if (measurement->period_ticks < record->period_min_ticks)
    {
        record->period_min_ticks = measurement->period_ticks;
    }
    if (measurement->period_ticks > record->period_max_ticks)
    {
        record->period_max_ticks = measurement->period_ticks;
    }
    if (measurement->high_ticks < record->high_min_ticks)
    {
        record->high_min_ticks = measurement->high_ticks;
    }
    if (measurement->high_ticks > record->high_max_ticks)
    {
        record->high_max_ticks = measurement->high_ticks;
    }
    record->period_sum_ticks += measurement->period_ticks;
    record->high_sum_ticks += measurement->high_ticks;
    record->count++;
}

int b_target_sim_config_valid(const struct b_target_sim_config *config)
{
    int valid = 0;

    if (config != NULL)
    {
        valid = 1;
        if (config->period_min_ticks < 8u)
        {
            valid = 0;
        }
        if (config->period_min_ticks > config->period_max_ticks)
        {
            valid = 0;
        }
        if (config->period_max_ticks > 4095u)
        {
            valid = 0;
        }
        if (config->high_min_ticks == 0u)
        {
            valid = 0;
        }
        if (config->high_min_ticks > config->high_max_ticks)
        {
            valid = 0;
        }
        if (config->high_max_ticks > 2046u)
        {
            valid = 0;
        }
        if (config->high_max_ticks >= config->period_min_ticks)
        {
            valid = 0;
        }
        if (config->match_periods == 0u)
        {
            valid = 0;
        }
        if (config->match_periods > 1024u)
        {
            valid = 0;
        }
        if (config->release_periods == 0u)
        {
            valid = 0;
        }
        if (config->release_periods > 1024u)
        {
            valid = 0;
        }
        if (config->success_attempt == 0u)
        {
            valid = 0;
        }
        if (config->success_attempt > 64u)
        {
            valid = 0;
        }
        if (config->baseline_mv > 3300u)
        {
            valid = 0;
        }
        if (config->response_mv > 3300u)
        {
            valid = 0;
        }
    }
    return valid;
}

int b_target_sim_init(struct b_target_sim *state, const struct b_target_sim_config *config)
{
    int initialized = 0;

    if (state != NULL)
    {
        if (b_target_sim_config_valid(config) == 1)
        {
            state->config = *config;
            state->matches = 0u;
            state->releases = 0u;
            state->attempts = 0u;
            state->periods = 0u;
            state->in_window = 0u;
            state->success = 0u;
            state->matching.count = 0u;
            initialized = 1;
        }
    }
    return initialized;
}

enum b_target_sim_result b_target_sim_feed(struct b_target_sim *state, uint32_t period_ticks,
                                           uint32_t high_ticks)
{
    enum b_target_sim_result result = B_TARGET_SIM_INVALID;

    if (state != NULL)
    {
        if (period_ticks != 0u)
        {
            if (high_ticks != 0u)
            {
                if (high_ticks < period_ticks)
                {
                    result = B_TARGET_SIM_WAIT;
                    state->periods++;
                    if (state->success == 0u)
                    {
                        int selected = 0;

                        if (period_ticks >= state->config.period_min_ticks)
                        {
                            if (period_ticks <= state->config.period_max_ticks)
                            {
                                if (high_ticks >= state->config.high_min_ticks)
                                {
                                    if (high_ticks <= state->config.high_max_ticks)
                                    {
                                        selected = 1;
                                    }
                                }
                            }
                        }
                        if (state->in_window == 0u)
                        {
                            state->releases = 0u;
                            if (selected == 1)
                            {
                                struct b_target_sim_measurement measurement;

                                measurement.period_ticks = period_ticks;
                                measurement.high_ticks = high_ticks;
                                b_target_sim_record_feed(&state->matching, &measurement);
                                state->matches++;
                                if (state->matches >= state->config.match_periods)
                                {
                                    state->captured[state->attempts] = state->matching;
                                    state->in_window = 1u;
                                    state->matches = 0u;
                                    state->matching.count = 0u;
                                    state->attempts++;
                                    result = B_TARGET_SIM_ATTEMPT;
                                    if (state->attempts == state->config.success_attempt)
                                    {
                                        state->success = 1u;
                                        result = B_TARGET_SIM_SUCCESS;
                                    }
                                }
                            }
                            else
                            {
                                state->matches = 0u;
                                state->matching.count = 0u;
                            }
                        }
                        else if (selected == 0)
                        {
                            state->releases++;
                            if (state->releases >= state->config.release_periods)
                            {
                                state->in_window = 0u;
                                state->releases = 0u;
                            }
                        }
                        else
                        {
                            state->releases = 0u;
                        }
                    }
                }
            }
        }
    }
    return result;
}

const struct b_target_sim_attempt *b_target_sim_get_attempt(const struct b_target_sim *state,
                                                            uint32_t index)
{
    const struct b_target_sim_attempt *record = NULL;

    if (state != NULL)
    {
        if (index < state->attempts && index < B_TARGET_SIM_MAX_ATTEMPTS)
        {
            record = &state->captured[index];
        }
    }
    return record;
}
