/* Synthetic Pico 2 PWM-IN and Board B LINE/SENSE roles. This test exercises
   portable Board A policy code. It does not model analog rails or hardware
   trigger-to-output latency. */
#include "fi_clone_sweep.h"
#include "fi_clone_train.h"
#include "fi_pwm_sequence.h"
#include "fi_sense_condition.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_clone_train_plan base_plan(void)
{
    struct fi_clone_train_plan plan;

    plan.delta_counts = 400;
    plan.delay_ms = 2u;
    plan.width_ms = 3u;
    plan.interval_ms = 2u;
    plan.count = 2u;
    plan.lease_ms = 100u;
    return plan;
}

static struct fi_pwm_sequence_spec pico_pattern(void)
{
    struct fi_pwm_sequence_spec spec;

    memset(&spec, 0, sizeof spec);
    spec.count = 3u;
    spec.steps[0].minimum_ticks = 100u;
    spec.steps[0].maximum_ticks = 110u;
    spec.steps[1].minimum_ticks = 100u;
    spec.steps[1].maximum_ticks = 110u;
    spec.steps[2].minimum_ticks = 150u;
    spec.steps[2].maximum_ticks = 160u;
    return spec;
}

static void pattern_starts_two_line_windows(void)
{
    /* A,A,A,B has an overlapping A,A,B suffix. Board A must match at B. */
    const uint32_t pico_high_ticks[] = {105u, 105u, 105u, 155u};
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence matcher;
    struct fi_clone_train_plan plan;
    struct fi_clone_train train;
    struct fi_sense_condition condition;
    enum fi_clone_train_event event;
    uint32_t index;
    uint32_t now_ms;
    uint32_t matched;
    uint32_t apply_count;
    uint32_t restore_count;
    int line_shifted;
    int expected_shifted;

    spec = pico_pattern();
    assert(fi_pwm_sequence_init(&matcher, &spec) != 0);
    matched = 0u;
    for (index = 0u; index < sizeof pico_high_ticks / sizeof pico_high_ticks[0]; ++index)
    {
        if (fi_pwm_sequence_feed(&matcher, pico_high_ticks[index]) == 1)
        {
            matched++;
            assert(index == 3u);
        }
    }
    assert(matched == 1u);

    plan = base_plan();
    assert(fi_clone_train_prepare(&train, &plan) != 0);
    assert(fi_clone_train_begin(&train, 100u) != 0);
    line_shifted = 0;
    apply_count = 0u;
    restore_count = 0u;
    for (now_ms = 100u; now_ms < 113u; ++now_ms)
    {
        event = fi_clone_train_tick(&train, now_ms);
        assert(event != FI_CLONE_TRAIN_ERROR);
        if (event == FI_CLONE_TRAIN_APPLY)
        {
            assert(line_shifted == 0);
            line_shifted = 1;
            apply_count++;
        }
        else if ((event == FI_CLONE_TRAIN_RESTORE) || (event == FI_CLONE_TRAIN_DONE))
        {
            assert(line_shifted != 0);
            line_shifted = 0;
            restore_count++;
        }
        /* Board B's synthetic LINE observer samples the model once per ms. */
        expected_shifted = ((now_ms >= 102u && now_ms < 105u) || (now_ms >= 107u && now_ms < 110u));
        assert(line_shifted == expected_shifted);
    }
    assert(apply_count == 2u && restore_count == 2u);
    assert(train.phase == FI_CLONE_TRAIN_COMPLETE);
    condition.mode = (uint32_t)FI_SENSE_INSIDE;
    condition.minimum_mv = 900u;
    condition.maximum_mv = 1100u;
    assert(fi_sense_condition_match(&condition, 1001u) != 0);
}

static void missing_pattern_leaves_line_idle(void)
{
    const uint32_t pico_high_ticks[] = {105u, 155u, 105u, 155u, 105u, 155u};
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence matcher;
    struct fi_clone_train train;
    uint32_t index;
    int matched;

    memset(&train, 0, sizeof train);
    spec = pico_pattern();
    assert(fi_pwm_sequence_init(&matcher, &spec) != 0);
    matched = 0;
    for (index = 0u; index < sizeof pico_high_ticks / sizeof pico_high_ticks[0]; ++index)
    {
        matched += fi_pwm_sequence_feed(&matcher, pico_high_ticks[index]);
    }
    assert(matched == 0);
    assert(fi_clone_train_tick(&train, 500u) == FI_CLONE_TRAIN_WAIT);
    assert(train.active == 0);
    /* An invalid captured width stands for loss and never starts a train. */
    assert(fi_pwm_sequence_feed(&matcher, 2047u) == -1);
    assert(train.active == 0);
}

