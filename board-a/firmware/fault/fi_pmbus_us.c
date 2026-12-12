/* Method credit: dalzyu/pico-ga100vfi, commit e1ebd972f28ebd621c483a6c8d9f0ab69b3ba73c,
 * and darkmaniac7/cmp170hx-8gb-vfi-tools, commit b0af266c849d65e129e933f3aedfa16c54a12316.
 * This finite Board A C89 PMBus timeline core is rewritten.
 * MIT permission notices: ../../../THIRD_PARTY_NOTICES.md.
 */
#include "fi_pmbus_us.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_PMBUS_US_MAX_EVENTS == 128u, "PMBus event bound changed");
#endif

static int fi_pmbus_us_profile_valid(const struct fi_pmbus_us_profile *profile)
{
    if ((profile == NULL) || (fi_mp2888b_vid_validate(&profile->vid) != FI_MP2888B_VID_OK) ||
        (profile->write_worst_us == 0u) || (profile->write_worst_us > 100000u) ||
        (profile->read_worst_us == 0u) || (profile->read_worst_us > 100000u) ||
        (profile->trigger_worst_us == 0u) || (profile->trigger_worst_us > 100000u) ||
        (profile->maximum_lateness_us > 100000u) || (profile->maximum_preflight_age_us == 0u) ||
        (profile->maximum_preflight_age_us > 100000u) ||
        (profile->rail_lag_min_us > profile->rail_lag_max_us) ||
        (profile->rail_lag_max_us > 100000u) || (profile->trigger_guard_us > 100000u) ||
        (profile->maximum_window_us == 0u) ||
        (profile->maximum_window_us > FI_PMBUS_US_MAX_LEASE_US) ||
        (profile->active_lease_us == 0u) || (profile->active_lease_us > FI_PMBUS_US_MAX_LEASE_US) ||
        (profile->restore_deadline_us == 0u) ||
        (profile->restore_deadline_us > FI_PMBUS_US_MAX_LEASE_US) ||
        ((uint64_t)profile->restore_deadline_us <
         (uint64_t)profile->write_worst_us + (uint64_t)profile->read_worst_us) ||
        (profile->restore_attempts == 0u) ||
        (profile->restore_attempts > FI_PMBUS_US_MAX_RESTORE_ATTEMPTS))
    {
        return 0;
    }
    return 1;
}

static int fi_pmbus_us_append(struct fi_pmbus_us_plan *plan, int64_t relative_us,
                              const struct fi_pmbus_us_event *template_event)
{
    struct fi_pmbus_us_event *event;

    if ((plan->count >= FI_PMBUS_US_MAX_EVENTS) ||
        (relative_us < -(int64_t)FI_PMBUS_US_MAX_LEASE_US) ||
        (relative_us > (int64_t)FI_PMBUS_US_MAX_LEASE_US))
    {
        return 0;
    }
    event = &plan->events[plan->count];
    event->relative_us = (int32_t)relative_us;
    event->due_us = 0u;
    event->requested_mv = template_event->requested_mv;
    event->code = template_event->code;
    event->kind = template_event->kind;
    plan->count++;
    return 1;
}

