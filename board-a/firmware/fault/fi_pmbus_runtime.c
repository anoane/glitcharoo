#include "fi_pmbus_runtime.h"

#include <stddef.h>
#include <stdint.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(sizeof(struct fi_pmbr_event) <= 64u, "PMBus event grew beyond the log budget");
#endif

struct fi_pmbr_event_marker
{
    enum fi_pmbr_event_kind kind;
    uint32_t now_ms;
};

static enum fi_pmbr_status fi_pmbr_terminal_status(const struct fi_pmbr_runtime *runtime)
{
    if (runtime->actuator.touched != 0u)
    {
        return FI_PMBR_RESTORE_UNVERIFIED;
    }
    if ((runtime->guard_lost != 0u) || (runtime->poll_late != 0u) || (runtime->log_failed != 0u) ||
        (runtime->actuator.restore_verified == 0u))
    {
        return FI_PMBR_FAILED;
    }
    if (runtime->actuator.result == FI_PMBA_DONE)
    {
        return FI_PMBR_DONE;
    }
    if (runtime->actuator.result == FI_PMBA_MATCHED)
    {
        return FI_PMBR_MATCHED;
    }
    return FI_PMBR_FAILED;
}

static int fi_pmbr_timing_admitted(const struct fi_pmba_target_profile *profile,
                                   const struct fi_pmbr_timing *timing)
{
    uint64_t worst_restore_ms;

    /* A cancel can enter restore just after a poll. Each restore attempt
       needs a nominal write, at least one settle poll and a readback poll.
       The extra poll gap covers the settle interval's rounding. This bound
       is evaluated only after fi_pmba_validate_plan bounds the profile. */
    worst_restore_ms =
        (uint64_t)profile->restore_attempts *
        ((uint64_t)profile->settle_ms + (3u * (uint64_t)timing->maximum_poll_gap_ms));
    return profile->maximum_lease_ms >= timing->maximum_poll_gap_ms &&
           (uint64_t)profile->maximum_restore_ms >= worst_restore_ms;
}

static int fi_pmbr_emit(struct fi_pmbr_runtime *runtime, const struct fi_pmbr_event_marker *marker)
{
    struct fi_pmbr_event event;
    const struct fi_pmba_actuator *actuator;

    if ((runtime->log_failed != 0u) || (runtime->next_sequence == UINT32_MAX))
    {
        runtime->log_failed = 1u;
        fi_pmba_request_cancel(&runtime->actuator);
        return 0;
    }
    actuator = &runtime->actuator;
    event.sequence = runtime->next_sequence;
    event.now_ms = marker->now_ms;
    event.kind = (uint32_t)marker->kind;
    event.candidate_index = actuator->candidate_index;
    event.repeat_index = actuator->repeat_index;
    event.point_index = actuator->point_index;
    event.attempts_started = actuator->attempts_started;
    event.verified_setpoints = actuator->verified_setpoints;
    event.expected_mv = actuator->expected_mv;
    event.touched = actuator->touched;
    event.restore_verified = actuator->restore_verified;
    event.phase = actuator->phase;
    event.result = actuator->result;
    event.cause = actuator->cause;
    event.bus_status = actuator->last_bus_status;
    if (runtime->log.append(runtime->log.context, &event) != 1)
    {
        runtime->log_failed = 1u;
        fi_pmba_request_cancel(&runtime->actuator);
        return 0;
    }
    runtime->next_sequence += 1u;
    return 1;
}

