#include "fi_adaptive.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct mock_backend
{
    struct fi_adaptive *owner;
    struct fi_trigger_rule_sample trigger;
    struct fi_response_sample response;
    struct fi_log_record records[32];
    struct fi_plan started_plans[4];
    uint32_t record_count;
    uint32_t action_count;
    uint32_t response_poll_count;
    uint32_t safe_count;
    int trigger_ready;
    int response_ready;
    int action_done;
    int output_on;
    int reject_action;
    int false_done;
    uint32_t clock_offset_ms;
    uint32_t action_poll_advance_ms;
};

static void mock_safe(void *context)
{
    struct mock_backend *mock = (struct mock_backend *)context;

    mock->output_on = 0;
    mock->safe_count++;
}

static int mock_safe_confirm(void *context)
{
    const struct mock_backend *mock = (const struct mock_backend *)context;

    return mock->output_on == 0;
}

static int mock_append(void *context, const struct fi_log_record *record)
{
    struct mock_backend *mock = (struct mock_backend *)context;

    if (mock->output_on != 0 || mock->record_count >= 32u)
    {
        return 0;
    }
    mock->records[mock->record_count] = *record;
    mock->record_count++;
    return 1;
}

static int mock_trigger_sample(void *context, struct fi_trigger_rule_sample *sample)
{
    struct mock_backend *mock = (struct mock_backend *)context;

    if (mock->trigger_ready == 0)
    {
        return 0;
    }
    *sample = mock->trigger;
    mock->trigger_ready = 0;
    return 1;
}

static int mock_action_start(void *context, const struct fi_plan *plan, uint32_t attempt)
{
    struct mock_backend *mock = (struct mock_backend *)context;

    if (mock->reject_action != 0 || mock->output_on != 0 || mock->action_count >= 4u ||
        attempt != mock->action_count || plan->point_count != 3u || plan->count != 3u)
    {
        return 0;
    }
    mock->started_plans[mock->action_count] = *plan;
    mock->action_count++;
    mock->action_done = 0;
    mock->output_on = 1;
    return 1;
}

static int mock_action_poll(void *context)
{
    struct mock_backend *mock = (struct mock_backend *)context;

    mock->clock_offset_ms += mock->action_poll_advance_ms;
    if (mock->action_done != 0 && mock->false_done == 0)
    {
        mock->output_on = 0;
    }
    return mock->action_done;
}

static uint32_t mock_clock_ms(void *context)
{
    const struct mock_backend *mock = (const struct mock_backend *)context;

    return mock->owner->now_ms + mock->clock_offset_ms;
}

static int mock_response_sample(void *context, struct fi_response_sample *sample)
{
    struct mock_backend *mock = (struct mock_backend *)context;

    mock->response_poll_count++;
    if (mock->response_ready == 0)
    {
        return 0;
    }
    *sample = mock->response;
    mock->response_ready = 0;
    return 1;
}

static struct fi_adaptive_io mock_io(struct mock_backend *mock, struct fi_adaptive *adaptive)
{
    struct fi_adaptive_io io;

    mock->owner = adaptive;
    io.safe = mock_safe;
    io.safe_confirm = mock_safe_confirm;
    io.append = mock_append;
    io.trigger_sample = mock_trigger_sample;
    io.action_start = mock_action_start;
    io.action_poll = mock_action_poll;
    io.clock_ms = mock_clock_ms;
    io.response_sample = mock_response_sample;
    return io;
}

static struct fi_plan base_plan(void)
{
    struct fi_plan plan;

    (void)memset(&plan, 0, sizeof plan);
    plan.version = FI_PLAN_VERSION;
    plan.mode = (uint32_t)FI_MODE_PWM_DUTY;
    plan.trigger = (uint32_t)FI_TRIGGER_RULE;
    plan.baseline = 2048;
    plan.delay_ns = 291000u;
    plan.period_ns = 198000u;
    plan.interval_ns = 150000u;
    plan.count = 3u;
    plan.lease_ns = 100000000u;
    plan.point_count = 3u;
    plan.points[0].at_ns = 0u;
    plan.points[0].delta = 100;
    plan.points[1].at_ns = 66000u;
    plan.points[1].delta = -100;
    plan.points[2].at_ns = 132000u;
    plan.points[2].delta = 331;
    return plan;
}

