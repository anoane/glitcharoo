#include "fi_trigger_rules.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static struct fi_trigger_rule_spec empty_spec(void)
{
    struct fi_trigger_rule_spec spec;

    (void)memset(&spec, 0, sizeof spec);
    return spec;
}

static struct fi_trigger_rule_sample empty_sample(uint32_t id, uint32_t now)
{
    struct fi_trigger_rule_sample sample;

    (void)memset(&sample, 0, sizeof sample);
    sample.sample_id = id;
    sample.now_ticks = now;
    return sample;
}

static void pwm_node(struct fi_trigger_rule_node *node)
{
    node->kind = FI_TRIGGER_RULE_PWM_RANGE;
    node->lower = 80u;
    node->upper = 90u;
    node->auxiliary_lower = 250u;
    node->auxiliary_upper = 255u;
    node->max_age_ticks = 2u;
}

static void sense_node(struct fi_trigger_rule_node *node)
{
    node->kind = FI_TRIGGER_RULE_SENSE_RANGE;
    node->lower = 900u;
    node->upper = 1100u;
    node->max_age_ticks = 3u;
}

static void one_stage(struct fi_trigger_rule_spec *spec, uint32_t count, uint32_t maximum_delay)
{
    spec->node_count = count;
    spec->stage_count = 1u;
    spec->stages[0].first_node = 0u;
    spec->stages[0].node_count = count;
    spec->stages[0].minimum_delay_ticks = 0u;
    spec->stages[0].maximum_delay_ticks = maximum_delay;
}

