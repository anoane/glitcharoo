/* Method credit: darkmaniac7/cmp170hx-8gb-vfi-tools, commit
 * b0af266c849d65e129e933f3aedfa16c54a12316. This Board A C89 reviewed-register
 * snapshot/restore guard is rewritten. MIT permission notice:
 * ../../../third_party/attribution/darkmaniac7-cmp170hx-8gb-vfi-tools.LICENSE.
 */
#include "fi_pmbus_profile_guard.h"

#include "fi_pmbus.h"

#include <stddef.h>
#include <stdint.h>

static int fi_pmbus_guard_config_valid(const struct fi_pmbus_guard_config *config)
{
    uint32_t i;
    uint32_t j;
    uint32_t seen;

    if ((config == NULL) || (config->address_7bit < 3u) || (config->address_7bit > 0x77u) ||
        (config->register_count == 0u) || (config->register_count > FI_PMBUS_GUARD_MAX_REGISTERS) ||
        (config->restore_attempts == 0u) ||
        (config->restore_attempts > FI_PMBUS_GUARD_MAX_RESTORE_ATTEMPTS) ||
        (config->restore_deadline_ms == 0u) ||
        (config->restore_deadline_ms > FI_PMBUS_GUARD_MAX_RESTORE_MS) ||
        (config->maximum_active_ms == 0u) ||
        (config->maximum_active_ms > FI_PMBUS_GUARD_MAX_ACTIVE_MS) ||
        (config->maximum_precheck_gap_ms == 0u) ||
        (config->maximum_precheck_gap_ms > FI_PMBUS_GUARD_MAX_PRECHECK_GAP_MS) ||
        (config->use_pec > 1u))
    {
        return 0;
    }
    seen = 0u;
    for (i = 0u; i < config->register_count; ++i)
    {
        uint32_t restore_index;

        restore_index = config->restore_order[i];
        if ((restore_index >= config->register_count) || ((seen & (1u << restore_index)) != 0u))
        {
            return 0;
        }
        seen |= 1u << restore_index;
        if ((config->registers[i].width != 1u) && (config->registers[i].width != 2u))
        {
            return 0;
        }
        if ((config->registers[i].width == 1u) && (config->registers[i].override_value > 255u))
        {
            return 0;
        }
        for (j = 0u; j < i; ++j)
        {
            if (config->registers[i].command == config->registers[j].command)
            {
                return 0;
            }
        }
    }
    return 1;
}

static uint32_t fi_pmbus_guard_mix(uint32_t stamp, uint32_t value)
{
    return (stamp ^ value) * 16777619u;
}

static uint32_t fi_pmbus_guard_config_stamp(const struct fi_pmbus_guard_config *config)
{
    uint32_t index;
    uint32_t stamp;

    stamp = 2166136261u;
    stamp = fi_pmbus_guard_mix(stamp, config->address_7bit);
    stamp = fi_pmbus_guard_mix(stamp, config->register_count);
    stamp = fi_pmbus_guard_mix(stamp, config->restore_attempts);
    stamp = fi_pmbus_guard_mix(stamp, config->restore_deadline_ms);
    stamp = fi_pmbus_guard_mix(stamp, config->maximum_active_ms);
    stamp = fi_pmbus_guard_mix(stamp, config->maximum_precheck_gap_ms);
    stamp = fi_pmbus_guard_mix(stamp, config->use_pec);
    for (index = 0u; index < config->register_count; ++index)
    {
        stamp = fi_pmbus_guard_mix(stamp, config->restore_order[index]);
        stamp = fi_pmbus_guard_mix(stamp, config->registers[index].command);
        stamp = fi_pmbus_guard_mix(stamp, config->registers[index].width);
        stamp = fi_pmbus_guard_mix(stamp, config->registers[index].override_value);
    }
    return stamp;
}

static int fi_pmbus_guard_state_valid(const struct fi_pmbus_profile_guard *guard)
{
    return (fi_pmbus_guard_config_valid(&guard->config) != 0) &&
           (fi_pmbus_guard_config_stamp(&guard->config) == guard->config_stamp) &&
           (guard->bus.write != NULL) && (guard->bus.read_register != NULL);
}