static struct fi_capability capability(void)
{
    struct fi_capability cap;

    (void)memset(&cap, 0, sizeof cap);
    cap.mode = (uint32_t)FI_MODE_PWM_DUTY;
    cap.quantum_ns = 1000u;
    cap.min_dwell_ns = 20000u;
    cap.max_delay_ns = 59000000u;
    cap.max_period_ns = 59000000u;
    cap.max_count = 64u;
    cap.max_total_ns = 59000000u;
    cap.value_min = 1;
    cap.value_max = 4094;
    cap.allow_negative_offset = 1u;
    return cap;
}

static void prepare_config(struct fi_adaptive_config *config)
{
    struct fi_plan plan;
    struct fi_capability cap;
    struct fi_sweep_axis axes[2];
    struct fi_trigger_rule_spec *trigger;
    struct fi_response_spec *response;

    (void)memset(config, 0, sizeof *config);
    (void)memset(axes, 0, sizeof axes);
    plan = base_plan();
    cap = capability();
    axes[0].field = (uint32_t)FI_SWEEP_DELAY_NS;
    axes[0].first = 291000;
    axes[0].step = 1000;
    axes[0].choices = 2u;
    axes[1].field = (uint32_t)FI_SWEEP_POINT_DELTA;
    axes[1].point_index = 2u;
    axes[1].first = 331;
    axes[1].step = -662;
    axes[1].choices = 2u;
    assert(fi_sweep_init(&config->sweep, &plan, &cap, axes, 2u) == FI_SWEEP_OK);
    trigger = &config->trigger;
    trigger->node_count = 4u;
    trigger->stage_count = 2u;
    trigger->nodes[0].kind = (uint32_t)FI_TRIGGER_RULE_PWM_RANGE;
    trigger->nodes[0].lower = 75u;
    trigger->nodes[0].upper = 85u;
    trigger->nodes[0].auxiliary_lower = 245u;
    trigger->nodes[0].auxiliary_upper = 260u;
    trigger->nodes[1].kind = (uint32_t)FI_TRIGGER_RULE_SENSE_RANGE;
    trigger->nodes[1].lower = 990u;
    trigger->nodes[1].upper = 1010u;
    trigger->nodes[2].kind = (uint32_t)FI_TRIGGER_RULE_AND;
    trigger->nodes[3].kind = (uint32_t)FI_TRIGGER_RULE_EVENT_MASK;
    trigger->nodes[3].lower = 1u;
    trigger->nodes[3].upper = 1u;
    trigger->stages[0].first_node = 0u;
    trigger->stages[0].node_count = 3u;
    trigger->stages[0].minimum_delay_ticks = 1u;
    trigger->stages[0].maximum_delay_ticks = 3u;
    trigger->stages[1].first_node = 3u;
    trigger->stages[1].node_count = 1u;
    trigger->stages[1].minimum_delay_ticks = 2u;
    trigger->stages[1].maximum_delay_ticks = 4u;
    response = &config->response;
    response->node_count = 1u;
    response->window_start_ms = 0u;
    response->window_end_ms = 5u;
    response->timeout_ms = 10u;
    response->nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_RANGE;
    response->nodes[0].lower = 1290;
    response->nodes[0].upper = 1310;
    config->trigger_sample_period_ms = 1u;
    config->trigger_timeout_ms = 10u;
    config->response_sample_period_ms = 1u;
    config->max_lateness_ns = 10000u;
    config->cooldown_ms = 2u;
    config->journal_free_slots = 32u;
    config->initial_sequence = 100u;
}

static void set_stage_zero(struct mock_backend *mock, uint32_t now_ms, uint32_t sample_id)
{
    (void)memset(&mock->trigger, 0, sizeof mock->trigger);
    mock->trigger.sample_id = sample_id;
    mock->trigger.now_ticks = now_ms;
    mock->trigger.valid_mask = FI_TRIGGER_RULE_PWM_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    mock->trigger.pwm_high_ticks = 80u;
    mock->trigger.pwm_period_ticks = 252u;
    mock->trigger.sense_mv = 1000u;
    mock->trigger_ready = 1;
}

