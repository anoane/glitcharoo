#include "fi_pwm_sequence.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static void high_only_sample_compatibility(void)
{
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence sequence;

    memset(&spec, 0, sizeof spec);
    spec.count = 1u;
    spec.steps[0].minimum_ticks = 80u;
    spec.steps[0].maximum_ticks = 90u;
    assert(fi_pwm_sequence_init(&sequence, &spec) != 0);
    assert(fi_pwm_sequence_feed_sample(&sequence, 252u, 83u) == 1);
    assert(fi_pwm_sequence_feed_sample(&sequence, 300u, 83u) == 1);
    assert(sequence.periods == 2u);
}

static void period_and_high_bounds(void)
{
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence sequence;

    memset(&spec, 0, sizeof spec);
    spec.count = 2u;
    spec.steps[0].minimum_ticks = 70u;
    spec.steps[0].maximum_ticks = 90u;
    spec.steps[0].minimum_period_ticks = 240u;
    spec.steps[0].maximum_period_ticks = 260u;
    spec.steps[1].minimum_ticks = 120u;
    spec.steps[1].maximum_ticks = 140u;
    spec.steps[1].minimum_period_ticks = 280u;
    spec.steps[1].maximum_period_ticks = 300u;
    assert(fi_pwm_sequence_init(&sequence, &spec) != 0);
    assert(fi_pwm_sequence_feed_sample(&sequence, 252u, 83u) == 0);
    assert(fi_pwm_sequence_feed_sample(&sequence, 252u, 130u) == 0);
    assert(fi_pwm_sequence_feed_sample(&sequence, 252u, 83u) == 0);
    assert(fi_pwm_sequence_feed_sample(&sequence, 290u, 130u) == 1);
    assert(sequence.periods == 4u);
    assert(fi_pwm_sequence_feed(&sequence, 83u) == -1);
    assert(sequence.periods == 4u);
    assert(fi_pwm_sequence_feed_sample(&sequence, 0u, 83u) == -1);
    assert(fi_pwm_sequence_feed_sample(&sequence, 252u, 252u) == -1);
    assert(fi_pwm_sequence_feed_sample(&sequence, 2047u, 83u) == -1);
    assert(sequence.periods == 4u);

    spec.steps[0].minimum_period_ticks = 0u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.steps[0].minimum_period_ticks = 240u;
    spec.steps[0].maximum_period_ticks = 2047u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.steps[0].maximum_period_ticks = 70u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.steps[0].minimum_period_ticks = 8u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
}

static void maximum_length_period_pattern(void)
{
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence sequence;
    uint32_t index;

    memset(&spec, 0, sizeof spec);
    spec.count = FI_PWM_SEQUENCE_MAX_STEPS;
    for (index = 0u; index < spec.count; ++index)
    {
        spec.steps[index].minimum_ticks = 83u;
        spec.steps[index].maximum_ticks = 83u;
        spec.steps[index].minimum_period_ticks = 252u;
        spec.steps[index].maximum_period_ticks = 252u;
    }
    assert(fi_pwm_sequence_init(&sequence, &spec) != 0);
    for (index = 0u; index < spec.count - 1u; ++index)
    {
        assert(fi_pwm_sequence_feed_sample(&sequence, 252u, 83u) == 0);
    }
    assert(fi_pwm_sequence_feed_sample(&sequence, 253u, 83u) == 0);
    for (index = 0u; index < spec.count - 1u; ++index)
    {
        assert(fi_pwm_sequence_feed_sample(&sequence, 252u, 83u) == 0);
    }
    assert(fi_pwm_sequence_feed_sample(&sequence, 252u, 83u) == 1);
    assert(sequence.periods == 2u * FI_PWM_SEQUENCE_MAX_STEPS);
}

int main(void)
{
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence sequence;
    uint32_t index;

    assert(fi_pwm_sequence_valid(NULL) == 0);
    memset(&spec, 0, sizeof spec);
    spec.count = 0u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.count = 3u;
    for (index = 0u; index < spec.count; ++index)
    {
        spec.steps[index].minimum_ticks = 100u;
        spec.steps[index].maximum_ticks = 110u;
    }
    spec.steps[2].minimum_ticks = 150u;
    spec.steps[2].maximum_ticks = 160u;
    assert(fi_pwm_sequence_init(&sequence, &spec) != 0);
    assert(fi_pwm_sequence_feed(&sequence, 105u) == 0);
    assert(fi_pwm_sequence_feed(&sequence, 105u) == 0);
    assert(fi_pwm_sequence_feed(&sequence, 105u) == 0);
    assert(fi_pwm_sequence_feed(&sequence, 155u) == 1);
    assert(sequence.periods == 4u);
    assert(fi_pwm_sequence_feed(&sequence, 155u) == 0);
    assert(fi_pwm_sequence_feed(&sequence, 105u) == 0);
    assert(fi_pwm_sequence_feed(&sequence, 50u) == 0);
    assert(fi_pwm_sequence_feed(&sequence, 105u) == 0);
    assert(fi_pwm_sequence_feed(&sequence, 105u) == 0);
    assert(fi_pwm_sequence_feed(&sequence, 155u) == 1);
    assert(fi_pwm_sequence_feed(&sequence, 0u) == -1);
    assert(fi_pwm_sequence_feed(&sequence, 2047u) == -1);
    spec.steps[0].minimum_ticks = 0u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.steps[0].minimum_ticks = 100u;
    spec.steps[1].maximum_ticks = 2047u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.steps[1].maximum_ticks = 110u;
    spec.count = FI_PWM_SEQUENCE_MAX_STEPS + 1u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    assert(fi_pwm_sequence_init(NULL, &spec) == 0);
    high_only_sample_compatibility();
    period_and_high_bounds();
    maximum_length_period_pattern();
    return 0;
}