enum fi_pmbus_us_plan_result fi_pmbus_us_compile(struct fi_pmbus_us_plan *plan,
                                                 const struct fi_pmbus_us_profile *profile,
                                                 const struct fi_pmbus_us_train *train)
{
    uint16_t dip_code;
    uint16_t restore_code;
    uint16_t nominal_code;
    uint32_t actual_uv;
    uint32_t burst;
    uint32_t pulse;
    uint32_t index;
    uint32_t shift;
    int64_t span;
    int64_t burst_start;
    int64_t relative_us;
    int64_t final_us;
    int64_t window_us;
    struct fi_pmbus_us_event dip_event;
    struct fi_pmbus_us_event restore_event;
    struct fi_pmbus_us_event nominal_event;

    if (plan == NULL)
    {
        return FI_PMBUS_US_PLAN_NULL;
    }
    plan->count = 0u;
    if ((profile == NULL) || (train == NULL))
    {
        return FI_PMBUS_US_PLAN_NULL;
    }
    if (fi_pmbus_us_profile_valid(profile) == 0)
    {
        return FI_PMBUS_US_PLAN_PROFILE;
    }
    if ((train->pulse_count == 0u) || (train->pulse_count > FI_PMBUS_US_MAX_PULSES) ||
        (train->burst_count == 0u) || (train->burst_count > FI_PMBUS_US_MAX_BURSTS) ||
        ((2u * train->pulse_count * train->burst_count) + 1u > FI_PMBUS_US_MAX_EVENTS) ||
        (train->pulse_width_us < profile->write_worst_us) ||
        (train->pulse_width_us > FI_PMBUS_US_MAX_LEASE_US) ||
        (train->final_nominal_gap_us < profile->write_worst_us) ||
        (train->final_nominal_gap_us > FI_PMBUS_US_MAX_LEASE_US) ||
        (train->delay_us < profile->rail_lag_min_us) ||
        (train->delay_us > profile->rail_lag_max_us) || (train->owns_trigger > 1u) ||
        ((train->pulse_count == 1u) && (train->gap_us != 0u)) ||
        ((train->pulse_count > 1u) && (train->gap_us < profile->write_worst_us)) ||
        (train->gap_us > FI_PMBUS_US_MAX_LEASE_US) ||
        ((train->burst_count == 1u) && (train->interval_us != 0u)) ||
        ((train->burst_count > 1u) && (train->interval_us < profile->write_worst_us)) ||
        (train->interval_us > FI_PMBUS_US_MAX_LEASE_US) ||
        ((int64_t)train->t_dip_us < -(int64_t)FI_PMBUS_US_MAX_LEASE_US) ||
        ((int64_t)train->t_dip_us > (int64_t)FI_PMBUS_US_MAX_LEASE_US))
    {
        return FI_PMBUS_US_PLAN_RANGE;
    }
    if ((fi_mp2888b_vid_from_mv(&profile->vid, train->v_dip_mv, &dip_code, &actual_uv) !=
         FI_MP2888B_VID_OK) ||
        (fi_mp2888b_vid_from_mv(&profile->vid, train->v_restore_mv, &restore_code, &actual_uv) !=
         FI_MP2888B_VID_OK) ||
        (fi_mp2888b_vid_from_mv(&profile->vid, profile->vid.nominal_mv, &nominal_code,
                                &actual_uv) != FI_MP2888B_VID_OK))
    {
        return FI_PMBUS_US_PLAN_RANGE;
    }
    if ((fi_mp2888b_vid_check_step(&profile->vid, nominal_code, dip_code) != FI_MP2888B_VID_OK) ||
        (fi_mp2888b_vid_check_step(&profile->vid, dip_code, restore_code) != FI_MP2888B_VID_OK) ||
        (fi_mp2888b_vid_check_step(&profile->vid, restore_code, nominal_code) != FI_MP2888B_VID_OK))
    {
        return FI_PMBUS_US_PLAN_STEP;
    }
    plan->profile = *profile;
    plan->train = *train;
    plan->nominal_code = nominal_code;
    dip_event.requested_mv = train->v_dip_mv;
    dip_event.code = dip_code;
    dip_event.kind = FI_PMBUS_US_DIP;
    restore_event.requested_mv = train->v_restore_mv;
    restore_event.code = restore_code;
    restore_event.kind = FI_PMBUS_US_PULSE_RESTORE;
    nominal_event.requested_mv = profile->vid.nominal_mv;
    nominal_event.code = nominal_code;
    nominal_event.kind = FI_PMBUS_US_FINAL_NOMINAL;
    span = ((int64_t)train->pulse_count * (int64_t)train->pulse_width_us) +
           ((int64_t)(train->pulse_count - 1u) * (int64_t)train->gap_us);
    for (burst = 0u; burst < train->burst_count; ++burst)
    {
        burst_start = (int64_t)burst * (span + (int64_t)train->interval_us);
        for (pulse = 0u; pulse < train->pulse_count; ++pulse)
        {
            relative_us =
                (int64_t)train->t_dip_us + burst_start +
                ((int64_t)pulse * ((int64_t)train->pulse_width_us + (int64_t)train->gap_us)) -
                (int64_t)train->delay_us;
            if ((fi_pmbus_us_append(plan, relative_us, &dip_event) == 0) ||
                (fi_pmbus_us_append(plan, relative_us + (int64_t)train->pulse_width_us,
                                    &restore_event) == 0))
            {
                plan->count = 0u;
                return FI_PMBUS_US_PLAN_LEASE;
            }
        }
    }
    final_us =
        (int64_t)plan->events[plan->count - 1u].relative_us + (int64_t)train->final_nominal_gap_us;
    if (fi_pmbus_us_append(plan, final_us, &nominal_event) == 0)
    {
        plan->count = 0u;
        return FI_PMBUS_US_PLAN_LEASE;
    }
    shift = plan->events[0].relative_us < 0 ? (uint32_t)(-plan->events[0].relative_us) : 0u;
    plan->trigger_due_us = shift;
    for (index = 0u; index < plan->count; ++index)
    {
        int64_t at_us;

        at_us = (int64_t)plan->events[index].relative_us;
        if ((train->owns_trigger == 0u) && (at_us < 0))
        {
            return FI_PMBUS_US_PLAN_TRIGGER;
        }
        if ((train->owns_trigger != 0u) &&
            (at_us < (int64_t)profile->trigger_worst_us + (int64_t)profile->trigger_guard_us) &&
            (at_us + (int64_t)profile->write_worst_us > -(int64_t)profile->trigger_guard_us))
        {
            return FI_PMBUS_US_PLAN_TRIGGER;
        }
        if (index > 0u && (at_us - (int64_t)plan->events[index - 1u].relative_us <
                           (int64_t)profile->write_worst_us))
        {
            return FI_PMBUS_US_PLAN_OVERLAP;
        }
        plan->events[index].due_us = (uint32_t)(at_us + (int64_t)shift);
    }
    window_us = (int64_t)plan->events[plan->count - 1u].relative_us +
                (int64_t)profile->write_worst_us - (int64_t)plan->events[0].relative_us;
    if ((window_us > (int64_t)profile->maximum_window_us) ||
        ((int64_t)plan->events[0].relative_us < -(int64_t)profile->active_lease_us) ||
        ((int64_t)plan->events[plan->count - 1u].relative_us + (int64_t)profile->write_worst_us >
         (int64_t)profile->active_lease_us) ||
        ((uint64_t)plan->events[plan->count - 1u].due_us + (uint64_t)profile->write_worst_us +
             (uint64_t)profile->read_worst_us + (uint64_t)profile->maximum_lateness_us >=
         (uint64_t)profile->active_lease_us) ||
        ((train->owns_trigger != 0u) &&
         ((uint64_t)plan->trigger_due_us + (uint64_t)profile->trigger_worst_us +
              (uint64_t)profile->read_worst_us + (uint64_t)profile->maximum_lateness_us >=
          (uint64_t)profile->active_lease_us)))
    {
        return FI_PMBUS_US_PLAN_LEASE;
    }
    plan->command_window_us = (uint32_t)window_us;
    return FI_PMBUS_US_PLAN_OK;
}

