#ifndef BOARD_A_FAULT_FI_PWM_SEQUENCE_H
#define BOARD_A_FAULT_FI_PWM_SEQUENCE_H

#include <stdint.h>

#define FI_PWM_SEQUENCE_MAX_STEPS 16u

struct fi_pwm_sequence_step
{
    uint32_t minimum_ticks;
    uint32_t maximum_ticks;
    /* Zero/zero preserves the historical high-time-only step. */
    uint32_t minimum_period_ticks;
    uint32_t maximum_period_ticks;
};

struct fi_pwm_sequence_spec
{
    uint32_t count;
    struct fi_pwm_sequence_step steps[FI_PWM_SEQUENCE_MAX_STEPS];
};

struct fi_pwm_sequence
{
    struct fi_pwm_sequence_spec spec;
    uint32_t candidates;
    uint32_t periods;
};

/* A step describes one complete PWM-IN period. All steps must match on
   consecutive periods. Candidate bits preserve overlapping prefixes. */
int fi_pwm_sequence_valid(const struct fi_pwm_sequence_spec *spec);
int fi_pwm_sequence_init(struct fi_pwm_sequence *sequence, const struct fi_pwm_sequence_spec *spec);
/* The hardware path passes both values from the same complete PWM period. */
int fi_pwm_sequence_feed_sample(struct fi_pwm_sequence *sequence, uint32_t period_ticks,
                                uint32_t high_ticks);
/* Historical high-time-only test and software model API. */
int fi_pwm_sequence_feed(struct fi_pwm_sequence *sequence, uint32_t high_ticks);

#endif
