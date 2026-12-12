#include "fi_pwm_sequence.h"

#include <stddef.h>

int fi_pwm_sequence_valid(const struct fi_pwm_sequence_spec *spec)
{
    uint32_t index;

    if ((spec == NULL) || (spec->count == 0u) || (spec->count > FI_PWM_SEQUENCE_MAX_STEPS))
    {
        return 0;
    }
    for (index = 0u; index < spec->count; ++index)
    {
        if ((spec->steps[index].minimum_ticks == 0u) ||
            (spec->steps[index].minimum_ticks > spec->steps[index].maximum_ticks) ||
            (spec->steps[index].maximum_ticks > 2046u) ||
            ((spec->steps[index].minimum_period_ticks == 0u) !=
             (spec->steps[index].maximum_period_ticks == 0u)) ||
            (spec->steps[index].minimum_period_ticks != 0u &&
             (spec->steps[index].minimum_period_ticks < 8u ||
              spec->steps[index].minimum_period_ticks > spec->steps[index].maximum_period_ticks ||
              spec->steps[index].maximum_period_ticks > 2046u ||
              spec->steps[index].minimum_ticks >= spec->steps[index].maximum_period_ticks)))
        {
            return 0;
        }
    }
    return 1;
}

int fi_pwm_sequence_init(struct fi_pwm_sequence *sequence, const struct fi_pwm_sequence_spec *spec)
{
    if ((sequence == NULL) || (fi_pwm_sequence_valid(spec) == 0))
    {
        return 0;
    }
    sequence->spec = *spec;
    sequence->candidates = 0u;
    sequence->periods = 0u;
    return 1;
}

static int fi_pwm_sequence_feed_internal(struct fi_pwm_sequence *sequence, uint32_t period_ticks,
                                         uint32_t high_ticks, int use_period)
{
    uint32_t index;
    uint32_t next;
    uint32_t active;

    if ((sequence == NULL) || (high_ticks == 0u) || (high_ticks > 2046u) ||
        (sequence->spec.count == 0u) || (sequence->spec.count > FI_PWM_SEQUENCE_MAX_STEPS))
    {
        return -1;
    }
    if (use_period != 0 &&
        (period_ticks < 8u || period_ticks > 2046u || high_ticks >= period_ticks))
    {
        return -1;
    }
    if (use_period == 0)
    {
        for (index = 0u; index < sequence->spec.count; ++index)
        {
            if (sequence->spec.steps[index].minimum_period_ticks != 0u)
            {
                return -1;
            }
        }
    }
    active = sequence->candidates | 1u;
    next = 0u;
    for (index = 0u; (index < sequence->spec.count) && (active != 0u); ++index)
    {
        if (((active & 1u) != 0u) && (high_ticks >= sequence->spec.steps[index].minimum_ticks) &&
            (high_ticks <= sequence->spec.steps[index].maximum_ticks) &&
            (sequence->spec.steps[index].minimum_period_ticks == 0u ||
             (period_ticks >= sequence->spec.steps[index].minimum_period_ticks &&
              period_ticks <= sequence->spec.steps[index].maximum_period_ticks)))
        {
            next |= 1u << (index + 1u);
        }
        active >>= 1u;
    }
    sequence->periods++;
    if ((next & (1u << sequence->spec.count)) != 0u)
    {
        sequence->candidates = 0u;
        return 1;
    }
    sequence->candidates = next;
    return 0;
}

int fi_pwm_sequence_feed_sample(struct fi_pwm_sequence *sequence, uint32_t period_ticks,
                                uint32_t high_ticks)
{
    return fi_pwm_sequence_feed_internal(sequence, period_ticks, high_ticks, 1);
}

int fi_pwm_sequence_feed(struct fi_pwm_sequence *sequence, uint32_t high_ticks)
{
    return fi_pwm_sequence_feed_internal(sequence, 0u, high_ticks, 0);
}
