#include "fi_pmbus_actuator.h"

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct fake_regulator
{
    struct fi_pmba_target_profile profile;
    uint32_t setpoint_mv;
    uint32_t measured_mv;
    uint32_t last_active_mv;
    uint32_t writes;
    uint32_t reads;
    uint32_t fail_write_number;
    uint32_t mode_mismatch;
    uint32_t bad_mode_pec;
    uint32_t stale_readback;
    uint32_t mismatch_readback;
    uint32_t stale_restore_readback;
    uint32_t bad_active_pec;
    uint32_t brownout_after_write;
    uint32_t timeout_after_write;
    uint32_t nack_restore;
};

struct fake_stop
{
    uint32_t checks;
    uint32_t match_after_attempt;
    uint32_t match_candidate_index;
    uint32_t match_before_first;
    uint32_t error;
};

static struct fi_pmba_target_profile target_profile(void)
{
    struct fi_pmba_target_profile profile;

    (void)memset(&profile, 0, sizeof(profile));
    profile.codec.address_7bit = 0x40u;
    profile.codec.vout_command = 0x21u;
    profile.codec.linear16_exponent = -9;
    profile.codec.minimum_mv = 800u;
    profile.codec.nominal_mv = 1000u;
    profile.codec.maximum_mv = 1200u;
    profile.codec.maximum_error_mv = 1u;
    profile.codec.use_pec = 1u;
    profile.maximum_step_mv = 200u;
    profile.readback_tolerance_mv = 5u;
    profile.settle_ms = 2u;
    profile.maximum_lease_ms = 1000u;
    profile.maximum_restore_ms = 30u;
    profile.maximum_attempts = 8u;
    profile.restore_attempts = 2u;
    return profile;
}

static struct fi_pmba_plan plan(void)
{
    struct fi_pmba_plan result;

    (void)memset(&result, 0, sizeof(result));
    result.candidate_count = 1u;
    result.candidates[0].delay_ms = 1u;
    result.candidates[0].repeat_count = 2u;
    result.candidates[0].interval_ms = 3u;
    result.candidates[0].observe_ms = 5u;
    result.candidates[0].point_count = 1u;
    result.candidates[0].points[0].offset_mv = -100;
    result.candidates[0].points[0].hold_ms = 5u;
    return result;
}

static void init_fake(struct fake_regulator *fake)
{
    (void)memset(fake, 0, sizeof(*fake));
    fake->profile = target_profile();
    fake->setpoint_mv = fake->profile.codec.nominal_mv;
    fake->measured_mv = fake->profile.codec.nominal_mv;
}

static enum fi_i2c1_status fake_write(void *context, uint8_t address_7bit, const uint8_t *bytes,
                                      uint32_t length)
{
    struct fake_regulator *fake;
    uint8_t pec_input[4];
    uint16_t code;
    uint32_t millivolts;

    fake = (struct fake_regulator *)context;
    assert(fake != NULL);
    assert(bytes != NULL);
    assert(address_7bit == fake->profile.codec.address_7bit);
    assert(length == 4u);
    assert(bytes[0] == 0x21u);
    pec_input[0] = (uint8_t)(((uint32_t)address_7bit) << 1u);
    pec_input[1] = bytes[0];
    pec_input[2] = bytes[1];
    pec_input[3] = bytes[2];
    assert(fi_pmbus_pec(pec_input, 4u) == bytes[3]);
    code = (uint16_t)(((uint32_t)bytes[1]) | (((uint32_t)bytes[2]) << 8u));
    assert(fi_pmbus_code_to_voltage(&fake->profile.codec, code, &millivolts) == FI_PMBUS_OK);
    fake->writes += 1u;
    if ((fake->writes == fake->fail_write_number) ||
        ((fake->nack_restore != 0u) && (millivolts == fake->profile.codec.nominal_mv) &&
         (fake->writes > 1u)))
    {
        return FI_I2C1_NACK;
    }
    fake->setpoint_mv = millivolts;
    if (millivolts != fake->profile.codec.nominal_mv)
    {
        fake->last_active_mv = millivolts;
    }
    if ((fake->brownout_after_write != 0u) && (millivolts != fake->profile.codec.nominal_mv))
    {
        fake->measured_mv = 300u;
    }
    else
    {
        fake->measured_mv = millivolts;
    }
    return FI_I2C1_OK;
}