static enum fi_pmbus_guard_result fi_pmbus_guard_result(const struct fi_pmbus_profile_guard *guard)
{
    if (guard == NULL)
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    switch (guard->phase)
    {
        case FI_PMBUS_GUARD_CAPTURE:
        case FI_PMBUS_GUARD_APPLY_PRECHECK:
        case FI_PMBUS_GUARD_APPLY_WRITE:
        case FI_PMBUS_GUARD_APPLY_VERIFY:
        case FI_PMBUS_GUARD_RESTORE_WRITE:
        case FI_PMBUS_GUARD_RESTORE_VERIFY:
            return FI_PMBUS_GUARD_RUNNING;
        case FI_PMBUS_GUARD_READY:
            return FI_PMBUS_GUARD_SNAPSHOT_READY;
        case FI_PMBUS_GUARD_ACTIVE:
            return FI_PMBUS_GUARD_OVERRIDE_ACTIVE;
        case FI_PMBUS_GUARD_RESTORED:
            return guard->cause == FI_PMBUS_GUARD_CAUSE_NONE ? FI_PMBUS_GUARD_RESTORE_VERIFIED
                                                             : FI_PMBUS_GUARD_ABORT_RESTORED;
        case FI_PMBUS_GUARD_CAPTURE_FAULT:
            return FI_PMBUS_GUARD_CAPTURE_FAILED;
        case FI_PMBUS_GUARD_RESTORE_FAULT:
            return FI_PMBUS_GUARD_RESTORE_UNVERIFIED;
        case FI_PMBUS_GUARD_IDLE:
        default:
            return FI_PMBUS_GUARD_REFUSED;
    }
}

static enum fi_pmbus_guard_result fi_pmbus_guard_latch_invalid(struct fi_pmbus_profile_guard *guard)
{
    guard->cause = FI_PMBUS_GUARD_CAUSE_INVALID_STATE;
    if (guard->touched_mask != 0u)
    {
        guard->restore_failed_mask |= guard->touched_mask & ~guard->restore_verified_mask;
        guard->restore_cause = FI_PMBUS_GUARD_CAUSE_INVALID_STATE;
        guard->phase = FI_PMBUS_GUARD_RESTORE_FAULT;
    }
    else
    {
        guard->phase = FI_PMBUS_GUARD_CAPTURE_FAULT;
    }
    return fi_pmbus_guard_result(guard);
}

static enum fi_pmbus_guard_cause fi_pmbus_guard_read(struct fi_pmbus_profile_guard *guard,
                                                     uint32_t index, uint16_t *value)
{
    uint8_t bytes[3];
    uint32_t width;
    enum fi_pmbus_guard_bus_result bus_result;

    width = guard->config.registers[index].width;
    bytes[0] = 0u;
    bytes[1] = 0u;
    bytes[2] = 0u;
    bus_result = guard->bus.read_register(guard->bus.context, (uint8_t)guard->config.address_7bit,
                                          guard->config.registers[index].command, bytes,
                                          width + guard->config.use_pec);
    guard->last_bus_result = bus_result;
    if (bus_result != FI_PMBUS_GUARD_BUS_OK)
    {
        return FI_PMBUS_GUARD_CAUSE_BUS;
    }
    if (guard->config.use_pec != 0u)
    {
        uint8_t pec_input[5];
        uint32_t i;

        pec_input[0] = (uint8_t)(guard->config.address_7bit << 1u);
        pec_input[1] = guard->config.registers[index].command;
        pec_input[2] = (uint8_t)((guard->config.address_7bit << 1u) | 1u);
        for (i = 0u; i < width; ++i)
        {
            pec_input[3u + i] = bytes[i];
        }
        if (fi_pmbus_pec(pec_input, width + 3u) != bytes[width])
        {
            return FI_PMBUS_GUARD_CAUSE_PEC;
        }
    }
    *value = (uint16_t)bytes[0];
    if (width == 2u)
    {
        *value = (uint16_t)(((uint32_t)(*value)) | (((uint32_t)bytes[1]) << 8u));
    }
    return FI_PMBUS_GUARD_CAUSE_NONE;
}

