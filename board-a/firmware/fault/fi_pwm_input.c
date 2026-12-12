#include "fi_pwm_input.h"

#include <stddef.h>
#include <stdint.h>

void fi_pwm_input_lost(struct fi_pwm_input *input)
{
    if (input != NULL)
    {
        input->fault = 1u;
        input->capture.overrun += 1u;
    }
}

enum fi_pwm_input_status fi_pwm_input_init(struct fi_pwm_input *input, uint32_t max_period_ticks)
{
    if (input == NULL)
    {
        return FI_PWM_INPUT_INVALID;
    }
    if ((max_period_ticks < 8u) || (max_period_ticks > 2047u))
    {
        return FI_PWM_INPUT_INVALID;
    }
    input->capture.periods = 0u;
    input->capture.period_sum_ticks = 0u;
    input->capture.high_sum_ticks = 0u;
    input->capture.period_min_ticks = 0u;
    input->capture.period_max_ticks = 0u;
    input->capture.high_min_ticks = 0u;
    input->capture.high_max_ticks = 0u;
    input->capture.missing_edges = 0u;
    input->capture.extra_edges = 0u;
    input->capture.overrun = 0u;
    input->max_period_ticks = max_period_ticks;
    input->phase = 0u;
    input->last_edge_tick = 0u;
    input->rise_tick = 0u;
    input->high_ticks = 0u;
    input->fault = 0u;
    return FI_PWM_INPUT_WAIT;
}

enum fi_pwm_input_status fi_pwm_input_feed(struct fi_pwm_input *input,
                                           const struct fi_pwm_edge *edge,
                                           struct fi_pwm_period *period)
{
    uint32_t elapsed;

    if ((input == NULL) || (edge == NULL) || (period == NULL) || (edge->level > 1u) ||
        (input->max_period_ticks == 0u))
    {
        return FI_PWM_INPUT_INVALID;
    }
    if (input->fault != 0u)
    {
        return FI_PWM_INPUT_LOSS;
    }
    if (input->phase == 0u)
    {
        if (edge->level != 0u)
        {
            input->rise_tick = edge->tick;
            input->last_edge_tick = edge->tick;
            input->phase = 1u;
        }
        return FI_PWM_INPUT_WAIT;
    }
    elapsed = edge->tick - input->last_edge_tick;
    if ((elapsed == 0u) || (elapsed > input->max_period_ticks))
    {
        fi_pwm_input_lost(input);
        return FI_PWM_INPUT_LOSS;
    }
    input->last_edge_tick = edge->tick;
    if (input->phase == 1u)
    {
        if (edge->level != 0u)
        {
            input->capture.missing_edges += 1u;
            fi_pwm_input_lost(input);
            return FI_PWM_INPUT_LOSS;
        }
        input->high_ticks = edge->tick - input->rise_tick;
        input->phase = 2u;
        return FI_PWM_INPUT_WAIT;
    }
    if (edge->level == 0u)
    {
        input->capture.extra_edges += 1u;
        fi_pwm_input_lost(input);
        return FI_PWM_INPUT_LOSS;
    }
    period->rise_tick = input->rise_tick;
    period->period_ticks = edge->tick - input->rise_tick;
    period->high_ticks = input->high_ticks;
    if ((period->period_ticks > input->max_period_ticks) ||
        (period->high_ticks >= period->period_ticks) || (input->capture.periods >= 4096u))
    {
        fi_pwm_input_lost(input);
        return FI_PWM_INPUT_LOSS;
    }
    if (input->capture.periods == 0u)
    {
        input->capture.period_min_ticks = period->period_ticks;
        input->capture.period_max_ticks = period->period_ticks;
        input->capture.high_min_ticks = period->high_ticks;
        input->capture.high_max_ticks = period->high_ticks;
    }
    else
    {
        if (period->period_ticks < input->capture.period_min_ticks)
        {
            input->capture.period_min_ticks = period->period_ticks;
        }
        if (period->period_ticks > input->capture.period_max_ticks)
        {
            input->capture.period_max_ticks = period->period_ticks;
        }
        if (period->high_ticks < input->capture.high_min_ticks)
        {
            input->capture.high_min_ticks = period->high_ticks;
        }
        if (period->high_ticks > input->capture.high_max_ticks)
        {
            input->capture.high_max_ticks = period->high_ticks;
        }
    }
    input->capture.periods += 1u;
    input->capture.period_sum_ticks += period->period_ticks;
    input->capture.high_sum_ticks += period->high_ticks;
    input->rise_tick = edge->tick;
    input->phase = 1u;
    return FI_PWM_INPUT_PERIOD;
}
