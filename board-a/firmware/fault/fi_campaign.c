#include "fi_campaign.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

struct fi_time_ms
{
    uint32_t value;
};

#define FI_CAMPAIGN_INIT_MAGIC 0x46494341u

static int fi_predicate_valid(const struct fi_predicate *predicate)
{
    if ((predicate->kind < (uint32_t)FI_OBS_DIGITAL_MASK) ||
        (predicate->kind > (uint32_t)FI_OBS_RESPONSE_RULE))
    {
        return 0;
    }
    if (predicate->kind == (uint32_t)FI_OBS_DIGITAL_MASK)
    {
        return predicate->mask != 0u;
    }
    if (predicate->kind == (uint32_t)FI_OBS_ANALOG_RANGE)
    {
        return (predicate->minimum <= predicate->maximum) &&
               (predicate->mask <= (uint32_t)FI_ANALOG_AT_MOST);
    }
    if (predicate->kind == (uint32_t)FI_OBS_RESPONSE_RULE)
    {
        return (predicate->mask == FI_RESPONSE_RESULT_MATCH_BIT) &&
               (predicate->expected == (int32_t)FI_RESPONSE_RESULT_MATCH_BIT) &&
               (predicate->minimum == 0) && (predicate->maximum == 0);
    }
    return 1;
}

static int fi_response_observation_valid(const struct fi_observation *observation)
{
    uint32_t packed;
    uint32_t baseline_mv;
    uint32_t final_mv;

    if ((observation == NULL) || (observation->kind != (uint32_t)FI_OBS_RESPONSE_RULE) ||
        (observation->valid != 1u) || (observation->value < 0))
    {
        return 0;
    }
    packed = (uint32_t)observation->value;
    baseline_mv = packed & FI_RESPONSE_RESULT_MV_MASK;
    final_mv = (packed >> 13u) & FI_RESPONSE_RESULT_MV_MASK;
    return ((packed >> 27u) == 0u) && (baseline_mv <= 7200u) && (final_mv <= 7200u);
}

static int fi_predicate_match(const struct fi_predicate *predicate,
                              const struct fi_observation *observation)
{
    if ((observation->valid == 0u) || (observation->kind != predicate->kind))
    {
        return 0;
    }
    if (predicate->kind == (uint32_t)FI_OBS_DIGITAL_MASK)
    {
        return (((uint32_t)observation->value & predicate->mask) ==
                ((uint32_t)predicate->expected & predicate->mask));
    }
    if (predicate->kind == (uint32_t)FI_OBS_ANALOG_RANGE)
    {
        if (predicate->mask == (uint32_t)FI_ANALOG_OUTSIDE)
        {
            return (observation->value < predicate->minimum) ||
                   (observation->value > predicate->maximum);
        }
        if (predicate->mask == (uint32_t)FI_ANALOG_AT_LEAST)
        {
            return observation->value >= predicate->minimum;
        }
        if (predicate->mask == (uint32_t)FI_ANALOG_AT_MOST)
        {
            return observation->value <= predicate->maximum;
        }
        return (observation->value >= predicate->minimum) &&
               (observation->value <= predicate->maximum);
    }
    if (predicate->kind == (uint32_t)FI_OBS_RESPONSE_RULE)
    {
        return (fi_response_observation_valid(observation) != 0) &&
               (((uint32_t)observation->value & FI_RESPONSE_RESULT_MATCH_BIT) != 0u);
    }
    return observation->value == predicate->expected;
}

static int fi_append(struct fi_campaign *campaign, const struct fi_log_record *fields)
{
    struct fi_log_record record;

    if (campaign->io.safe_confirm(campaign->context) == 0)
    {
        campaign->error = (uint32_t)FI_CAMPAIGN_UNSAFE;
        return 0;
    }
    /* Callers supply event payload fields; sequence and attempt are owned by
       the campaign. Copying an entire partially initialized stack record
       would read indeterminate members before they are overwritten. */
    record.event = fields->event;
    record.flags = fields->flags;
    record.uptime_ms = fields->uptime_ms;
    record.data0 = fields->data0;
    record.data1 = fields->data1;
    record.sequence = campaign->sequence;
    record.attempt = campaign->attempt;
    if (campaign->io.append(campaign->context, &record) == 0)
    {
        campaign->error = (uint32_t)FI_CAMPAIGN_LOG_ERROR;
        return 0;
    }
    campaign->sequence += 1u;
    return 1;
}