static void board_b_sense_stops_second_sweep_attempt(void)
{
    const uint32_t board_b_sense_mv[] = {1000u, 1300u};
    struct fi_clone_train_plan base;
    struct fi_clone_train_plan candidate;
    struct fi_clone_sweep_axis axis;
    struct fi_clone_sweep sweep;
    struct fi_sense_condition condition;
    uint32_t attempt;
    uint32_t started;
    uint32_t found;

    base = base_plan();
    axis.field = (uint32_t)FI_CLONE_SWEEP_DELTA;
    axis.first = -400;
    axis.step = 800;
    axis.choices = 2u;
    assert(fi_clone_sweep_init(&sweep, &base, &axis, 1u) == FI_CLONE_SWEEP_OK);
    condition.mode = (uint32_t)FI_SENSE_OUTSIDE;
    condition.minimum_mv = 900u;
    condition.maximum_mv = 1100u;
    started = 0u;
    found = 0u;
    for (attempt = 0u; attempt < sweep.total; ++attempt)
    {
        assert(fi_clone_sweep_get(&sweep, attempt, &candidate) == FI_CLONE_SWEEP_OK);
        assert(candidate.delta_counts == (attempt == 0u ? -400 : 400));
        started++;
        if (fi_sense_condition_match(&condition, board_b_sense_mv[attempt]) != 0)
        {
            found = 1u;
            break;
        }
    }
    assert(started == 2u && found == 1u && attempt == 1u);
    condition.mode = (uint32_t)FI_SENSE_AT_LEAST;
    condition.minimum_mv = 1200u;
    condition.maximum_mv = 6600u;
    assert(fi_sense_condition_match(&condition, board_b_sense_mv[0]) == 0);
    assert(fi_sense_condition_match(&condition, board_b_sense_mv[1]) != 0);
}

static void invalid_search_never_starts_an_attempt(void)
{
    struct fi_clone_train_plan base;
    struct fi_clone_sweep_axis axis;
    struct fi_clone_sweep sweep;
    struct fi_clone_train train;

    base = base_plan();
    axis.field = (uint32_t)FI_CLONE_SWEEP_DELTA;
    axis.first = -400;
    axis.step = 10;
    axis.choices = FI_CLONE_SWEEP_MAX_ATTEMPTS + 1u;
    assert(fi_clone_sweep_init(&sweep, &base, &axis, 1u) != FI_CLONE_SWEEP_OK);
    assert(sweep.total == 0u);
    memset(&train, 0, sizeof train);
    assert(fi_clone_train_begin(&train, 0u) == 0);
    assert(train.active == 0);
}

static void inside_range_includes_both_bounds(void)
{
    struct fi_sense_condition condition;

    condition.mode = (uint32_t)FI_SENSE_INSIDE;
    condition.minimum_mv = 900u;
    condition.maximum_mv = 1100u;
    assert(fi_sense_condition_match(&condition, 899u) == 0);
    assert(fi_sense_condition_match(&condition, 900u) != 0);
    assert(fi_sense_condition_match(&condition, 1100u) != 0);
    assert(fi_sense_condition_match(&condition, 1101u) == 0);
}

static void sense_outside_exhausts_finite_sweep(void)
{
    const uint32_t board_b_sense_mv[] = {1000u, 1001u};
    struct fi_clone_train_plan base;
    struct fi_clone_train_plan candidate;
    struct fi_clone_sweep_axis axis;
    struct fi_clone_sweep sweep;
    struct fi_sense_condition condition;
    uint32_t index;
    uint32_t completed;

    base = base_plan();
    axis.field = (uint32_t)FI_CLONE_SWEEP_DELTA;
    axis.first = -400;
    axis.step = 800;
    axis.choices = 2u;
    assert(fi_clone_sweep_init(&sweep, &base, &axis, 1u) == FI_CLONE_SWEEP_OK);
    condition.mode = (uint32_t)FI_SENSE_OUTSIDE;
    condition.minimum_mv = 900u;
    condition.maximum_mv = 1100u;
    completed = 0u;
    for (index = 0u; index < sweep.total; ++index)
    {
        assert(fi_clone_sweep_get(&sweep, index, &candidate) == FI_CLONE_SWEEP_OK);
        assert(fi_sense_condition_match(&condition, board_b_sense_mv[index]) == 0);
        completed++;
    }
    assert(completed == sweep.total && completed == 2u);
}

