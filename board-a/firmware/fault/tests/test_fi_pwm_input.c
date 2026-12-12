#include "fi_pwm_input.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static enum fi_pwm_input_status feed(struct fi_pwm_input *input, uint32_t tick, uint32_t level,
                                     struct fi_pwm_period *period)
{
    struct fi_pwm_edge edge;

    edge.tick = tick;
    edge.level = level;
    return fi_pwm_input_feed(input, &edge, period);
}

static void stable_and_wrap(void)
{
    struct fi_pwm_input input;
    struct fi_pwm_period period;

    assert(fi_pwm_input_init(&input, 300u) == FI_PWM_INPUT_WAIT);
    assert(feed(&input, 0xFFFFFF00u, 1u, &period) == FI_PWM_INPUT_WAIT);
    assert(feed(&input, 0xFFFFFF4Bu, 0u, &period) == FI_PWM_INPUT_WAIT);
    assert(feed(&input, 0xFFFFFFFCu, 1u, &period) == FI_PWM_INPUT_PERIOD);
    assert(period.period_ticks == 252u);
    assert(period.high_ticks == 75u);
    assert(feed(&input, 0x00000047u, 0u, &period) == FI_PWM_INPUT_WAIT);
    assert(feed(&input, 0x000000F8u, 1u, &period) == FI_PWM_INPUT_PERIOD);
    assert(input.capture.periods == 2u);
    assert(input.capture.period_sum_ticks == 504u);
    assert(input.capture.high_sum_ticks == 150u);
}

static void missing_edge_fails_closed(void)
{
    struct fi_pwm_input input;
    struct fi_pwm_period period;

    assert(fi_pwm_input_init(&input, 300u) == FI_PWM_INPUT_WAIT);
    assert(feed(&input, 100u, 1u, &period) == FI_PWM_INPUT_WAIT);
    assert(feed(&input, 200u, 1u, &period) == FI_PWM_INPUT_LOSS);
    assert(input.capture.missing_edges == 1u);
    assert(input.capture.overrun == 1u);
    assert(feed(&input, 250u, 0u, &period) == FI_PWM_INPUT_LOSS);
}

int main(void)
{
    stable_and_wrap();
    missing_edge_fails_closed();
    (void)puts("fi_pwm_input C89 tests passed");
    return 0;
}