static int fi_pmbus_us_read_code(struct fi_pmbus_us_executor *executor, uint16_t *code)
{
    uint8_t bytes[3];
    uint32_t length;
    uint32_t started_us;
    uint32_t ended_us;
    uint32_t actual_uv;
    enum fi_pmbus_us_bus_result result;

    length = executor->plan.profile.vid.use_pec != 0u ? 3u : 2u;
    bytes[0] = 0u;
    bytes[1] = 0u;
    bytes[2] = 0u;
    started_us = executor->io.now_us(executor->io.context);
    result = executor->io.read_command(executor->io.context,
                                       (uint8_t)executor->plan.profile.vid.address_7bit,
                                       (uint8_t)FI_MP2888B_VOUT_COMMAND, bytes, length);
    ended_us = executor->io.now_us(executor->io.context);
    executor->last_bus_result = result;
    if ((result != FI_PMBUS_US_BUS_OK) ||
        ((uint32_t)(ended_us - started_us) > executor->plan.profile.read_worst_us) ||
        (fi_mp2888b_vid_check_command_read(&executor->plan.profile.vid, bytes, length, code,
                                           &actual_uv) != FI_MP2888B_VID_OK))
    {
        return 0;
    }
    return 1;
}

static void fi_pmbus_us_begin_restore(struct fi_pmbus_us_executor *executor,
                                      enum fi_pmbus_us_cause cause)
{
    if (executor->cause == FI_PMBUS_US_CAUSE_NONE)
    {
        executor->cause = cause;
    }
    if (executor->touched == 0u)
    {
        executor->phase = FI_PMBUS_US_ABORTED;
        return;
    }
    executor->restore_started_us = executor->io.now_us(executor->io.context);
    executor->restore_tries = 0u;
    executor->phase = FI_PMBUS_US_RESTORE_WRITE;
}

