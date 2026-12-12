#include "fi_pmbus_actuator.h"

#include <stddef.h>
#include <stdint.h>

#define FI_PMBA_VOUT_MODE 0x20u
#define FI_PMBA_VOUT_COMMAND 0x21u
#define FI_PMBA_READ_VOUT 0x8Bu
#define FI_PMBA_MAX_SETPOINT_MV 5000u
#define FI_PMBA_MAX_STEP_MV 1000u
#define FI_PMBA_MAX_TOLERANCE_MV 50u
#define FI_PMBA_MAX_CODEC_ERROR_MV 50u
#define FI_PMBA_MAX_SETTLE_MS 1000u
#define FI_PMBA_MAX_LEASE_MS 600000u
#define FI_PMBA_MAX_RESTORE_MS 60000u

static uint32_t fi_pmba_distance(uint32_t first, uint32_t second)
{
    return first > second ? first - second : second - first;
}

static enum fi_pmba_result fi_pmba_bus_result(enum fi_i2c1_status status)
{
    if (status == FI_I2C1_NACK)
    {
        return FI_PMBA_NACK;
    }
    if (status == FI_I2C1_TIMEOUT)
    {
        return FI_PMBA_TIMEOUT;
    }
    return FI_PMBA_BUS;
}

static uint8_t fi_pmba_expected_mode(int32_t exponent)
{
    if (exponent < 0)
    {
        return (uint8_t)(exponent + 32);
    }
    return (uint8_t)exponent;
}

static enum fi_pmba_result fi_pmba_code_for_mv(const struct fi_pmba_target_profile *profile,
                                               uint32_t millivolts, uint16_t *code,
                                               uint32_t *actual_mv)
{
    if (fi_pmbus_voltage_to_code(&profile->codec, millivolts, code) != FI_PMBUS_OK)
    {
        return FI_PMBA_BAD_PLAN;
    }
    if (fi_pmbus_code_to_voltage(&profile->codec, *code, actual_mv) != FI_PMBUS_OK)
    {
        return FI_PMBA_BAD_PLAN;
    }
    if ((*actual_mv < profile->codec.minimum_mv) || (*actual_mv > profile->codec.maximum_mv))
    {
        return FI_PMBA_BAD_PLAN;
    }
    return FI_PMBA_RUNNING;
}

enum fi_pmba_result fi_pmba_validate_profile(const struct fi_pmba_target_profile *profile)
{
    uint16_t nominal_code;
    uint32_t nominal_actual;

    if (profile == NULL)
    {
        return FI_PMBA_BAD_ARGUMENT;
    }
    if ((fi_pmbus_validate(&profile->codec) != FI_PMBUS_OK) ||
        (profile->codec.vout_command != FI_PMBA_VOUT_COMMAND) || (profile->codec.use_pec != 1u) ||
        (profile->codec.maximum_mv > FI_PMBA_MAX_SETPOINT_MV) ||
        (profile->codec.maximum_error_mv > FI_PMBA_MAX_CODEC_ERROR_MV) ||
        (profile->codec.minimum_mv == profile->codec.maximum_mv) ||
        (profile->maximum_step_mv == 0u) || (profile->maximum_step_mv > FI_PMBA_MAX_STEP_MV) ||
        (profile->maximum_step_mv > profile->codec.maximum_mv - profile->codec.minimum_mv) ||
        (profile->readback_tolerance_mv > FI_PMBA_MAX_TOLERANCE_MV) ||
        (profile->readback_tolerance_mv >= profile->maximum_step_mv) ||
        (profile->settle_ms == 0u) || (profile->settle_ms > FI_PMBA_MAX_SETTLE_MS) ||
        (profile->maximum_lease_ms < profile->settle_ms) ||
        (profile->maximum_lease_ms > FI_PMBA_MAX_LEASE_MS) ||
        (profile->maximum_restore_ms < profile->settle_ms) ||
        (profile->maximum_restore_ms > FI_PMBA_MAX_RESTORE_MS) ||
        (profile->maximum_attempts == 0u) || (profile->maximum_attempts > FI_PMBA_MAX_ATTEMPTS) ||
        (profile->restore_attempts == 0u) || (profile->restore_attempts > 3u))
    {
        return FI_PMBA_BAD_PROFILE;
    }
    if (fi_pmba_code_for_mv(profile, profile->codec.nominal_mv, &nominal_code, &nominal_actual) !=
        FI_PMBA_RUNNING)
    {
        return FI_PMBA_BAD_PROFILE;
    }
    return FI_PMBA_RUNNING;
}

