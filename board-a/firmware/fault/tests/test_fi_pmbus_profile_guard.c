#include "fi_pmbus_profile_guard.h"

#include "fi_pmbus.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct fake_bus
{
    uint8_t address;
    uint8_t use_pec;
    uint8_t width[256];
    uint16_t value[256];
    uint32_t writes[256];
    uint8_t write_order[32];
    uint32_t write_order_len;
    uint32_t reads;
    uint32_t bad_frame;
    uint32_t corrupt_pec_once;
    uint32_t skip_write_once;
    uint32_t nack_after_write_once;
    uint32_t nack_before_restore;
    uint8_t restore_command;
    uint16_t restore_value;
};

static enum fi_pmbus_guard_bus_result fake_read(void *context, uint8_t address, uint8_t command,
                                                uint8_t *bytes, uint32_t length)
{
    struct fake_bus *fake;
    uint8_t pec_input[5];
    uint32_t width;

    fake = (struct fake_bus *)context;
    width = fake->width[command];
    assert(address == fake->address);
    if ((width == 0u) || (length != width + fake->use_pec))
    {
        return FI_PMBUS_GUARD_BUS_FAULT;
    }
    fake->reads++;
    bytes[0] = (uint8_t)(fake->value[command] & 0xFFu);
    pec_input[0] = (uint8_t)(address << 1u);
    pec_input[1] = command;
    pec_input[2] = (uint8_t)((((uint32_t)address) << 1u) | 1u);
    pec_input[3] = bytes[0];
    if (width == 2u)
    {
        bytes[1] = (uint8_t)(fake->value[command] >> 8u);
        pec_input[4] = bytes[1];
    }
    if (fake->use_pec != 0u)
    {
        bytes[width] = fi_pmbus_pec(pec_input, width + 3u);
        if (fake->corrupt_pec_once != 0u)
        {
            bytes[width] ^= 0x80u;
            fake->corrupt_pec_once = 0u;
        }
    }
    return FI_PMBUS_GUARD_BUS_OK;
}

static enum fi_pmbus_guard_bus_result fake_write(void *context, uint8_t address,
                                                 const uint8_t *frame, uint32_t length)
{
    struct fake_bus *fake;
    uint8_t command;
    uint32_t width;
    uint16_t value;

    fake = (struct fake_bus *)context;
    command = frame[0];
    width = fake->width[command];
    assert(address == fake->address);
    if ((width == 0u) || (length != width + 1u + fake->use_pec))
    {
        fake->bad_frame++;
        return FI_PMBUS_GUARD_BUS_FAULT;
    }
    if (fake->use_pec != 0u)
    {
        uint8_t pec_input[4];
        uint32_t index;

        pec_input[0] = (uint8_t)(address << 1u);
        for (index = 0u; index < width + 1u; ++index)
        {
            pec_input[index + 1u] = frame[index];
        }
        if (fi_pmbus_pec(pec_input, width + 2u) != frame[width + 1u])
        {
            fake->bad_frame++;
            return FI_PMBUS_GUARD_BUS_FAULT;
        }
    }
    value = (uint16_t)frame[1];
    if (width == 2u)
    {
        value = (uint16_t)(((uint32_t)value) | (((uint32_t)frame[2]) << 8u));
    }
    fake->writes[command]++;
    assert(fake->write_order_len < 32u);
    fake->write_order[fake->write_order_len] = command;
    fake->write_order_len++;
    if ((fake->nack_before_restore != 0u) && (command == fake->restore_command) &&
        (value == fake->restore_value))
    {
        fake->nack_before_restore--;
        return FI_PMBUS_GUARD_BUS_NACK;
    }
    if (fake->skip_write_once != 0u)
    {
        fake->skip_write_once = 0u;
        return FI_PMBUS_GUARD_BUS_OK;
    }
    fake->value[command] = value;
    if (fake->nack_after_write_once != 0u)
    {
        fake->nack_after_write_once = 0u;
        return FI_PMBUS_GUARD_BUS_NACK;
    }
    return FI_PMBUS_GUARD_BUS_OK;
}