static enum fi_pmbus_guard_bus_result fi_pmbus_guard_write(struct fi_pmbus_profile_guard *guard,
                                                           uint32_t index, const uint16_t *value)
{
    uint8_t frame[4];
    uint32_t width;
    enum fi_pmbus_guard_bus_result bus_result;

    width = guard->config.registers[index].width;
    frame[0] = guard->config.registers[index].command;
    frame[1] = (uint8_t)((*value) & 0xFFu);
    frame[2] = (uint8_t)((*value) >> 8u);
    if (guard->config.use_pec != 0u)
    {
        uint8_t pec_input[4];
        uint32_t i;

        pec_input[0] = (uint8_t)(guard->config.address_7bit << 1u);
        for (i = 0u; i < width + 1u; ++i)
        {
            pec_input[i + 1u] = frame[i];
        }
        frame[width + 1u] = fi_pmbus_pec(pec_input, width + 2u);
    }
    bus_result = guard->bus.write(guard->bus.context, (uint8_t)guard->config.address_7bit, frame,
                                  width + 1u + guard->config.use_pec);
    guard->last_bus_result = bus_result;
    return bus_result;
}

static void fi_pmbus_guard_next_apply(struct fi_pmbus_profile_guard *guard, uint32_t first_index)
{
    uint32_t index;

    for (index = first_index; index < guard->config.register_count; ++index)
    {
        if ((guard->selected_mask & (1u << index)) != 0u)
        {
            guard->next_index = index;
            guard->phase = FI_PMBUS_GUARD_APPLY_PRECHECK;
            return;
        }
    }
    guard->phase = FI_PMBUS_GUARD_ACTIVE;
}

static void fi_pmbus_guard_next_restore(struct fi_pmbus_profile_guard *guard)
{
    uint32_t index;
    uint32_t pending;

    pending = guard->touched_mask & ~(guard->restore_verified_mask | guard->restore_failed_mask);
    for (index = 0u; index < guard->config.register_count; ++index)
    {
        uint32_t restore_index;

        restore_index = guard->config.restore_order[index];
        if ((pending & (1u << restore_index)) != 0u)
        {
            guard->next_index = restore_index;
            guard->phase = FI_PMBUS_GUARD_RESTORE_WRITE;
            return;
        }
    }
    guard->phase =
        guard->restore_failed_mask == 0u ? FI_PMBUS_GUARD_RESTORED : FI_PMBUS_GUARD_RESTORE_FAULT;
}

static void fi_pmbus_guard_start_restore(struct fi_pmbus_profile_guard *guard, uint32_t now_ms)
{
    uint32_t index;

    guard->restore_started_ms = now_ms;
    guard->restore_verified_mask = 0u;
    guard->restore_failed_mask = 0u;
    guard->restore_cause = FI_PMBUS_GUARD_CAUSE_NONE;
    for (index = 0u; index < FI_PMBUS_GUARD_MAX_REGISTERS; ++index)
    {
        guard->restore_tries[index] = 0u;
    }
    fi_pmbus_guard_next_restore(guard);
}

enum fi_pmbus_guard_result fi_pmbus_profile_guard_begin(struct fi_pmbus_profile_guard *guard,
                                                        const struct fi_pmbus_guard_config *config,
                                                        const struct fi_pmbus_guard_bus *bus)
{
    uint32_t index;

    if ((guard == NULL) || (bus == NULL) || (bus->write == NULL) || (bus->read_register == NULL) ||
        (fi_pmbus_guard_config_valid(config) == 0))
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    if ((guard->phase != FI_PMBUS_GUARD_IDLE) || (guard->touched_mask != 0u))
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    guard->config = *config;
    guard->bus = *bus;
    guard->config_stamp = fi_pmbus_guard_config_stamp(config);
    for (index = 0u; index < FI_PMBUS_GUARD_MAX_REGISTERS; ++index)
    {
        guard->snapshot[index] = 0u;
        guard->restore_tries[index] = 0u;
    }
    guard->captured_mask = 0u;
    guard->selected_mask = 0u;
    guard->touched_mask = 0u;
    guard->applied_mask = 0u;
    guard->restore_verified_mask = 0u;
    guard->restore_failed_mask = 0u;
    guard->restore_started_ms = 0u;
    guard->active_started_ms = 0u;
    guard->precheck_at_ms = 0u;
    guard->next_index = 0u;
    guard->cause = FI_PMBUS_GUARD_CAUSE_NONE;
    guard->restore_cause = FI_PMBUS_GUARD_CAUSE_NONE;
    guard->last_bus_result = FI_PMBUS_GUARD_BUS_OK;
    guard->phase = FI_PMBUS_GUARD_CAPTURE;
    return FI_PMBUS_GUARD_RUNNING;
}

