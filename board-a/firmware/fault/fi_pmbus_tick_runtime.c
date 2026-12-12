#include "fi_pmbus_tick_runtime.h"

#include <stddef.h>
#include <stdint.h>

#define FI_PMBUS_TICK_RUNTIME_MAX_ELAPSED_US 1200000000u

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_PMBUS_TICK_RUNTIME_MAX_ELAPSED_US < 2147483648u,
               "Tick runtime elapsed bound must remain below half-wrap");
#endif

static uint64_t fi_pmbus_tick_runtime_read(struct fi_pmbus_tick_runtime *runtime)
{
    uint64_t ticks;

    ticks = runtime->clock.now_ticks(runtime->clock.context);
    if ((runtime->clock_active != 0u) && (ticks < runtime->last_ticks))
    {
        runtime->clock_fault = 1u;
    }
    runtime->last_ticks = ticks;
    return ticks;
}

static uint32_t fi_pmbus_tick_runtime_now_us(void *context)
{
    struct fi_pmbus_tick_runtime *runtime;
    uint64_t ticks;
    uint64_t elapsed_ticks;
    uint64_t shifted_ticks;
    uint64_t elapsed_us;
    int32_t fine_ticks;

    runtime = (struct fi_pmbus_tick_runtime *)context;
    if ((runtime->clock_active == 0u) || (runtime->clock_fault != 0u))
    {
        return runtime->physical_io.now_us(runtime->physical_io.context);
    }
    ticks = fi_pmbus_tick_runtime_read(runtime);
    if ((runtime->clock_fault != 0u) || (ticks < runtime->origin_ticks))
    {
        runtime->clock_fault = 1u;
        return runtime->physical_io.now_us(runtime->physical_io.context);
    }
    elapsed_ticks = ticks - runtime->origin_ticks;
    if (elapsed_ticks >
        ((uint64_t)FI_PMBUS_TICK_RUNTIME_MAX_ELAPSED_US) * FI_PMBUS_TICK_PLAN_TICKS_PER_US)
    {
        runtime->clock_fault = 1u;
        return runtime->physical_io.now_us(runtime->physical_io.context);
    }
    fine_ticks = runtime->timeline.fine.ticks;
    if (fine_ticks >= 0)
    {
        if (elapsed_ticks < (uint64_t)fine_ticks)
        {
            return runtime->origin_us;
        }
        shifted_ticks = elapsed_ticks - (uint64_t)fine_ticks;
    }
    else
    {
        shifted_ticks = elapsed_ticks + (uint64_t)(-(int64_t)fine_ticks);
    }
    /* A short command train stays inside 32-bit relative ticks. Cortex-M4
       has 32-bit divide in hardware, while the 64-bit path calls libgcc.
       Keep the latter for long leases and restoration. */
    if (shifted_ticks <= (uint64_t)UINT32_MAX)
    {
        elapsed_us = (uint32_t)shifted_ticks / FI_PMBUS_TICK_PLAN_TICKS_PER_US;
    }
    else
    {
        elapsed_us = shifted_ticks / FI_PMBUS_TICK_PLAN_TICKS_PER_US;
    }
    if (elapsed_us > FI_PMBUS_TICK_RUNTIME_MAX_ELAPSED_US)
    {
        runtime->clock_fault = 1u;
        return runtime->physical_io.now_us(runtime->physical_io.context);
    }
    return runtime->origin_us + (uint32_t)elapsed_us;
}

static int fi_pmbus_tick_runtime_due(struct fi_pmbus_tick_runtime *runtime, int64_t due_ticks,
                                     uint64_t at_ticks)
{
    uint64_t elapsed_ticks;
    uint64_t lateness_ticks;

    if ((runtime->clock_fault != 0u) || (at_ticks < runtime->origin_ticks) || (due_ticks < 0))
    {
        return 0;
    }
    elapsed_ticks = at_ticks - runtime->origin_ticks;
    lateness_ticks = ((uint64_t)runtime->executor.plan.profile.maximum_lateness_us) *
                     FI_PMBUS_TICK_PLAN_TICKS_PER_US;
    if ((elapsed_ticks < (uint64_t)due_ticks) ||
        (elapsed_ticks - (uint64_t)due_ticks > lateness_ticks))
    {
        return 0;
    }
    return 1;
}

