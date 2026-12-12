#include "fi_campaign.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct fake_backend
{
    struct fi_campaign *campaign;
    struct fi_log_record records[16];
    uint32_t record_count;
    uint32_t safe_count;
    uint32_t start_count;
    uint32_t allow_safe;
    uint32_t allow_append;
    uint32_t allow_start;
    int32_t expected_offset_ns;
    int poll_status;
    uint32_t start_detail;
    uint32_t poll_detail;
    struct fi_observation observation;
};

static void fake_safe(void *context)
{
    struct fake_backend *backend;

    backend = (struct fake_backend *)context;
    backend->safe_count += 1u;
}

static int fake_safe_confirm(void *context)
{
    struct fake_backend *backend;

    backend = (struct fake_backend *)context;
    return backend->allow_safe != 0u;
}

static int fake_append(void *context, const struct fi_log_record *record)
{
    struct fake_backend *backend;

    backend = (struct fake_backend *)context;
    if ((backend->allow_append == 0u) || (backend->record_count >= 16u))
    {
        return 0;
    }
    backend->records[backend->record_count] = *record;
    backend->record_count += 1u;
    return 1;
}

static int fake_start(void *context, const struct fi_plan *plan, uint32_t attempt)
{
    struct fake_backend *backend;

    backend = (struct fake_backend *)context;
    assert(plan->mode == (uint32_t)FI_MODE_PWM_DUTY);
    assert(plan->offset_ns == backend->expected_offset_ns);
    assert(attempt == backend->start_count);
    backend->start_count += 1u;
    if (backend->start_detail != 0u)
    {
        assert(fi_campaign_set_backend_detail(backend->campaign, backend->start_detail) == 1);
    }
    return backend->allow_start != 0u;
}

static int fake_poll(void *context, struct fi_observation *observation)
{
    struct fake_backend *backend;

    backend = (struct fake_backend *)context;
    if (backend->poll_detail != 0u)
    {
        assert(fi_campaign_set_backend_detail(backend->campaign, backend->poll_detail) == 1);
    }
    *observation = backend->observation;
    return backend->poll_status;
}

static void fixture(struct fi_sweep *sweep, struct fi_predicate *predicate,
                    struct fi_campaign_options *options, struct fi_campaign_io *io,
                    struct fake_backend *backend)
{
    struct fi_plan plan;
    struct fi_capability capability;
    struct fi_sweep_axis axis;

    (void)memset(&plan, 0, sizeof(plan));
    (void)memset(&capability, 0, sizeof(capability));
    (void)memset(&axis, 0, sizeof(axis));
    (void)memset(predicate, 0, sizeof(*predicate));
    (void)memset(options, 0, sizeof(*options));
    (void)memset(io, 0, sizeof(*io));
    (void)memset(backend, 0, sizeof(*backend));
    plan.version = FI_PLAN_VERSION;
    plan.mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan.trigger = (uint32_t)FI_TRIGGER_TIMER;
    plan.baseline = 2048;
    plan.delay_ns = 1000u;
    plan.period_ns = 2000u;
    plan.count = 1u;
    plan.lease_ns = 1000000u;
    plan.point_count = 1u;
    plan.points[0].delta = -50;
    capability.mode = plan.mode;
    capability.quantum_ns = 100u;
    capability.min_dwell_ns = 100u;
    capability.max_delay_ns = 10000u;
    capability.max_period_ns = 10000u;
    capability.max_count = 20u;
    capability.max_total_ns = 100000u;
    capability.value_min = 128;
    capability.value_max = 3967;
    axis.field = (uint32_t)FI_SWEEP_DELAY_NS;
    axis.first = 1000;
    axis.step = 100;
    axis.choices = 2u;
    assert(fi_sweep_init(sweep, &plan, &capability, &axis, 1u) == FI_SWEEP_OK);
    predicate->kind = (uint32_t)FI_OBS_PROTOCOL_CODE;
    predicate->expected = 7;
    options->cooldown_ms = 100u;
    options->trigger_timeout_ms = 10u;
    options->journal_free_slots = 6u;
    io->safe = fake_safe;
    io->safe_confirm = fake_safe_confirm;
    io->append = fake_append;
    io->start = fake_start;
    io->poll = fake_poll;
    backend->allow_safe = 1u;
    backend->allow_append = 1u;
    backend->allow_start = 1u;
    backend->observation.kind = (uint32_t)FI_OBS_PROTOCOL_CODE;
    backend->observation.valid = 1u;
}