static enum fi_pmbus_us_step fi_pmbus_us_terminal(const struct fi_pmbus_us_executor *executor)
{
    if (executor->phase == FI_PMBUS_US_COMPLETE)
    {
        return FI_PMBUS_US_COMMAND_VERIFIED;
    }
    if (executor->phase == FI_PMBUS_US_ABORTED)
    {
        if ((executor->trigger_attempted != 0u) && (executor->trigger_released == 0u))
        {
            return FI_PMBUS_US_ABORT_TRIGGER_UNCERTAIN;
        }
        return executor->touched != 0u ? FI_PMBUS_US_ABORT_REGISTER_RESTORED
                                       : FI_PMBUS_US_ABORT_UNTOUCHED;
    }
    if (executor->phase == FI_PMBUS_US_RESTORE_FAULT)
    {
        return FI_PMBUS_US_RESTORE_UNVERIFIED;
    }
    return FI_PMBUS_US_WAIT;
}

static int fi_pmbus_us_io_valid(const struct fi_pmbus_us_executor *executor)
{
    return (executor->io.now_us != NULL) && (executor->io.write != NULL) &&
           (executor->io.read_command != NULL) &&
           ((executor->plan.train.owns_trigger == 0u) || (executor->io.release_trigger != NULL)) &&
           (executor->plan.profile.vid.address_7bit == executor->admitted_address_7bit);
}

static enum fi_pmbus_us_step fi_pmbus_us_latch_invalid(struct fi_pmbus_us_executor *executor)
{
    if (executor->cause == FI_PMBUS_US_CAUSE_NONE)
    {
        executor->cause = FI_PMBUS_US_CAUSE_INVALID_STATE;
    }
    if (executor->touched != 0u)
    {
        executor->restore_cause = FI_PMBUS_US_CAUSE_INVALID_STATE;
        executor->phase = FI_PMBUS_US_RESTORE_FAULT;
    }
    else
    {
        executor->phase = FI_PMBUS_US_ABORTED;
    }
    return fi_pmbus_us_terminal(executor);
}