static enum fi_campaign_error fi_fault(struct fi_campaign *campaign, enum fi_campaign_error error)
{
    campaign->io.safe(campaign->context);
    campaign->state = (uint32_t)FI_CAMPAIGN_FAULT;
    campaign->error = (uint32_t)error;
    return error;
}

static enum fi_campaign_error fi_terminal(struct fi_campaign *campaign,
                                          enum fi_campaign_state state,
                                          const struct fi_time_ms *when)
{
    struct fi_log_record record;

    campaign->io.safe(campaign->context);
    record.event = (uint32_t)FI_LOG_TERMINAL;
    record.flags = (uint32_t)state;
    record.uptime_ms = when->value;
    record.data0 = campaign->attempt;
    record.data1 = campaign->error;
    if (fi_append(campaign, &record) == 0)
    {
        return fi_fault(campaign, (enum fi_campaign_error)campaign->error);
    }
    campaign->state = (uint32_t)state;
    if (state == FI_CAMPAIGN_FAULT)
    {
        return (enum fi_campaign_error)campaign->error;
    }
    return FI_CAMPAIGN_OK;
}

static uint32_t fi_campaign_total(const struct fi_campaign *campaign)
{
    return campaign->provider_mode == 1u ? campaign->provider.total : campaign->sweep.total;
}

static uint32_t fi_campaign_mode(const struct fi_campaign *campaign)
{
    return campaign->provider_mode == 1u ? campaign->provider.capability.mode
                                         : campaign->sweep.base.mode;
}

static uint64_t fi_campaign_hash_word(uint64_t digest, uint32_t word)
{
    const uint64_t prime = (((uint64_t)0x100u) << 32u) | (uint64_t)0x1b3u;
    uint32_t byte_index;

    for (byte_index = 0u; byte_index < 4u; ++byte_index)
    {
        digest ^= (uint64_t)(word & 0xffu);
        digest *= prime;
        word >>= 8u;
    }
    return digest;
}

static uint64_t fi_campaign_plan_fingerprint(const struct fi_plan *plan)
{
    uint64_t digest = (((uint64_t)0xcbf29ce4u) << 32u) | (uint64_t)0x84222325u;
    uint32_t point_index;

    digest = fi_campaign_hash_word(digest, plan->version);
    digest = fi_campaign_hash_word(digest, plan->mode);
    digest = fi_campaign_hash_word(digest, plan->trigger);
    digest = fi_campaign_hash_word(digest, (uint32_t)plan->baseline);
    digest = fi_campaign_hash_word(digest, (uint32_t)plan->offset_ns);
    digest = fi_campaign_hash_word(digest, plan->delay_ns);
    digest = fi_campaign_hash_word(digest, plan->period_ns);
    digest = fi_campaign_hash_word(digest, plan->interval_ns);
    digest = fi_campaign_hash_word(digest, plan->count);
    digest = fi_campaign_hash_word(digest, plan->lease_ns);
    digest = fi_campaign_hash_word(digest, plan->point_count);
    for (point_index = 0u; point_index < plan->point_count; ++point_index)
    {
        digest = fi_campaign_hash_word(digest, plan->points[point_index].at_ns);
        digest = fi_campaign_hash_word(digest, (uint32_t)plan->points[point_index].delta);
    }
    return digest;
}

static int fi_campaign_provider_get(const struct fi_campaign *campaign, uint32_t index,
                                    struct fi_plan *out)
{
    struct fi_plan candidate = {0};
    uint32_t start_ns;
    uint32_t end_ns;

    if (campaign->provider_mode != 1u || campaign->provider.get == NULL ||
        campaign->provider.fingerprints == NULL || out == NULL ||
        index >= campaign->provider.total || index >= campaign->provider.fingerprint_capacity ||
        campaign->provider.get(campaign->provider.source_context, index, &candidate) != 1 ||
        candidate.trigger != campaign->provider_trigger ||
        fi_plan_validate(&candidate, &campaign->provider.capability, &start_ns, &end_ns) != FI_OK ||
        fi_campaign_plan_fingerprint(&candidate) != campaign->provider.fingerprints[index])
    {
        return 0;
    }
    *out = candidate;
    return 1;
}