static void match_and_cooldown(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};

    fixture(&sweep, &predicate, &options, &io, &backend);
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(backend.start_count == 1u);
    assert(backend.records[1].event == (uint32_t)FI_LOG_ATTEMPT_START);
    backend.poll_status = 1;
    backend.observation.value = 6;
    assert(fi_campaign_poll(&campaign, 2u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_WAIT);
    assert(backend.records[2].flags == 2u);
    assert(fi_campaign_poll(&campaign, 101u) == FI_CAMPAIGN_OK);
    assert(backend.start_count == 1u);
    assert(fi_campaign_poll(&campaign, 102u) == FI_CAMPAIGN_OK);
    assert(backend.start_count == 2u);
    backend.observation.value = 7;
    assert(fi_campaign_poll(&campaign, 103u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
    assert(backend.record_count == 6u);
    assert(backend.records[4].flags == 3u);
    assert(backend.records[5].event == (uint32_t)FI_LOG_TERMINAL);
    assert(backend.safe_count >= 4u);
    assert(fi_campaign_poll(&campaign, 1000u) == FI_CAMPAIGN_OK);
    assert(backend.start_count == 2u);
}

static void rejected_admission_cannot_begin(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};

    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    fixture(&sweep, &predicate, &options, &io, &backend);
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    options.journal_free_slots = 0u;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_NO_LOG_SPACE);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    assert(backend.safe_count == 0u && backend.record_count == 0u);
}

static void active_reinit_is_rejected(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};
    uint32_t safe_count;

    fixture(&sweep, &predicate, &options, &io, &backend);
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    safe_count = backend.safe_count;
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_ACTIVE);
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_UNSAFE);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_ACTIVE && backend.safe_count == safe_count);
    assert(fi_campaign_cancel(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_CANCELLED);
    assert(backend.safe_count > safe_count);
}

static void timeout_and_failure(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};

    fixture(&sweep, &predicate, &options, &io, &backend);
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 12u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(backend.records[2].event == (uint32_t)FI_LOG_ATTEMPT_ABORT);
    assert(backend.records[3].event == (uint32_t)FI_LOG_TERMINAL);
    fixture(&sweep, &predicate, &options, &io, &backend);
    backend.allow_start = 0u;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(backend.records[2].event == (uint32_t)FI_LOG_ATTEMPT_ABORT);
}

static void guard_and_cancel(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};

    fixture(&sweep, &predicate, &options, &io, &backend);
    options.journal_free_slots = 5u;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_NO_LOG_SPACE);
    options.journal_free_slots = 6u;
    backend.allow_safe = 0u;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_UNSAFE);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    fixture(&sweep, &predicate, &options, &io, &backend);
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_cancel(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_CANCELLED);
    assert(backend.records[2].event == (uint32_t)FI_LOG_ATTEMPT_ABORT);
    assert(backend.records[3].event == (uint32_t)FI_LOG_TERMINAL);
}

