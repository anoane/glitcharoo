#include "fi_pmbus_runtime.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

struct fixture
{
    struct fi_pmba_target_profile profile;
    uint32_t setpoint_mv;
    uint32_t writes;
    uint32_t reads;
    uint32_t guard_ok;
    uint32_t response;
    uint32_t fail_restore;
    uint32_t log_count;
    uint32_t fail_log_at;
    struct fi_pmbr_event events[256];
};

static struct fi_pmba_target_profile profile_make(void)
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
    profile.maximum_restore_ms = 100u;
    profile.maximum_attempts = 8u;
    profile.restore_attempts = 2u;
    return profile;
}

static struct fi_pmba_plan plan_make(void)
{
    struct fi_pmba_plan plan;

    (void)memset(&plan, 0, sizeof(plan));
    plan.candidate_count = 1u;
    plan.candidates[0].delay_ms = 1u;
    plan.candidates[0].repeat_count = 1u;
    plan.candidates[0].observe_ms = 3u;
    plan.candidates[0].point_count = 1u;
    plan.candidates[0].points[0].offset_mv = -100;
    plan.candidates[0].points[0].hold_ms = 5u;
    return plan;
}

static void fixture_init(struct fixture *fixture)
{
    (void)memset(fixture, 0, sizeof(*fixture));
    fixture->profile = profile_make();
    fixture->setpoint_mv = fixture->profile.codec.nominal_mv;
    fixture->guard_ok = 1u;
}

static enum fi_i2c1_status bus_write(void *context, uint8_t address_7bit, const uint8_t *bytes,
                                     uint32_t length)
{
    struct fixture *fixture = (struct fixture *)context;
    uint8_t input[4];
    uint16_t code;
    uint32_t millivolts;

    assert(fixture != NULL && bytes != NULL);
    assert(address_7bit == fixture->profile.codec.address_7bit);
    assert(length == 4u && bytes[0] == 0x21u);
    input[0] = (uint8_t)((uint32_t)address_7bit << 1u);
    input[1] = bytes[0];
    input[2] = bytes[1];
    input[3] = bytes[2];
    assert(fi_pmbus_pec(input, 4u) == bytes[3]);
    code = (uint16_t)(((uint32_t)bytes[1]) | ((uint32_t)bytes[2] << 8u));
    assert(fi_pmbus_code_to_voltage(&fixture->profile.codec, code, &millivolts) == FI_PMBUS_OK);
    fixture->writes += 1u;
    if ((fixture->fail_restore != 0u) && (millivolts == fixture->profile.codec.nominal_mv) &&
        (fixture->writes > 1u))
    {
        return FI_I2C1_NACK;
    }
    fixture->setpoint_mv = millivolts;
    return FI_I2C1_OK;
}

static enum fi_i2c1_status bus_read(void *context, const struct fi_i2c1_register *target,
                                    uint8_t *bytes, uint32_t length)
{
    struct fixture *fixture = (struct fixture *)context;
    uint8_t input[5];
    uint16_t code;

    assert(fixture != NULL && target != NULL && bytes != NULL);
    assert(target->address_7bit == fixture->profile.codec.address_7bit);
    fixture->reads += 1u;
    input[0] = (uint8_t)((uint32_t)target->address_7bit << 1u);
    input[1] = target->command;
    input[2] = (uint8_t)(((uint32_t)target->address_7bit << 1u) | 1u);
    if (target->command == 0x20u)
    {
        assert(length == 2u);
        bytes[0] = 0x17u;
        input[3] = bytes[0];
        bytes[1] = fi_pmbus_pec(input, 4u);
        return FI_I2C1_OK;
    }
    assert(target->command == 0x8Bu && length == 3u);
    assert(fi_pmbus_voltage_to_code(&fixture->profile.codec, fixture->setpoint_mv, &code) ==
           FI_PMBUS_OK);
    bytes[0] = (uint8_t)(code & 0xFFu);
    bytes[1] = (uint8_t)(code >> 8u);
    input[3] = bytes[0];
    input[4] = bytes[1];
    bytes[2] = fi_pmbus_pec(input, 5u);
    return FI_I2C1_OK;
}

static int guard_check(void *context)
{
    const struct fixture *fixture = (const struct fixture *)context;

    return fixture->guard_ok != 0u ? 1 : 0;
}

static int stop_check(void *context, uint32_t candidate_index, uint32_t attempts_started)
{
    const struct fixture *fixture = (const struct fixture *)context;

    assert(candidate_index == 0u);
    (void)attempts_started;
    return fixture->response != 0u ? 1 : 0;
}

static int log_append(void *context, const struct fi_pmbr_event *event)
{
    struct fixture *fixture = (struct fixture *)context;

    assert(event != NULL);
    if ((fixture->fail_log_at != 0u) && (fixture->log_count + 1u == fixture->fail_log_at))
    {
        return 0;
    }
    assert(fixture->log_count < 256u);
    assert(event->sequence == fixture->log_count);
    fixture->events[fixture->log_count] = *event;
    fixture->log_count += 1u;
    return 1;
}