static enum fi_i2c1_status fake_read(void *context, const struct fi_i2c1_register *target,
                                     uint8_t *bytes, uint32_t length)
{
    struct fake_regulator *fake;
    uint8_t pec_input[5];
    uint32_t measured;
    uint32_t code;
    uint8_t address_7bit;
    uint8_t command;

    fake = (struct fake_regulator *)context;
    assert(fake != NULL);
    assert(target != NULL);
    assert(bytes != NULL);
    address_7bit = target->address_7bit;
    command = target->command;
    assert(address_7bit == fake->profile.codec.address_7bit);
    fake->reads += 1u;
    pec_input[0] = (uint8_t)(((uint32_t)address_7bit) << 1u);
    pec_input[1] = command;
    pec_input[2] = (uint8_t)((((uint32_t)address_7bit) << 1u) | 1u);
    if (command == 0x20u)
    {
        assert(length == 2u);
        bytes[0] = fake->mode_mismatch != 0u ? 0x15u : 0x17u;
        pec_input[3] = bytes[0];
        bytes[1] = fi_pmbus_pec(pec_input, 4u);
        if (fake->bad_mode_pec != 0u)
        {
            bytes[1] ^= 1u;
        }
        return FI_I2C1_OK;
    }
    assert(command == 0x8Bu);
    assert(length == 3u);
    if ((fake->timeout_after_write != 0u) && (fake->setpoint_mv != fake->profile.codec.nominal_mv))
    {
        return FI_I2C1_TIMEOUT;
    }
    measured = fake->measured_mv;
    if ((fake->stale_readback != 0u) && (fake->setpoint_mv != fake->profile.codec.nominal_mv))
    {
        measured = fake->profile.codec.nominal_mv;
    }
    if ((fake->mismatch_readback != 0u) && (fake->setpoint_mv != fake->profile.codec.nominal_mv))
    {
        measured = 1100u;
    }
    if ((fake->stale_restore_readback != 0u) &&
        (fake->setpoint_mv == fake->profile.codec.nominal_mv) && (fake->writes > 1u))
    {
        measured = fake->last_active_mv;
    }
    code = ((measured * 512u) + 500u) / 1000u;
    assert(code <= 65535u);
    bytes[0] = (uint8_t)(code & 0xFFu);
    bytes[1] = (uint8_t)(code >> 8u);
    pec_input[3] = bytes[0];
    pec_input[4] = bytes[1];
    bytes[2] = fi_pmbus_pec(pec_input, 5u);
    if ((fake->bad_active_pec != 0u) && (fake->setpoint_mv != fake->profile.codec.nominal_mv))
    {
        bytes[2] ^= 1u;
    }
    return FI_I2C1_OK;
}

static int fake_stop_check(void *context, uint32_t candidate_index, uint32_t attempts_started)
{
    struct fake_stop *stop;

    stop = (struct fake_stop *)context;
    assert(stop != NULL);
    assert(candidate_index < FI_PMBA_MAX_CANDIDATES);
    stop->checks += 1u;
    if (stop->error != 0u)
    {
        return -1;
    }
    if (stop->match_before_first != 0u)
    {
        return 1;
    }
    if ((stop->match_after_attempt != 0u) && (attempts_started >= stop->match_after_attempt) &&
        (candidate_index == stop->match_candidate_index))
    {
        return 1;
    }
    return 0;
}

static enum fi_pmba_result begin(struct fi_pmba_actuator *actuator, struct fake_regulator *fake,
                                 const struct fi_pmba_plan *shot, const struct fi_pmba_stop *stop)
{
    struct fi_pmba_bus bus;

    bus.context = fake;
    bus.write = fake_write;
    bus.read_register = fake_read;
    return fi_pmba_begin(actuator, &fake->profile, shot, &bus, stop, 0u);
}

static void start_test(struct fi_pmba_actuator *actuator, struct fake_regulator *fake,
                       const struct fi_pmba_plan *shot, const struct fi_pmba_stop *stop)
{
    enum fi_pmba_result result;

    (void)memset(actuator, 0, sizeof(*actuator));
    result = begin(actuator, fake, shot, stop);
    assert(result == FI_PMBA_RUNNING);
}