static void negative_shift_has_finite_completion(void)
{
    struct fi_clone_train_plan plan;
    struct fi_clone_train train;

    plan = base_plan();
    plan.delta_counts = -400;
    plan.delay_ms = 1u;
    plan.width_ms = 2u;
    plan.count = 1u;
    plan.interval_ms = 0u;
    assert(fi_clone_train_prepare(&train, &plan) != 0);
    assert(train.plan.delta_counts == -400);
    assert(fi_clone_train_begin(&train, 100u) != 0);
    assert(fi_clone_train_tick(&train, 100u) == FI_CLONE_TRAIN_WAIT);
    assert(fi_clone_train_tick(&train, 101u) == FI_CLONE_TRAIN_APPLY);
    assert(fi_clone_train_tick(&train, 102u) == FI_CLONE_TRAIN_WAIT);
    assert(fi_clone_train_tick(&train, 103u) == FI_CLONE_TRAIN_DONE);
    assert(train.active == 0 && train.completed == 1u);
    assert(fi_clone_train_tick(&train, 104u) == FI_CLONE_TRAIN_WAIT);
}

static void cancellation_stops_later_windows(void)
{
    struct fi_clone_train_plan plan;
    struct fi_clone_train train;
    uint32_t now_ms;

    plan = base_plan();
    assert(fi_clone_train_prepare(&train, &plan) != 0);
    assert(fi_clone_train_begin(&train, 100u) != 0);
    assert(fi_clone_train_tick(&train, 102u) == FI_CLONE_TRAIN_APPLY);
    fi_clone_train_cancel(&train);
    assert(train.active == 0 && train.phase == FI_CLONE_TRAIN_IDLE);
    for (now_ms = 103u; now_ms < 120u; ++now_ms)
        assert(fi_clone_train_tick(&train, now_ms) == FI_CLONE_TRAIN_WAIT);
}

static void maximum_length_pattern_matches_only_when_complete(void)
{
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence matcher;
    uint32_t index;

    memset(&spec, 0, sizeof spec);
    spec.count = FI_PWM_SEQUENCE_MAX_STEPS;
    for (index = 0u; index < spec.count; ++index)
    {
        spec.steps[index].minimum_ticks = 100u + index * 10u;
        spec.steps[index].maximum_ticks = spec.steps[index].minimum_ticks;
    }
    assert(fi_pwm_sequence_init(&matcher, &spec) != 0);
    for (index = 0u; index < spec.count - 1u; ++index)
        assert(fi_pwm_sequence_feed(&matcher, spec.steps[index].minimum_ticks) == 0);
    assert(fi_pwm_sequence_feed(&matcher, spec.steps[spec.count - 1u].minimum_ticks) == 1);
    assert(matcher.periods == FI_PWM_SEQUENCE_MAX_STEPS);
    assert(fi_pwm_sequence_feed(&matcher, 170u) == 0);
}

static void invalid_pwm_pattern_bounds_are_rejected(void)
{
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence matcher;

    memset(&spec, 0, sizeof spec);
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.count = FI_PWM_SEQUENCE_MAX_STEPS + 1u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.count = 1u;
    spec.steps[0].minimum_ticks = 0u;
    spec.steps[0].maximum_ticks = 100u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.steps[0].minimum_ticks = 101u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.steps[0].maximum_ticks = 2047u;
    assert(fi_pwm_sequence_valid(&spec) == 0);
    spec.steps[0].minimum_ticks = 100u;
    spec.steps[0].maximum_ticks = 110u;
    assert(fi_pwm_sequence_init(&matcher, &spec) != 0);
    assert(fi_pwm_sequence_feed(&matcher, 0u) == -1);
    assert(fi_pwm_sequence_feed(&matcher, 2047u) == -1);
    assert(matcher.periods == 0u);
}

static void two_axis_candidate_order_is_deterministic(void)
{
    struct fi_clone_train_plan base;
    struct fi_clone_train_plan candidate;
    struct fi_clone_sweep_axis axes[2];
    struct fi_clone_sweep sweep;
    uint32_t index;

    base = base_plan();
    axes[0].field = (uint32_t)FI_CLONE_SWEEP_DELTA;
    axes[0].first = -400;
    axes[0].step = 800;
    axes[0].choices = 2u;
    axes[1].field = (uint32_t)FI_CLONE_SWEEP_DELAY;
    axes[1].first = 2;
    axes[1].step = 1;
    axes[1].choices = 2u;
    assert(fi_clone_sweep_init(&sweep, &base, axes, 2u) == FI_CLONE_SWEEP_OK);
    assert(sweep.total == 4u);
    for (index = 0u; index < sweep.total; ++index)
    {
        assert(fi_clone_sweep_get(&sweep, index, &candidate) == FI_CLONE_SWEEP_OK);
        assert(candidate.delta_counts == ((index % 2u) == 0u ? -400 : 400));
        assert(candidate.delay_ms == 2u + index / 2u);
    }
}