enum fi_pmbus_us_plan_result fi_pmbus_us_prepare(struct fi_pmbus_us_executor *executor,
                                                 const struct fi_pmbus_us_profile *profile,
                                                 const struct fi_pmbus_us_train *train,
                                                 const struct fi_pmbus_us_io *io)
{
    enum fi_pmbus_us_plan_result result;

    if ((executor == NULL) || (io == NULL))
    {
        return FI_PMBUS_US_PLAN_NULL;
    }
    if ((io->now_us == NULL) || (io->write == NULL) || (io->read_command == NULL) ||
        ((train != NULL) && (train->owns_trigger != 0u) && (io->release_trigger == NULL)))
    {
        return FI_PMBUS_US_PLAN_NULL;
    }
    if (executor->phase != FI_PMBUS_US_EMPTY)
    {
        return FI_PMBUS_US_PLAN_RANGE;
    }
    result = fi_pmbus_us_compile(&executor->plan, profile, train);
    if (result != FI_PMBUS_US_PLAN_OK)
    {
        return result;
    }
    executor->io = *io;
    executor->origin_us = 0u;
    executor->admitted_address_7bit = profile->vid.address_7bit;
    executor->baseline_captured_us = 0u;
    executor->last_elapsed_us = 0u;
    executor->restore_started_us = 0u;
    executor->restore_tries = 0u;
    executor->next_event = 0u;
    executor->touched = 0u;
    executor->trigger_attempted = 0u;
    executor->trigger_released = 0u;
    executor->baseline_code = 0u;
    executor->cause = FI_PMBUS_US_CAUSE_NONE;
    executor->restore_cause = FI_PMBUS_US_CAUSE_NONE;
    executor->last_bus_result = FI_PMBUS_US_BUS_OK;
    executor->last_measurement.event_index = 0u;
    executor->last_measurement.requested_start_us = 0u;
    executor->last_measurement.callback_enter_us = 0u;
    executor->last_measurement.callback_return_us = 0u;
    executor->last_measurement.bus_result = FI_PMBUS_US_BUS_OK;
    executor->phase = FI_PMBUS_US_READY;
    return FI_PMBUS_US_PLAN_OK;
}

int fi_pmbus_us_capture(struct fi_pmbus_us_executor *executor)
{
    uint16_t code;

    if ((executor == NULL) || (executor->phase != FI_PMBUS_US_READY))
    {
        return 0;
    }
    if (fi_pmbus_us_io_valid(executor) == 0)
    {
        (void)fi_pmbus_us_latch_invalid(executor);
        return 0;
    }
    if ((fi_pmbus_us_read_code(executor, &code) == 0) || (code != executor->plan.nominal_code))
    {
        executor->cause = FI_PMBUS_US_CAUSE_READBACK;
        return 0;
    }
    executor->baseline_code = code;
    executor->baseline_captured_us = executor->io.now_us(executor->io.context);
    executor->cause = FI_PMBUS_US_CAUSE_NONE;
    executor->phase = FI_PMBUS_US_CAPTURED;
    return 1;
}

int fi_pmbus_us_start(struct fi_pmbus_us_executor *executor, uint32_t origin_us)
{
    uint32_t now_us;

    if ((executor == NULL) || (executor->phase != FI_PMBUS_US_CAPTURED))
    {
        return 0;
    }
    if (fi_pmbus_us_io_valid(executor) == 0)
    {
        (void)fi_pmbus_us_latch_invalid(executor);
        return 0;
    }
    now_us = executor->io.now_us(executor->io.context);
    if (((uint32_t)(now_us - origin_us) > executor->plan.profile.maximum_lateness_us) ||
        ((uint32_t)(origin_us - executor->baseline_captured_us) >
         executor->plan.profile.maximum_preflight_age_us) ||
        ((uint32_t)(now_us - executor->baseline_captured_us) >
         executor->plan.profile.maximum_preflight_age_us))
    {
        executor->cause = FI_PMBUS_US_CAUSE_TIMING;
        return 0;
    }
    executor->origin_us = origin_us;
    executor->last_elapsed_us = (uint32_t)(now_us - origin_us);
    executor->phase = FI_PMBUS_US_ACTIVE;
    return 1;
}