static void set_stage_one(struct mock_backend *mock, uint32_t now_ms, uint32_t sample_id)
{
    (void)memset(&mock->trigger, 0, sizeof mock->trigger);
    mock->trigger.sample_id = sample_id;
    mock->trigger.now_ticks = now_ms;
    mock->trigger.valid_mask = FI_TRIGGER_RULE_EVENTS_VALID | FI_TRIGGER_RULE_SENSE_VALID;
    mock->trigger.event_bits = 1u;
    mock->trigger.sense_mv = 1000u;
    mock->trigger_ready = 1;
}

static void set_response(struct mock_backend *mock, uint32_t now_ms, uint32_t sample_id,
                         uint32_t sense_mv)
{
    (void)memset(&mock->response, 0, sizeof mock->response);
    mock->response.sample_id = sample_id;
    mock->response.now_ms = now_ms;
    mock->response.valid_mask = FI_RESPONSE_SENSE_VALID;
    mock->response.sense_mv = sense_mv;
    mock->response_ready = 1;
}

static void run_attempt(struct fi_adaptive *adaptive, struct mock_backend *mock, uint32_t start_ms,
                        uint32_t sample_id, int match)
{
    assert(fi_adaptive_poll(adaptive, start_ms) == FI_CAMPAIGN_OK);
    assert(adaptive->phase == (uint32_t)FI_ADAPTIVE_TRIGGER);
    set_stage_zero(mock, start_ms + 1u, sample_id);
    assert(fi_adaptive_poll(adaptive, start_ms + 1u) == FI_CAMPAIGN_OK);
    assert(adaptive->trigger_state.stage_index == 1u);
    set_stage_one(mock, start_ms + 3u, sample_id + 1u);
    assert(fi_adaptive_poll(adaptive, start_ms + 3u) == FI_CAMPAIGN_OK);
    assert(adaptive->phase == (uint32_t)FI_ADAPTIVE_ACTION);
    assert(fi_adaptive_poll(adaptive, start_ms + 4u) == FI_CAMPAIGN_OK);
    mock->action_done = 1;
    assert(fi_adaptive_poll(adaptive, start_ms + 5u) == FI_CAMPAIGN_OK);
    assert(adaptive->phase == (uint32_t)FI_ADAPTIVE_RESPONSE);
    set_response(mock, start_ms + 6u, sample_id + 2u, match != 0 ? 1300u : 1000u);
    assert(fi_adaptive_poll(adaptive, start_ms + 6u) == FI_CAMPAIGN_OK);
    if (match == 0)
    {
        assert(fi_adaptive_poll(adaptive, start_ms + 15u) == FI_CAMPAIGN_OK);
    }
}

static void found_after_miss(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;

    prepare_config(&config);
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    run_attempt(&adaptive, &mock, 0u, 1u, 0);
    assert(adaptive.campaign.attempt == 1u);
    assert(fi_adaptive_poll(&adaptive, 16u) == FI_CAMPAIGN_OK);
    assert(adaptive.phase == (uint32_t)FI_ADAPTIVE_RESPONSE);
    run_attempt(&adaptive, &mock, 17u, 4u, 1);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
    assert(mock.action_count == 2u && mock.output_on == 0);
    assert(mock.started_plans[0].delay_ns == 291000u);
    assert(mock.started_plans[1].delay_ns == 292000u);
    assert(mock.started_plans[0].points[2].delta == 331);
    assert(mock.started_plans[1].points[2].delta == 331);
    assert(mock.record_count == 6u);
    assert(mock.records[5].event == (uint32_t)FI_LOG_TERMINAL);
    assert(mock.records[5].flags == (uint32_t)FI_CAMPAIGN_SUCCESS);
}

static void trigger_timeout_exhausts_without_action(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;
    uint32_t attempt;
    uint32_t start;

    prepare_config(&config);
    config.cooldown_ms = 0u;
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    for (attempt = 0u; attempt < 4u; ++attempt)
    {
        start = attempt * 11u;
        assert(fi_adaptive_poll(&adaptive, start) == FI_CAMPAIGN_OK);
        assert(adaptive.phase == (uint32_t)FI_ADAPTIVE_TRIGGER);
        assert(fi_adaptive_poll(&adaptive, start + 10u) == FI_CAMPAIGN_OK);
    }
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_EXHAUSTED);
    assert(mock.action_count == 0u && mock.output_on == 0);
    assert(mock.record_count == 10u);
}