enum fi_campaign_error fi_campaign_init(struct fi_campaign *campaign, const struct fi_sweep *sweep,
                                        const struct fi_predicate *predicate,
                                        const struct fi_campaign_options *options,
                                        const struct fi_campaign_io *io, void *context)
{
    uint32_t index;
    struct fi_plan candidate;

    if (campaign == NULL)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    if (campaign->initialized == FI_CAMPAIGN_INIT_MAGIC &&
        (campaign->state == (uint32_t)FI_CAMPAIGN_WAIT ||
         campaign->state == (uint32_t)FI_CAMPAIGN_ACTIVE))
    {
        return FI_CAMPAIGN_UNSAFE;
    }
    campaign->initialized = 0u;
    if ((sweep == NULL) || (predicate == NULL) || (options == NULL) || (io == NULL) ||
        (io->safe == NULL) || (io->safe_confirm == NULL) || (io->append == NULL) ||
        (io->start == NULL) || (io->poll == NULL) || (fi_predicate_valid(predicate) == 0) ||
        (options->cooldown_ms > 3600000u) || (options->trigger_timeout_ms == 0u) ||
        (options->trigger_timeout_ms > 60000u))
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    campaign->state = (uint32_t)FI_CAMPAIGN_IDLE;
    campaign->error = (uint32_t)FI_CAMPAIGN_OK;
    if ((sweep->total == 0u) || (sweep->total > FI_SWEEP_MAX_SHOTS))
    {
        return FI_CAMPAIGN_BAD_PLAN;
    }
    if (options->journal_free_slots < (2u * sweep->total) + 2u)
    {
        return FI_CAMPAIGN_NO_LOG_SPACE;
    }
    if (options->initial_sequence > UINT32_MAX - ((2u * sweep->total) + 2u))
    {
        return FI_CAMPAIGN_NO_LOG_SPACE;
    }
    /* A sweep could have been modified after its initialization. Recheck all
       candidates before accepting any physical attempt. */
    for (index = 0u; index < sweep->total; ++index)
    {
        if (fi_sweep_get(sweep, index, &candidate) != FI_SWEEP_OK)
        {
            return FI_CAMPAIGN_BAD_PLAN;
        }
    }
    campaign->sweep = *sweep;
    campaign->predicate = *predicate;
    campaign->options = *options;
    campaign->io = *io;
    campaign->context = context;
    campaign->attempt = 0u;
    campaign->sequence = options->initial_sequence;
    campaign->active_since_ms = 0u;
    campaign->wait_since_ms = 0u;
    campaign->active_limit_ms = 0u;
    campaign->backend_detail = (uint32_t)FI_BACKEND_DETAIL_NONE;
    campaign->provider_mode = 0u;
    campaign->provider_trigger = 0u;
    campaign->initialized = FI_CAMPAIGN_INIT_MAGIC;
    return FI_CAMPAIGN_OK;
}

enum fi_campaign_error fi_campaign_init_provider(struct fi_campaign *campaign,
                                                 const struct fi_campaign_plan_provider *provider,
                                                 const struct fi_predicate *predicate,
                                                 const struct fi_campaign_options *options,
                                                 const struct fi_campaign_io *io, void *context)
{
    struct fi_plan candidate;
    const struct fi_plan empty = {0};
    uint32_t first_trigger;
    uint32_t start_ns;
    uint32_t end_ns;
    uint32_t index;

    if (campaign == NULL)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    if (campaign->initialized == FI_CAMPAIGN_INIT_MAGIC &&
        (campaign->state == (uint32_t)FI_CAMPAIGN_WAIT ||
         campaign->state == (uint32_t)FI_CAMPAIGN_ACTIVE))
    {
        return FI_CAMPAIGN_UNSAFE;
    }
    campaign->initialized = 0u;
    if (provider == NULL || provider->get == NULL || provider->fingerprints == NULL ||
        predicate == NULL || options == NULL || io == NULL || io->safe == NULL ||
        io->safe_confirm == NULL || io->append == NULL || io->start == NULL || io->poll == NULL ||
        fi_predicate_valid(predicate) == 0 || options->cooldown_ms > 3600000u ||
        options->trigger_timeout_ms == 0u || options->trigger_timeout_ms > 60000u)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    if (provider->total == 0u || provider->total > FI_SWEEP_MAX_SHOTS ||
        provider->fingerprint_capacity < provider->total)
    {
        return FI_CAMPAIGN_BAD_PLAN;
    }
    if (options->journal_free_slots < (2u * provider->total) + 2u ||
        options->initial_sequence > UINT32_MAX - ((2u * provider->total) + 2u))
    {
        return FI_CAMPAIGN_NO_LOG_SPACE;
    }
    first_trigger = 0u;
    for (index = 0u; index < provider->total; ++index)
    {
        candidate = empty;
        if (provider->get(provider->source_context, index, &candidate) != 1 ||
            fi_plan_validate(&candidate, &provider->capability, &start_ns, &end_ns) != FI_OK ||
            (index != 0u && candidate.trigger != first_trigger))
        {
            return FI_CAMPAIGN_BAD_PLAN;
        }
        if (index == 0u)
        {
            first_trigger = candidate.trigger;
        }
        provider->fingerprints[index] = fi_campaign_plan_fingerprint(&candidate);
    }
    campaign->provider = *provider;
    campaign->provider_trigger = first_trigger;
    campaign->provider_mode = 1u;
    campaign->predicate = *predicate;
    campaign->options = *options;
    campaign->io = *io;
    campaign->context = context;
    campaign->state = (uint32_t)FI_CAMPAIGN_IDLE;
    campaign->error = (uint32_t)FI_CAMPAIGN_OK;
    campaign->attempt = 0u;
    campaign->sequence = options->initial_sequence;
    campaign->active_since_ms = 0u;
    campaign->wait_since_ms = 0u;
    campaign->active_limit_ms = 0u;
    campaign->backend_detail = (uint32_t)FI_BACKEND_DETAIL_NONE;
    campaign->initialized = FI_CAMPAIGN_INIT_MAGIC;
    return FI_CAMPAIGN_OK;
}