enum fi_pmba_result fi_pmba_validate_plan(const struct fi_pmba_target_profile *profile,
                                          const struct fi_pmba_plan *plan)
{
    uint32_t candidate_index;
    uint32_t point_index;
    uint16_t code;
    uint32_t actual_mv;
    uint32_t previous_mv;
    uint32_t nominal_actual;
    uint64_t total_ms;
    uint64_t attempts;
    uint64_t repeat_ms;
    int64_t requested_mv;
    int64_t offset;
    const struct fi_pmba_candidate *candidate;

    if ((profile == NULL) || (plan == NULL))
    {
        return FI_PMBA_BAD_ARGUMENT;
    }
    if (fi_pmba_validate_profile(profile) != FI_PMBA_RUNNING)
    {
        return FI_PMBA_BAD_PROFILE;
    }
    if ((plan->candidate_count == 0u) || (plan->candidate_count > FI_PMBA_MAX_CANDIDATES))
    {
        return FI_PMBA_BAD_PLAN;
    }
    if (fi_pmba_code_for_mv(profile, profile->codec.nominal_mv, &code, &nominal_actual) !=
        FI_PMBA_RUNNING)
    {
        return FI_PMBA_BAD_PROFILE;
    }
    total_ms = 0u;
    attempts = 0u;
    for (candidate_index = 0u; candidate_index < plan->candidate_count; ++candidate_index)
    {
        candidate = &plan->candidates[candidate_index];
        if ((candidate->point_count == 0u) || (candidate->point_count > FI_PMBA_MAX_POINTS) ||
            (candidate->repeat_count == 0u))
        {
            return FI_PMBA_BAD_PLAN;
        }
        attempts += (uint64_t)candidate->repeat_count;
        if (attempts > profile->maximum_attempts)
        {
            return FI_PMBA_BAD_PLAN;
        }
        repeat_ms = (uint64_t)profile->settle_ms;
        previous_mv = nominal_actual;
        for (point_index = 0u; point_index < candidate->point_count; ++point_index)
        {
            offset = (int64_t)candidate->points[point_index].offset_mv;
            requested_mv = (int64_t)profile->codec.nominal_mv + offset;
            if ((offset < -(int64_t)profile->maximum_step_mv) ||
                (offset > (int64_t)profile->maximum_step_mv) ||
                (requested_mv < (int64_t)profile->codec.minimum_mv) ||
                (requested_mv > (int64_t)profile->codec.maximum_mv) ||
                (candidate->points[point_index].hold_ms == 0u))
            {
                return FI_PMBA_BAD_PLAN;
            }
            if (fi_pmba_code_for_mv(profile, (uint32_t)requested_mv, &code, &actual_mv) !=
                FI_PMBA_RUNNING)
            {
                return FI_PMBA_BAD_PLAN;
            }
            if ((fi_pmba_distance(actual_mv, previous_mv) > profile->maximum_step_mv) ||
                (fi_pmba_distance(actual_mv, previous_mv) <= profile->readback_tolerance_mv))
            {
                return FI_PMBA_BAD_PLAN;
            }
            previous_mv = actual_mv;
            repeat_ms +=
                (uint64_t)candidate->points[point_index].hold_ms + (uint64_t)profile->settle_ms;
        }
        if (fi_pmba_distance(previous_mv, nominal_actual) > profile->maximum_step_mv)
        {
            return FI_PMBA_BAD_PLAN;
        }
        total_ms += (uint64_t)candidate->delay_ms + (uint64_t)candidate->observe_ms +
                    ((uint64_t)candidate->repeat_count * repeat_ms) +
                    ((uint64_t)(candidate->repeat_count - 1u) * (uint64_t)candidate->interval_ms);
        if (total_ms > (uint64_t)profile->maximum_lease_ms)
        {
            return FI_PMBA_BAD_PLAN;
        }
    }
    return FI_PMBA_RUNNING;
}