static enum fi_pmbus_us_step fi_pmbus_us_restore_poll(struct fi_pmbus_us_executor *executor,
                                                      uint32_t now_us)
{
    uint8_t frame[4];
    uint32_t length;
    uint32_t started_us;
    uint32_t ended_us;
    uint16_t code;
    enum fi_pmbus_us_bus_result result;

    if ((uint32_t)(now_us - executor->restore_started_us) >
        executor->plan.profile.restore_deadline_us)
    {
        executor->phase = FI_PMBUS_US_RESTORE_FAULT;
        executor->restore_cause = FI_PMBUS_US_CAUSE_RESTORE_DEADLINE;
        return FI_PMBUS_US_RESTORE_UNVERIFIED;
    }
    if (executor->phase == FI_PMBUS_US_RESTORE_WRITE)
    {
        if (executor->restore_tries >= executor->plan.profile.restore_attempts)
        {
            executor->phase = FI_PMBUS_US_RESTORE_FAULT;
            return FI_PMBUS_US_RESTORE_UNVERIFIED;
        }
        executor->restore_tries++;
        if (fi_mp2888b_vid_write_command(&executor->plan.profile.vid, executor->baseline_code,
                                         frame, &length) != FI_MP2888B_VID_OK)
        {
            executor->phase = FI_PMBUS_US_RESTORE_FAULT;
            return FI_PMBUS_US_RESTORE_UNVERIFIED;
        }
        started_us = executor->io.now_us(executor->io.context);
        result = executor->io.write(
            executor->io.context, (uint8_t)executor->plan.profile.vid.address_7bit, frame, length);
        ended_us = executor->io.now_us(executor->io.context);
        executor->last_bus_result = result;
        if (result != FI_PMBUS_US_BUS_OK)
        {
            executor->restore_cause = FI_PMBUS_US_CAUSE_BUS;
        }
        if (result == FI_PMBUS_US_BUS_OK)
        {
            executor->phase = FI_PMBUS_US_RESTORE_VERIFY;
        }
        if ((uint32_t)(ended_us - started_us) > executor->plan.profile.write_worst_us)
        {
            executor->restore_cause = FI_PMBUS_US_CAUSE_TIMING;
        }
        return FI_PMBUS_US_WAIT;
    }
    if (fi_pmbus_us_read_code(executor, &code) != 0 && code == executor->baseline_code)
    {
        executor->phase = FI_PMBUS_US_ABORTED;
        return fi_pmbus_us_terminal(executor);
    }
    executor->restore_cause = FI_PMBUS_US_CAUSE_READBACK;
    if (executor->restore_tries >= executor->plan.profile.restore_attempts)
    {
        executor->phase = FI_PMBUS_US_RESTORE_FAULT;
        return FI_PMBUS_US_RESTORE_UNVERIFIED;
    }
    executor->phase = FI_PMBUS_US_RESTORE_WRITE;
    return FI_PMBUS_US_WAIT;
}

enum fi_pmbus_us_step fi_pmbus_us_poll(struct fi_pmbus_us_executor *executor)
{
    uint32_t now_us;
    uint32_t elapsed_us;
    uint32_t started_us;
    uint32_t ended_us;
    uint32_t length;
    uint8_t frame[4];
    uint16_t code;
    const struct fi_pmbus_us_event *event;
    enum fi_pmbus_us_bus_result result;