enum fi_campaign_error fi_campaign_begin(struct fi_campaign *campaign, uint32_t now_ms)
{
    struct fi_log_record record;

    if ((campaign == NULL) || (campaign->initialized != FI_CAMPAIGN_INIT_MAGIC) ||
        (campaign->state != (uint32_t)FI_CAMPAIGN_IDLE))
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    campaign->io.safe(campaign->context);
    record.event = (uint32_t)FI_LOG_CAMPAIGN;
    record.flags = 0u;
    record.uptime_ms = now_ms;
    record.data0 = fi_campaign_total(campaign);
    record.data1 = fi_campaign_mode(campaign);
    if (fi_append(campaign, &record) == 0)
    {
        return fi_fault(campaign, (enum fi_campaign_error)campaign->error);
    }
    campaign->wait_since_ms = now_ms;
    campaign->state = (uint32_t)FI_CAMPAIGN_WAIT;
    return FI_CAMPAIGN_OK;
}

static enum fi_campaign_error fi_finish_attempt(struct fi_campaign *campaign,
                                                const struct fi_time_ms *when,
                                                enum fi_log_event event,
                                                const struct fi_observation *observation)
{
    uint32_t matched;
    uint32_t flags;
    struct fi_log_record record;

    campaign->io.safe(campaign->context);
    matched = 0u;
    flags = 0u;
    if (observation != NULL)
    {
        matched = (uint32_t)fi_predicate_match(&campaign->predicate, observation);
        if (observation->valid != 0u)
        {
            flags |= 2u;
        }
    }
    if (matched != 0u)
    {
        flags |= 1u;
    }
    record.event = (uint32_t)event;
    record.flags = flags;
    record.uptime_ms = when->value;
    record.data0 = (observation == NULL) ? 0u : observation->kind;
    record.data1 = (observation == NULL)
                       ? (event == FI_LOG_ATTEMPT_ABORT ? campaign->backend_detail : 0u)
                       : (uint32_t)observation->value;
    if (fi_append(campaign, &record) == 0)
    {
        return fi_fault(campaign, (enum fi_campaign_error)campaign->error);
    }
    if (event == FI_LOG_ATTEMPT_ABORT)
    {
        campaign->error = (uint32_t)FI_CAMPAIGN_BACKEND_ERROR;
        return fi_terminal(campaign, FI_CAMPAIGN_FAULT, when);
    }
    if (matched != 0u)
    {
        return fi_terminal(campaign, FI_CAMPAIGN_SUCCESS, when);
    }
    campaign->attempt += 1u;
    if (campaign->attempt == fi_campaign_total(campaign))
    {
        return fi_terminal(campaign, FI_CAMPAIGN_EXHAUSTED, when);
    }
    campaign->wait_since_ms = when->value;
    campaign->state = (uint32_t)FI_CAMPAIGN_WAIT;
    return FI_CAMPAIGN_OK;
}

enum fi_campaign_error fi_campaign_poll(struct fi_campaign *campaign, uint32_t now_ms)
{
    struct fi_observation observation;
    struct fi_log_record record;
    struct fi_time_ms when;