static enum fi_pmba_result fi_pmba_read_mode(struct fi_pmba_actuator *actuator)
{
    uint8_t bytes[2];
    uint8_t pec_input[4];
    enum fi_i2c1_status bus_status;
    struct fi_i2c1_register target;
    uint8_t address;

    address = (uint8_t)actuator->profile.codec.address_7bit;
    target.address_7bit = address;
    target.command = FI_PMBA_VOUT_MODE;
    bus_status = actuator->bus.read_register(actuator->bus.context, &target, bytes, 2u);
    actuator->last_bus_status = bus_status;
    if (bus_status != FI_I2C1_OK)
    {
        return fi_pmba_bus_result(bus_status);
    }
    pec_input[0] = (uint8_t)(address << 1u);
    pec_input[1] = FI_PMBA_VOUT_MODE;
    pec_input[2] = (uint8_t)((((uint32_t)address) << 1u) | 1u);
    pec_input[3] = bytes[0];
    if (fi_pmbus_pec(pec_input, 4u) != bytes[1])
    {
        return FI_PMBA_PEC;
    }
    if (bytes[0] != fi_pmba_expected_mode(actuator->profile.codec.linear16_exponent))
    {
        return FI_PMBA_MODE_MISMATCH;
    }
    return FI_PMBA_RUNNING;
}

static enum fi_pmba_result fi_pmba_read_voltage(struct fi_pmba_actuator *actuator,
                                                uint32_t *millivolts)
{
    uint8_t bytes[3];
    uint16_t code;
    enum fi_i2c1_status bus_status;
    enum fi_pmbus_status codec_status;
    struct fi_i2c1_register target;

    target.address_7bit = (uint8_t)actuator->profile.codec.address_7bit;
    target.command = FI_PMBA_READ_VOUT;
    bus_status = actuator->bus.read_register(actuator->bus.context, &target, bytes, 3u);
    actuator->last_bus_status = bus_status;
    if (bus_status != FI_I2C1_OK)
    {
        return fi_pmba_bus_result(bus_status);
    }
    codec_status =
        fi_pmbus_check_read_word(&actuator->profile.codec, FI_PMBA_READ_VOUT, bytes, &code);
    if (codec_status == FI_PMBUS_PEC)
    {
        return FI_PMBA_PEC;
    }
    if ((codec_status != FI_PMBUS_OK) ||
        (fi_pmbus_code_to_voltage(&actuator->profile.codec, code, millivolts) != FI_PMBUS_OK))
    {
        return FI_PMBA_READBACK;
    }
    return FI_PMBA_RUNNING;
}

static enum fi_pmba_result fi_pmba_write_voltage(struct fi_pmba_actuator *actuator,
                                                 uint32_t millivolts)
{
    uint8_t bytes[4];
    uint16_t code;
    uint32_t length;
    uint32_t actual_mv;
    enum fi_i2c1_status bus_status;

    if (fi_pmba_code_for_mv(&actuator->profile, millivolts, &code, &actual_mv) != FI_PMBA_RUNNING)
    {
        return FI_PMBA_BAD_PLAN;
    }
    if (fi_pmbus_write_word(&actuator->profile.codec, code, bytes, &length) != FI_PMBUS_OK)
    {
        return FI_PMBA_BAD_PLAN;
    }
    actuator->expected_mv = actual_mv;
    actuator->touched = 1u;
    actuator->restore_verified = 0u;
    bus_status = actuator->bus.write(actuator->bus.context,
                                     (uint8_t)actuator->profile.codec.address_7bit, bytes, length);
    actuator->last_bus_status = bus_status;
    if (bus_status != FI_I2C1_OK)
    {
        return fi_pmba_bus_result(bus_status);
    }
    return FI_PMBA_RUNNING;
}