static void fixture(struct fi_pmbus_profile_guard *guard, struct fi_pmbus_guard_config *config,
                    struct fi_pmbus_guard_bus *bus, struct fake_bus *fake)
{
    (void)memset(guard, 0, sizeof(*guard));
    (void)memset(config, 0, sizeof(*config));
    (void)memset(bus, 0, sizeof(*bus));
    (void)memset(fake, 0, sizeof(*fake));
    config->address_7bit = 0x25u;
    config->register_count = 3u;
    config->restore_attempts = 2u;
    config->restore_deadline_ms = 50u;
    config->maximum_active_ms = 100u;
    config->maximum_precheck_gap_ms = 5u;
    config->use_pec = 1u;
    config->restore_order[0] = 0u;
    config->restore_order[1] = 1u;
    config->restore_order[2] = 2u;
    config->registers[0].command = 0x60u;
    config->registers[0].width = 1u;
    config->registers[0].override_value = 0x34u;
    config->registers[1].command = 0x61u;
    config->registers[1].width = 2u;
    config->registers[1].override_value = 0xABCDu;
    config->registers[2].command = 0x62u;
    config->registers[2].width = 2u;
    config->registers[2].override_value = 0x1357u;
    fake->address = 0x25u;
    fake->use_pec = 1u;
    fake->width[0x60u] = 1u;
    fake->width[0x61u] = 2u;
    fake->width[0x62u] = 2u;
    fake->value[0x60u] = 0x12u;
    fake->value[0x61u] = 0x3456u;
    fake->value[0x62u] = 0x789Au;
    bus->context = fake;
    bus->write = fake_write;
    bus->read_register = fake_read;
}

static enum fi_pmbus_guard_result run_poll(struct fi_pmbus_profile_guard *guard, uint32_t first_ms)
{
    enum fi_pmbus_guard_result result;
    uint32_t count;

    result = FI_PMBUS_GUARD_RUNNING;
    for (count = 0u; count < 32u; ++count)
    {
        result = fi_pmbus_profile_guard_poll(guard, first_ms + count);
        if (result != FI_PMBUS_GUARD_RUNNING)
        {
            return result;
        }
    }
    assert(0);
    return result;
}

static void capture(struct fi_pmbus_profile_guard *guard,
                    const struct fi_pmbus_guard_config *config,
                    const struct fi_pmbus_guard_bus *bus)
{
    assert(fi_pmbus_profile_guard_begin(guard, config, bus) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(guard, 0u) == FI_PMBUS_GUARD_SNAPSHOT_READY);
    assert(guard->captured_mask == 7u);
}

static void test_selected_round_trip(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fake.reads == 3u);
    assert(fake.writes[0x60u] == 0u);
    assert(fi_pmbus_profile_guard_select(&guard, 0x5u) == FI_PMBUS_GUARD_RUNNING);
    config.registers[0].override_value = 0xFFu;
    assert(run_poll(&guard, 10u) == FI_PMBUS_GUARD_OVERRIDE_ACTIVE);
    assert(fake.value[0x60u] == 0x34u);
    assert(fake.value[0x61u] == 0x3456u);
    assert(fake.value[0x62u] == 0x1357u);
    assert(fake.writes[0x61u] == 0u);
    assert(guard.touched_mask == 0x5u);
    assert(guard.applied_mask == 0x5u);
    assert(fi_pmbus_profile_guard_finish(&guard, 20u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 20u) == FI_PMBUS_GUARD_RESTORE_VERIFIED);
    assert(guard.restore_verified_mask == 0x5u);
    assert(fake.value[0x60u] == 0x12u);
    assert(fake.value[0x61u] == 0x3456u);
    assert(fake.value[0x62u] == 0x789Au);
    assert(fake.bad_frame == 0u);
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
}

static void test_capture_pec_failure(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    fake.corrupt_pec_once = 1u;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 0u) == FI_PMBUS_GUARD_CAPTURE_FAILED);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_PEC);
    assert(guard.touched_mask == 0u);
    assert(fake.writes[0x60u] == 0u);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_REFUSED);
}

static void test_ambiguous_write_restored(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    fake.nack_after_write_once = 1u;
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_RUNNING);
    assert(guard.touched_mask == 0u);
    assert(fi_pmbus_profile_guard_poll(&guard, 11u) == FI_PMBUS_GUARD_RUNNING);
    assert(fake.value[0x60u] == 0x34u);
    assert(guard.touched_mask == 1u);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_BUS);
    assert(run_poll(&guard, 12u) == FI_PMBUS_GUARD_ABORT_RESTORED);
    assert(fake.value[0x60u] == 0x12u);
    assert(guard.restore_verified_mask == 1u);
}

static void test_apply_readback_mismatch(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    fake.skip_write_once = 1u;
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 11u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 12u) == FI_PMBUS_GUARD_RUNNING);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_READBACK);
    assert(run_poll(&guard, 13u) == FI_PMBUS_GUARD_ABORT_RESTORED);
    assert(fake.value[0x60u] == 0x12u);
}