    if (campaign == NULL || campaign->initialized != FI_CAMPAIGN_INIT_MAGIC)
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    when.value = now_ms;
    if (campaign->state == (uint32_t)FI_CAMPAIGN_WAIT)
    {
        uint32_t lease_ms;

        if ((campaign->attempt != 0u) &&
            ((uint32_t)(now_ms - campaign->wait_since_ms) < campaign->options.cooldown_ms))
        {
            return FI_CAMPAIGN_OK;
        }
        if (campaign->provider_mode == 1u)
        {
            if (fi_campaign_provider_get(campaign, campaign->attempt, &campaign->active_plan) == 0)
            {
                campaign->error = (uint32_t)FI_CAMPAIGN_BAD_PLAN;
                return fi_terminal(campaign, FI_CAMPAIGN_FAULT, &when);
            }
        }
        else if (fi_sweep_get(&campaign->sweep, campaign->attempt, &campaign->active_plan) !=
                 FI_SWEEP_OK)
        {
            return fi_fault(campaign, FI_CAMPAIGN_BAD_PLAN);
        }
        record.event = (uint32_t)FI_LOG_ATTEMPT_START;
        record.flags = 0u;
        record.uptime_ms = now_ms;
        record.data0 = campaign->attempt;
        record.data1 = campaign->active_plan.mode;
        if (fi_append(campaign, &record) == 0)
        {
            return fi_fault(campaign, (enum fi_campaign_error)campaign->error);
        }
        lease_ms = campaign->active_plan.lease_ns / 1000000u;
        if ((campaign->active_plan.lease_ns % 1000000u) != 0u)
        {
            lease_ms += 1u;
        }
        campaign->active_limit_ms = campaign->options.trigger_timeout_ms + lease_ms + 1u;
        campaign->active_since_ms = now_ms;
        campaign->backend_detail = (uint32_t)FI_BACKEND_DETAIL_NONE;
        campaign->state = (uint32_t)FI_CAMPAIGN_ACTIVE;
        if (campaign->io.start(campaign->context, &campaign->active_plan, campaign->attempt) == 0)
        {
            return fi_finish_attempt(campaign, &when, FI_LOG_ATTEMPT_ABORT, NULL);
        }
        return FI_CAMPAIGN_OK;
    }
    if (campaign->state == (uint32_t)FI_CAMPAIGN_ACTIVE)
    {
        int status;

        if ((uint32_t)(now_ms - campaign->active_since_ms) >= campaign->active_limit_ms)
        {
            return fi_finish_attempt(campaign, &when, FI_LOG_ATTEMPT_ABORT, NULL);
        }
        observation.kind = 0u;
        observation.valid = 0u;
        observation.value = 0;
        status = campaign->io.poll(campaign->context, &observation);
        if (status < 0)
        {
            return fi_finish_attempt(campaign, &when, FI_LOG_ATTEMPT_ABORT, NULL);
        }
        if (status > 0)
        {
            if ((campaign->predicate.kind == (uint32_t)FI_OBS_RESPONSE_RULE) &&
                (fi_response_observation_valid(&observation) == 0))
            {
                return fi_finish_attempt(campaign, &when, FI_LOG_ATTEMPT_ABORT, NULL);
            }
            return fi_finish_attempt(campaign, &when, FI_LOG_ATTEMPT_RESULT, &observation);
        }
    }
    return FI_CAMPAIGN_OK;
}

enum fi_campaign_error fi_campaign_cancel(struct fi_campaign *campaign, uint32_t now_ms)
{
    struct fi_log_record record;
    struct fi_time_ms when;

    if ((campaign == NULL) || (campaign->initialized != FI_CAMPAIGN_INIT_MAGIC) ||
        ((campaign->state != (uint32_t)FI_CAMPAIGN_WAIT) &&
         (campaign->state != (uint32_t)FI_CAMPAIGN_ACTIVE)))
    {
        return FI_CAMPAIGN_BAD_ARGUMENT;
    }
    when.value = now_ms;
    if (campaign->state == (uint32_t)FI_CAMPAIGN_ACTIVE)
    {
        campaign->io.safe(campaign->context);
        record.event = (uint32_t)FI_LOG_ATTEMPT_ABORT;
        record.flags = 0u;
        record.uptime_ms = now_ms;
        record.data0 = 0u;
        record.data1 = 0u;
        if (fi_append(campaign, &record) == 0)
        {
            return fi_fault(campaign, (enum fi_campaign_error)campaign->error);
        }
    }
    return fi_terminal(campaign, FI_CAMPAIGN_CANCELLED, &when);
}

int fi_campaign_set_backend_detail(struct fi_campaign *campaign, uint32_t detail)
{
    if (campaign == NULL || campaign->initialized != FI_CAMPAIGN_INIT_MAGIC ||
        campaign->state != (uint32_t)FI_CAMPAIGN_ACTIVE || detail > FI_BACKEND_DETAIL_MAX)
        return 0;
    campaign->backend_detail = detail;
    return 1;
}
