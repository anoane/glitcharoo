#include "fi_campaign.h"
#include "fi_shape_sweep.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

struct provider_fixture
{
    struct fi_shape_sweep sweep;
    uint64_t fingerprints[8];
    uint32_t fail_index;
    uint32_t invalid_index;
    uint32_t get_calls;
};

struct campaign_fixture
{
    struct fi_log_record records[32];
    uint32_t record_count;
    uint32_t safe_count;
    uint32_t start_count;
    uint32_t poll_count;
    uint32_t point_counts[8];
    uint32_t periods_ns[8];
    uint32_t selected_attempt;
    uint32_t match_attempt;
};

static int provider_get(void *context, uint32_t index, struct fi_plan *plan)
{
    struct provider_fixture *fixture = (struct provider_fixture *)context;
    struct fi_shape_sweep_candidate candidate;

    fixture->get_calls += 1u;
    if (index == fixture->fail_index ||
        fi_shape_sweep_get(&fixture->sweep, index, &candidate) != FI_SHAPE_SWEEP_OK)
    {
        return 0;
    }
    *plan = candidate.plan;
    if (index == fixture->invalid_index)
    {
        plan->baseline = 4095;
    }
    return 1;
}

static void output_safe(void *context)
{
    struct campaign_fixture *fixture = (struct campaign_fixture *)context;
    fixture->safe_count += 1u;
}

static int output_safe_confirm(void *context)
{
    (void)context;
    return 1;
}

static int append_record(void *context, const struct fi_log_record *record)
{
    struct campaign_fixture *fixture = (struct campaign_fixture *)context;

    if (fixture->record_count >= 32u)
    {
        return 0;
    }
    fixture->records[fixture->record_count] = *record;
    fixture->record_count += 1u;
    return 1;
}

static int start_plan(void *context, const struct fi_plan *plan, uint32_t attempt)
{
    struct campaign_fixture *fixture = (struct campaign_fixture *)context;

    assert(attempt == fixture->start_count && attempt < 8u);
    assert(plan->trigger == (uint32_t)FI_TRIGGER_RULE);
    assert(plan->point_count <= FI_MAX_POINTS);
    fixture->point_counts[attempt] = plan->point_count;
    fixture->periods_ns[attempt] = plan->period_ns;
    fixture->selected_attempt = attempt;
    fixture->start_count += 1u;
    return 1;
}

static int poll_response(void *context, struct fi_observation *observation)
{
    struct campaign_fixture *fixture = (struct campaign_fixture *)context;
    uint32_t packed = 1000u | (1200u << 13u);

    fixture->poll_count += 1u;
    if (fixture->selected_attempt == fixture->match_attempt)
    {
        packed |= FI_RESPONSE_RESULT_MATCH_BIT;
    }
    observation->kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    observation->valid = 1u;
    observation->value = (int32_t)packed;
    return 1;
}

static void fixture_init(struct provider_fixture *source, struct campaign_fixture *backend,
                         struct fi_campaign_plan_provider *provider, struct fi_predicate *predicate,
                         struct fi_campaign_options *options, struct fi_campaign_io *io)
{
    struct fi_shape_spec base;
    struct fi_capability capability;
    struct fi_shape_sweep_axis axes[3];
    struct fi_shape_sweep_ram_budget budget;