static void fi_pmba_terminal(struct fi_pmba_actuator *actuator, enum fi_pmba_result result)
{
    actuator->phase = FI_PMBA_PHASE_TERMINAL;
    actuator->result = result;
}

static void fi_pmba_start_restore(struct fi_pmba_actuator *actuator, enum fi_pmba_result goal)
{
    if ((goal != FI_PMBA_RUNNING) && (goal != FI_PMBA_DONE) && (actuator->cause == FI_PMBA_RUNNING))
    {
        actuator->cause = goal;
    }
    if (actuator->touched == 0u)
    {
        fi_pmba_terminal(actuator, goal == FI_PMBA_RUNNING ? FI_PMBA_BAD_STATE : goal);
        return;
    }
    actuator->restore_goal = goal;
    actuator->restore_tries = 0u;
    actuator->restore_started_ms = actuator->last_poll_ms;
    actuator->phase = FI_PMBA_PHASE_RESTORE_WRITE;
}

static void fi_pmba_restore_fault(struct fi_pmba_actuator *actuator, enum fi_pmba_result fault)
{
    if ((actuator->cause == FI_PMBA_RUNNING) || (actuator->cause == FI_PMBA_MATCHED) ||
        (actuator->cause == FI_PMBA_CANCELED))
    {
        actuator->cause = fault;
    }
    actuator->restore_goal = actuator->cause;
    if (actuator->restore_tries >= actuator->profile.restore_attempts)
    {
        fi_pmba_terminal(actuator, FI_PMBA_RESTORE_FAILED);
    }
    else
    {
        actuator->phase = FI_PMBA_PHASE_RESTORE_WRITE;
    }
}

enum fi_pmba_result fi_pmba_begin(struct fi_pmba_actuator *actuator,
                                  const struct fi_pmba_target_profile *profile,
                                  const struct fi_pmba_plan *plan, const struct fi_pmba_bus *bus,
                                  const struct fi_pmba_stop *stop, uint32_t now_ms)
{
    enum fi_pmba_result result;

    if ((actuator == NULL) || (profile == NULL) || (plan == NULL) || (bus == NULL) ||
        (bus->write == NULL) || (bus->read_register == NULL) ||
        ((stop != NULL) && (stop->check == NULL)))
    {
        return FI_PMBA_BAD_ARGUMENT;
    }
    /* A new plan must not erase the restore state for an active setpoint.
       A failed restore also remains latched until external recovery. */
    if (((actuator->phase != FI_PMBA_PHASE_IDLE) && (actuator->phase != FI_PMBA_PHASE_TERMINAL)) ||
        (actuator->touched != 0u))
    {
        return FI_PMBA_BAD_STATE;
    }
    result = fi_pmba_validate_plan(profile, plan);
    if (result != FI_PMBA_RUNNING)
    {
        return result;
    }
    actuator->profile = *profile;
    actuator->plan = *plan;
    actuator->bus = *bus;
    actuator->stop.context = NULL;
    actuator->stop.check = NULL;
    if (stop != NULL)
    {
        actuator->stop = *stop;
    }
    actuator->phase = FI_PMBA_PHASE_MODE;
    actuator->result = FI_PMBA_RUNNING;
    actuator->cause = FI_PMBA_RUNNING;
    actuator->restore_goal = FI_PMBA_RUNNING;
    actuator->last_bus_status = FI_I2C1_OK;
    actuator->started_ms = now_ms;
    actuator->last_poll_ms = now_ms;
    actuator->phase_started_ms = now_ms;
    actuator->restore_started_ms = 0u;
    actuator->candidate_index = 0u;
    actuator->repeat_index = 0u;
    actuator->point_index = 0u;
    actuator->attempts_started = 0u;
    actuator->verified_setpoints = 0u;
    actuator->candidate_verified_setpoints = 0u;
    {
        uint16_t nominal_code;
        uint32_t nominal_actual;

        if (fi_pmba_code_for_mv(profile, profile->codec.nominal_mv, &nominal_code,
                                &nominal_actual) != FI_PMBA_RUNNING)
        {
            return FI_PMBA_BAD_PROFILE;
        }
        actuator->expected_mv = nominal_actual;
    }
    actuator->touched = 0u;
    actuator->restore_verified = 0u;
    actuator->restore_tries = 0u;
    actuator->cancel_requested = 0u;
    return FI_PMBA_RUNNING;
}