static void fail_closed_admission_and_backend(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;

    prepare_config(&config);
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_BAD_ARGUMENT);
    config.journal_free_slots = 9u;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_NO_LOG_SPACE);
    config.journal_free_slots = 32u;
    config.trigger.stage_count = 0u;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_BAD_PLAN);
    prepare_config(&config);
    config.response.nodes[0].kind = (uint32_t)FI_RESPONSE_PA10_LEVEL;
    config.response.nodes[0].lower = 1;
    config.response.nodes[0].upper = 0;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_BAD_PLAN);
    prepare_config(&config);
    config.sweep.base.offset_ns = -60000;
    config.sweep.capability.allow_negative_offset = 0u;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_BAD_PLAN);
    prepare_config(&config);
    config.sweep.base.points[2].at_ns = config.sweep.base.period_ns;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_BAD_PLAN);
    prepare_config(&config);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_poll(&adaptive, 0u) == FI_CAMPAIGN_OK);
    set_stage_zero(&mock, 1u, 1u);
    assert(fi_adaptive_poll(&adaptive, 1u) == FI_CAMPAIGN_OK);
    set_stage_one(&mock, 3u, 2u);
    mock.reject_action = 1;
    assert(fi_adaptive_poll(&adaptive, 3u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(mock.output_on == 0);
    assert(mock.records[mock.record_count - 1u].event == (uint32_t)FI_LOG_TERMINAL);
}

static void external_stop_proof_and_negative_offset(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;
    struct fi_plan candidate;
    uint32_t start;
    uint32_t end;

    prepare_config(&config);
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    config.response.nodes[0].kind = (uint32_t)FI_RESPONSE_ELAPSED_RANGE;
    config.response.nodes[0].lower = 1;
    config.response.nodes[0].upper = 2;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_BAD_PLAN);

    prepare_config(&config);
    config.response.node_count = 3u;
    config.response.nodes[1].kind = (uint32_t)FI_RESPONSE_ELAPSED_RANGE;
    config.response.nodes[1].lower = 1;
    config.response.nodes[1].upper = 2;
    config.response.nodes[2].kind = (uint32_t)FI_RESPONSE_OR;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_BAD_PLAN);
    config.response.nodes[2].kind = (uint32_t)FI_RESPONSE_AND;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);

    prepare_config(&config);
    config.response.node_count = 3u;
    config.response.nodes[1].kind = (uint32_t)FI_RESPONSE_SENSE_DELTA;
    config.response.nodes[1].lower = 290;
    config.response.nodes[1].upper = 310;
    config.response.nodes[2].kind = (uint32_t)FI_RESPONSE_OR;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    prepare_config(&config);
    config.response.node_count = 2u;
    config.response.nodes[1].kind = (uint32_t)FI_RESPONSE_NOT;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);

    prepare_config(&config);
    config.sweep.base.delay_ns = 351000u;
    config.sweep.base.offset_ns = -60000;
    config.sweep.axes[0].first = 351000;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_sweep_get(&adaptive.campaign.sweep, 0u, &candidate) == FI_SWEEP_OK);
    assert(fi_plan_validate(&candidate, &adaptive.campaign.sweep.capability, &start, &end) ==
           FI_OK);
    assert(start == 291000u && end == 1185000u);
    config.sweep.capability.allow_negative_offset = 0u;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_BAD_PLAN);
    config.sweep.capability.allow_negative_offset = 1u;
    config.sweep.base.offset_ns = -352000;
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_BAD_PLAN);
}

