#ifndef BOARD_A_FAULT_FI_PWM_INPUT_H
#define BOARD_A_FAULT_FI_PWM_INPUT_H

#include "fi_replay.h"

#include <stdint.h>

enum fi_pwm_input_status
{
    FI_PWM_INPUT_WAIT = 0,
    FI_PWM_INPUT_PERIOD = 1,
    FI_PWM_INPUT_INVALID = -1,
    FI_PWM_INPUT_LOSS = -2
};

struct fi_pwm_edge
{
    uint32_t tick;
    uint32_t level;
};

struct fi_pwm_period
{
    uint32_t rise_tick;
    uint32_t period_ticks;
    uint32_t high_ticks;
};

struct fi_pwm_input
{
    struct fi_pwm_capture capture;
    uint32_t max_period_ticks;
    uint32_t phase;
    uint32_t last_edge_tick;
    uint32_t rise_tick;
    uint32_t high_ticks;
    uint32_t fault;
};

/* Feed TIM2 rising/falling capture events in chronological order. A completed
   period is available only after the next rising edge, hence causal replay
   needs at least one carrier-period delay. */
enum fi_pwm_input_status fi_pwm_input_init(struct fi_pwm_input *input, uint32_t max_period_ticks);
enum fi_pwm_input_status fi_pwm_input_feed(struct fi_pwm_input *input,
                                           const struct fi_pwm_edge *edge,
                                           struct fi_pwm_period *period);
void fi_pwm_input_lost(struct fi_pwm_input *input);

#endif
