#include "fi_pmbus_us.h"

#include "fi_pmbus.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct fake_bus
{
    uint32_t now_us;
    uint32_t write_duration_us;
    uint32_t read_duration_us;
    uint32_t write_count;
    uint32_t read_count;
    uint32_t clock_reads;
    uint32_t release_count;
    uint32_t nack_next_write;
    uint32_t fail_restore_writes;
    uint32_t bad_readback;
    uint32_t partial_read_ok;
    uint32_t fail_trigger_after_release;
    uint32_t use_pec;
    uint16_t code;
};

static uint32_t fake_now(void *context)
{
    struct fake_bus *fake;

    fake = (struct fake_bus *)context;
    fake->clock_reads++;
    return fake->now_us;
}

static enum fi_pmbus_us_bus_result fake_write(void *context, uint8_t address_7bit,
                                              const uint8_t *bytes, uint32_t length)
{
    struct fake_bus *fake;
    uint16_t code;

    fake = (struct fake_bus *)context;
    assert(address_7bit == 0x25u);
    assert(bytes != NULL);
    assert(length == 3u + fake->use_pec);
    assert(bytes[0] == FI_MP2888B_VOUT_COMMAND);
    code = (uint16_t)(((uint32_t)bytes[1]) | (((uint32_t)bytes[2]) << 8u));
    fake->write_count++;
    fake->now_us += fake->write_duration_us;
    if ((fake->fail_restore_writes != 0u) && (code == 96u))
    {
        fake->fail_restore_writes--;
        return FI_PMBUS_US_BUS_NACK;
    }
    fake->code = code;
    if (fake->nack_next_write != 0u)
    {
        fake->nack_next_write = 0u;
        return FI_PMBUS_US_BUS_NACK;
    }
    return FI_PMBUS_US_BUS_OK;
}

static enum fi_pmbus_us_bus_result fake_read(void *context, uint8_t address_7bit, uint8_t command,
                                             uint8_t *bytes, uint32_t length)
{
    struct fake_bus *fake;
    uint8_t pec_input[5];
    uint16_t code;

    fake = (struct fake_bus *)context;
    assert(address_7bit == 0x25u);
    assert(command == FI_MP2888B_VOUT_COMMAND);
    assert(bytes != NULL);
    assert(length == 2u + fake->use_pec);
    fake->read_count++;
    fake->now_us += fake->read_duration_us;
    if (fake->partial_read_ok != 0u)
    {
        bytes[1] = 0u;
        return FI_PMBUS_US_BUS_OK;
    }
    code = fake->bad_readback != 0u ? 80u : fake->code;
    bytes[0] = (uint8_t)(code & 0xFFu);
    bytes[1] = (uint8_t)(code >> 8u);
    if (fake->use_pec != 0u)
    {
        pec_input[0] = (uint8_t)(((uint32_t)address_7bit) << 1u);
        pec_input[1] = command;
        pec_input[2] = (uint8_t)((((uint32_t)address_7bit) << 1u) | 1u);
        pec_input[3] = bytes[0];
        pec_input[4] = bytes[1];
        bytes[2] = fi_pmbus_pec(pec_input, 5u);
    }
    return FI_PMBUS_US_BUS_OK;
}

static int fake_trigger(void *context)
{
    struct fake_bus *fake;

    fake = (struct fake_bus *)context;
    fake->release_count++;
    fake->now_us++;
    return fake->fail_trigger_after_release == 0u ? 1 : 0;
}

static void fixture(struct fi_pmbus_us_profile *profile, struct fi_pmbus_us_train *train,
                    struct fi_pmbus_us_io *io, struct fake_bus *fake)
{
    (void)memset(profile, 0, sizeof(*profile));
    (void)memset(train, 0, sizeof(*train));
    (void)memset(io, 0, sizeof(*io));
    (void)memset(fake, 0, sizeof(*fake));
    profile->vid.address_7bit = 0x25u;
    profile->vid.minimum_mv = 300u;
    profile->vid.nominal_mv = 600u;
    profile->vid.maximum_mv = 900u;
    profile->vid.maximum_step_mv = 100u;
    profile->vid.maximum_quantization_error_uv = 3125u;
    profile->vid.use_pec = 0u;
    profile->write_worst_us = 40u;
    profile->read_worst_us = 40u;
    profile->trigger_worst_us = 2u;
    profile->maximum_lateness_us = 5u;
    profile->maximum_preflight_age_us = 1000u;
    profile->rail_lag_min_us = 0u;
    profile->rail_lag_max_us = 30u;
    profile->trigger_guard_us = 5u;
    profile->maximum_window_us = 10000u;
    profile->active_lease_us = 10000u;
    profile->restore_deadline_us = 1000u;
    profile->restore_attempts = 2u;
    train->v_dip_mv = 500u;
    train->v_restore_mv = 600u;
    train->t_dip_us = 100;
    train->pulse_width_us = 100u;
    train->pulse_count = 1u;
    train->burst_count = 1u;
    train->final_nominal_gap_us = 50u;
    fake->code = 96u;
    fake->write_duration_us = 10u;
    fake->read_duration_us = 5u;
    io->context = fake;
    io->now_us = fake_now;
    io->write = fake_write;
    io->read_command = fake_read;
    io->release_trigger = fake_trigger;
}