static enum fi_pmbus_us_bus_result fi_pmbus_tick_runtime_write(void *context, uint8_t address_7bit,
                                                               const uint8_t *bytes,
                                                               uint32_t length)
{
    struct fi_pmbus_tick_runtime *runtime;
    enum fi_pmbus_us_bus_result result;
    uint64_t started_ticks;
    uint64_t ended_ticks;

    runtime = (struct fi_pmbus_tick_runtime *)context;
    if (runtime->clock_fault != 0u)
    {
        /* Restoration uses the original bus and coarse clock after a fine
           clock fault. A nominal write must remain possible. */
        if (runtime->executor.phase == FI_PMBUS_US_RESTORE_WRITE)
        {
            return runtime->physical_io.write(runtime->physical_io.context, address_7bit, bytes,
                                              length);
        }
        return FI_PMBUS_US_BUS_FAULT;
    }
    started_ticks = fi_pmbus_tick_runtime_read(runtime);
    if ((runtime->executor.phase == FI_PMBUS_US_ACTIVE) &&
        ((runtime->executor.next_event >= runtime->timeline.count) ||
         (fi_pmbus_tick_runtime_due(runtime,
                                    runtime->timeline.event_due_ticks[runtime->executor.next_event],
                                    started_ticks) == 0)))
    {
        return FI_PMBUS_US_BUS_TIMEOUT;
    }
    result = runtime->physical_io.write(runtime->physical_io.context, address_7bit, bytes, length);
    ended_ticks = fi_pmbus_tick_runtime_read(runtime);
    runtime->last_write_enter_ticks = started_ticks;
    runtime->last_write_return_ticks = ended_ticks;
    if ((runtime->clock_fault != 0u) || (ended_ticks < started_ticks) ||
        (ended_ticks - started_ticks > ((uint64_t)runtime->executor.plan.profile.write_worst_us) *
                                           FI_PMBUS_TICK_PLAN_TICKS_PER_US))
    {
        return FI_PMBUS_US_BUS_TIMEOUT;
    }
    return result;
}

static enum fi_pmbus_us_bus_result
fi_pmbus_tick_runtime_read_command(void *context, uint8_t address_7bit, uint8_t command,
                                   uint8_t *bytes, uint32_t length)
{
    struct fi_pmbus_tick_runtime *runtime;
    enum fi_pmbus_us_bus_result result;
    uint64_t started_ticks;
    uint64_t ended_ticks;

    runtime = (struct fi_pmbus_tick_runtime *)context;
    if (runtime->clock_fault != 0u)
    {
        return runtime->physical_io.read_command(runtime->physical_io.context, address_7bit,
                                                 command, bytes, length);
    }
    started_ticks = fi_pmbus_tick_runtime_read(runtime);
    result = runtime->physical_io.read_command(runtime->physical_io.context, address_7bit, command,
                                               bytes, length);
    ended_ticks = fi_pmbus_tick_runtime_read(runtime);
    if ((runtime->clock_fault != 0u) || (ended_ticks < started_ticks) ||
        (ended_ticks - started_ticks > ((uint64_t)runtime->executor.plan.profile.read_worst_us) *
                                           FI_PMBUS_TICK_PLAN_TICKS_PER_US))
    {
        return FI_PMBUS_US_BUS_TIMEOUT;
    }
    return result;
}

static int fi_pmbus_tick_runtime_release_trigger(void *context)
{
    struct fi_pmbus_tick_runtime *runtime;
    uint64_t started_ticks;
    uint64_t ended_ticks;
    int result;

    runtime = (struct fi_pmbus_tick_runtime *)context;
    if (runtime->clock_fault != 0u)
    {
        return 0;
    }
    started_ticks = fi_pmbus_tick_runtime_read(runtime);
    if (fi_pmbus_tick_runtime_due(runtime, runtime->timeline.trigger_due_ticks, started_ticks) == 0)
    {
        return 0;
    }
    result = runtime->physical_io.release_trigger(runtime->physical_io.context);
    ended_ticks = fi_pmbus_tick_runtime_read(runtime);
    if ((runtime->clock_fault != 0u) || (ended_ticks < started_ticks) ||
        (ended_ticks - started_ticks > ((uint64_t)runtime->executor.plan.profile.trigger_worst_us) *
                                           FI_PMBUS_TICK_PLAN_TICKS_PER_US))
    {
        return 0;
    }
    return result;
}

