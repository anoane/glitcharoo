#include "fi_adaptive.h"

#include <stddef.h>
#include <stdint.h>

#define FI_ADAPTIVE_HALF_RANGE 0x80000000u

static int fi_adaptive_read_clock(struct fi_adaptive *adaptive, uint32_t *now_ms)
{
    uint32_t measured;

    measured = adaptive->io.clock_ms(adaptive->context);
    if ((uint32_t)(measured - adaptive->now_ms) >= FI_ADAPTIVE_HALF_RANGE)
    {
        return 0;
    }
    *now_ms = measured;
    return 1;
}

static void fi_adaptive_safe(void *context)
{
    struct fi_adaptive *adaptive = (struct fi_adaptive *)context;

    adaptive->io.safe(adaptive->context);
}

static int fi_adaptive_safe_confirm(void *context)
{
    struct fi_adaptive *adaptive = (struct fi_adaptive *)context;

    return adaptive->io.safe_confirm(adaptive->context);
}

static int fi_adaptive_append(void *context, const struct fi_log_record *record)
{
    struct fi_adaptive *adaptive = (struct fi_adaptive *)context;

    return adaptive->io.append(adaptive->context, record);
}

static int fi_adaptive_start(void *context, const struct fi_plan *plan, uint32_t attempt)
{
    struct fi_adaptive *adaptive = (struct fi_adaptive *)context;

    (void)attempt;
    if (adaptive->io.safe_confirm(adaptive->context) == 0 ||
        fi_us_schedule_prepare(&adaptive->validation_schedule, plan,
                               &adaptive->campaign.sweep.capability,
                               adaptive->max_lateness_ns) != FI_OK ||
        fi_trigger_rules_arm(&adaptive->trigger_state, &adaptive->trigger, adaptive->now_ms) == 0)
    {
        return 0;
    }
    adaptive->baseline.valid = 0u;
    adaptive->baseline.sense_mv = 0u;
    adaptive->trigger_armed_ms = adaptive->now_ms;
    adaptive->phase = (uint32_t)FI_ADAPTIVE_TRIGGER;
    return 1;
}

static int fi_adaptive_miss(struct fi_observation *observation)
{
    observation->kind = (uint32_t)FI_OBS_DIGITAL_MASK;
    observation->valid = 1u;
    observation->value = 0;
    return 1;
}

static int fi_adaptive_match(struct fi_observation *observation)
{
    observation->kind = (uint32_t)FI_OBS_DIGITAL_MASK;
    observation->valid = 1u;
    observation->value = 1;
    return 1;
}

static int fi_adaptive_trigger_poll(struct fi_adaptive *adaptive,
                                    struct fi_observation *observation)
{
    struct fi_trigger_rule_sample sample;
    enum fi_trigger_rule_result result;
    uint32_t action_started_ms;
    uint32_t action_after_ms;
    int obtained;

    if ((uint32_t)(adaptive->now_ms - adaptive->trigger_armed_ms) >= adaptive->trigger_timeout_ms)
    {
        return fi_adaptive_miss(observation);
    }
    obtained = adaptive->io.trigger_sample(adaptive->context, &sample);
    if (obtained < 0 || obtained > 1)
    {
        return -1;
    }
    if (obtained == 0)
    {
        return 0;
    }
    if (sample.now_ticks != adaptive->now_ms)
    {
        return -1;
    }
    result = fi_trigger_rules_feed(&adaptive->trigger_state, &sample);
    if (result == FI_TRIGGER_RULE_EXPIRED)
    {
        return fi_adaptive_miss(observation);
    }
    if (result == FI_TRIGGER_RULE_FAULT)
    {
        return -1;
    }
    if (result == FI_TRIGGER_RULE_MATCH)
    {
        if (adaptive->io.safe_confirm(adaptive->context) == 0)
        {
            return -1;
        }
        if ((sample.valid_mask & FI_TRIGGER_RULE_SENSE_VALID) != 0u &&
            sample.sense_age_ticks == 0u && sample.sense_mv <= 7200u)
        {
            adaptive->baseline.valid = 1u;
            adaptive->baseline.sense_mv = sample.sense_mv;
        }
        if (fi_adaptive_read_clock(adaptive, &action_started_ms) == 0)
        {
            return -1;
        }
        adaptive->action_started_ms = action_started_ms;
        adaptive->action_lease_ms =
            adaptive->campaign.active_plan.lease_ns / 1000000u +
            (adaptive->campaign.active_plan.lease_ns % 1000000u != 0u ? 1u : 0u);
        if (adaptive->io.action_start(adaptive->context, &adaptive->campaign.active_plan,
                                      adaptive->campaign.attempt) != 1)
        {
            return -1;
        }
        if (fi_adaptive_read_clock(adaptive, &action_after_ms) == 0 ||
            (uint32_t)(action_after_ms - adaptive->action_started_ms) >= adaptive->action_lease_ms)
        {
            return -1;
        }
        adaptive->phase = (uint32_t)FI_ADAPTIVE_ACTION;
    }
    return 0;
}