static void test_mixed_and_freshness(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    pwm_node(&spec.nodes[0]);
    sense_node(&spec.nodes[1]);
    spec.nodes[2].kind = FI_TRIGGER_RULE_AND;
    one_stage(&spec, 3u, 100u);
    assert(fi_trigger_rules_valid(&spec) == 1);
    assert(fi_trigger_rules_arm(&state, &spec, 100u) == 1);

    sample = empty_sample(1u, 101u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 83u;
    sample.pwm_period_ticks = 252u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);

    sample = empty_sample(2u, 102u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 83u;
    sample.pwm_period_ticks = 252u;
    sample.sense_mv = 1000u;
    sample.sense_age_ticks = 4u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);

    sample = empty_sample(3u, 103u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 80u;
    sample.pwm_period_ticks = 250u;
    sample.sense_mv = 900u;
    sample.sense_age_ticks = 3u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
    assert(state.samples_seen == 3u && state.stage_index == 1u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_missing_not_stays_unknown(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    sense_node(&spec.nodes[0]);
    spec.nodes[1].kind = FI_TRIGGER_RULE_NOT;
    one_stage(&spec, 2u, 10u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);

    sample = empty_sample(1u, 1u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1300u;
    sample.sense_age_ticks = 4u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1300u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_boolean_truth_table(void)
{
    struct fi_trigger_rule_spec spec;
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;
    uint32_t pwm_truth;
    uint32_t sense_truth;
    uint32_t operation;
    int expected;

    for (operation = FI_TRIGGER_RULE_AND; operation <= FI_TRIGGER_RULE_OR; ++operation)
    {
        for (pwm_truth = 0u; pwm_truth < 3u; ++pwm_truth)
        {
            for (sense_truth = 0u; sense_truth < 3u; ++sense_truth)
            {
                spec = empty_spec();
                pwm_node(&spec.nodes[0]);
                sense_node(&spec.nodes[1]);
                spec.nodes[2].kind = operation;
                one_stage(&spec, 3u, 5u);
                assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
                sample = empty_sample(1u, 1u);
                if (pwm_truth != 2u)
                {
                    sample.valid_mask |= FI_TRIGGER_RULE_PWM_VALID;
                    sample.pwm_high_ticks = pwm_truth == 1u ? 83u : 100u;
                    sample.pwm_period_ticks = 252u;
                }
                if (sense_truth != 2u)
                {
                    sample.valid_mask |= FI_TRIGGER_RULE_SENSE_VALID;
                    sample.sense_mv = sense_truth == 1u ? 1000u : 1300u;
                }
                expected = operation == FI_TRIGGER_RULE_AND ? pwm_truth == 1u && sense_truth == 1u
                                                            : pwm_truth == 1u || sense_truth == 1u;
                assert(fi_trigger_rules_feed(&state, &sample) ==
                       (expected ? FI_TRIGGER_RULE_MATCH : FI_TRIGGER_RULE_WAIT));
            }
        }
    }
}

static void test_ordered_stages_and_wrap(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;
    uint32_t arm = UINT32_MAX - 10u;

    pwm_node(&spec.nodes[0]);
    sense_node(&spec.nodes[1]);
    spec.nodes[2].kind = FI_TRIGGER_RULE_ELAPSED_RANGE;
    spec.nodes[2].lower = 6u;
    spec.nodes[2].upper = 20u;
    spec.nodes[3].kind = FI_TRIGGER_RULE_AND;
    spec.node_count = 4u;
    spec.stage_count = 2u;
    spec.stages[0].node_count = 1u;
    spec.stages[0].maximum_delay_ticks = 10u;
    spec.stages[1].first_node = 1u;
    spec.stages[1].node_count = 3u;
    spec.stages[1].minimum_delay_ticks = 5u;
    spec.stages[1].maximum_delay_ticks = 20u;
    assert(fi_trigger_rules_arm(&state, &spec, arm) == 1);

    sample = empty_sample(100u, arm + 2u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 83u;
    sample.pwm_period_ticks = 252u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.stage_index == 1u);

    sample = empty_sample(101u, arm + 4u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.stage_index == 1u);

    sample = empty_sample(102u, arm + 12u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_timeout_and_event_bits(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    spec.nodes[0].kind = FI_TRIGGER_RULE_EVENT_MASK;
    spec.nodes[0].lower = 0x03u;
    spec.nodes[0].upper = 0x01u;
    spec.nodes[0].max_age_ticks = 2u;
    one_stage(&spec, 1u, 5u);
    assert(fi_trigger_rules_arm(&state, &spec, 100u) == 1);
    sample = empty_sample(1u, 101u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 102u);
    sample.valid_mask = FI_TRIGGER_RULE_EVENTS_VALID;
    sample.event_bits = 3u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 106u);
    sample.valid_mask = FI_TRIGGER_RULE_EVENTS_VALID;
    sample.event_bits = 1u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_EXPIRED);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_EXPIRED);

    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_EVENTS_VALID;
    sample.event_bits = 1u;
    sample.event_age_ticks = 3u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_EVENTS_VALID;
    sample.event_bits = 1u;
    sample.event_age_ticks = 2u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_invalid_programs(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;

    (void)memset(&state, 0, sizeof state);
    state.stage_index = 42u;
    assert(fi_trigger_rules_valid(NULL) == 0);
    assert(fi_trigger_rules_arm(NULL, &spec, 0u) == 0);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 0);
    assert(state.stage_index == 42u);

    spec.nodes[0].kind = FI_TRIGGER_RULE_AND;
    one_stage(&spec, 1u, 10u);
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.nodes[0].kind = FI_TRIGGER_RULE_NOT;
    assert(fi_trigger_rules_valid(&spec) == 0);
    pwm_node(&spec.nodes[0]);
    spec.nodes[0].auxiliary_upper = 80u;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.nodes[0].auxiliary_upper = 255u;
    assert(fi_trigger_rules_valid(&spec) == 1);

    spec.nodes[1].kind = FI_TRIGGER_RULE_SENSE_RANGE;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.nodes[1].kind = 0u;
    spec.stages[0].first_node = 1u;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.stages[0].first_node = 0u;
    spec.stages[0].maximum_delay_ticks = FI_TRIGGER_RULE_MAX_SPAN_TICKS + 1u;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.stages[0].maximum_delay_ticks = 10u;
    spec.nodes[0].kind = FI_TRIGGER_RULE_EVENT_MASK;
    spec.nodes[0].lower = 1u;
    spec.nodes[0].upper = 2u;
    spec.nodes[0].auxiliary_lower = 0u;
    spec.nodes[0].auxiliary_upper = 0u;
    assert(fi_trigger_rules_valid(&spec) == 0);
}

static void test_sampled_stage_admission(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();

    spec.node_count = 3u;
    spec.stage_count = 3u;
    spec.nodes[0].kind = FI_TRIGGER_RULE_ELAPSED_RANGE;
    spec.nodes[0].upper = 100u;
    spec.nodes[1].kind = FI_TRIGGER_RULE_ELAPSED_RANGE;
    spec.nodes[1].upper = 100u;
    spec.nodes[2].kind = FI_TRIGGER_RULE_ELAPSED_RANGE;
    spec.nodes[2].upper = 100u;
    spec.stages[0].node_count = 1u;
    spec.stages[0].maximum_delay_ticks = 10u;
    spec.stages[1].first_node = 1u;
    spec.stages[1].node_count = 1u;
    spec.stages[1].maximum_delay_ticks = 0u;
    spec.stages[2].first_node = 2u;
    spec.stages[2].node_count = 1u;
    spec.stages[2].maximum_delay_ticks = 10u;
    assert(fi_trigger_rules_valid(&spec) == 1);
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 10u) == 0);

    spec.stages[1].maximum_delay_ticks = 1u;
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 2u) == 0);
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 3u) == 1);
    spec.stages[0].minimum_delay_ticks = 2u;
    spec.stages[1].minimum_delay_ticks = 3u;
    spec.stages[1].maximum_delay_ticks = 3u;
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 6u) == 0);
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 7u) == 1);

    spec.stages[0].minimum_delay_ticks = 3u;
    spec.stages[0].maximum_delay_ticks = 4u;
    spec.stages[1].minimum_delay_ticks = 3u;
    spec.stages[1].maximum_delay_ticks = 4u;
    spec.stages[2].maximum_delay_ticks = 2u;
    assert(fi_trigger_rules_valid_sampled(&spec, 2u, 10u) == 0);
    assert(fi_trigger_rules_valid_sampled(&spec, 2u, 11u) == 1);
    spec.stages[2].maximum_delay_ticks = 1u;
    assert(fi_trigger_rules_valid_sampled(&spec, 2u, 11u) == 0);
    assert(fi_trigger_rules_valid_sampled(&spec, 0u, 11u) == 0);
    assert(fi_trigger_rules_valid_sampled(&spec, 2u, 0u) == 0);
    assert(fi_trigger_rules_valid_sampled(NULL, 1u, 10u) == 0);
}