static void analog_predicate_modes(void)
{
    static const uint32_t modes[5] = {0u, (uint32_t)FI_ANALOG_INSIDE, (uint32_t)FI_ANALOG_OUTSIDE,
                                      (uint32_t)FI_ANALOG_AT_LEAST, (uint32_t)FI_ANALOG_AT_MOST};
    static const int32_t matching_values[5] = {1000, 1000, 800, 1200, 800};
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};
    uint32_t index;

    for (index = 0u; index < 5u; ++index)
    {
        fixture(&sweep, &predicate, &options, &io, &backend);
        predicate.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
        predicate.mask = modes[index];
        predicate.minimum = 900;
        predicate.maximum = 1100;
        backend.observation.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
        backend.observation.value = matching_values[index];
        backend.poll_status = 1;
        assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
               FI_CAMPAIGN_OK);
        assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
        assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
        assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_OK);
        assert(campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
        assert(backend.records[2].flags == 3u);
    }
    fixture(&sweep, &predicate, &options, &io, &backend);
    predicate.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
    predicate.mask = (uint32_t)FI_ANALOG_OUTSIDE;
    predicate.minimum = 900;
    predicate.maximum = 1100;
    backend.observation.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
    backend.observation.value = 1000;
    backend.poll_status = 1;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_WAIT);
    assert(backend.records[2].flags == 2u);
    assert(fi_campaign_cancel(&campaign, 2u) == FI_CAMPAIGN_OK);
    fixture(&sweep, &predicate, &options, &io, &backend);
    predicate.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
    predicate.mask = 5u;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_BAD_ARGUMENT);
}