static int fi_adaptive_action_poll(struct fi_adaptive *adaptive)
{
    uint32_t before_ms;
    uint32_t after_ms;
    int result;

    if (fi_adaptive_read_clock(adaptive, &before_ms) == 0 ||
        (uint32_t)(before_ms - adaptive->action_started_ms) >= adaptive->action_lease_ms)
    {
        return -1;
    }
    result = adaptive->io.action_poll(adaptive->context);
    if (fi_adaptive_read_clock(adaptive, &after_ms) == 0 ||
        (uint32_t)(after_ms - before_ms) >= FI_ADAPTIVE_HALF_RANGE ||
        (uint32_t)(after_ms - adaptive->action_started_ms) >= adaptive->action_lease_ms)
    {
        return -1;
    }
    if (result < 0 || result > 1)
    {
        return -1;
    }
    if (result == 0)
    {
        return 0;
    }
    /* A backend cannot claim completion while the controlled output is
       still enabled. The later safe() call is a redundant gate-off. */
    if (adaptive->io.safe_confirm(adaptive->context) == 0)
    {
        return -1;
    }
    adaptive->io.safe(adaptive->context);
    if (adaptive->io.safe_confirm(adaptive->context) == 0 ||
        fi_response_rules_arm(&adaptive->response_state, &adaptive->response, &adaptive->baseline,
                              after_ms) == 0)
    {
        return -1;
    }
    adaptive->response_armed_ms = after_ms;
    adaptive->phase = (uint32_t)FI_ADAPTIVE_RESPONSE;
    return 0;
}

static int fi_adaptive_response_poll(struct fi_adaptive *adaptive,
                                     struct fi_observation *observation)
{
    struct fi_response_sample sample;
    enum fi_response_result result;
    int obtained;

    if ((uint32_t)(adaptive->now_ms - adaptive->response_armed_ms) >= adaptive->response.timeout_ms)
    {
        return fi_adaptive_miss(observation);
    }
    obtained = adaptive->io.response_sample(adaptive->context, &sample);
    if (obtained < 0 || obtained > 1)
    {
        return -1;
    }
    if (obtained == 0)
    {
        return 0;
    }
    if (sample.now_ms != adaptive->now_ms)
    {
        return -1;
    }
    result = fi_response_rules_feed(&adaptive->response_state, &sample);
    if (result == FI_RESPONSE_MATCH)
    {
        return fi_adaptive_match(observation);
    }
    if (result == FI_RESPONSE_EXPIRED)
    {
        return fi_adaptive_miss(observation);
    }
    return result == FI_RESPONSE_FAULT ? -1 : 0;
}

static int fi_adaptive_backend_poll(void *context, struct fi_observation *observation)
{
    struct fi_adaptive *adaptive = (struct fi_adaptive *)context;

    if (adaptive->phase == (uint32_t)FI_ADAPTIVE_TRIGGER)
    {
        return fi_adaptive_trigger_poll(adaptive, observation);
    }
    if (adaptive->phase == (uint32_t)FI_ADAPTIVE_ACTION)
    {
        return fi_adaptive_action_poll(adaptive);
    }
    if (adaptive->phase == (uint32_t)FI_ADAPTIVE_RESPONSE)
    {
        return fi_adaptive_response_poll(adaptive, observation);
    }
    return -1;
}