static enum fi_pmba_result run(struct fi_pmba_actuator *actuator, uint32_t *now_ms)
{
    enum fi_pmba_result result;
    uint32_t step;

    result = FI_PMBA_RUNNING;
    for (step = 0u; step < 1000u; ++step)
    {
        result = fi_pmba_poll(actuator, *now_ms);
        if (result != FI_PMBA_RUNNING)
        {
            return result;
        }
        *now_ms += 1u;
    }
    assert(0);
    return result;
}

static void success_and_shape(void)
{
    struct fake_regulator fake;
    struct fi_pmba_actuator actuator;
    struct fi_pmba_plan shot;
    uint32_t now_ms;

    init_fake(&fake);
    shot = plan();
    assert(fi_pmba_validate_profile(&fake.profile) == FI_PMBA_RUNNING);
    assert(fi_pmba_validate_plan(&fake.profile, &shot) == FI_PMBA_RUNNING);
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_DONE);
    assert(actuator.restore_verified == 1u);
    assert(actuator.attempts_started == 2u);
    assert(fake.setpoint_mv == 1000u);
    assert(fake.measured_mv == 1000u);
    assert(fake.writes == 4u);
    assert(fi_pmba_poll(&actuator, now_ms + 1u) == FI_PMBA_DONE);

    init_fake(&fake);
    shot = plan();
    shot.candidates[0].repeat_count = 1u;
    shot.candidates[0].point_count = 3u;
    shot.candidates[0].points[0].offset_mv = -100;
    shot.candidates[0].points[1].offset_mv = -50;
    shot.candidates[0].points[1].hold_ms = 4u;
    shot.candidates[0].points[2].offset_mv = 100;
    shot.candidates[0].points[2].hold_ms = 3u;
    assert(fi_pmba_validate_plan(&fake.profile, &shot) == FI_PMBA_RUNNING);
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_DONE);
    assert(fake.writes == 4u);
    assert(actuator.restore_verified == 1u);
}

static void bus_and_readback_faults(void)
{
    struct fake_regulator fake;
    struct fi_pmba_actuator actuator;
    struct fi_pmba_plan shot;
    uint32_t now_ms;

    shot = plan();
    init_fake(&fake);
    fake.fail_write_number = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_NACK);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    fake.stale_readback = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_READBACK);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    fake.mismatch_readback = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_READBACK);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    fake.brownout_after_write = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_BROWNOUT);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    fake.timeout_after_write = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_TIMEOUT);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    fake.bad_active_pec = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_PEC);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    fake.nack_restore = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_RESTORE_FAILED);
    assert(actuator.restore_verified == 0u);
    assert(actuator.cause == FI_PMBA_NACK);
    assert(fake.writes == 3u);

    init_fake(&fake);
    fake.stale_restore_readback = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_RESTORE_FAILED);
    assert(actuator.restore_verified == 0u);
    assert(actuator.cause == FI_PMBA_READBACK);
    assert(fake.writes == 3u);

    init_fake(&fake);
    shot = plan();
    shot.candidates[0].repeat_count = 1u;
    shot.candidates[0].point_count = 2u;
    shot.candidates[0].points[1].offset_mv = 100;
    shot.candidates[0].points[1].hold_ms = 5u;
    fake.fail_write_number = 2u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_NACK);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 3u);
}

static void precheck_faults(void)
{
    struct fake_regulator fake;
    struct fi_pmba_actuator actuator;
    struct fi_pmba_plan shot;
    uint32_t now_ms;

    shot = plan();
    init_fake(&fake);
    fake.mode_mismatch = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_MODE_MISMATCH);
    assert(fake.writes == 0u);

    init_fake(&fake);
    fake.bad_mode_pec = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_PEC);
    assert(fake.writes == 0u);

    init_fake(&fake);
    fake.measured_mv = 300u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_BROWNOUT);
    assert(fake.writes == 0u);
}