static enum fi_pmbr_status begin(struct fi_pmbr_runtime *runtime, struct fixture *fixture,
                                 const struct fi_pmba_plan *plan, uint32_t now_ms)
{
    struct fi_pmba_bus bus;
    struct fi_pmba_stop stop;
    struct fi_pmbr_guard guard;
    struct fi_pmbr_log log;
    struct fi_pmbr_timing timing;

    bus.context = fixture;
    bus.write = bus_write;
    bus.read_register = bus_read;
    stop.context = fixture;
    stop.check = stop_check;
    guard.context = fixture;
    guard.permitted = guard_check;
    log.context = fixture;
    log.append = log_append;
    timing.maximum_poll_gap_ms = 10u;
    timing.now_ms = now_ms;
    return fi_pmbr_begin(runtime, &fixture->profile, plan, &bus, &stop, &guard, &log, &timing);
}

static enum fi_pmbr_status run_until_terminal(struct fi_pmbr_runtime *runtime, uint32_t *now_ms)
{
    enum fi_pmbr_status status = FI_PMBR_RUNNING;
    uint32_t count;

    for (count = 0u; count < 2000u && status == FI_PMBR_RUNNING; ++count)
    {
        *now_ms += 1u;
        status = fi_pmbr_poll(runtime, *now_ms);
    }
    assert(status != FI_PMBR_RUNNING);
    return status;
}

static void test_complete_and_rearm(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    uint32_t now_ms = 0u;

    fixture_init(&fixture);
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_RUNNING);
    assert(fixture.reads == 0u && fixture.writes == 0u);
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_DONE);
    assert(fixture.setpoint_mv == fixture.profile.codec.nominal_mv);
    assert(runtime.actuator.touched == 0u && runtime.actuator.restore_verified == 1u);
    assert(runtime.actuator.attempts_started == 1u && fixture.writes == 2u);
    assert(fixture.log_count > 5u);
    assert(fixture.events[0].kind == (uint32_t)FI_PMBR_EVENT_BEGIN);
    assert(fixture.events[fixture.log_count - 1u].kind == (uint32_t)FI_PMBR_EVENT_TERMINAL);
    assert(fi_pmbr_poll(&runtime, now_ms + 1u) == FI_PMBR_DONE);
    assert(begin(&runtime, &fixture, &plan, now_ms + 2u) == FI_PMBR_RUNNING);
    now_ms += 2u;
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_DONE);
    assert(runtime.actuator.attempts_started == 1u && fixture.writes == 4u);
}

static void test_match_after_verified_point(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    enum fi_pmbr_status status = FI_PMBR_RUNNING;
    uint32_t now_ms = 0u;

    fixture_init(&fixture);
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_RUNNING);
    while (runtime.actuator.verified_setpoints == 0u)
    {
        now_ms += 1u;
        assert(now_ms < 100u);
        status = fi_pmbr_poll(&runtime, now_ms);
        assert(status == FI_PMBR_RUNNING);
    }
    fixture.response = 1u;
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_MATCHED);
    assert(fixture.setpoint_mv == fixture.profile.codec.nominal_mv);
    assert(runtime.actuator.touched == 0u);
}

static void test_guard_loss_restores(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    uint32_t now_ms = 0u;

    fixture_init(&fixture);
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_RUNNING);
    while (runtime.actuator.touched == 0u)
    {
        now_ms += 1u;
        assert(now_ms < 100u);
        assert(fi_pmbr_poll(&runtime, now_ms) == FI_PMBR_RUNNING);
    }
    fixture.guard_ok = 0u;
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_FAILED);
    assert(runtime.guard_lost == 1u && runtime.actuator.touched == 0u &&
           runtime.actuator.restore_verified == 1u);
    assert(fixture.setpoint_mv == fixture.profile.codec.nominal_mv);
}

static void test_poll_gap_restores(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    uint32_t now_ms = 0u;

    fixture_init(&fixture);
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_RUNNING);
    while (runtime.actuator.touched == 0u)
    {
        now_ms += 1u;
        assert(now_ms < 100u);
        assert(fi_pmbr_poll(&runtime, now_ms) == FI_PMBR_RUNNING);
    }
    now_ms += 11u;
    assert(fi_pmbr_poll(&runtime, now_ms) == FI_PMBR_RUNNING);
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_FAILED);
    assert(runtime.poll_late == 1u && runtime.actuator.touched == 0u &&
           runtime.actuator.restore_verified == 1u);
    assert(fixture.setpoint_mv == fixture.profile.codec.nominal_mv);
}

static void test_log_failure_cancels_and_restores(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    uint32_t now_ms = 0u;

    fixture_init(&fixture);
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_RUNNING);
    while (runtime.actuator.phase != FI_PMBA_PHASE_VERIFY)
    {
        now_ms += 1u;
        assert(now_ms < 100u);
        assert(fi_pmbr_poll(&runtime, now_ms) == FI_PMBR_RUNNING);
    }
    fixture.fail_log_at = fixture.log_count + 1u;
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_FAILED);
    assert(runtime.log_failed == 1u && runtime.actuator.touched == 0u &&
           runtime.actuator.restore_verified == 1u);
    assert(fixture.setpoint_mv == fixture.profile.codec.nominal_mv);
    assert(begin(&runtime, &fixture, &plan, now_ms + 1u) == FI_PMBR_REFUSED);
}