static void test_plan_math_and_admission(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_plan plan;

    fixture(&profile, &train, &io, &fake);
    assert(fi_pmbus_us_compile(&plan, &profile, &train) == FI_PMBUS_US_PLAN_OK);
    assert(plan.count == 3u);
    assert(plan.events[0].relative_us == 100);
    assert(plan.events[1].relative_us == 200);
    assert(plan.events[2].relative_us == 250);
    assert(plan.events[0].code == 80u);
    assert(plan.events[1].code == 96u);
    assert(plan.command_window_us == 190u);
    train.pulse_width_us = 39u;
    assert(fi_pmbus_us_compile(&plan, &profile, &train) == FI_PMBUS_US_PLAN_RANGE);
    train.pulse_width_us = 100u;
    train.t_dip_us = -100;
    assert(fi_pmbus_us_compile(&plan, &profile, &train) == FI_PMBUS_US_PLAN_TRIGGER);
    train.owns_trigger = 1u;
    assert(fi_pmbus_us_compile(&plan, &profile, &train) == FI_PMBUS_US_PLAN_TRIGGER);
    train.t_dip_us = -200;
    assert(fi_pmbus_us_compile(&plan, &profile, &train) == FI_PMBUS_US_PLAN_OK);
    assert(plan.trigger_due_us == 200u);
    assert(plan.events[0].due_us == 0u);
    train.v_dip_mv = 400u;
    assert(fi_pmbus_us_compile(&plan, &profile, &train) == FI_PMBUS_US_PLAN_STEP);
    train.v_dip_mv = 500u;
    train.t_dip_us = 6;
    assert(fi_pmbus_us_compile(&plan, &profile, &train) == FI_PMBUS_US_PLAN_TRIGGER);
    train.t_dip_us = 7;
    assert(fi_pmbus_us_compile(&plan, &profile, &train) == FI_PMBUS_US_PLAN_OK);
}

static void test_successful_observed_timeline(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    fake.now_us = origin + 100u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    assert(fake.code == 80u);
    assert(executor.last_measurement.callback_enter_us == 100u);
    assert(executor.last_measurement.callback_return_us == 110u);
    assert(fake.now_us == origin + 110u);
    fake.now_us = origin + 200u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    assert(fake.now_us == origin + 210u);
    fake.now_us = origin + 250u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_COMMAND_VERIFIED);
    assert(executor.phase == FI_PMBUS_US_COMPLETE);
    assert(fake.code == 96u);
    assert(fake.write_count == 3u);
    assert(fake.read_count == 2u);
    assert(fake.release_count == 0u);
}

static void test_controlled_trigger_after_negative_commands(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    train.owns_trigger = 1u;
    train.t_dip_us = -200;
    train.pulse_width_us = 50u;
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    fake.now_us = origin + 50u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    assert(fake.now_us == origin + 60u);
    fake.now_us = origin + 100u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    assert(fake.now_us == origin + 110u);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    fake.now_us = origin + 200u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_TRIGGER_RELEASED);
    assert(fake.release_count == 1u);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_COMMAND_VERIFIED);
}

static void test_pending_pretrigger_write_blocks_release(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    train.owns_trigger = 1u;
    train.t_dip_us = -200;
    train.pulse_width_us = 50u;
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    fake.now_us = origin + 200u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_ABORT_UNTOUCHED);
    assert(fake.release_count == 0u);
    assert(fake.write_count == 0u);
    assert(executor.cause == FI_PMBUS_US_CAUSE_TIMING);
}

static void test_failed_trigger_callback_is_uncertain(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    train.owns_trigger = 1u;
    fake.fail_trigger_after_release = 1u;
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_ABORT_TRIGGER_UNCERTAIN);
    assert(executor.trigger_attempted == 1u);
    assert(executor.trigger_released == 0u);
    assert(executor.cause == FI_PMBUS_US_CAUSE_TRIGGER_UNCERTAIN);
    assert(fake.release_count == 1u);
    assert(fake.write_count == 0u);

    fixture(&profile, &train, &io, &fake);
    train.owns_trigger = 1u;
    train.t_dip_us = -200;
    train.pulse_width_us = 50u;
    fake.fail_trigger_after_release = 1u;
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    fake.now_us = origin + 50u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    fake.now_us = origin + 100u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    fake.now_us = origin + 200u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(executor.touched == 1u);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_ABORT_TRIGGER_UNCERTAIN);
    assert(fake.code == 96u);
    assert(executor.trigger_attempted == 1u);
    assert(executor.trigger_released == 0u);
}

static void test_ambiguous_nack_restores_exact_baseline(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    fake.now_us = origin + 100u;
    fake.nack_next_write = 1u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(executor.touched == 1u);
    assert(fake.code == 80u);
    assert(executor.phase == FI_PMBUS_US_RESTORE_WRITE);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_ABORT_REGISTER_RESTORED);
    assert(fake.code == 96u);
    assert(executor.cause == FI_PMBUS_US_CAUSE_BUS);
}