static void input_dropout_does_not_complete_pattern(void)
{
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence matcher;
    struct fi_clone_train train;

    spec = pico_pattern();
    assert(fi_pwm_sequence_init(&matcher, &spec) != 0);
    assert(fi_pwm_sequence_feed(&matcher, 105u) == 0);
    assert(fi_pwm_sequence_feed(&matcher, 105u) == 0);
    memset(&train, 0, sizeof train);
    assert(fi_clone_train_tick(&train, 100u) == FI_CLONE_TRAIN_WAIT);
    assert(fi_clone_train_tick(&train, 500u) == FI_CLONE_TRAIN_WAIT);
    assert(train.active == 0);
}

static void at_most_condition_includes_its_bound(void)
{
    struct fi_sense_condition condition;

    condition.mode = (uint32_t)FI_SENSE_AT_MOST;
    condition.minimum_mv = 0u;
    condition.maximum_mv = 1000u;
    assert(fi_sense_condition_match(&condition, 999u) != 0);
    assert(fi_sense_condition_match(&condition, 1000u) != 0);
    assert(fi_sense_condition_match(&condition, 1001u) == 0);
}

static void same_high_with_wrong_period_does_not_trigger(void)
{
    struct fi_pwm_sequence_spec spec;
    struct fi_pwm_sequence matcher;

    memset(&spec, 0, sizeof spec);
    spec.count = 2u;
    spec.steps[0].minimum_ticks = 80u;
    spec.steps[0].maximum_ticks = 90u;
    spec.steps[0].minimum_period_ticks = 240u;
    spec.steps[0].maximum_period_ticks = 260u;
    spec.steps[1].minimum_ticks = 120u;
    spec.steps[1].maximum_ticks = 130u;
    spec.steps[1].minimum_period_ticks = 280u;
    spec.steps[1].maximum_period_ticks = 300u;
    assert(fi_pwm_sequence_init(&matcher, &spec) != 0);
    assert(fi_pwm_sequence_feed_sample(&matcher, 252u, 83u) == 0);
    assert(fi_pwm_sequence_feed_sample(&matcher, 252u, 125u) == 0);
    assert(fi_pwm_sequence_feed_sample(&matcher, 252u, 83u) == 0);
    assert(fi_pwm_sequence_feed_sample(&matcher, 290u, 125u) == 1);
    assert(matcher.periods == 4u);
}

int main(void)
{
    pattern_starts_two_line_windows();
    puts("SIM01 S07/S02 overlapping pattern and two LINE windows passed");
    missing_pattern_leaves_line_idle();
    puts("SIM02 S08/S06 near match and invalid width passed");
    board_b_sense_stops_second_sweep_attempt();
    puts("SIM03 S12/S13 second-attempt SENSE stop passed");
    invalid_search_never_starts_an_attempt();
    puts("SIM04 S17 invalid sweep admission passed");
    inside_range_includes_both_bounds();
    puts("SIM05 S13 inclusive inside bounds passed");
    sense_outside_exhausts_finite_sweep();
    puts("SIM06 S11 finite exhaustion passed");
    negative_shift_has_finite_completion();
    puts("SIM07 S03 negative shift schedule passed");
    cancellation_stops_later_windows();
    puts("SIM08 S16 cancellation schedule passed");
    maximum_length_pattern_matches_only_when_complete();
    puts("SIM09 S07 sixteen-step boundary passed");
    invalid_pwm_pattern_bounds_are_rejected();
    puts("SIM10 S06/S17 invalid pattern bounds passed");
    two_axis_candidate_order_is_deterministic();
    puts("SIM11 S15 two-axis candidate order passed");
    input_dropout_does_not_complete_pattern();
    puts("SIM12 S05 input dropout remains idle passed");
    at_most_condition_includes_its_bound();
    puts("SIM13 S13 inclusive at-most bound passed");
    same_high_with_wrong_period_does_not_trigger();
    puts("SIM14 S08 period-aware near match passed");
    return 0;
}