static void test_invalid_samples_and_distinct_ids(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    pwm_node(&spec.nodes[0]);
    one_stage(&spec, 1u, 100u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 90u;
    sample.pwm_period_ticks = 90u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_FAULT);

    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_FAULT);

    assert(fi_trigger_rules_arm(&state, &spec, 100u) == 1);
    sample = empty_sample(1u, 99u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_FAULT);

    assert(fi_trigger_rules_feed(NULL, &sample) == FI_TRIGGER_RULE_FAULT);
    assert(fi_trigger_rules_feed(&state, NULL) == FI_TRIGGER_RULE_FAULT);
}

static void test_missing_input_never_matches_negation_stress(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;
    uint32_t index;

    pwm_node(&spec.nodes[0]);
    spec.nodes[1].kind = FI_TRIGGER_RULE_NOT;
    one_stage(&spec, 2u, 10000u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    for (index = 1u; index <= 10000u; ++index)
    {
        sample = empty_sample(index, index);
        assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    }
    assert(state.samples_seen == 10000u);
    sample = empty_sample(10001u, 10001u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_EXPIRED);
}

/* Pico stimulus and Board B observations, expressed in the units that Board A
   would pass to the portable core: TIM2 counts, SENSE mV, and caller ticks. */
static void test_mixed_bench_scenario(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    pwm_node(&spec.nodes[0]);
    sense_node(&spec.nodes[1]);
    spec.nodes[2].kind = FI_TRIGGER_RULE_AND;
    spec.nodes[3].kind = FI_TRIGGER_RULE_EVENT_MASK;
    spec.nodes[3].lower = 1u;
    spec.nodes[3].upper = 1u;
    sense_node(&spec.nodes[4]);
    spec.nodes[4].lower = 800u;
    spec.nodes[4].upper = 900u;
    spec.nodes[5].kind = FI_TRIGGER_RULE_OR;
    spec.nodes[6].kind = FI_TRIGGER_RULE_ELAPSED_RANGE;
    spec.nodes[6].lower = 15u;
    spec.nodes[6].upper = 40u;
    spec.nodes[7].kind = FI_TRIGGER_RULE_AND;
    pwm_node(&spec.nodes[8]);
    spec.nodes[8].lower = 88u;
    spec.nodes[8].upper = 92u;
    sense_node(&spec.nodes[9]);
    spec.nodes[9].lower = 1100u;
    spec.nodes[9].upper = 1300u;
    spec.nodes[10].kind = FI_TRIGGER_RULE_NOT;
    spec.nodes[11].kind = FI_TRIGGER_RULE_AND;
    spec.node_count = 12u;
    spec.stage_count = 3u;
    spec.stages[0].node_count = 3u;
    spec.stages[0].maximum_delay_ticks = 10u;
    spec.stages[1].first_node = 3u;
    spec.stages[1].node_count = 5u;
    spec.stages[1].minimum_delay_ticks = 5u;
    spec.stages[1].maximum_delay_ticks = 30u;
    spec.stages[2].first_node = 8u;
    spec.stages[2].node_count = 4u;
    spec.stages[2].minimum_delay_ticks = 3u;
    spec.stages[2].maximum_delay_ticks = 20u;
    assert(fi_trigger_rules_arm(&state, &spec, 1000u) == 1);

    sample = empty_sample(1u, 1004u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 260u;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.stage_index == 0u);

    sample = empty_sample(2u, 1005u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    sample.sense_mv = 1000u;
    sample.sense_age_ticks = 4u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.stage_index == 0u);

    sample = empty_sample(3u, 1006u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.stage_index == 1u);

    sample = empty_sample(4u, 1010u);
    sample.valid_mask = FI_TRIGGER_RULE_EVENTS_VALID;
    sample.event_bits = 1u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.stage_index == 1u);

    sample = empty_sample(5u, 1020u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 850u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.stage_index == 2u);

    sample = empty_sample(6u, 1022u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 90u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(7u, 1024u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 90u;
    sample.pwm_period_ticks = 251u;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_sense_geometry_and_gaps(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    spec.nodes[0].kind = FI_TRIGGER_RULE_SENSE_RISE;
    spec.nodes[0].lower = 90u;
    spec.nodes[0].upper = 110u;
    spec.nodes[0].auxiliary_lower = 1u;
    spec.nodes[0].auxiliary_upper = 3u;
    one_stage(&spec, 1u, 30u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 900u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    sample.sense_age_ticks = 1u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(5u, 5u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1100u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);

    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 900u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 7u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 8u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1100u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);

    spec.nodes[0].kind = FI_TRIGGER_RULE_SENSE_FALL;
    assert(fi_trigger_rules_arm(&state, &spec, UINT32_MAX - 2u) == 1);
    sample = empty_sample(UINT32_MAX, UINT32_MAX - 1u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(0u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1100u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_corrupted_expression_fails_closed(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    spec.nodes[0].kind = FI_TRIGGER_RULE_ELAPSED_RANGE;
    spec.nodes[0].upper = 10u;
    one_stage(&spec, 1u, 10u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    state.spec.nodes[0].kind = FI_TRIGGER_RULE_AND;
    sample = empty_sample(1u, 1u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_FAULT);

    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    state.spec.stages[0].first_node = FI_TRIGGER_RULE_MAX_NODES;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_FAULT);
}

static void test_negated_geometry_requires_fresh_pair(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    spec.nodes[0].kind = FI_TRIGGER_RULE_SENSE_FALL;
    spec.nodes[0].lower = 90u;
    spec.nodes[0].upper = 110u;
    spec.nodes[0].auxiliary_lower = 1u;
    spec.nodes[0].auxiliary_upper = 2u;
    spec.nodes[1].kind = FI_TRIGGER_RULE_NOT;
    one_stage(&spec, 2u, 5u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    sample.sense_age_ticks = 1u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1010u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_sense_run_requires_fresh_consecutive_observations(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    spec.nodes[0].kind = FI_TRIGGER_RULE_SENSE_RUN;
    spec.nodes[0].lower = 900u;
    spec.nodes[0].upper = 1100u;
    spec.nodes[0].auxiliary_lower = 3u;
    spec.nodes[0].auxiliary_upper = 2u;
    one_stage(&spec, 1u, 20u);
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 21u) == 1);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.run_seen[0] == 0u);
    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    sample.sense_age_ticks = 1u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.run_seen[0] == 0u);
    sample = empty_sample(5u, 5u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(6u, 6u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(7u, 7u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);

    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 5u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.run_seen[0] == 1u);
    sample = empty_sample(3u, 6u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 7u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);

    spec.nodes[1].kind = FI_TRIGGER_RULE_NOT;
    one_stage(&spec, 2u, 20u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_SENSE_VALID;
    sample.sense_mv = 1200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_pwm_run_and_mixed_period(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    spec.nodes[0].kind = FI_TRIGGER_RULE_PWM_HIGH_RUN;
    spec.nodes[0].lower = 80u;
    spec.nodes[0].upper = 90u;
    spec.nodes[0].auxiliary_lower = 3u;
    spec.nodes[0].auxiliary_upper = 1u;
    pwm_node(&spec.nodes[1]);
    spec.nodes[1].max_age_ticks = 0u;
    spec.nodes[2].kind = FI_TRIGGER_RULE_AND;
    one_stage(&spec, 3u, 20u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 270u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);

    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.run_seen[0] == 1u);
    sample = empty_sample(4u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(5u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 85u;
    sample.pwm_period_ticks = 251u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
}

static void test_pwm_geometry_directions_and_stale_baseline(void)
{
    const uint32_t kinds[4] = {FI_TRIGGER_RULE_PWM_HIGH_RISE, FI_TRIGGER_RULE_PWM_HIGH_FALL,
                               FI_TRIGGER_RULE_PWM_PERIOD_RISE, FI_TRIGGER_RULE_PWM_PERIOD_FALL};
    const uint32_t first_high[4] = {80u, 90u, 80u, 80u};
    const uint32_t second_high[4] = {90u, 80u, 80u, 80u};
    const uint32_t first_period[4] = {250u, 250u, 250u, 260u};
    const uint32_t second_period[4] = {250u, 250u, 260u, 250u};
    struct fi_trigger_rule_spec spec;
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;
    uint32_t index;

    for (index = 0u; index < 4u; ++index)
    {
        spec = empty_spec();
        spec.nodes[0].kind = kinds[index];
        spec.nodes[0].lower = 10u;
        spec.nodes[0].upper = 10u;
        spec.nodes[0].auxiliary_lower = 1u;
        spec.nodes[0].auxiliary_upper = 2u;
        one_stage(&spec, 1u, 10u);
        assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
        sample = empty_sample(1u, 1u);
        sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
        sample.pwm_high_ticks = first_high[index];
        sample.pwm_period_ticks = first_period[index];
        assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
        sample = empty_sample(2u, 2u);
        sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
        sample.pwm_high_ticks = second_high[index];
        sample.pwm_period_ticks = second_period[index];
        sample.pwm_age_ticks = 1u;
        assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
        sample = empty_sample(3u, 3u);
        sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
        sample.pwm_high_ticks = first_high[index];
        sample.pwm_period_ticks = first_period[index];
        assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
        sample = empty_sample(4u, 4u);
        sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
        sample.pwm_high_ticks = second_high[index];
        sample.pwm_period_ticks = second_period[index];
        assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);
    }
}

static void test_run_timing_admission_and_invalid_parameters(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();

    spec.nodes[0].kind = FI_TRIGGER_RULE_SENSE_RUN;
    spec.nodes[0].lower = 900u;
    spec.nodes[0].upper = 1100u;
    spec.nodes[0].auxiliary_lower = 4u;
    spec.nodes[0].auxiliary_upper = 1u;
    one_stage(&spec, 1u, 2u);
    assert(fi_trigger_rules_valid(&spec) == 1);
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 10u) == 0);
    spec.stages[0].maximum_delay_ticks = 3u;
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 3u) == 0);
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 4u) == 1);
    assert(fi_trigger_rules_valid_sampled(&spec, 2u, 10u) == 0);
    spec.nodes[0].auxiliary_lower = 5001u;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.nodes[0].auxiliary_lower = 4u;
    spec.nodes[0].auxiliary_upper = 0u;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.nodes[0].auxiliary_upper = 1u;
    spec.nodes[1].kind = FI_TRIGGER_RULE_ELAPSED_RANGE;
    spec.nodes[1].upper = 10u;
    spec.nodes[2].kind = FI_TRIGGER_RULE_OR;
    one_stage(&spec, 3u, 3u);
    assert(fi_trigger_rules_valid_sampled(&spec, 2u, 10u) == 1);
    spec.nodes[2].kind = FI_TRIGGER_RULE_AND;
    assert(fi_trigger_rules_valid_sampled(&spec, 2u, 10u) == 0);
}

static void test_pwm_duty_range_uses_one_complete_cycle(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    spec.nodes[0].kind = FI_TRIGGER_RULE_PWM_DUTY_RANGE;
    spec.nodes[0].lower = 5000u;
    spec.nodes[0].upper = 5000u;
    spec.nodes[0].max_age_ticks = 2u;
    sense_node(&spec.nodes[1]);
    spec.nodes[2].kind = FI_TRIGGER_RULE_AND;
    one_stage(&spec, 3u, 20u);
    assert(fi_trigger_rules_valid(&spec) == 1);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);

    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 101u;
    sample.pwm_period_ticks = 200u;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);

    sample = empty_sample(2u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 100u;
    sample.pwm_period_ticks = 200u;
    sample.pwm_age_ticks = 3u;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);

    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    sample.pwm_high_ticks = 123u;
    sample.pwm_period_ticks = 246u;
    sample.pwm_age_ticks = 2u;
    sample.sense_mv = 1000u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);

    spec.nodes[0].upper = 10001u;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.nodes[0].upper = 5000u;
    spec.nodes[0].auxiliary_lower = 1u;
    assert(fi_trigger_rules_valid(&spec) == 0);
}