enum fi_pmbus_tick_runtime_result fi_pmbus_tick_runtime_prepare(
    struct fi_pmbus_tick_runtime *runtime, const struct fi_pmbus_us_profile *profile,
    const struct fi_pmbus_us_train *train, const struct fi_pmbus_us_io *physical_io,
    const struct fi_pmbus_tick_offset *fine, const struct fi_pmbus_tick_clock *clock)
{
    struct fi_pmbus_us_io wrapped_io;
    struct fi_pmbus_tick_offset canonical;
    struct fi_pmbus_tick_quantize_request quantize_request;
    uint32_t index;

    if ((runtime == NULL) || (profile == NULL) || (train == NULL) || (physical_io == NULL) ||
        (fine == NULL) || (clock == NULL) || (clock->now_ticks == NULL) ||
        (physical_io->now_us == NULL) || (physical_io->write == NULL) ||
        (physical_io->read_command == NULL) ||
        ((train->owns_trigger != 0u) && (physical_io->release_trigger == NULL)))
    {
        return FI_PMBUS_TICK_RUNTIME_NULL;
    }
    quantize_request.requested_ps = fine->requested_ps;
    quantize_request.maximum_error_ps = fine->maximum_error_ps;
    if ((runtime->prepared != 0u) || (runtime->executor.phase != FI_PMBUS_US_EMPTY) ||
        (fi_pmbus_tick_quantize(&quantize_request, &canonical) != FI_PMBUS_TICK_PLAN_OK) ||
        (canonical.ticks != fine->ticks) ||
        (canonical.error_numerator_ps != fine->error_numerator_ps) ||
        (canonical.maximum_error_ps != fine->maximum_error_ps) ||
        (fine->ticks <= -(int32_t)FI_PMBUS_TICK_PLAN_TICKS_PER_US) ||
        (fine->ticks >= (int32_t)FI_PMBUS_TICK_PLAN_TICKS_PER_US))
    {
        return FI_PMBUS_TICK_RUNTIME_RANGE;
    }
    runtime->physical_io = *physical_io;
    runtime->clock = *clock;
    runtime->clock_active = 0u;
    runtime->clock_fault = 0u;
    wrapped_io.context = runtime;
    wrapped_io.now_us = fi_pmbus_tick_runtime_now_us;
    wrapped_io.write = fi_pmbus_tick_runtime_write;
    wrapped_io.read_command = fi_pmbus_tick_runtime_read_command;
    wrapped_io.release_trigger = fi_pmbus_tick_runtime_release_trigger;
    if (fi_pmbus_us_prepare(&runtime->executor, profile, train, &wrapped_io) != FI_PMBUS_US_PLAN_OK)
    {
        return FI_PMBUS_TICK_RUNTIME_PLAN;
    }
    if (fi_pmbus_tick_compile(&runtime->executor.plan, fine, &runtime->timeline) !=
        FI_PMBUS_TICK_PLAN_OK)
    {
        return FI_PMBUS_TICK_RUNTIME_PLAN;
    }
    for (index = 0u; index < runtime->timeline.count; ++index)
    {
        if (runtime->timeline.event_due_ticks[index] < 0)
        {
            return FI_PMBUS_TICK_RUNTIME_RANGE;
        }
    }
    if ((train->owns_trigger != 0u) && (runtime->timeline.trigger_due_ticks < 0))
    {
        return FI_PMBUS_TICK_RUNTIME_RANGE;
    }
    runtime->origin_us = 0u;
    runtime->origin_ticks = 0u;
    runtime->last_ticks = 0u;
    runtime->last_write_enter_ticks = 0u;
    runtime->last_write_return_ticks = 0u;
    runtime->prepared = 1u;
    return FI_PMBUS_TICK_RUNTIME_OK;
}

int fi_pmbus_tick_runtime_capture(struct fi_pmbus_tick_runtime *runtime)
{
    if ((runtime == NULL) || (runtime->prepared == 0u))
    {
        return 0;
    }
    return fi_pmbus_us_capture(&runtime->executor);
}