void fi_pmba_request_cancel(struct fi_pmba_actuator *actuator)
{
    if ((actuator != NULL) && (actuator->phase != FI_PMBA_PHASE_TERMINAL) &&
        (actuator->phase != FI_PMBA_PHASE_IDLE))
    {
        actuator->cancel_requested = 1u;
    }
}

static uint32_t fi_pmba_is_restore_phase(enum fi_pmba_phase phase)
{
    return ((phase == FI_PMBA_PHASE_RESTORE_WRITE) || (phase == FI_PMBA_PHASE_RESTORE_SETTLE) ||
            (phase == FI_PMBA_PHASE_RESTORE_VERIFY))
               ? 1u
               : 0u;
}

static uint32_t fi_pmba_is_stop_phase(enum fi_pmba_phase phase)
{
    return ((phase == FI_PMBA_PHASE_DELAY) || (phase == FI_PMBA_PHASE_HOLD) ||
            (phase == FI_PMBA_PHASE_GAP) || (phase == FI_PMBA_PHASE_OBSERVE))
               ? 1u
               : 0u;
}

static enum fi_pmba_result fi_pmba_poll_restore(struct fi_pmba_actuator *actuator, uint32_t now_ms)
{
    enum fi_pmba_result result;
    uint32_t measured_mv;
    const struct fi_pmba_candidate *candidate;

    if ((uint32_t)(now_ms - actuator->restore_started_ms) > actuator->profile.maximum_restore_ms)
    {
        fi_pmba_terminal(actuator, FI_PMBA_RESTORE_FAILED);
        return actuator->result;
    }
    if (actuator->phase == FI_PMBA_PHASE_RESTORE_WRITE)
    {
        actuator->restore_tries += 1u;
        result = fi_pmba_write_voltage(actuator, actuator->profile.codec.nominal_mv);
        if (result != FI_PMBA_RUNNING)
        {
            fi_pmba_restore_fault(actuator, result);
            return actuator->result;
        }
        actuator->phase = FI_PMBA_PHASE_RESTORE_SETTLE;
        actuator->phase_started_ms = now_ms;
        return FI_PMBA_RUNNING;
    }
    if (actuator->phase == FI_PMBA_PHASE_RESTORE_SETTLE)
    {
        if ((uint32_t)(now_ms - actuator->phase_started_ms) >= actuator->profile.settle_ms)
        {
            actuator->phase = FI_PMBA_PHASE_RESTORE_VERIFY;
        }
        return FI_PMBA_RUNNING;
    }
    result = fi_pmba_read_voltage(actuator, &measured_mv);
    if (result == FI_PMBA_RUNNING)
    {
        if (measured_mv < actuator->profile.codec.minimum_mv)
        {
            result = FI_PMBA_BROWNOUT;
        }
        else if ((measured_mv > actuator->profile.codec.maximum_mv) ||
                 (fi_pmba_distance(measured_mv, actuator->expected_mv) >
                  actuator->profile.readback_tolerance_mv))
        {
            result = FI_PMBA_READBACK;
        }
    }
    if (result != FI_PMBA_RUNNING)
    {
        fi_pmba_restore_fault(actuator, result);
        return actuator->result;
    }
    actuator->restore_verified = 1u;
    actuator->touched = 0u;
    if (actuator->restore_goal != FI_PMBA_RUNNING)
    {
        fi_pmba_terminal(actuator, actuator->restore_goal);
        return actuator->result;
    }
    candidate = &actuator->plan.candidates[actuator->candidate_index];
    if (actuator->repeat_index + 1u < candidate->repeat_count)
    {
        actuator->phase = FI_PMBA_PHASE_GAP;
    }
    else
    {
        actuator->phase = FI_PMBA_PHASE_OBSERVE;
    }
    actuator->phase_started_ms = now_ms;
    return FI_PMBA_RUNNING;
}