static void offset_sweep_stops_on_outside_response(void)
{
    struct fi_sweep sweep;
    struct fi_plan base;
    struct fi_capability capability;
    struct fi_sweep_axis axis;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};

    fixture(&sweep, &predicate, &options, &io, &backend);
    base = sweep.base;
    capability = sweep.capability;
    (void)memset(&axis, 0, sizeof(axis));
    axis.field = (uint32_t)FI_SWEEP_OFFSET_NS;
    axis.first = 0;
    axis.step = 200;
    axis.choices = 2u;
    assert(fi_sweep_init(&sweep, &base, &capability, &axis, 1u) == FI_SWEEP_OK);
    predicate.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
    predicate.mask = (uint32_t)FI_ANALOG_OUTSIDE;
    predicate.minimum = 900;
    predicate.maximum = 1100;
    backend.observation.kind = (uint32_t)FI_OBS_ANALOG_RANGE;
    backend.observation.value = 1000;
    backend.poll_status = 1;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_WAIT);
    backend.expected_offset_ns = 200;
    assert(fi_campaign_poll(&campaign, 101u) == FI_CAMPAIGN_OK);
    backend.observation.value = 1200;
    assert(fi_campaign_poll(&campaign, 102u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
    assert(campaign.attempt == 1u);
    assert(backend.records[2].flags == 2u);
    assert(backend.records[4].flags == 3u);
}

static void response_rule_result_preserves_sense(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};
    uint32_t packed;

    fixture(&sweep, &predicate, &options, &io, &backend);
    predicate.kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    predicate.mask = FI_RESPONSE_RESULT_MATCH_BIT;
    predicate.expected = (int32_t)FI_RESPONSE_RESULT_MATCH_BIT;
    backend.observation.kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    packed = 1000u | (1300u << 13u) | FI_RESPONSE_RESULT_MATCH_BIT;
    backend.observation.value = (int32_t)packed;
    backend.poll_status = 1;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
    assert(backend.records[2].data0 == (uint32_t)FI_OBS_RESPONSE_RULE);
    assert(backend.records[2].data1 == packed);
    assert(backend.records[2].flags == 3u);

    fixture(&sweep, &predicate, &options, &io, &backend);
    predicate.kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    predicate.mask = FI_RESPONSE_RESULT_MATCH_BIT;
    predicate.expected = (int32_t)FI_RESPONSE_RESULT_MATCH_BIT;
    backend.observation.kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    backend.observation.value = (int32_t)(1000u | (1200u << 13u));
    backend.poll_status = 1;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_WAIT);
    assert(backend.records[2].flags == 2u);
    backend.observation.value = (int32_t)packed;
    assert(fi_campaign_poll(&campaign, 100u) == FI_CAMPAIGN_OK);
    assert(backend.start_count == 1u);
    assert(fi_campaign_poll(&campaign, 101u) == FI_CAMPAIGN_OK);
    assert(backend.start_count == 2u);
    assert(fi_campaign_poll(&campaign, 102u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
    assert(campaign.attempt == 1u);
    assert(backend.records[4].flags == 3u);
    assert(backend.records[4].data1 == packed);
    assert(backend.records[5].event == (uint32_t)FI_LOG_TERMINAL);

    fixture(&sweep, &predicate, &options, &io, &backend);
    predicate.kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    predicate.mask = FI_RESPONSE_RESULT_MATCH_BIT;
    predicate.expected = (int32_t)FI_RESPONSE_RESULT_MATCH_BIT;
    backend.observation.kind = (uint32_t)FI_OBS_RESPONSE_RULE;
    backend.observation.value = (int32_t)(1000u | (8191u << 13u));
    backend.poll_status = 1;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(backend.records[2].event == (uint32_t)FI_LOG_ATTEMPT_ABORT);
}

static void backend_abort_detail_is_bounded_and_reset(void)
{
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_campaign_io io;
    struct fake_backend backend;
    struct fi_campaign campaign = {0};

    fixture(&sweep, &predicate, &options, &io, &backend);
    backend.campaign = &campaign;
    backend.allow_start = 0u;
    backend.start_detail = (uint32_t)FI_BACKEND_DETAIL_MATCH_STALE;
    assert(fi_campaign_set_backend_detail(NULL, 1u) == 0);
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_set_backend_detail(&campaign, 1u) == 0);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(backend.records[2].event == (uint32_t)FI_LOG_ATTEMPT_ABORT);
    assert(backend.records[2].data1 == (uint32_t)FI_BACKEND_DETAIL_MATCH_STALE);
    assert(backend.records[3].data1 == (uint32_t)FI_CAMPAIGN_BACKEND_ERROR);
    assert(fi_campaign_set_backend_detail(&campaign, 1u) == 0);

    fixture(&sweep, &predicate, &options, &io, &backend);
    backend.campaign = &campaign;
    backend.poll_status = -1;
    backend.poll_detail = (uint32_t)FI_BACKEND_DETAIL_TIMER_FAULT;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_set_backend_detail(&campaign, FI_BACKEND_DETAIL_MAX + 1u) == 0);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(backend.records[2].data1 == (uint32_t)FI_BACKEND_DETAIL_TIMER_FAULT);

    fixture(&sweep, &predicate, &options, &io, &backend);
    backend.campaign = &campaign;
    backend.poll_status = 1;
    backend.observation.value = 6;
    assert(fi_campaign_init(&campaign, &sweep, &predicate, &options, &io, &backend) ==
           FI_CAMPAIGN_OK);
    assert(fi_campaign_begin(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_poll(&campaign, 0u) == FI_CAMPAIGN_OK);
    assert(fi_campaign_set_backend_detail(&campaign, (uint32_t)FI_BACKEND_DETAIL_OUTPUT_GUARD) ==
           1);
    assert(fi_campaign_poll(&campaign, 1u) == FI_CAMPAIGN_OK);
    assert(campaign.state == (uint32_t)FI_CAMPAIGN_WAIT);
    assert(fi_campaign_poll(&campaign, 101u) == FI_CAMPAIGN_OK);
    assert(campaign.backend_detail == (uint32_t)FI_BACKEND_DETAIL_NONE);
}

int main(void)
{
    rejected_admission_cannot_begin();
    active_reinit_is_rejected();
    match_and_cooldown();
    timeout_and_failure();
    guard_and_cancel();
    analog_predicate_modes();
    offset_sweep_stops_on_outside_response();
    response_rule_result_preserves_sense();
    backend_abort_detail_is_bounded_and_reset();
    (void)puts("fi_campaign C89 tests passed");
    return 0;
}