static void false_completion_and_stale_clock_fault(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;

    prepare_config(&config);
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_poll(&adaptive, 0u) == FI_CAMPAIGN_OK);
    set_stage_zero(&mock, 2u, 1u);
    assert(fi_adaptive_poll(&adaptive, 1u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(mock.action_count == 0u && mock.output_on == 0);

    prepare_config(&config);
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_poll(&adaptive, 0u) == FI_CAMPAIGN_OK);
    set_stage_zero(&mock, 1u, 1u);
    assert(fi_adaptive_poll(&adaptive, 1u) == FI_CAMPAIGN_OK);
    set_stage_one(&mock, 3u, 2u);
    assert(fi_adaptive_poll(&adaptive, 3u) == FI_CAMPAIGN_OK);
    mock.action_done = 1;
    mock.false_done = 1;
    assert(fi_adaptive_poll(&adaptive, 4u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(mock.output_on == 0);
    assert(mock.response_poll_count == 0u);
}

static void long_action_waits_for_confirmed_off(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;

    prepare_config(&config);
    config.sweep.base.period_ns = 10000000u;
    config.sweep.base.interval_ns = 5000000u;
    config.sweep.base.points[1].at_ns = 3000000u;
    config.sweep.base.points[2].at_ns = 6000000u;
    config.sweep.axes[0].first = 10000000;
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_poll(&adaptive, 0u) == FI_CAMPAIGN_OK);
    set_stage_zero(&mock, 1u, 1u);
    assert(fi_adaptive_poll(&adaptive, 1u) == FI_CAMPAIGN_OK);
    set_stage_one(&mock, 3u, 2u);
    assert(fi_adaptive_poll(&adaptive, 3u) == FI_CAMPAIGN_OK);
    assert(adaptive.phase == (uint32_t)FI_ADAPTIVE_ACTION);
    assert(fi_adaptive_poll(&adaptive, 20u) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_poll(&adaptive, 50u) == FI_CAMPAIGN_OK);
    assert(adaptive.phase == (uint32_t)FI_ADAPTIVE_ACTION);
    assert(mock.response_poll_count == 0u && mock.output_on != 0);
    mock.action_done = 1;
    assert(fi_adaptive_poll(&adaptive, 53u) == FI_CAMPAIGN_OK);
    assert(adaptive.phase == (uint32_t)FI_ADAPTIVE_RESPONSE);
    assert(mock.response_poll_count == 0u && mock.output_on == 0);
    set_response(&mock, 54u, 3u, 1300u);
    assert(fi_adaptive_poll(&adaptive, 54u) == FI_CAMPAIGN_OK);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
    assert(mock.response_poll_count == 1u);
}

static void action_lease_stops_stuck_backend(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;

    prepare_config(&config);
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_poll(&adaptive, 0u) == FI_CAMPAIGN_OK);
    set_stage_zero(&mock, 1u, 1u);
    assert(fi_adaptive_poll(&adaptive, 1u) == FI_CAMPAIGN_OK);
    set_stage_one(&mock, 3u, 2u);
    assert(fi_adaptive_poll(&adaptive, 3u) == FI_CAMPAIGN_OK);
    assert(mock.output_on != 0);
    assert(fi_adaptive_poll(&adaptive, 102u) == FI_CAMPAIGN_OK);
    assert(mock.output_on != 0);
    assert(fi_adaptive_poll(&adaptive, 103u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(mock.output_on == 0 && mock.response_poll_count == 0u);

    prepare_config(&config);
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_poll(&adaptive, 0u) == FI_CAMPAIGN_OK);
    set_stage_zero(&mock, 1u, 1u);
    assert(fi_adaptive_poll(&adaptive, 1u) == FI_CAMPAIGN_OK);
    set_stage_one(&mock, 3u, 2u);
    assert(fi_adaptive_poll(&adaptive, 3u) == FI_CAMPAIGN_OK);
    mock.action_poll_advance_ms = 100u;
    assert(fi_adaptive_poll(&adaptive, 4u) == FI_CAMPAIGN_BACKEND_ERROR);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_FAULT);
    assert(mock.output_on == 0 && mock.response_poll_count == 0u);
}