static void test_begin_log_failure_has_no_bus_transaction(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();

    fixture_init(&fixture);
    fixture.fail_log_at = 1u;
    assert(begin(&runtime, &fixture, &plan, 0u) == FI_PMBR_REFUSED);
    assert(runtime.log_failed == 1u && runtime.active == 0u);
    assert(fixture.reads == 0u && fixture.writes == 0u);
    assert(fi_pmbr_poll(&runtime, 1u) == FI_PMBR_FAILED);
}

static void test_restore_nack_is_unverified(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    uint32_t now_ms = 0u;

    fixture_init(&fixture);
    fixture.fail_restore = 1u;
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_RUNNING);
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_RESTORE_UNVERIFIED);
    assert(runtime.actuator.result == FI_PMBA_RESTORE_FAILED);
    assert(runtime.actuator.touched == 1u);
    assert(fixture.setpoint_mv != fixture.profile.codec.nominal_mv);
    assert(begin(&runtime, &fixture, &plan, now_ms + 1u) == FI_PMBR_REFUSED);
}

static void test_log_sequence_exhaustion_cancels(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    uint32_t now_ms = 0u;

    fixture_init(&fixture);
    runtime.next_sequence = UINT32_MAX;
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_REFUSED);
    assert(runtime.log_failed == 1u && fixture.reads == 0u && fixture.writes == 0u);

    (void)memset(&runtime, 0, sizeof(runtime));
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_RUNNING);
    while (runtime.actuator.phase != FI_PMBA_PHASE_VERIFY)
    {
        now_ms += 1u;
        assert(now_ms < 100u);
        assert(fi_pmbr_poll(&runtime, now_ms) == FI_PMBR_RUNNING);
    }
    runtime.next_sequence = UINT32_MAX;
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_FAILED);
    assert(runtime.log_failed == 1u && runtime.actuator.touched == 0u &&
           runtime.actuator.restore_verified == 1u);
    assert(fixture.setpoint_mv == fixture.profile.codec.nominal_mv);
}

static void test_invalid_admission_never_touches_bus(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    struct fi_pmba_bus bus;
    struct fi_pmbr_guard guard;
    struct fi_pmbr_log log;
    struct fi_pmbr_timing timing;

    fixture_init(&fixture);
    fixture.guard_ok = 0u;
    assert(begin(&runtime, &fixture, &plan, 0u) == FI_PMBR_REFUSED);
    assert(fixture.reads == 0u && fixture.writes == 0u);
    fixture.guard_ok = 1u;
    plan.candidates[0].points[0].offset_mv = -400;
    assert(begin(&runtime, &fixture, &plan, 0u) == FI_PMBR_REFUSED);
    assert(fixture.reads == 0u && fixture.writes == 0u);
    bus.context = &fixture;
    bus.write = bus_write;
    bus.read_register = bus_read;
    guard.context = &fixture;
    guard.permitted = guard_check;
    log.context = &fixture;
    log.append = log_append;
    timing.maximum_poll_gap_ms = 10u;
    timing.now_ms = 0u;
    assert(fi_pmbr_begin(&runtime, &fixture.profile, &plan, &bus, NULL, &guard, &log, &timing) ==
           FI_PMBR_REFUSED);
    timing.maximum_poll_gap_ms = 51u;
    assert(fi_pmbr_begin(&runtime, &fixture.profile, &plan, &bus, NULL, &guard, &log, &timing) ==
           FI_PMBR_REFUSED);
    assert(fixture.reads == 0u && fixture.writes == 0u);
}

static void test_restore_deadline_must_cover_poll_contract(void)
{
    struct fixture fixture;
    struct fi_pmbr_runtime runtime = {0};
    struct fi_pmba_plan plan = plan_make();
    uint32_t now_ms = 0u;

    fixture_init(&fixture);
    fixture.profile.maximum_restore_ms = 63u;
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_REFUSED);
    assert(fixture.reads == 0u && fixture.writes == 0u && fixture.log_count == 0u);
    fixture.profile.maximum_restore_ms = 64u;
    assert(begin(&runtime, &fixture, &plan, now_ms) == FI_PMBR_RUNNING);
    assert(run_until_terminal(&runtime, &now_ms) == FI_PMBR_DONE);
    assert(runtime.actuator.touched == 0u && runtime.actuator.restore_verified == 1u);
}

int main(void)
{
    test_complete_and_rearm();
    test_match_after_verified_point();
    test_guard_loss_restores();
    test_poll_gap_restores();
    test_log_failure_cancels_and_restores();
    test_begin_log_failure_has_no_bus_transaction();
    test_restore_nack_is_unverified();
    test_log_sequence_exhaustion_cancels();
    test_invalid_admission_never_touches_bus();
    test_restore_deadline_must_cover_poll_contract();
    return 0;
}