static void test_pwm_duty_run_is_sampled_and_resets(void)
{
    struct fi_trigger_rule_spec spec = empty_spec();
    struct fi_trigger_rule_state state;
    struct fi_trigger_rule_sample sample;

    spec.nodes[0].kind = FI_TRIGGER_RULE_PWM_DUTY_RUN;
    spec.nodes[0].lower = 5000u;
    spec.nodes[0].upper = 5000u;
    spec.nodes[0].auxiliary_lower = 3u;
    spec.nodes[0].auxiliary_upper = 1u;
    one_stage(&spec, 1u, 20u);
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 2u) == 0);
    assert(fi_trigger_rules_valid_sampled(&spec, 1u, 3u) == 1);
    assert(fi_trigger_rules_valid_sampled(&spec, 2u, 20u) == 0);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);

    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 100u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.run_seen[0] == 0u);
    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 100u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 100u;
    sample.pwm_period_ticks = 200u;
    sample.pwm_age_ticks = 1u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.run_seen[0] == 0u);
    sample = empty_sample(5u, 5u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 100u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(6u, 6u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 150u;
    sample.pwm_period_ticks = 300u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(7u, 7u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 125u;
    sample.pwm_period_ticks = 250u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);

    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 100u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 100u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    assert(state.run_seen[0] == 1u);

    spec.nodes[1].kind = FI_TRIGGER_RULE_NOT;
    one_stage(&spec, 2u, 20u);
    assert(fi_trigger_rules_arm(&state, &spec, 0u) == 1);
    sample = empty_sample(1u, 1u);
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(2u, 2u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 101u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(3u, 3u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 101u;
    sample.pwm_period_ticks = 200u;
    sample.pwm_age_ticks = 1u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(4u, 4u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 101u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(5u, 5u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 101u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_WAIT);
    sample = empty_sample(6u, 6u);
    sample.valid_mask = FI_TRIGGER_RULE_PWM_VALID;
    sample.pwm_high_ticks = 101u;
    sample.pwm_period_ticks = 200u;
    assert(fi_trigger_rules_feed(&state, &sample) == FI_TRIGGER_RULE_MATCH);

    spec.nodes[0].upper = 10001u;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.nodes[0].upper = 5000u;
    spec.nodes[0].auxiliary_lower = 1u;
    assert(fi_trigger_rules_valid(&spec) == 0);
    spec.nodes[0].auxiliary_lower = 3u;
    spec.nodes[0].max_age_ticks = 1u;
    assert(fi_trigger_rules_valid(&spec) == 0);
}

static void test_first_stage_edge_needs_baseline_feed(void)
{
    const uint32_t kinds[6] = {FI_TRIGGER_RULE_SENSE_RISE,      FI_TRIGGER_RULE_SENSE_FALL,
                               FI_TRIGGER_RULE_PWM_HIGH_RISE,   FI_TRIGGER_RULE_PWM_HIGH_FALL,
                               FI_TRIGGER_RULE_PWM_PERIOD_RISE, FI_TRIGGER_RULE_PWM_PERIOD_FALL};
    struct fi_trigger_rule_spec spec;
    uint32_t index;

    for (index = 0u; index < 6u; ++index)
    {
        spec = empty_spec();
        spec.nodes[0].kind = kinds[index];
        spec.nodes[0].lower = 1u;
        spec.nodes[0].upper = 1u;
        spec.nodes[0].auxiliary_lower = 1u;
        spec.nodes[0].auxiliary_upper = 1u;
        one_stage(&spec, 1u, 0u);
        assert(fi_trigger_rules_valid(&spec) == 1);
        assert(fi_trigger_rules_valid_sampled(&spec, 1u, 10u) == 0);
        spec.stages[0].maximum_delay_ticks = 1u;
        assert(fi_trigger_rules_valid_sampled(&spec, 1u, 2u) == 1);
        spec.stages[0].minimum_delay_ticks = 1u;
        assert(fi_trigger_rules_valid_sampled(&spec, 1u, 2u) == 1);
    }
}

int main(void)
{
    test_mixed_and_freshness();
    test_missing_not_stays_unknown();
    test_boolean_truth_table();
    test_ordered_stages_and_wrap();
    test_timeout_and_event_bits();
    test_invalid_programs();
    test_sampled_stage_admission();
    test_invalid_samples_and_distinct_ids();
    test_missing_input_never_matches_negation_stress();
    test_mixed_bench_scenario();
    test_sense_geometry_and_gaps();
    test_corrupted_expression_fails_closed();
    test_negated_geometry_requires_fresh_pair();
    test_sense_run_requires_fresh_consecutive_observations();
    test_pwm_run_and_mixed_period();
    test_pwm_geometry_directions_and_stale_baseline();
    test_run_timing_admission_and_invalid_parameters();
    test_pwm_duty_range_uses_one_complete_cycle();
    test_pwm_duty_run_is_sampled_and_resets();
    test_first_stage_edge_needs_baseline_feed();
    return 0;
}