enum fi_pmbus_guard_result fi_pmbus_profile_guard_select(struct fi_pmbus_profile_guard *guard,
                                                         uint32_t selected_mask)
{
    uint32_t valid_mask;
    uint32_t index;

    if ((guard == NULL) || (guard->phase != FI_PMBUS_GUARD_READY))
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    if (fi_pmbus_guard_state_valid(guard) == 0)
    {
        return fi_pmbus_guard_latch_invalid(guard);
    }
    valid_mask = (1u << guard->config.register_count) - 1u;
    if ((selected_mask == 0u) || ((selected_mask & ~valid_mask) != 0u))
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    for (index = 0u; index < guard->config.register_count; ++index)
    {
        if (((selected_mask & (1u << index)) != 0u) &&
            (guard->snapshot[index] == guard->config.registers[index].override_value))
        {
            return FI_PMBUS_GUARD_REFUSED;
        }
    }
    guard->selected_mask = selected_mask;
    fi_pmbus_guard_next_apply(guard, 0u);
    return FI_PMBUS_GUARD_RUNNING;
}

enum fi_pmbus_guard_end_kind
{
    FI_PMBUS_GUARD_END_CANCEL = 0,
    FI_PMBUS_GUARD_END_NORMAL = 1
};

struct fi_pmbus_guard_end_request
{
    uint32_t now_ms;
    enum fi_pmbus_guard_end_kind kind;
};

static enum fi_pmbus_guard_result
fi_pmbus_guard_end(struct fi_pmbus_profile_guard *guard,
                   const struct fi_pmbus_guard_end_request *request)
{
    if (guard == NULL)
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    if ((guard->phase == FI_PMBUS_GUARD_IDLE) || (guard->phase == FI_PMBUS_GUARD_RESTORED) ||
        (guard->phase == FI_PMBUS_GUARD_CAPTURE_FAULT) ||
        (guard->phase == FI_PMBUS_GUARD_RESTORE_FAULT))
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    if (fi_pmbus_guard_state_valid(guard) == 0)
    {
        return fi_pmbus_guard_latch_invalid(guard);
    }
    if ((request->kind == FI_PMBUS_GUARD_END_NORMAL) &&
        ((guard->phase != FI_PMBUS_GUARD_ACTIVE) || (guard->cause != FI_PMBUS_GUARD_CAUSE_NONE)))
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    if ((guard->phase == FI_PMBUS_GUARD_RESTORE_WRITE) ||
        (guard->phase == FI_PMBUS_GUARD_RESTORE_VERIFY))
    {
        return FI_PMBUS_GUARD_RUNNING;
    }
    if ((guard->phase != FI_PMBUS_GUARD_READY) && (guard->phase != FI_PMBUS_GUARD_APPLY_PRECHECK) &&
        (guard->phase != FI_PMBUS_GUARD_APPLY_WRITE) &&
        (guard->phase != FI_PMBUS_GUARD_APPLY_VERIFY) && (guard->phase != FI_PMBUS_GUARD_ACTIVE))
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    if ((request->kind == FI_PMBUS_GUARD_END_CANCEL) && (guard->cause == FI_PMBUS_GUARD_CAUSE_NONE))
    {
        guard->cause = FI_PMBUS_GUARD_CAUSE_CANCEL;
    }
    fi_pmbus_guard_start_restore(guard, request->now_ms);
    return fi_pmbus_guard_result(guard);
}

enum fi_pmbus_guard_result fi_pmbus_profile_guard_finish(struct fi_pmbus_profile_guard *guard,
                                                         uint32_t now_ms)
{
    struct fi_pmbus_guard_end_request request;

    request.now_ms = now_ms;
    request.kind = FI_PMBUS_GUARD_END_NORMAL;
    return fi_pmbus_guard_end(guard, &request);
}

enum fi_pmbus_guard_result
fi_pmbus_profile_guard_request_restore(struct fi_pmbus_profile_guard *guard, uint32_t now_ms)
{
    struct fi_pmbus_guard_end_request request;

    request.now_ms = now_ms;
    request.kind = FI_PMBUS_GUARD_END_CANCEL;
    return fi_pmbus_guard_end(guard, &request);
}

