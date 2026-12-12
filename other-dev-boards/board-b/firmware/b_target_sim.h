#ifndef BOARD_B_TARGET_SIM_H
#define BOARD_B_TARGET_SIM_H

#include <stdint.h>

#define B_TARGET_SIM_MAX_ATTEMPTS 64u

enum b_target_sim_result
{
    B_TARGET_SIM_WAIT = 0,
    B_TARGET_SIM_ATTEMPT = 1,
    B_TARGET_SIM_SUCCESS = 2,
    B_TARGET_SIM_INVALID = -1
};

struct b_target_sim_config
{
    uint32_t period_min_ticks;
    uint32_t period_max_ticks;
    uint32_t high_min_ticks;
    uint32_t high_max_ticks;
    uint32_t match_periods;
    uint32_t release_periods;
    uint32_t success_attempt;
    uint32_t baseline_mv;
    uint32_t response_mv;
};

/* A complete matched window, captured from Board B's TIM2 input periods.
   Sums fit in uint32_t: 1024 * 4095 < UINT32_MAX. */
struct b_target_sim_attempt
{
    uint32_t count;
    uint32_t period_min_ticks;
    uint32_t period_max_ticks;
    uint32_t period_sum_ticks;
    uint32_t high_min_ticks;
    uint32_t high_max_ticks;
    uint32_t high_sum_ticks;
};

struct b_target_sim
{
    struct b_target_sim_config config;
    uint32_t matches;
    uint32_t releases;
    uint32_t attempts;
    uint32_t periods;
    uint32_t in_window;
    uint32_t success;
    struct b_target_sim_attempt matching;
    struct b_target_sim_attempt captured[B_TARGET_SIM_MAX_ATTEMPTS];
};

int b_target_sim_config_valid(const struct b_target_sim_config *config);
int b_target_sim_init(struct b_target_sim *state, const struct b_target_sim_config *config);
enum b_target_sim_result b_target_sim_feed(struct b_target_sim *state, uint32_t period_ticks,
                                           uint32_t high_ticks);
const struct b_target_sim_attempt *b_target_sim_get_attempt(const struct b_target_sim *state,
                                                            uint32_t index);

#endif