enum fi_pmba_result fi_pmba_poll(struct fi_pmba_actuator *actuator, uint32_t now_ms)
{
    const struct fi_pmba_candidate *candidate;
    enum fi_pmba_result result;
    uint32_t measured_mv;
    uint32_t delay_ms;
    int stop_result;
    int64_t requested_mv;

    if (actuator == NULL)
    {
        return FI_PMBA_BAD_ARGUMENT;
    }
    if (actuator->phase == FI_PMBA_PHASE_TERMINAL)
    {
        return actuator->result;
    }
    if (actuator->phase == FI_PMBA_PHASE_IDLE)
    {
        return FI_PMBA_BAD_STATE;
    }
    if ((uint32_t)(now_ms - actuator->last_poll_ms) > actuator->profile.maximum_lease_ms)
    {
        if (fi_pmba_is_restore_phase(actuator->phase) != 0u)
        {
            fi_pmba_terminal(actuator, FI_PMBA_RESTORE_FAILED);
            return actuator->result;
        }
        actuator->last_poll_ms = now_ms;
        fi_pmba_start_restore(actuator, FI_PMBA_LEASE);
        return actuator->result;
    }
    actuator->last_poll_ms = now_ms;
    if (fi_pmba_is_restore_phase(actuator->phase) != 0u)
    {
        return fi_pmba_poll_restore(actuator, now_ms);
    }
    if (actuator->cancel_requested != 0u)
    {
        fi_pmba_start_restore(actuator, FI_PMBA_CANCELED);
        return actuator->result;
    }
    if ((uint32_t)(now_ms - actuator->started_ms) > actuator->profile.maximum_lease_ms)
    {
        fi_pmba_start_restore(actuator, FI_PMBA_LEASE);
        return actuator->result;
    }
    if ((fi_pmba_is_stop_phase(actuator->phase) != 0u) && (actuator->stop.check != NULL))
    {
        stop_result = actuator->stop.check(actuator->stop.context, actuator->candidate_index,
                                           actuator->attempts_started);
        if (stop_result != 0)
        {
            if ((stop_result == 1) && (actuator->candidate_verified_setpoints == 0u))
            {
                fi_pmba_terminal(actuator, FI_PMBA_PREEXISTING_RESPONSE);
            }
            else
            {
                fi_pmba_start_restore(actuator,
                                      stop_result == 1 ? FI_PMBA_MATCHED : FI_PMBA_STOP_ERROR);
            }
            return actuator->result;
        }
    }
    candidate = &actuator->plan.candidates[actuator->candidate_index];
    if (actuator->phase == FI_PMBA_PHASE_MODE)
    {
        result = fi_pmba_read_mode(actuator);
        if (result != FI_PMBA_RUNNING)
        {
            fi_pmba_terminal(actuator, result);
        }
        else
        {
            actuator->phase = FI_PMBA_PHASE_BASELINE;
        }
    }
    else if (actuator->phase == FI_PMBA_PHASE_BASELINE)
    {
        result = fi_pmba_read_voltage(actuator, &measured_mv);
        if (result == FI_PMBA_RUNNING)
        {
            if (measured_mv < actuator->profile.codec.minimum_mv)
            {
                result = FI_PMBA_BROWNOUT;
            }
            else if ((measured_mv > actuator->profile.codec.maximum_mv) ||
                     (fi_pmba_distance(measured_mv, actuator->expected_mv) >
                      actuator->profile.readback_tolerance_mv))
            {
                result = FI_PMBA_PRECHECK;
            }
        }
        if (result != FI_PMBA_RUNNING)
        {
            fi_pmba_terminal(actuator, result);
        }
        else
        {
            actuator->phase = FI_PMBA_PHASE_DELAY;
            actuator->phase_started_ms = now_ms;
            actuator->restore_verified = 1u;
        }
    }
    else if (actuator->phase == FI_PMBA_PHASE_DELAY)
    {
        delay_ms = candidate->delay_ms;
        if ((uint32_t)(now_ms - actuator->phase_started_ms) >= delay_ms)
        {
            actuator->phase = FI_PMBA_PHASE_APPLY;
        }
    }
    else if (actuator->phase == FI_PMBA_PHASE_APPLY)
    {
        requested_mv = (int64_t)actuator->profile.codec.nominal_mv +
                       (int64_t)candidate->points[actuator->point_index].offset_mv;
        if ((actuator->point_index == 0u) &&
            (actuator->attempts_started < actuator->profile.maximum_attempts))
        {
            actuator->attempts_started += 1u;
        }
        result = fi_pmba_write_voltage(actuator, (uint32_t)requested_mv);
        if (result != FI_PMBA_RUNNING)
        {
            fi_pmba_start_restore(actuator, result);
        }
        else
        {
            actuator->phase = FI_PMBA_PHASE_SETTLE;
            actuator->phase_started_ms = now_ms;
        }
    }
    else if (actuator->phase == FI_PMBA_PHASE_SETTLE)
    {
        if ((uint32_t)(now_ms - actuator->phase_started_ms) >= actuator->profile.settle_ms)
        {
            actuator->phase = FI_PMBA_PHASE_VERIFY;
        }
    }
    else if (actuator->phase == FI_PMBA_PHASE_VERIFY)
    {
        result = fi_pmba_read_voltage(actuator, &measured_mv);
        if (result == FI_PMBA_RUNNING)
        {
            if (measured_mv < actuator->profile.codec.minimum_mv)
            {
                result = FI_PMBA_BROWNOUT;
            }
            else if ((measured_mv > actuator->profile.codec.maximum_mv) ||
                     (fi_pmba_distance(measured_mv, actuator->expected_mv) >
                      actuator->profile.readback_tolerance_mv))
            {
                result = FI_PMBA_READBACK;
            }
        }
        if (result != FI_PMBA_RUNNING)
        {
            fi_pmba_start_restore(actuator, result);
        }
        else
        {
            actuator->verified_setpoints += 1u;
            actuator->candidate_verified_setpoints += 1u;
            actuator->phase = FI_PMBA_PHASE_HOLD;
            actuator->phase_started_ms = now_ms;
        }
    }
    else if (actuator->phase == FI_PMBA_PHASE_HOLD)
    {
        if ((uint32_t)(now_ms - actuator->phase_started_ms) >=
            candidate->points[actuator->point_index].hold_ms)
        {
            actuator->point_index += 1u;
            if (actuator->point_index < candidate->point_count)
            {
                actuator->phase = FI_PMBA_PHASE_APPLY;
            }
            else
            {
                fi_pmba_start_restore(actuator, FI_PMBA_RUNNING);
            }
        }
    }
    else if (actuator->phase == FI_PMBA_PHASE_GAP)
    {
        if ((uint32_t)(now_ms - actuator->phase_started_ms) >= candidate->interval_ms)
        {
            actuator->repeat_index += 1u;
            actuator->point_index = 0u;
            actuator->phase = FI_PMBA_PHASE_APPLY;
        }
    }
    else if (actuator->phase == FI_PMBA_PHASE_OBSERVE)
    {
        if ((uint32_t)(now_ms - actuator->phase_started_ms) >= candidate->observe_ms)
        {
            actuator->candidate_index += 1u;
            if (actuator->candidate_index >= actuator->plan.candidate_count)
            {
                fi_pmba_terminal(actuator, FI_PMBA_DONE);
            }
            else
            {
                actuator->repeat_index = 0u;
                actuator->point_index = 0u;
                actuator->candidate_verified_setpoints = 0u;
                actuator->phase = FI_PMBA_PHASE_DELAY;
                actuator->phase_started_ms = now_ms;
            }
        }
    }
    else
    {
        fi_pmba_start_restore(actuator, FI_PMBA_BAD_STATE);
    }
    return actuator->result;
}