static void active_reinit_preserves_cancel_path(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;
    uint32_t records_before;

    prepare_config(&config);
    (void)memset(&adaptive, 0, sizeof adaptive);
    (void)memset(&mock, 0, sizeof mock);
    io = mock_io(&mock, &adaptive);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
    assert(fi_adaptive_poll(&adaptive, 0u) == FI_CAMPAIGN_OK);
    set_stage_zero(&mock, 1u, 1u);
    assert(fi_adaptive_poll(&adaptive, 1u) == FI_CAMPAIGN_OK);
    set_stage_one(&mock, 3u, 2u);
    assert(fi_adaptive_poll(&adaptive, 3u) == FI_CAMPAIGN_OK);
    assert(adaptive.phase == (uint32_t)FI_ADAPTIVE_ACTION && mock.output_on != 0);
    records_before = mock.record_count;
    assert(fi_adaptive_init(&adaptive, NULL, &io, &mock) == FI_CAMPAIGN_UNSAFE);
    assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_UNSAFE);
    assert(adaptive.initialized == 1u && adaptive.phase == (uint32_t)FI_ADAPTIVE_ACTION);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_ACTIVE);
    assert(mock.output_on != 0 && mock.record_count == records_before);
    assert(fi_adaptive_cancel(&adaptive, 4u) == FI_CAMPAIGN_OK);
    assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_CANCELLED);
    assert(mock.output_on == 0);
    assert(mock.records[mock.record_count - 1u].event == (uint32_t)FI_LOG_TERMINAL);
}

static void seeded_stop_property(void)
{
    struct fi_adaptive_config config;
    struct fi_adaptive adaptive = {0};
    struct fi_adaptive_io io;
    struct mock_backend mock;
    uint32_t seed;
    uint32_t attempt;
    uint32_t target;
    uint32_t start;
    uint32_t width_ns;
    uint32_t gap_ns;
    uint32_t delay_ns;
    int32_t shift;

    for (seed = 0u; seed < 1024u; ++seed)
    {
        prepare_config(&config);
        (void)memset(&adaptive, 0, sizeof adaptive);
        (void)memset(&mock, 0, sizeof mock);
        io = mock_io(&mock, &adaptive);
        target = (seed * 1664525u + 1013904223u) % 4u;
        width_ns = 180000u + (seed % 41u) * 1000u;
        gap_ns = 100000u + ((seed * 17u) % 101u) * 1000u;
        delay_ns = 100000u + ((seed * 31u) % 401u) * 1000u;
        shift = (int32_t)(200u + (seed % 601u));
        config.sweep.base.period_ns = width_ns;
        config.sweep.base.interval_ns = gap_ns;
        config.sweep.base.points[1].at_ns = width_ns / 3000u * 1000u;
        config.sweep.base.points[2].at_ns = width_ns / 3000u * 2000u;
        config.sweep.axes[0].first = (int64_t)delay_ns;
        config.sweep.axes[1].first = (int64_t)shift;
        config.sweep.axes[1].step = -2 * (int64_t)shift;
        if ((seed & 1u) != 0u)
        {
            config.response.nodes[0].kind = (uint32_t)FI_RESPONSE_SENSE_DELTA;
            config.response.nodes[0].lower = 290;
            config.response.nodes[0].upper = 310;
        }
        assert(fi_adaptive_init(&adaptive, &config, &io, &mock) == FI_CAMPAIGN_OK);
        assert(fi_adaptive_begin(&adaptive, 0u) == FI_CAMPAIGN_OK);
        for (attempt = 0u; attempt <= target; ++attempt)
        {
            start = attempt * 17u;
            run_attempt(&adaptive, &mock, start, attempt * 3u + 1u, attempt == target);
        }
        assert(adaptive.campaign.state == (uint32_t)FI_CAMPAIGN_SUCCESS);
        assert(mock.action_count == target + 1u);
        assert(mock.record_count == 2u * (target + 1u) + 2u);
        assert(mock.output_on == 0);
        for (attempt = 0u; attempt < mock.action_count; ++attempt)
        {
            assert(mock.started_plans[attempt].delay_ns == delay_ns + (attempt % 2u) * 1000u);
            assert(mock.started_plans[attempt].period_ns == width_ns);
            assert(mock.started_plans[attempt].interval_ns == gap_ns);
            assert(mock.started_plans[attempt].points[2].delta == (attempt < 2u ? shift : -shift));
        }
    }
}

int main(void)
{
    found_after_miss();
    trigger_timeout_exhausts_without_action();
    fail_closed_admission_and_backend();
    external_stop_proof_and_negative_offset();
    false_completion_and_stale_clock_fault();
    long_action_waits_for_confirmed_off();
    action_lease_stops_stuck_backend();
    active_reinit_preserves_cancel_path();
    seeded_stop_property();
    return 0;
}