static void test_restore_retry_and_pec(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 10u) == FI_PMBUS_GUARD_OVERRIDE_ACTIVE);
    fake.corrupt_pec_once = 1u;
    assert(fi_pmbus_profile_guard_finish(&guard, 20u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 20u) == FI_PMBUS_GUARD_RESTORE_VERIFIED);
    assert(guard.restore_tries[0] == 2u);
    assert(guard.restore_cause == FI_PMBUS_GUARD_CAUSE_PEC);
    assert(fake.value[0x60u] == 0x12u);
}

static void test_restore_failure_latched(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 10u) == FI_PMBUS_GUARD_OVERRIDE_ACTIVE);
    fake.nack_before_restore = 5u;
    fake.restore_command = 0x60u;
    fake.restore_value = 0x12u;
    assert(fi_pmbus_profile_guard_request_restore(&guard, 20u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 20u) == FI_PMBUS_GUARD_RESTORE_UNVERIFIED);
    assert(fake.value[0x60u] == 0x34u);
    assert(guard.restore_failed_mask == 1u);
    assert(guard.touched_mask == 1u);
    assert(fi_pmbus_profile_guard_request_restore(&guard, 25u) == FI_PMBUS_GUARD_REFUSED);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_REFUSED);
}

static void test_restore_deadline(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    config.restore_deadline_ms = 5u;
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 10u) == FI_PMBUS_GUARD_OVERRIDE_ACTIVE);
    assert(fi_pmbus_profile_guard_request_restore(&guard, 20u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 26u) == FI_PMBUS_GUARD_RESTORE_UNVERIFIED);
    assert(guard.restore_cause == FI_PMBUS_GUARD_CAUSE_DEADLINE);
    assert(guard.restore_failed_mask == 1u);
    assert(fake.value[0x60u] == 0x34u);
}

static void test_cancel_partial_apply(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 3u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 11u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 12u) == FI_PMBUS_GUARD_RUNNING);
    assert(guard.touched_mask == 1u);
    assert(fi_pmbus_profile_guard_request_restore(&guard, 13u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 13u) == FI_PMBUS_GUARD_ABORT_RESTORED);
    assert(fake.writes[0x61u] == 0u);
    assert(fake.value[0x60u] == 0x12u);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_CANCEL);
}

static void test_invalid_config_no_bus(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    config.registers[1].command = config.registers[0].command;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
    config.registers[1].command = 0x61u;
    config.registers[0].width = 3u;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
    config.registers[0].width = 1u;
    config.registers[0].override_value = 256u;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
    config.registers[0].override_value = 0x34u;
    config.restore_deadline_ms = 0u;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
    config.restore_deadline_ms = 50u;
    config.maximum_active_ms = 0u;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
    config.maximum_active_ms = 100u;
    config.maximum_precheck_gap_ms = 0u;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
    config.maximum_precheck_gap_ms = 5u;
    config.use_pec = 2u;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
    config.use_pec = 1u;
    config.restore_order[1] = 0u;
    assert(fi_pmbus_profile_guard_begin(&guard, &config, &bus) == FI_PMBUS_GUARD_REFUSED);
    assert(fake.reads == 0u);
    assert(fake.writes[0x60u] == 0u);
}

static void test_tainted_snapshot_refused(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    fake.value[0x60u] = 0x34u;
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_REFUSED);
    assert(fake.writes[0x60u] == 0u);
    assert(guard.touched_mask == 0u);
}

static void test_stale_snapshot_before_first_write(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    fake.value[0x60u] = 0x13u;
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_CAPTURE_FAILED);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_READBACK);
    assert(guard.touched_mask == 0u);
    assert(fake.writes[0x60u] == 0u);
}

static void test_stale_snapshot_after_first_write(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 3u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 11u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 12u) == FI_PMBUS_GUARD_RUNNING);
    fake.value[0x61u] = 0x3457u;
    assert(fi_pmbus_profile_guard_poll(&guard, 13u) == FI_PMBUS_GUARD_RUNNING);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_READBACK);
    assert(guard.touched_mask == 1u);
    assert(run_poll(&guard, 14u) == FI_PMBUS_GUARD_ABORT_RESTORED);
    assert(fake.value[0x60u] == 0x12u);
    assert(fake.value[0x61u] == 0x3457u);
    assert(fake.writes[0x61u] == 0u);
}