static void stop_cancel_and_lease(void)
{
    struct fake_regulator fake;
    struct fake_stop stop_state;
    struct fi_pmba_stop stop;
    struct fi_pmba_actuator actuator;
    struct fi_pmba_plan shot;
    uint32_t now_ms;

    shot = plan();
    init_fake(&fake);
    (void)memset(&stop_state, 0, sizeof(stop_state));
    stop_state.match_after_attempt = 1u;
    stop.context = &stop_state;
    stop.check = fake_stop_check;
    start_test(&actuator, &fake, &shot, &stop);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_MATCHED);
    assert(actuator.attempts_started == 1u);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    (void)memset(&stop_state, 0, sizeof(stop_state));
    stop_state.match_before_first = 1u;
    start_test(&actuator, &fake, &shot, &stop);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_PREEXISTING_RESPONSE);
    assert(actuator.verified_setpoints == 0u);
    assert(fake.writes == 0u);

    init_fake(&fake);
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    while (actuator.phase != FI_PMBA_PHASE_HOLD)
    {
        assert(fi_pmba_poll(&actuator, now_ms) == FI_PMBA_RUNNING);
        now_ms += 1u;
        assert(now_ms < 100u);
    }
    fi_pmba_request_cancel(&actuator);
    assert(run(&actuator, &now_ms) == FI_PMBA_CANCELED);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    while (actuator.phase != FI_PMBA_PHASE_HOLD)
    {
        assert(fi_pmba_poll(&actuator, now_ms) == FI_PMBA_RUNNING);
        now_ms += 1u;
        assert(now_ms < 100u);
    }
    now_ms += 1002u;
    assert(fi_pmba_poll(&actuator, now_ms) == FI_PMBA_RUNNING);
    assert(actuator.phase == FI_PMBA_PHASE_RESTORE_WRITE);
    assert(run(&actuator, &now_ms) == FI_PMBA_LEASE);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);

    init_fake(&fake);
    (void)memset(&stop_state, 0, sizeof(stop_state));
    stop_state.error = 1u;
    start_test(&actuator, &fake, &shot, &stop);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_STOP_ERROR);
    assert(fake.writes == 0u);
}

static void reject_rebegin_while_setpoint_active(void)
{
    struct fake_regulator fake;
    struct fi_pmba_actuator actuator;
    struct fi_pmba_plan shot;
    enum fi_pmba_phase phase;
    uint32_t now_ms;
    uint32_t active_setpoint_mv;

    shot = plan();
    init_fake(&fake);
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    while (actuator.phase != FI_PMBA_PHASE_HOLD)
    {
        assert(fi_pmba_poll(&actuator, now_ms) == FI_PMBA_RUNNING);
        now_ms += 1u;
        assert(now_ms < 100u);
    }
    phase = actuator.phase;
    active_setpoint_mv = fake.setpoint_mv;
    assert(active_setpoint_mv != fake.profile.codec.nominal_mv);
    assert(actuator.touched == 1u);
    assert(begin(&actuator, &fake, &shot, NULL) == FI_PMBA_BAD_STATE);
    assert(actuator.phase == phase);
    assert(actuator.touched == 1u);
    assert(fake.setpoint_mv == active_setpoint_mv);
    fi_pmba_request_cancel(&actuator);
    assert(run(&actuator, &now_ms) == FI_PMBA_CANCELED);
    assert(actuator.restore_verified == 1u);
    assert(fake.setpoint_mv == fake.profile.codec.nominal_mv);
    assert(begin(&actuator, &fake, &shot, NULL) == FI_PMBA_RUNNING);

    init_fake(&fake);
    fake.nack_restore = 1u;
    start_test(&actuator, &fake, &shot, NULL);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_RESTORE_FAILED);
    assert(actuator.touched == 1u);
    assert(begin(&actuator, &fake, &shot, NULL) == FI_PMBA_BAD_STATE);
    assert(actuator.phase == FI_PMBA_PHASE_TERMINAL);
    assert(actuator.result == FI_PMBA_RESTORE_FAILED);
}