    (void)memset(source, 0, sizeof *source);
    (void)memset(backend, 0, sizeof *backend);
    (void)memset(provider, 0, sizeof *provider);
    (void)memset(predicate, 0, sizeof *predicate);
    (void)memset(options, 0, sizeof *options);
    (void)memset(io, 0, sizeof *io);
    (void)memset(&base, 0, sizeof base);
    (void)memset(&capability, 0, sizeof capability);
    base.kind = (uint32_t)FI_SHAPE_RAMP;
    base.trigger = (uint32_t)FI_TRIGGER_RULE;
    base.baseline_code = 2048;
    base.delta_code = -100;
    base.delay_us = 351u;
    base.offset_us = -60;
    base.width_us = 200u;
    base.gap_us = 150u;
    base.pulse_count = 2u;
    base.burst_count = 1u;
    base.lease_ms = 100u;
    base.max_lateness_us = 9u;
    base.steps = 2u;
    capability.mode = (uint32_t)FI_MODE_PWM_DUTY;
    capability.quantum_ns = 1000u;
    capability.min_dwell_ns = 20000u;
    capability.max_delay_ns = 58000000u;
    capability.max_period_ns = 59000000u;
    capability.max_count = 8u;
    capability.max_total_ns = 59000000u;
    capability.value_min = 1;
    capability.value_max = 4094;
    capability.allow_negative_offset = 1u;
    axes[0].field = (uint32_t)FI_SHAPE_SWEEP_KIND;
    axes[0].anchor_index = 0u;
    axes[0].first = 2;
    axes[0].step = 1;
    axes[0].choices = 2u;
    axes[1].field = (uint32_t)FI_SHAPE_SWEEP_WIDTH_US;
    axes[1].anchor_index = 0u;
    axes[1].first = 200;
    axes[1].step = 40;
    axes[1].choices = 2u;
    axes[2].field = (uint32_t)FI_SHAPE_SWEEP_PULSE_COUNT;
    axes[2].anchor_index = 0u;
    axes[2].first = 2;
    axes[2].step = 1;
    axes[2].choices = 2u;
    budget.capacity = 128u;
    budget.used = 0u;
    budget.config_records = 64u;
    assert(fi_shape_sweep_init(&source->sweep, &base, &capability, axes, 3u, &budget) ==
           FI_SHAPE_SWEEP_OK);
    source->fail_index = UINT32_MAX;
    source->invalid_index = UINT32_MAX;
    provider->source_context = source;
    provider->get = provider_get;
    provider->capability = capability;
    provider->total = source->sweep.total;
    provider->fingerprints = source->fingerprints;
    provider->fingerprint_capacity = 8u;
    predicate->kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    predicate->mask = FI_RESPONSE_RESULT_MATCH_BIT;
    predicate->expected = (int32_t)FI_RESPONSE_RESULT_MATCH_BIT;
    options->cooldown_ms = 1u;
    options->trigger_timeout_ms = 20u;
    options->journal_free_slots = 64u;
    options->initial_sequence = 64u;
    io->safe = output_safe;
    io->safe_confirm = output_safe_confirm;
    io->append = append_record;
    io->start = start_plan;
    io->poll = poll_response;
    backend->match_attempt = UINT32_MAX;
}

static void run_to_terminal(struct fi_campaign *campaign)
{
    uint32_t now_ms;

    for (now_ms = 0u; now_ms < 100u && (campaign->state == (uint32_t)FI_CAMPAIGN_WAIT ||
                                        campaign->state == (uint32_t)FI_CAMPAIGN_ACTIVE);
         ++now_ms)
    {
        assert(fi_campaign_poll(campaign, now_ms) == FI_CAMPAIGN_OK);
    }
    assert(campaign->state != (uint32_t)FI_CAMPAIGN_WAIT &&
           campaign->state != (uint32_t)FI_CAMPAIGN_ACTIVE);
}