static void test_active_lease_restores(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    config.maximum_active_ms = 5u;
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 11u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 12u) == FI_PMBUS_GUARD_OVERRIDE_ACTIVE);
    assert(fi_pmbus_profile_guard_poll(&guard, 17u) == FI_PMBUS_GUARD_RUNNING);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_LEASE);
    assert(run_poll(&guard, 18u) == FI_PMBUS_GUARD_ABORT_RESTORED);
    assert(fake.value[0x60u] == 0x12u);
}

static void test_apply_lease_restores(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    config.maximum_active_ms = 5u;
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 3u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 11u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 17u) == FI_PMBUS_GUARD_RUNNING);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_LEASE);
    assert(run_poll(&guard, 18u) == FI_PMBUS_GUARD_ABORT_RESTORED);
    assert(fake.value[0x60u] == 0x12u);
    assert(fake.writes[0x61u] == 0u);
}

static void test_nonascending_restore_order(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    config.restore_order[0] = 2u;
    config.restore_order[1] = 0u;
    config.restore_order[2] = 1u;
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 7u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 10u) == FI_PMBUS_GUARD_OVERRIDE_ACTIVE);
    assert(fi_pmbus_profile_guard_finish(&guard, 30u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 30u) == FI_PMBUS_GUARD_RESTORE_VERIFIED);
    assert(fake.write_order_len == 6u);
    assert(fake.write_order[0] == 0x60u);
    assert(fake.write_order[1] == 0x61u);
    assert(fake.write_order[2] == 0x62u);
    assert(fake.write_order[3] == 0x62u);
    assert(fake.write_order[4] == 0x60u);
    assert(fake.write_order[5] == 0x61u);
}

static void test_no_pec_round_trip(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    config.use_pec = 0u;
    fake.use_pec = 0u;
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 3u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 10u) == FI_PMBUS_GUARD_OVERRIDE_ACTIVE);
    assert(fi_pmbus_profile_guard_finish(&guard, 25u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 25u) == FI_PMBUS_GUARD_RESTORE_VERIFIED);
    assert(fake.bad_frame == 0u);
    assert(fake.value[0x60u] == 0x12u);
    assert(fake.value[0x61u] == 0x3456u);
}

static void test_active_cancel_is_not_normal_finish(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 10u) == FI_PMBUS_GUARD_OVERRIDE_ACTIVE);
    assert(fi_pmbus_profile_guard_request_restore(&guard, 20u) == FI_PMBUS_GUARD_RUNNING);
    assert(run_poll(&guard, 20u) == FI_PMBUS_GUARD_ABORT_RESTORED);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_CANCEL);
}

static void test_stale_precheck_gap_refuses_write(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_RUNNING);
    fake.value[0x60u] = 0x55u;
    assert(fi_pmbus_profile_guard_poll(&guard, 20u) == FI_PMBUS_GUARD_CAPTURE_FAILED);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_STALE_PRECHECK);
    assert(fake.writes[0x60u] == 0u);
    assert(fake.value[0x60u] == 0x55u);
}

static void test_invalid_mutable_config_latches_without_bus_overflow(void)
{
    struct fi_pmbus_profile_guard guard;
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    struct fake_bus fake;

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    guard.config.registers[0].width = 4u;
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_CAPTURE_FAILED);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_INVALID_STATE);
    assert(fake.writes[0x60u] == 0u);

    fixture(&guard, &config, &bus, &fake);
    capture(&guard, &config, &bus);
    assert(fi_pmbus_profile_guard_select(&guard, 1u) == FI_PMBUS_GUARD_RUNNING);
    guard.config.registers[0].override_value = 0x35u;
    assert(fi_pmbus_profile_guard_poll(&guard, 10u) == FI_PMBUS_GUARD_CAPTURE_FAILED);
    assert(guard.cause == FI_PMBUS_GUARD_CAUSE_INVALID_STATE);
    assert(fake.writes[0x60u] == 0u);
}

int main(void)
{
    test_selected_round_trip();
    test_capture_pec_failure();
    test_ambiguous_write_restored();
    test_apply_readback_mismatch();
    test_restore_retry_and_pec();
    test_restore_failure_latched();
    test_restore_deadline();
    test_cancel_partial_apply();
    test_invalid_config_no_bus();
    test_tainted_snapshot_refused();
    test_stale_snapshot_before_first_write();
    test_stale_snapshot_after_first_write();
    test_active_lease_restores();
    test_apply_lease_restores();
    test_nonascending_restore_order();
    test_no_pec_round_trip();
    test_active_cancel_is_not_normal_finish();
    test_stale_precheck_gap_refuses_write();
    test_invalid_mutable_config_latches_without_bus_overflow();
    (void)puts("fi_pmbus_profile_guard C89 fake-bus tests passed");
    return 0;
}