enum fi_pmbus_guard_result fi_pmbus_profile_guard_poll(struct fi_pmbus_profile_guard *guard,
                                                       uint32_t now_ms)
{
    uint32_t index;
    uint32_t bit;
    uint16_t value;
    enum fi_pmbus_guard_cause read_cause;
    enum fi_pmbus_guard_bus_result write_result;

    if (guard == NULL)
    {
        return FI_PMBUS_GUARD_REFUSED;
    }
    if ((guard->phase == FI_PMBUS_GUARD_IDLE) || (guard->phase == FI_PMBUS_GUARD_RESTORED) ||
        (guard->phase == FI_PMBUS_GUARD_CAPTURE_FAULT) ||
        (guard->phase == FI_PMBUS_GUARD_RESTORE_FAULT))
    {
        return fi_pmbus_guard_result(guard);
    }
    if (fi_pmbus_guard_state_valid(guard) == 0)
    {
        return fi_pmbus_guard_latch_invalid(guard);
    }
    if (((guard->phase == FI_PMBUS_GUARD_APPLY_PRECHECK) ||
         (guard->phase == FI_PMBUS_GUARD_APPLY_WRITE) ||
         (guard->phase == FI_PMBUS_GUARD_APPLY_VERIFY) ||
         (guard->phase == FI_PMBUS_GUARD_ACTIVE)) &&
        (guard->touched_mask != 0u) &&
        ((uint32_t)(now_ms - guard->active_started_ms) > guard->config.maximum_active_ms))
    {
        guard->cause = FI_PMBUS_GUARD_CAUSE_LEASE;
        fi_pmbus_guard_start_restore(guard, now_ms);
        return fi_pmbus_guard_result(guard);
    }
    if (((guard->phase == FI_PMBUS_GUARD_RESTORE_WRITE) ||
         (guard->phase == FI_PMBUS_GUARD_RESTORE_VERIFY)) &&
        ((uint32_t)(now_ms - guard->restore_started_ms) > guard->config.restore_deadline_ms))
    {
        guard->restore_failed_mask |= guard->touched_mask & ~guard->restore_verified_mask;
        guard->restore_cause = FI_PMBUS_GUARD_CAUSE_DEADLINE;
        guard->phase = FI_PMBUS_GUARD_RESTORE_FAULT;
        return FI_PMBUS_GUARD_RESTORE_UNVERIFIED;
    }

    if ((guard->phase != FI_PMBUS_GUARD_CAPTURE) &&
        (guard->phase != FI_PMBUS_GUARD_APPLY_PRECHECK) &&
        (guard->phase != FI_PMBUS_GUARD_APPLY_WRITE) &&
        (guard->phase != FI_PMBUS_GUARD_APPLY_VERIFY) &&
        (guard->phase != FI_PMBUS_GUARD_RESTORE_WRITE) &&
        (guard->phase != FI_PMBUS_GUARD_RESTORE_VERIFY))
    {
        return fi_pmbus_guard_result(guard);
    }
    if ((guard->config.register_count == 0u) ||
        (guard->config.register_count > FI_PMBUS_GUARD_MAX_REGISTERS) ||
        (guard->next_index >= guard->config.register_count))
    {
        guard->cause = FI_PMBUS_GUARD_CAUSE_READBACK;
        if (guard->touched_mask != 0u)
        {
            guard->restore_failed_mask |= guard->touched_mask & ~guard->restore_verified_mask;
            guard->restore_cause = FI_PMBUS_GUARD_CAUSE_READBACK;
            guard->phase = FI_PMBUS_GUARD_RESTORE_FAULT;
        }
        else
        {
            guard->phase = FI_PMBUS_GUARD_CAPTURE_FAULT;
        }
        return fi_pmbus_guard_result(guard);
    }
    index = guard->next_index;
    bit = 1u << index;
    switch (guard->phase)
    {
        case FI_PMBUS_GUARD_CAPTURE:
            read_cause = fi_pmbus_guard_read(guard, index, &value);
            if (read_cause != FI_PMBUS_GUARD_CAUSE_NONE)
            {
                guard->cause = read_cause;
                guard->phase = FI_PMBUS_GUARD_CAPTURE_FAULT;
                break;
            }
            guard->snapshot[index] = value;
            guard->captured_mask |= bit;
            guard->next_index++;
            if (guard->next_index == guard->config.register_count)
            {
                guard->phase = FI_PMBUS_GUARD_READY;
            }
            break;
        case FI_PMBUS_GUARD_APPLY_PRECHECK:
            read_cause = fi_pmbus_guard_read(guard, index, &value);
            if ((read_cause != FI_PMBUS_GUARD_CAUSE_NONE) || (value != guard->snapshot[index]))
            {
                guard->cause = read_cause == FI_PMBUS_GUARD_CAUSE_NONE
                                   ? FI_PMBUS_GUARD_CAUSE_READBACK
                                   : read_cause;
                if (guard->touched_mask != 0u)
                {
                    fi_pmbus_guard_start_restore(guard, now_ms);
                }
                else
                {
                    guard->phase = FI_PMBUS_GUARD_CAPTURE_FAULT;
                }
                break;
            }
            guard->precheck_at_ms = now_ms;
            guard->phase = FI_PMBUS_GUARD_APPLY_WRITE;
            break;
        case FI_PMBUS_GUARD_APPLY_WRITE:
            if ((uint32_t)(now_ms - guard->precheck_at_ms) > guard->config.maximum_precheck_gap_ms)
            {
                guard->cause = FI_PMBUS_GUARD_CAUSE_STALE_PRECHECK;
                if (guard->touched_mask != 0u)
                {
                    fi_pmbus_guard_start_restore(guard, now_ms);
                }
                else
                {
                    guard->phase = FI_PMBUS_GUARD_CAPTURE_FAULT;
                }
                break;
            }
            /* A NACK or timeout may occur after the target accepted a write. */
            if (guard->touched_mask == 0u)
            {
                guard->active_started_ms = now_ms;
            }
            guard->touched_mask |= bit;
            write_result =
                fi_pmbus_guard_write(guard, index, &guard->config.registers[index].override_value);
            if (write_result != FI_PMBUS_GUARD_BUS_OK)
            {
                guard->cause = FI_PMBUS_GUARD_CAUSE_BUS;
                fi_pmbus_guard_start_restore(guard, now_ms);
                break;
            }
            guard->phase = FI_PMBUS_GUARD_APPLY_VERIFY;
            break;
        case FI_PMBUS_GUARD_APPLY_VERIFY:
            read_cause = fi_pmbus_guard_read(guard, index, &value);
            if (read_cause != FI_PMBUS_GUARD_CAUSE_NONE)
            {
                guard->cause = read_cause;
                fi_pmbus_guard_start_restore(guard, now_ms);
                break;
            }
            if (value != guard->config.registers[index].override_value)
            {
                guard->cause = FI_PMBUS_GUARD_CAUSE_READBACK;
                fi_pmbus_guard_start_restore(guard, now_ms);
                break;
            }
            guard->applied_mask |= bit;
            fi_pmbus_guard_next_apply(guard, index + 1u);
            break;
        case FI_PMBUS_GUARD_RESTORE_WRITE:
            guard->restore_tries[index]++;
            write_result = fi_pmbus_guard_write(guard, index, &guard->snapshot[index]);
            if (write_result != FI_PMBUS_GUARD_BUS_OK)
            {
                guard->restore_cause = FI_PMBUS_GUARD_CAUSE_BUS;
                if (guard->restore_tries[index] >= guard->config.restore_attempts)
                {
                    guard->restore_failed_mask |= bit;
                    fi_pmbus_guard_next_restore(guard);
                }
                break;
            }
            guard->phase = FI_PMBUS_GUARD_RESTORE_VERIFY;
            break;
        case FI_PMBUS_GUARD_RESTORE_VERIFY:
            read_cause = fi_pmbus_guard_read(guard, index, &value);
            if ((read_cause == FI_PMBUS_GUARD_CAUSE_NONE) && (value == guard->snapshot[index]))
            {
                guard->restore_verified_mask |= bit;
                fi_pmbus_guard_next_restore(guard);
                break;
            }
            guard->restore_cause = read_cause == FI_PMBUS_GUARD_CAUSE_NONE
                                       ? FI_PMBUS_GUARD_CAUSE_READBACK
                                       : read_cause;
            if (guard->restore_tries[index] >= guard->config.restore_attempts)
            {
                guard->restore_failed_mask |= bit;
                fi_pmbus_guard_next_restore(guard);
            }
            else
            {
                guard->phase = FI_PMBUS_GUARD_RESTORE_WRITE;
            }
            break;
        case FI_PMBUS_GUARD_IDLE:
        case FI_PMBUS_GUARD_READY:
        case FI_PMBUS_GUARD_ACTIVE:
        case FI_PMBUS_GUARD_RESTORED:
        case FI_PMBUS_GUARD_CAPTURE_FAULT:
        case FI_PMBUS_GUARD_RESTORE_FAULT:
        default:
            break;
    }
    return fi_pmbus_guard_result(guard);
}