enum fi_campaign_error fi_adaptive_init(struct fi_adaptive *adaptive,
                                        const struct fi_adaptive_config *config,
                                        const struct fi_adaptive_io *io, void *context)
{
    struct fi_campaign_io campaign_io;
    struct fi_campaign_options options;
    struct fi_predicate predicate;
    struct fi_plan plan;
    enum fi_campaign_error result;
    uint64_t active_timeout;
    uint32_t index;

    if (adaptive == NULL)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    if (adaptive->initialized == 1u && (adaptive->campaign.state == (uint32_t)FI_CAMPAIGN_WAIT ||
                                        adaptive->campaign.state == (uint32_t)FI_CAMPAIGN_ACTIVE))
    {
        return FI_CAMPAIGN_UNSAFE;
    }
    adaptive->initialized = 0u;
    if (config == NULL || io == NULL || io->safe == NULL || io->safe_confirm == NULL ||
        io->append == NULL || io->trigger_sample == NULL || io->action_start == NULL ||
        io->action_poll == NULL || io->clock_ms == NULL || io->response_sample == NULL ||
        config->sweep.base.mode != (uint32_t)FI_MODE_PWM_DUTY ||
        config->sweep.base.trigger != (uint32_t)FI_TRIGGER_RULE ||
        config->trigger_sample_period_ms == 0u || config->response_sample_period_ms == 0u ||
        config->trigger_timeout_ms == 0u || config->max_lateness_ns == 0u)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    if (fi_trigger_rules_valid_sampled(&config->trigger, config->trigger_sample_period_ms,
                                       config->trigger_timeout_ms) == 0 ||
        fi_response_rules_valid_sampled(&config->response, config->response_sample_period_ms) == 0)
    {
        return FI_CAMPAIGN_BAD_PLAN;
    }
    if (fi_response_rules_external_sense_guarded(&config->response) == 0)
    {
        return FI_CAMPAIGN_BAD_PLAN;
    }
    active_timeout = (uint64_t)config->trigger_timeout_ms + config->response.timeout_ms + 2u;
    if (active_timeout > 60000u || config->sweep.total == 0u ||
        config->sweep.total > FI_SWEEP_MAX_SHOTS)
    {
        return FI_CAMPAIGN_BAD_PLAN;
    }
    for (index = 0u; index < config->sweep.total; ++index)
    {
        if (fi_sweep_get(&config->sweep, index, &plan) != FI_SWEEP_OK ||
            fi_us_schedule_prepare(&adaptive->validation_schedule, &plan, &config->sweep.capability,
                                   config->max_lateness_ns) != FI_OK)
        {
            return FI_CAMPAIGN_BAD_PLAN;
        }
    }
    adaptive->trigger = config->trigger;
    adaptive->response = config->response;
    adaptive->io = *io;
    adaptive->context = context;
    adaptive->trigger_timeout_ms = config->trigger_timeout_ms;
    adaptive->max_lateness_ns = config->max_lateness_ns;
    adaptive->now_ms = 0u;
    adaptive->trigger_armed_ms = 0u;
    adaptive->action_started_ms = 0u;
    adaptive->action_lease_ms = 0u;
    adaptive->response_armed_ms = 0u;
    adaptive->phase = (uint32_t)FI_ADAPTIVE_IDLE;
    adaptive->baseline.valid = 0u;
    adaptive->baseline.sense_mv = 0u;
    predicate.kind = (uint32_t)FI_OBS_DIGITAL_MASK;
    predicate.mask = 1u;
    predicate.expected = 1;
    predicate.minimum = 0;
    predicate.maximum = 0;
    options.cooldown_ms = config->cooldown_ms;
    options.trigger_timeout_ms = (uint32_t)active_timeout;
    options.journal_free_slots = config->journal_free_slots;
    options.initial_sequence = config->initial_sequence;
    campaign_io.safe = fi_adaptive_safe;
    campaign_io.safe_confirm = fi_adaptive_safe_confirm;
    campaign_io.append = fi_adaptive_append;
    campaign_io.start = fi_adaptive_start;
    campaign_io.poll = fi_adaptive_backend_poll;
    result = fi_campaign_init(&adaptive->campaign, &config->sweep, &predicate, &options,
                              &campaign_io, adaptive);
    if (result == FI_CAMPAIGN_OK)
    {
        adaptive->initialized = 1u;
    }
    return result;
}

enum fi_campaign_error fi_adaptive_begin(struct fi_adaptive *adaptive, uint32_t now_ms)
{
    if (adaptive == NULL || adaptive->initialized != 1u)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    adaptive->now_ms = now_ms;
    return fi_campaign_begin(&adaptive->campaign, now_ms);
}

enum fi_campaign_error fi_adaptive_poll(struct fi_adaptive *adaptive, uint32_t now_ms)
{
    enum fi_campaign_error result;

    if (adaptive == NULL || adaptive->initialized != 1u)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    adaptive->now_ms = now_ms;
    result = fi_campaign_poll(&adaptive->campaign, now_ms);
    if (adaptive->campaign.state >= (uint32_t)FI_CAMPAIGN_SUCCESS)
    {
        adaptive->phase = (uint32_t)FI_ADAPTIVE_IDLE;
    }
    return result;
}

enum fi_campaign_error fi_adaptive_cancel(struct fi_adaptive *adaptive, uint32_t now_ms)
{
    enum fi_campaign_error result;

    if (adaptive == NULL || adaptive->initialized != 1u)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    adaptive->now_ms = now_ms;
    result = fi_campaign_cancel(&adaptive->campaign, now_ms);
    if (result == FI_CAMPAIGN_OK)
    {
        adaptive->phase = (uint32_t)FI_ADAPTIVE_IDLE;
    }
    return result;
}
