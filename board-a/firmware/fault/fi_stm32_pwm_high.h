#ifndef BOARD_A_FAULT_FI_STM32_PWM_HIGH_H
#define BOARD_A_FAULT_FI_STM32_PWM_HIGH_H

#include "fi_pwm_sequence.h"

#include <stdint.h>

enum fi_stm32_pwm_high_status
{
    FI_STM32_PWM_HIGH_WAIT = 0,
    FI_STM32_PWM_HIGH_MATCH = 1,
    FI_STM32_PWM_HIGH_LOSS = -1
};

struct fi_stm32_pwm_high
{
    uint32_t minimum_ticks;
    uint32_t maximum_ticks;
    uint32_t read_rise;
    uint32_t read_fall;
    uint32_t previous_rise;
    uint32_t have_rise;
    uint32_t outside;
    uint32_t inside_count;
    uint32_t processed;
    uint32_t last_period;
    uint32_t last_high;
    uint32_t loss;
    uint32_t sequence_mode;
    struct fi_pwm_sequence sequence;
};

/* TIM2 captures both COMP2 edges into DMA rings. This bounded reader skips
   aggregate statistics and examines each complete period. Range mode matches
   an outside-window period followed by two inside-window periods. Pattern
   mode matches consecutive configured high-time and optional period ranges. */
int fi_stm32_pwm_high_start(struct fi_stm32_pwm_high *state, uint32_t minimum_ticks,
                            uint32_t maximum_ticks);
int fi_stm32_pwm_high_start_pattern(struct fi_stm32_pwm_high *state,
                                    const struct fi_pwm_sequence_spec *spec);
enum fi_stm32_pwm_high_status fi_stm32_pwm_high_poll(struct fi_stm32_pwm_high *state);
void fi_stm32_pwm_high_stop(void);

#endif