static void found_and_exhausted(void)
{
    struct provider_fixture source;
    struct campaign_fixture backend;
    struct fi_campaign_plan_provider provider;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fi_campaign campaign = {0};

    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    backend.match_attempt = 3u;
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(source.get_calls == 8u);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    run_to_terminal(&campaign);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS && campaign.attempt == 3u);
    assert(backend.start_count == 4u && source.get_calls == 12u);
    assert(backend.point_counts[0] == 5u && backend.point_counts[1] == 9u);
    assert(backend.point_counts[2] == 5u && backend.point_counts[3] == 9u);
    assert(backend.periods_ns[0] == 550000u && backend.periods_ns[2] == 630000u);
    assert(backend.records[0].event == (uint32_t)FI_LOG_CAMPAIGN);
    assert(backend.records[0].data0 == 8u &&
           backend.records[0].data1 == (uint32_t)FI_MODE_PWM_DUTY);
    assert(backend.records[backend.record_count - 1u].event == (uint32_t)FI_LOG_TERMINAL);
    assert(backend.records[backend.record_count - 1u].flags == (uint32_t)FI_CAMPAIGN_SUCCESS);

    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    run_to_terminal(&campaign);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_EXHAUSTED && campaign.attempt == 8u);
    assert(backend.start_count == 8u && backend.record_count == 18u);
    assert(backend.point_counts[4] == 8u && backend.point_counts[5] == 14u);
}

static void cancel_and_provider_failure(void)
{
    struct provider_fixture source;
    struct campaign_fixture backend;
    struct fi_campaign_plan_provider provider;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fi_campaign campaign = {0};

    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_cancel(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_CANCELLED);
    assert(backend.start_count == 1u && backend.records[2].event == (uint32_t)FI_LOG_ATTEMPT_ABORT);
    assert(backend.records[3].flags == (uint32_t)FI_CAMPAIGN_CANCELLED);
    assert(backend.safe_count >= 3u);

    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    source.fail_index = 2u;
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_BAD_PLAN);
    assert(backend.record_count == 0u && backend.start_count == 0u);

    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_OK);
    source.fail_index = 1u;
    assert(fi_campaign_poll(&campaign, 2u) == FI_CAMPAIGN_BAD_PLAN);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(backend.start_count == 1u && backend.record_count == 4u);
    assert(backend.safe_count >= 3u);
    assert(backend.records[3].event == (uint32_t)FI_LOG_TERMINAL);
    assert(backend.records[3].data1 == (uint32_t)FI_CAMPAIGN_BAD_PLAN);

    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    source.invalid_index = 0u;
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_BAD_PLAN);
    assert(backend.start_count == 0u && campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(backend.safe_count >= 2u);
    assert(backend.records[1].event == (uint32_t)FI_LOG_TERMINAL);

    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    source.sweep.base.baseline_code = 2047;
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_BAD_PLAN);
    assert(backend.start_count == 0u && campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(backend.safe_count >= 2u && backend.record_count == 2u);
    assert(backend.records[1].event == (uint32_t)FI_LOG_TERMINAL);
}

static void admission_limits(void)
{
    struct provider_fixture source;
    struct campaign_fixture backend;
    struct fi_campaign_plan_provider provider;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fi_campaign campaign = {0};

    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    provider.fingerprint_capacity = 7u;
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_BAD_PLAN);
    assert(source.get_calls == 0u);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    provider.fingerprint_capacity = 8u;
    options.journal_free_slots = 17u;
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_NO_LOG_SPACE);
    assert(source.get_calls == 0u && backend.start_count == 0u);

    options.journal_free_slots = 18u;
    options.initial_sequence = UINT32_MAX - 17u;
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_NO_LOG_SPACE);
    assert(source.get_calls == 0u);

    options.initial_sequence = UINT32_MAX - 18u;
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(source.get_calls == 8u);
}

static void active_reinit_is_rejected(void)
{
    struct provider_fixture source;
    struct campaign_fixture backend;
    struct fi_campaign_plan_provider provider;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fi_campaign campaign = {0};
    uint32_t safe_count;

    fixture_init(&source, &backend, &provider, &predicate, &options, &io);
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    safe_count = backend.safe_count;
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_ACTIVE);
    assert(fi_campaign_init_provider(&campaign, &provider, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_UNSAFE);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_ACTIVE && backend.safe_count == safe_count);
    assert(fi_campaign_cancel(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_CANCELLED);
    assert(backend.safe_count > safe_count);
}

int main(void)
{
    found_and_exhausted();
    cancel_and_provider_failure();
    admission_limits();
    active_reinit_is_rejected();
    return 0;
}