    if (executor == NULL)
    {
        return FI_PMBUS_US_REFUSED;
    }
    if ((executor->phase == FI_PMBUS_US_COMPLETE) || (executor->phase == FI_PMBUS_US_ABORTED) ||
        (executor->phase == FI_PMBUS_US_RESTORE_FAULT))
    {
        return fi_pmbus_us_terminal(executor);
    }
    if ((executor->phase != FI_PMBUS_US_ACTIVE) && (executor->phase != FI_PMBUS_US_FINAL_VERIFY) &&
        (executor->phase != FI_PMBUS_US_RESTORE_WRITE) &&
        (executor->phase != FI_PMBUS_US_RESTORE_VERIFY))
    {
        return FI_PMBUS_US_REFUSED;
    }
    if (fi_pmbus_us_io_valid(executor) == 0)
    {
        return fi_pmbus_us_latch_invalid(executor);
    }
    now_us = executor->io.now_us(executor->io.context);
    if ((executor->phase == FI_PMBUS_US_RESTORE_WRITE) ||
        (executor->phase == FI_PMBUS_US_RESTORE_VERIFY))
    {
        return fi_pmbus_us_restore_poll(executor, now_us);
    }
    elapsed_us = (uint32_t)(now_us - executor->origin_us);
    if ((elapsed_us < executor->last_elapsed_us) ||
        (elapsed_us >= executor->plan.profile.active_lease_us))
    {
        fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_LEASE);
        return fi_pmbus_us_terminal(executor);
    }
    executor->last_elapsed_us = elapsed_us;
    if ((executor->plan.count == 0u) || (executor->plan.count > FI_PMBUS_US_MAX_EVENTS) ||
        ((executor->phase == FI_PMBUS_US_ACTIVE) &&
         (executor->next_event >= executor->plan.count)) ||
        ((executor->phase == FI_PMBUS_US_FINAL_VERIFY) &&
         (executor->next_event != executor->plan.count)))
    {
        fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_READBACK);
        return fi_pmbus_us_terminal(executor);
    }
    if ((executor->plan.train.owns_trigger != 0u) && (executor->trigger_released == 0u) &&
        (elapsed_us >= executor->plan.trigger_due_us) &&
        (executor->next_event < executor->plan.count) &&
        (executor->plan.events[executor->next_event].due_us < executor->plan.trigger_due_us))
    {
        fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_TIMING);
        return fi_pmbus_us_terminal(executor);
    }
    if ((executor->plan.train.owns_trigger != 0u) && (executor->trigger_released == 0u) &&
        (elapsed_us >= executor->plan.trigger_due_us))
    {
        if (elapsed_us - executor->plan.trigger_due_us > executor->plan.profile.maximum_lateness_us)
        {
            fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_TIMING);
            return fi_pmbus_us_terminal(executor);
        }
        started_us = executor->io.now_us(executor->io.context);
        if ((uint32_t)(started_us - executor->origin_us) - executor->plan.trigger_due_us >
            executor->plan.profile.maximum_lateness_us)
        {
            fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_TIMING);
            return fi_pmbus_us_terminal(executor);
        }
        executor->trigger_attempted = 1u;
        if (executor->io.release_trigger(executor->io.context) != 1)
        {
            fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_TRIGGER_UNCERTAIN);
            return fi_pmbus_us_terminal(executor);
        }
        ended_us = executor->io.now_us(executor->io.context);
        executor->trigger_released = 1u;
        if ((uint32_t)(ended_us - started_us) > executor->plan.profile.trigger_worst_us)
        {
            fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_TIMING);
            return fi_pmbus_us_terminal(executor);
        }
        return FI_PMBUS_US_TRIGGER_RELEASED;
    }
    if (executor->phase == FI_PMBUS_US_FINAL_VERIFY)
    {
        if ((executor->plan.train.owns_trigger != 0u) && (executor->trigger_released == 0u))
        {
            return FI_PMBUS_US_WAIT;
        }
        if (fi_pmbus_us_read_code(executor, &code) == 0 || code != executor->baseline_code)
        {
            fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_READBACK);
            return fi_pmbus_us_terminal(executor);
        }
        if ((uint32_t)(executor->io.now_us(executor->io.context) - executor->origin_us) >=
            executor->plan.profile.active_lease_us)
        {
            fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_LEASE);
            return fi_pmbus_us_terminal(executor);
        }
        executor->phase = FI_PMBUS_US_COMPLETE;
        return FI_PMBUS_US_COMMAND_VERIFIED;
    }
    event = &executor->plan.events[executor->next_event];
    if (elapsed_us < event->due_us)
    {
        return FI_PMBUS_US_WAIT;
    }
    if (elapsed_us - event->due_us > executor->plan.profile.maximum_lateness_us)
    {
        fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_TIMING);
        return fi_pmbus_us_terminal(executor);
    }
    if (fi_mp2888b_vid_write_command(&executor->plan.profile.vid, event->code, frame, &length) !=
        FI_MP2888B_VID_OK)
    {
        fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_READBACK);
        return fi_pmbus_us_terminal(executor);
    }
    started_us = executor->io.now_us(executor->io.context);
    if ((uint32_t)(started_us - executor->origin_us) - event->due_us >
        executor->plan.profile.maximum_lateness_us)
    {
        fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_TIMING);
        return fi_pmbus_us_terminal(executor);
    }
    executor->touched = 1u; /* A failed callback may still have reached the regulator. */
    result = executor->io.write(executor->io.context,
                                (uint8_t)executor->plan.profile.vid.address_7bit, frame, length);
    ended_us = executor->io.now_us(executor->io.context);
    executor->last_bus_result = result;
    executor->last_measurement.event_index = executor->next_event;
    executor->last_measurement.requested_start_us = event->due_us;
    executor->last_measurement.callback_enter_us = (uint32_t)(started_us - executor->origin_us);
    executor->last_measurement.callback_return_us = (uint32_t)(ended_us - executor->origin_us);
    executor->last_measurement.bus_result = result;
    if ((result != FI_PMBUS_US_BUS_OK) ||
        ((uint32_t)(ended_us - started_us) > executor->plan.profile.write_worst_us))
    {
        fi_pmbus_us_begin_restore(executor, result != FI_PMBUS_US_BUS_OK
                                                ? FI_PMBUS_US_CAUSE_BUS
                                                : FI_PMBUS_US_CAUSE_TIMING);
        return FI_PMBUS_US_WAIT;
    }
    executor->next_event++;
    if (executor->next_event == executor->plan.count)
    {
        executor->phase = FI_PMBUS_US_FINAL_VERIFY;
    }
    return FI_PMBUS_US_EVENT_WRITTEN;
}