int fi_pmbus_tick_runtime_start(struct fi_pmbus_tick_runtime *runtime,
                                const struct fi_pmbus_tick_origin *origin)
{
    uint64_t now_ticks;
    uint64_t maximum_lateness_ticks;

    if ((runtime == NULL) || (origin == NULL) || (runtime->prepared == 0u) ||
        (runtime->clock_active != 0u))
    {
        return 0;
    }
    now_ticks = runtime->clock.now_ticks(runtime->clock.context);
    maximum_lateness_ticks = ((uint64_t)runtime->executor.plan.profile.maximum_lateness_us) *
                             FI_PMBUS_TICK_PLAN_TICKS_PER_US;
    if ((now_ticks < origin->ticks) || (now_ticks - origin->ticks > maximum_lateness_ticks))
    {
        return 0;
    }
    if (fi_pmbus_us_start(&runtime->executor, origin->coarse_us) == 0)
    {
        return 0;
    }
    now_ticks = runtime->clock.now_ticks(runtime->clock.context);
    if ((now_ticks < origin->ticks) || (now_ticks - origin->ticks > maximum_lateness_ticks))
    {
        (void)fi_pmbus_us_cancel(&runtime->executor);
        return 0;
    }
    runtime->origin_us = origin->coarse_us;
    runtime->origin_ticks = origin->ticks;
    runtime->last_ticks = now_ticks;
    runtime->clock_active = 1u;
    runtime->executor.last_elapsed_us =
        (uint32_t)(fi_pmbus_tick_runtime_now_us(runtime) - runtime->origin_us);
    if (runtime->clock_fault != 0u)
    {
        (void)fi_pmbus_us_cancel(&runtime->executor);
        return 0;
    }
    return 1;
}

enum fi_pmbus_us_step fi_pmbus_tick_runtime_poll(struct fi_pmbus_tick_runtime *runtime)
{
    enum fi_pmbus_us_step step;
    uint64_t ticks;
    uint64_t elapsed_ticks;

    if ((runtime == NULL) || (runtime->prepared == 0u))
    {
        return FI_PMBUS_US_REFUSED;
    }
    if ((runtime->clock_active != 0u) && (runtime->clock_fault == 0u))
    {
        ticks = fi_pmbus_tick_runtime_read(runtime);
        if (ticks < runtime->origin_ticks)
        {
            runtime->clock_fault = 1u;
        }
        else if (runtime->clock_fault == 0u)
        {
            elapsed_ticks = ticks - runtime->origin_ticks;
            if (elapsed_ticks >
                ((uint64_t)FI_PMBUS_TICK_RUNTIME_MAX_ELAPSED_US) * FI_PMBUS_TICK_PLAN_TICKS_PER_US)
            {
                runtime->clock_fault = 1u;
            }
            if ((runtime->executor.phase == FI_PMBUS_US_ACTIVE) &&
                (elapsed_ticks >= ((uint64_t)runtime->executor.plan.profile.active_lease_us) *
                                      FI_PMBUS_TICK_PLAN_TICKS_PER_US))
            {
                return fi_pmbus_us_cancel(&runtime->executor);
            }
            if ((runtime->executor.phase == FI_PMBUS_US_ACTIVE) &&
                (runtime->timeline.fine.ticks > 0) &&
                (elapsed_ticks < (uint64_t)runtime->timeline.fine.ticks))
            {
                return FI_PMBUS_US_WAIT;
            }
        }
    }
    if ((runtime->clock_fault != 0u) && ((runtime->executor.phase == FI_PMBUS_US_ACTIVE) ||
                                         (runtime->executor.phase == FI_PMBUS_US_FINAL_VERIFY)))
    {
        return fi_pmbus_us_cancel(&runtime->executor);
    }
    step = fi_pmbus_us_poll(&runtime->executor);
    if ((runtime->clock_fault != 0u) && ((runtime->executor.phase == FI_PMBUS_US_ACTIVE) ||
                                         (runtime->executor.phase == FI_PMBUS_US_FINAL_VERIFY)))
    {
        return fi_pmbus_us_cancel(&runtime->executor);
    }
    return step;
}

enum fi_pmbus_us_step fi_pmbus_tick_runtime_cancel(struct fi_pmbus_tick_runtime *runtime)
{
    if ((runtime == NULL) || (runtime->prepared == 0u))
    {
        return FI_PMBUS_US_REFUSED;
    }
    return fi_pmbus_us_cancel(&runtime->executor);
}
