#include "fi_response_rules.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const struct fi_response_baseline no_baseline = {0u, 0u};
static const struct fi_response_baseline sense_baseline = {1000u, 1u};
static const struct fi_response_baseline invalid_baseline = {1u, 0u};

static void empty_spec(struct fi_response_spec *spec, uint32_t nodes, uint32_t start_ms,
                       uint32_t end_ms, uint32_t timeout_ms)
{
    (void)memset(spec, 0, sizeof(*spec));
    spec->node_count = nodes;
    spec->window_start_ms = start_ms;
    spec->window_end_ms = end_ms;
    spec->timeout_ms = timeout_ms;
}

static struct fi_response_sample sample_at(uint32_t id, uint32_t now_ms, uint32_t valid_mask,
                                           uint32_t sense_mv, uint32_t pa10_high)
{
    struct fi_response_sample sample;

    sample.sample_id = id;
    sample.now_ms = now_ms;
    sample.valid_mask = valid_mask;
    sample.sense_mv = sense_mv;
    sample.pa10_high = pa10_high;
    return sample;
}

static void baseline_delta_and_digital_window(void)
{
    struct fi_response_spec spec;
    struct fi_response_state state;
    struct fi_response_sample sample;

    empty_spec(&spec, 5u, 2u, 5u, 6u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_DELTA;
    spec.nodes[0].lower = -150;
    spec.nodes[0].upper = -50;
    spec.nodes[1].kind = (uint32_t)FI_RESPONSE_PA10_LEVEL;
    spec.nodes[1].lower = 0;
    spec.nodes[2].kind = (uint32_t)FI_RESPONSE_AND;
    spec.nodes[3].kind = (uint32_t)FI_RESPONSE_ELAPSED_RANGE;
    spec.nodes[3].lower = 3;
    spec.nodes[3].upper = 5;
    spec.nodes[4].kind = (uint32_t)FI_RESPONSE_AND;
    assert(fi_response_rules_valid_sampled(&spec, 1u) == 1);
    assert(fi_response_rules_arm(&state, &spec, &sense_baseline, 100u) == 1);
    sample = sample_at(1u, 101u, FI_RESPONSE_SENSE_VALID | FI_RESPONSE_PA10_VALID, 900u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(2u, 102u, FI_RESPONSE_SENSE_VALID | FI_RESPONSE_PA10_VALID, 900u, 1u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(3u, 103u, FI_RESPONSE_SENSE_VALID | FI_RESPONSE_PA10_VALID, 900u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_MATCH);
    assert(state.samples_seen == 3u);
    sample = sample_at(4u, 104u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_MATCH);
}

static void missing_is_unknown_even_under_not(void)
{
    struct fi_response_spec spec;
    struct fi_response_state state;
    struct fi_response_sample sample;

    empty_spec(&spec, 2u, 0u, 4u, 5u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[0].lower = 900;
    spec.nodes[0].upper = 1100;
    spec.nodes[1].kind = (uint32_t)FI_RESPONSE_NOT;
    assert(fi_response_rules_arm(&state, &spec, &no_baseline, 0u) == 1);
    sample = sample_at(1u, 0u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(2u, 1u, FI_RESPONSE_SENSE_VALID, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(3u, 2u, FI_RESPONSE_SENSE_VALID, 1300u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_MATCH);

    empty_spec(&spec, 3u, 0u, 4u, 5u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[0].lower = 900;
    spec.nodes[0].upper = 1100;
    spec.nodes[1].kind = (uint32_t)FI_RESPONSE_PA10_LEVEL;
    spec.nodes[1].lower = 1;
    spec.nodes[2].kind = (uint32_t)FI_RESPONSE_OR;
    assert(fi_response_rules_arm(&state, &spec, &no_baseline, 0u) == 1);
    sample = sample_at(1u, 0u, FI_RESPONSE_PA10_VALID, 0u, 1u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_MATCH);
}

static void consecutive_run_resets_on_missing_and_id_gap(void)
{
    struct fi_response_spec spec;
    struct fi_response_state state;
    struct fi_response_sample sample;

    empty_spec(&spec, 1u, 1u, 7u, 8u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RUN;
    spec.nodes[0].lower = 900;
    spec.nodes[0].upper = 1100;
    spec.nodes[0].run_length = 3u;
    spec.nodes[0].maximum_gap_ms = 1u;
    assert(fi_response_rules_valid_sampled(&spec, 1u) == 1);
    assert(fi_response_rules_arm(&state, &spec, &sense_baseline, 0u) == 1);
    sample = sample_at(1u, 1u, FI_RESPONSE_SENSE_VALID, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(2u, 2u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(3u, 3u, FI_RESPONSE_SENSE_VALID, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(5u, 4u, FI_RESPONSE_SENSE_VALID, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(6u, 5u, FI_RESPONSE_SENSE_VALID, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(7u, 6u, FI_RESPONSE_SENSE_VALID, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_MATCH);

    spec.window_end_ms = 2u;
    spec.timeout_ms = 3u;
    assert(fi_response_rules_valid_sampled(&spec, 1u) == 0);
}

static void faults_timeouts_and_wrap(void)
{
    struct fi_response_spec spec;
    struct fi_response_state state;
    struct fi_response_sample sample;

    empty_spec(&spec, 1u, 0u, 2u, 3u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_ELAPSED_RANGE;
    spec.nodes[0].lower = 2;
    spec.nodes[0].upper = 2;
    assert(fi_response_rules_arm(&state, &spec, &no_baseline, UINT32_MAX - 1u) == 1);
    sample = sample_at(UINT32_MAX, UINT32_MAX, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(0u, 0u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_MATCH);

    assert(fi_response_rules_arm(&state, &spec, &no_baseline, 0u) == 1);
    sample = sample_at(1u, 1u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(2u, 3u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_EXPIRED);

    assert(fi_response_rules_arm(&state, &spec, &no_baseline, 0u) == 1);
    sample = sample_at(1u, 1u, FI_RESPONSE_SENSE_VALID, 7201u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_FAULT);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_FAULT);
    assert(fi_response_rules_arm(&state, &spec, &no_baseline, 0u) == 1);
    sample = sample_at(1u, 1u, 0u, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_FAULT);
    assert(fi_response_rules_arm(&state, &spec, &no_baseline, 0u) == 1);
    sample = sample_at(1u, 1u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_FAULT);
    assert(fi_response_rules_feed(NULL, &sample) == FI_RESPONSE_FAULT);
}

static void invalid_programs(void)
{
    struct fi_response_spec spec;
    struct fi_response_state state;
    struct fi_response_sample sample;

    empty_spec(&spec, 1u, 0u, 5u, 5u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[0].lower = 0;
    spec.nodes[0].upper = 7200;
    assert(fi_response_rules_valid(&spec) == 0);
    spec.window_end_ms = 4u;
    assert(fi_response_rules_valid(&spec) == 1);
    assert(fi_response_rules_arm(&state, &spec, &invalid_baseline, 0u) == 0);
    spec.nodes[0].upper = 7201;
    assert(fi_response_rules_valid(&spec) == 0);
    spec.nodes[0].upper = 7200;
    spec.nodes[1].kind = (uint32_t)FI_RESPONSE_PA10_LEVEL;
    assert(fi_response_rules_valid(&spec) == 0);
    spec.nodes[1].kind = 0u;
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_NOT;
    assert(fi_response_rules_valid(&spec) == 0);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_DELTA;
    spec.nodes[0].lower = -7201;
    spec.nodes[0].upper = 0;
    assert(fi_response_rules_valid(&spec) == 0);
    spec.nodes[0].lower = -100;
    spec.nodes[0].upper = 100;
    assert(fi_response_rules_valid(&spec) == 1);
    assert(fi_response_rules_valid_sampled(&spec, 0u) == 0);
    assert(fi_response_rules_arm(&state, &spec, &sense_baseline, 0u) == 1);
    state.spec.nodes[0].lower = -7201;
    sample = sample_at(1u, 1u, FI_RESPONSE_SENSE_VALID, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_FAULT);
}

static void external_sense_success_proof(void)
{
    struct fi_response_spec spec;
    struct fi_response_state state;
    struct fi_response_sample sample;

    empty_spec(&spec, 1u, 0u, 4u, 5u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_ELAPSED_RANGE;
    spec.nodes[0].lower = 1;
    spec.nodes[0].upper = 3;
    assert(fi_response_rules_valid_sampled(&spec, 1u) == 1);
    assert(fi_response_rules_external_sense_guarded(&spec) == 0);

    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[0].lower = 900;
    spec.nodes[0].upper = 1100;
    assert(fi_response_rules_external_sense_guarded(&spec) == 1);

    empty_spec(&spec, 3u, 0u, 4u, 5u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[0].lower = 900;
    spec.nodes[0].upper = 1100;
    spec.nodes[1].kind = (uint32_t)FI_RESPONSE_ELAPSED_RANGE;
    spec.nodes[1].lower = 1;
    spec.nodes[1].upper = 3;
    spec.nodes[2].kind = (uint32_t)FI_RESPONSE_OR;
    assert(fi_response_rules_valid_sampled(&spec, 1u) == 1);
    assert(fi_response_rules_external_sense_guarded(&spec) == 0);

    spec.nodes[2].kind = (uint32_t)FI_RESPONSE_AND;
    assert(fi_response_rules_external_sense_guarded(&spec) == 1);
    assert(fi_response_rules_arm(&state, &spec, &no_baseline, 0u) == 1);
    sample = sample_at(1u, 2u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(2u, 3u, FI_RESPONSE_SENSE_VALID, 1000u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_MATCH);

    spec.nodes[1].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[1].lower = 1200;
    spec.nodes[1].upper = 1400;
    spec.nodes[2].kind = (uint32_t)FI_RESPONSE_OR;
    assert(fi_response_rules_external_sense_guarded(&spec) == 1);
    assert(fi_response_rules_arm(&state, &spec, &no_baseline, 0u) == 1);
    sample = sample_at(1u, 1u, 0u, 0u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_WAIT);
    sample = sample_at(2u, 2u, FI_RESPONSE_SENSE_VALID, 1300u, 0u);
    assert(fi_response_rules_feed(&state, &sample) == FI_RESPONSE_MATCH);

    empty_spec(&spec, 2u, 0u, 4u, 5u);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    spec.nodes[0].lower = 900;
    spec.nodes[0].upper = 1100;
    spec.nodes[1].kind = (uint32_t)FI_RESPONSE_NOT;
    assert(fi_response_rules_external_sense_guarded(&spec) == 1);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_ELAPSED_RANGE;
    spec.nodes[0].lower = 1;
    spec.nodes[0].upper = 3;
    assert(fi_response_rules_external_sense_guarded(&spec) == 0);
    spec.nodes[0].kind = (uint32_t)FI_RESPONSE_PA10_LEVEL;
    spec.nodes[0].lower = 1;
    spec.nodes[0].upper = 0;
    assert(fi_response_rules_external_sense_guarded(&spec) == 0);
    spec.nodes[0].lower = 2;
    assert(fi_response_rules_external_sense_guarded(&spec) == 0);
    assert(fi_response_rules_external_sense_guarded(NULL) == 0);
}

int main(void)
{
    baseline_delta_and_digital_window();
    missing_is_unknown_even_under_not();
    consecutive_run_resets_on_missing_and_id_gap();
    faults_timeouts_and_wrap();
    invalid_programs();
    external_sense_success_proof();
    (void)puts("fi_response_rules C89 tests passed");
    return 0;
}