enum fi_pmbr_status fi_pmbr_begin(struct fi_pmbr_runtime *runtime,
                                  const struct fi_pmba_target_profile *profile,
                                  const struct fi_pmba_plan *plan, const struct fi_pmba_bus *bus,
                                  const struct fi_pmba_stop *stop,
                                  const struct fi_pmbr_guard *guard, const struct fi_pmbr_log *log,
                                  const struct fi_pmbr_timing *timing)
{
    enum fi_pmba_result result;
    struct fi_pmbr_event_marker marker;
    uint32_t now_ms;

    if ((runtime == NULL) || (profile == NULL) || (plan == NULL) || (bus == NULL) ||
        (stop == NULL) || (stop->check == NULL) || (guard == NULL) || (guard->permitted == NULL) ||
        (log == NULL) || (log->append == NULL) || (timing == NULL) ||
        (timing->maximum_poll_gap_ms == 0u) ||
        (timing->maximum_poll_gap_ms > FI_PMBR_MAX_POLL_GAP_MS))
    {
        return FI_PMBR_REFUSED;
    }
    now_ms = timing->now_ms;
    if ((runtime->active != 0u) || (runtime->actuator.touched != 0u) ||
        (runtime->log_failed != 0u) || (guard->permitted(guard->context) != 1) ||
        (fi_pmba_validate_plan(profile, plan) != FI_PMBA_RUNNING) ||
        (fi_pmbr_timing_admitted(profile, timing) == 0))
    {
        return FI_PMBR_REFUSED;
    }
    result = fi_pmba_begin(&runtime->actuator, profile, plan, bus, stop, now_ms);
    if (result != FI_PMBA_RUNNING)
    {
        return FI_PMBR_REFUSED;
    }
    runtime->guard = *guard;
    runtime->log = *log;
    runtime->maximum_poll_gap_ms = timing->maximum_poll_gap_ms;
    runtime->last_poll_ms = now_ms;
    runtime->active = 1u;
    runtime->guard_lost = 0u;
    runtime->poll_late = 0u;
    runtime->last_phase = runtime->actuator.phase;
    runtime->last_result = runtime->actuator.result;
    runtime->last_attempts = runtime->actuator.attempts_started;
    runtime->last_verified_setpoints = runtime->actuator.verified_setpoints;
    runtime->last_touched = runtime->actuator.touched;
    runtime->last_restore_verified = runtime->actuator.restore_verified;
    marker.kind = FI_PMBR_EVENT_BEGIN;
    marker.now_ms = now_ms;
    if (fi_pmbr_emit(runtime, &marker) == 0)
    {
        /* No transaction has occurred. Cancellation terminates before the
           MODE read, so a failed log cannot start an unlogged campaign. */
        (void)fi_pmba_poll(&runtime->actuator, now_ms);
        runtime->active = 0u;
        return FI_PMBR_REFUSED;
    }
    return FI_PMBR_RUNNING;
}

enum fi_pmbr_status fi_pmbr_poll(struct fi_pmbr_runtime *runtime, uint32_t now_ms)
{
    struct fi_pmbr_event_marker marker;

    if (runtime == NULL)
    {
        return FI_PMBR_REFUSED;
    }
    if (runtime->active == 0u)
    {
        if (runtime->actuator.phase == FI_PMBA_PHASE_TERMINAL)
        {
            return fi_pmbr_terminal_status(runtime);
        }
        return FI_PMBR_REFUSED;
    }
    if ((uint32_t)(now_ms - runtime->last_poll_ms) > runtime->maximum_poll_gap_ms)
    {
        runtime->poll_late = 1u;
        fi_pmba_request_cancel(&runtime->actuator);
    }
    runtime->last_poll_ms = now_ms;
    if (runtime->guard.permitted(runtime->guard.context) != 1)
    {
        runtime->guard_lost = 1u;
        fi_pmba_request_cancel(&runtime->actuator);
    }
    (void)fi_pmba_poll(&runtime->actuator, now_ms);
    if ((runtime->last_phase != runtime->actuator.phase) ||
        (runtime->last_result != runtime->actuator.result) ||
        (runtime->last_attempts != runtime->actuator.attempts_started) ||
        (runtime->last_verified_setpoints != runtime->actuator.verified_setpoints) ||
        (runtime->last_touched != runtime->actuator.touched) ||
        (runtime->last_restore_verified != runtime->actuator.restore_verified))
    {
        if (runtime->actuator.phase == FI_PMBA_PHASE_TERMINAL)
        {
            marker.kind = FI_PMBR_EVENT_TERMINAL;
        }
        else
        {
            marker.kind = FI_PMBR_EVENT_TRANSITION;
        }
        marker.now_ms = now_ms;
        (void)fi_pmbr_emit(runtime, &marker);
    }
    runtime->last_phase = runtime->actuator.phase;
    runtime->last_result = runtime->actuator.result;
    runtime->last_attempts = runtime->actuator.attempts_started;
    runtime->last_verified_setpoints = runtime->actuator.verified_setpoints;
    runtime->last_touched = runtime->actuator.touched;
    runtime->last_restore_verified = runtime->actuator.restore_verified;
    if (runtime->actuator.phase == FI_PMBA_PHASE_TERMINAL)
    {
        runtime->active = 0u;
        return fi_pmbr_terminal_status(runtime);
    }
    return FI_PMBR_RUNNING;
}

void fi_pmbr_request_cancel(struct fi_pmbr_runtime *runtime)
{
    if ((runtime != NULL) && (runtime->active != 0u))
    {
        fi_pmba_request_cancel(&runtime->actuator);
    }
}