static void test_restore_failure_stays_unverified(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    fake.now_us = origin + 100u;
    fake.nack_next_write = 1u;
    fake.fail_restore_writes = 2u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_RESTORE_UNVERIFIED);
    assert(fake.code == 80u);
    assert(executor.phase == FI_PMBUS_US_RESTORE_FAULT);
}

static void test_write_callback_overrun_restores(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    fake.now_us = origin + 100u;
    fake.write_duration_us = profile.write_worst_us + 1u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(executor.cause == FI_PMBUS_US_CAUSE_TIMING);
    assert(executor.touched == 1u);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_ABORT_REGISTER_RESTORED);
    assert(fake.code == 96u);
    assert(executor.restore_cause == FI_PMBUS_US_CAUSE_TIMING);
}

static void test_lateness_and_cancel(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_cancel(&executor) == FI_PMBUS_US_REFUSED);
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_cancel(&executor) == FI_PMBUS_US_ABORT_UNTOUCHED);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    fake.now_us = origin + 106u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_ABORT_UNTOUCHED);
    assert(fake.write_count == 0u);
    assert(executor.cause == FI_PMBUS_US_CAUSE_TIMING);
}

static void test_changed_address_or_callback_latches_without_wrong_write(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    executor.plan.profile.vid.address_7bit = 0x26u;
    fake.now_us = origin + 100u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_ABORT_UNTOUCHED);
    assert(executor.cause == FI_PMBUS_US_CAUSE_INVALID_STATE);
    assert(fake.write_count == 0u);

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    fake.now_us = origin + 100u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_EVENT_WRITTEN);
    executor.io.write = NULL;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_RESTORE_UNVERIFIED);
    assert(executor.restore_cause == FI_PMBUS_US_CAUSE_INVALID_STATE);
}

static void test_corrupt_count_aborts_before_event_access(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    executor.plan.count = 0u;
    fake.now_us = origin + 100u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_ABORT_UNTOUCHED);
    assert(fake.write_count == 0u);
    assert(executor.cause == FI_PMBUS_US_CAUSE_READBACK);
}

static void test_partial_ok_read_cannot_capture(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    fake.partial_read_ok = 1u;
    assert(fi_pmbus_us_capture(&executor) == 0);
    assert(executor.phase == FI_PMBUS_US_READY);
    assert(fake.write_count == 0u);
}

static void test_stale_preflight_is_refused(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    fake.now_us += profile.maximum_preflight_age_us + 1u;
    assert(fi_pmbus_us_start(&executor, fake.now_us) == 0);
    assert(executor.phase == FI_PMBUS_US_CAPTURED);
    assert(fake.write_count == 0u);

    fixture(&profile, &train, &io, &fake);
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    assert(fi_pmbus_us_start(&executor, fake.now_us - 1u) == 0);
    assert(executor.phase == FI_PMBUS_US_CAPTURED);
}

static void test_pec_and_restore_deadline(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fake_bus fake;
    struct fi_pmbus_us_executor executor;
    uint32_t origin;

    fixture(&profile, &train, &io, &fake);
    profile.vid.use_pec = 1u;
    fake.use_pec = 1u;
    profile.restore_deadline_us = 80u;
    (void)memset(&executor, 0, sizeof(executor));
    assert(fi_pmbus_us_prepare(&executor, &profile, &train, &io) == FI_PMBUS_US_PLAN_OK);
    assert(fi_pmbus_us_capture(&executor) == 1);
    origin = fake.now_us;
    assert(fi_pmbus_us_start(&executor, origin) == 1);
    fake.now_us = origin + 100u;
    fake.nack_next_write = 1u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_WAIT);
    fake.now_us += 81u;
    assert(fi_pmbus_us_poll(&executor) == FI_PMBUS_US_RESTORE_UNVERIFIED);
    assert(executor.cause == FI_PMBUS_US_CAUSE_BUS);
    assert(executor.restore_cause == FI_PMBUS_US_CAUSE_RESTORE_DEADLINE);
    profile.restore_deadline_us = 79u;
    assert(fi_pmbus_us_compile(&executor.plan, &profile, &train) == FI_PMBUS_US_PLAN_PROFILE);
}

int main(void)
{
    test_plan_math_and_admission();
    test_successful_observed_timeline();
    test_controlled_trigger_after_negative_commands();
    test_pending_pretrigger_write_blocks_release();
    test_failed_trigger_callback_is_uncertain();
    test_ambiguous_nack_restores_exact_baseline();
    test_restore_failure_stays_unverified();
    test_write_callback_overrun_restores();
    test_lateness_and_cancel();
    test_changed_address_or_callback_latches_without_wrong_write();
    test_corrupt_count_aborts_before_event_access();
    test_partial_ok_read_cannot_capture();
    test_stale_preflight_is_refused();
    test_pec_and_restore_deadline();
    (void)puts("fi_pmbus_us C89 fake-bus tests passed");
    return 0;
}