enum fi_pmbus_us_step fi_pmbus_us_cancel(struct fi_pmbus_us_executor *executor)
{
    if (executor == NULL)
    {
        return FI_PMBUS_US_REFUSED;
    }
    if ((executor->phase == FI_PMBUS_US_COMPLETE) || (executor->phase == FI_PMBUS_US_ABORTED) ||
        (executor->phase == FI_PMBUS_US_RESTORE_FAULT))
    {
        return fi_pmbus_us_terminal(executor);
    }
    if (executor->phase == FI_PMBUS_US_EMPTY)
    {
        return FI_PMBUS_US_REFUSED;
    }
    if (fi_pmbus_us_io_valid(executor) == 0)
    {
        return fi_pmbus_us_latch_invalid(executor);
    }
    if ((executor->phase == FI_PMBUS_US_RESTORE_WRITE) ||
        (executor->phase == FI_PMBUS_US_RESTORE_VERIFY))
    {
        return FI_PMBUS_US_WAIT;
    }
    if ((executor->phase == FI_PMBUS_US_READY) || (executor->phase == FI_PMBUS_US_CAPTURED) ||
        (executor->phase == FI_PMBUS_US_ACTIVE) || (executor->phase == FI_PMBUS_US_FINAL_VERIFY))
    {
        fi_pmbus_us_begin_restore(executor, FI_PMBUS_US_CAUSE_CANCEL);
        return fi_pmbus_us_terminal(executor);
    }
    return FI_PMBUS_US_REFUSED;
}
