#ifndef BOARD_A_FAULT_FI_PWM_PULSE_H
#define BOARD_A_FAULT_FI_PWM_PULSE_H

#include "fi_plan.h"

#include <stdint.h>

enum fi_pwm_pulse_step
{
    FI_PWM_PULSE_WAIT = 0,
    FI_PWM_PULSE_APPLY = 1,
    FI_PWM_PULSE_DONE = 2,
    FI_PWM_PULSE_FAULT = 3
};

struct fi_pwm_pulse
{
    struct fi_cursor cursor;
    struct fi_event next;
    uint32_t start_ms;
    volatile uint32_t events;
    volatile uint32_t error;
    int prepared;
    volatile int active;
};

int fi_pwm_pulse_prepare(struct fi_pwm_pulse *pulse, const struct fi_plan *plan,
                         const struct fi_capability *capability);
int fi_pwm_pulse_begin(struct fi_pwm_pulse *pulse, uint32_t now_ms);
enum fi_pwm_pulse_step fi_pwm_pulse_tick(struct fi_pwm_pulse *pulse, uint32_t now_ms,
                                         int32_t *duty_code);
void fi_pwm_pulse_cancel(struct fi_pwm_pulse *pulse);

#endif