static void sweep_stops_on_second_candidate(void)
{
    struct fake_regulator fake;
    struct fake_stop stop_state;
    struct fi_pmba_stop stop;
    struct fi_pmba_actuator actuator;
    struct fi_pmba_plan shot;
    uint32_t now_ms;

    init_fake(&fake);
    shot = plan();
    shot.candidate_count = 2u;
    shot.candidates[0].repeat_count = 1u;
    shot.candidates[0].observe_ms = 1u;
    shot.candidates[1] = shot.candidates[0];
    shot.candidates[1].points[0].offset_mv = 100;
    (void)memset(&stop_state, 0, sizeof(stop_state));
    stop_state.match_after_attempt = 2u;
    stop_state.match_candidate_index = 1u;
    stop.context = &stop_state;
    stop.check = fake_stop_check;
    assert(fi_pmba_validate_plan(&fake.profile, &shot) == FI_PMBA_RUNNING);
    start_test(&actuator, &fake, &shot, &stop);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_MATCHED);
    assert(actuator.candidate_index == 1u);
    assert(actuator.attempts_started == 2u);
    assert(actuator.verified_setpoints == 2u);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 4u);
    assert(fake.measured_mv == fake.profile.codec.nominal_mv);

    init_fake(&fake);
    (void)memset(&stop_state, 0, sizeof(stop_state));
    stop_state.match_after_attempt = 1u;
    stop_state.match_candidate_index = 1u;
    start_test(&actuator, &fake, &shot, &stop);
    now_ms = 0u;
    assert(run(&actuator, &now_ms) == FI_PMBA_PREEXISTING_RESPONSE);
    assert(actuator.candidate_index == 1u);
    assert(actuator.attempts_started == 1u);
    assert(actuator.candidate_verified_setpoints == 0u);
    assert(actuator.restore_verified == 1u);
    assert(fake.writes == 2u);
}

static void bounds_and_overflow(void)
{
    struct fi_pmba_target_profile profile;
    struct fi_pmba_plan shot;

    profile = target_profile();
    shot = plan();
    assert(fi_pmba_validate_profile(NULL) == FI_PMBA_BAD_ARGUMENT);
    assert(fi_pmba_validate_plan(NULL, &shot) == FI_PMBA_BAD_ARGUMENT);
    profile.codec.use_pec = 0u;
    assert(fi_pmba_validate_profile(&profile) == FI_PMBA_BAD_PROFILE);
    profile = target_profile();
    profile.codec.vout_command = 0x22u;
    assert(fi_pmba_validate_profile(&profile) == FI_PMBA_BAD_PROFILE);
    profile = target_profile();
    profile.maximum_attempts = 1u;
    assert(fi_pmba_validate_plan(&profile, &shot) == FI_PMBA_BAD_PLAN);
    profile = target_profile();
    shot.candidates[0].points[0].offset_mv = INT32_MIN;
    assert(fi_pmba_validate_plan(&profile, &shot) == FI_PMBA_BAD_PLAN);
    shot = plan();
    shot.candidates[0].points[0].offset_mv = 1;
    assert(fi_pmba_validate_plan(&profile, &shot) == FI_PMBA_BAD_PLAN);
    shot = plan();
    shot.candidates[0].repeat_count = UINT32_MAX;
    assert(fi_pmba_validate_plan(&profile, &shot) == FI_PMBA_BAD_PLAN);
    shot = plan();
    shot.candidates[0].delay_ms = UINT32_MAX;
    assert(fi_pmba_validate_plan(&profile, &shot) == FI_PMBA_BAD_PLAN);
    shot = plan();
    shot.candidates[0].points[0].hold_ms = UINT32_MAX;
    assert(fi_pmba_validate_plan(&profile, &shot) == FI_PMBA_BAD_PLAN);
    shot = plan();
    shot.candidates[0].point_count = FI_PMBA_MAX_POINTS + 1u;
    assert(fi_pmba_validate_plan(&profile, &shot) == FI_PMBA_BAD_PLAN);
    shot = plan();
    shot.candidate_count = FI_PMBA_MAX_CANDIDATES + 1u;
    assert(fi_pmba_validate_plan(&profile, &shot) == FI_PMBA_BAD_PLAN);
}

int main(void)
{
    success_and_shape();
    bus_and_readback_faults();
    precheck_faults();
    stop_cancel_and_lease();
    reject_rebegin_while_setpoint_active();
    sweep_stops_on_second_candidate();
    bounds_and_overflow();
    (void)puts("fi_pmbus_actuator C89 fake-bus tests passed");
    return 0;
}
