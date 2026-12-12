#include "fi_store.h"
#include "fi_config.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct fake_flash
{
    uint8_t region[FI_LOG_BYTES * 64u];
    uint32_t writes;
    uint32_t stop_after;
    uint32_t safe;
};

static int fake_safe(void *context)
{
    struct fake_flash *flash;

    flash = (struct fake_flash *)context;
    return flash->safe != 0u;
}

static int fake_program(void *context, uint32_t address, const uint8_t bytes[8])
{
    struct fake_flash *flash;
    uint32_t index;
    uint32_t offset;

    flash = (struct fake_flash *)context;
    if ((flash->stop_after != 0u) && (flash->writes >= flash->stop_after))
    {
        return 0;
    }
    if ((address < 0x08070000u) || (address - 0x08070000u > (uint32_t)sizeof(flash->region) - 8u))
    {
        return 0;
    }
    offset = address - 0x08070000u;
    for (index = 0u; index < 8u; ++index)
    {
        if (flash->region[offset + index] != 0xFFu)
        {
            return 0;
        }
        flash->region[offset + index] = bytes[index];
    }
    flash->writes += 1u;
    return 1;
}

static struct fi_log_record record(uint32_t sequence)
{
    struct fi_log_record result;

    (void)memset(&result, 0, sizeof(result));
    result.event = (uint32_t)FI_LOG_ATTEMPT_START;
    result.sequence = sequence;
    return result;
}

static void append_and_reopen(void)
{
    struct fake_flash flash;
    struct fi_store_io io;
    struct fi_store store;
    struct fi_log_record entry;

    (void)memset(&flash, 0, sizeof(flash));
    (void)memset(flash.region, 0xFF, sizeof(flash.region));
    flash.safe = 1u;
    io.safe_confirm = fake_safe;
    io.program64 = fake_program;
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_OK);
    assert(fi_store_free_slots(&store) == 64u);
    entry = record(0u);
    assert(fi_store_append(&store, &entry) == FI_STORE_OK);
    assert(fi_store_free_slots(&store) == 63u);
    assert(store.next_sequence == 1u);
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_OK);
    assert(store.next_sequence == 1u);
    entry = record(1u);
    flash.safe = 0u;
    assert(fi_store_append(&store, &entry) == FI_STORE_UNSAFE);
    flash.safe = 1u;
    assert(fi_store_append(&store, &entry) == FI_STORE_OK);
}

static void interrupted_program_is_corrupt(void)
{
    struct fake_flash flash;
    struct fi_store_io io;
    struct fi_store store;
    struct fi_log_record entry;

    (void)memset(&flash, 0, sizeof(flash));
    (void)memset(flash.region, 0xFF, sizeof(flash.region));
    flash.safe = 1u;
    flash.stop_after = 2u;
    io.safe_confirm = fake_safe;
    io.program64 = fake_program;
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_OK);
    entry = record(0u);
    assert(fi_store_append(&store, &entry) == FI_STORE_PROGRAM);
    assert(fi_store_free_slots(&store) == 0u);
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_CORRUPT);
}

static void programmed_slot_after_erased_gap_is_corrupt(void)
{
    struct fake_flash flash;
    struct fi_store_io io;
    struct fi_store store;
    struct fi_log_record entry;

    (void)memset(&flash, 0, sizeof(flash));
    (void)memset(flash.region, 0xFF, sizeof(flash.region));
    flash.safe = 1u;
    io.safe_confirm = fake_safe;
    io.program64 = fake_program;
    entry = record(0u);
    assert(fi_log_encode(&entry, &flash.region[0]) == FI_LOG_OK);
    entry = record(1u);
    assert(fi_log_encode(&entry, &flash.region[2u * FI_LOG_BYTES]) == FI_LOG_OK);
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_CORRUPT);
    assert(fi_store_free_slots(&store) == 0u);
}

static void first_sequence_must_be_zero(void)
{
    struct fake_flash flash;
    struct fi_store_io io;
    struct fi_store store;
    struct fi_log_record entry;

    (void)memset(&flash, 0, sizeof(flash));
    (void)memset(flash.region, 0xFF, sizeof(flash.region));
    flash.safe = 1u;
    io.safe_confirm = fake_safe;
    io.program64 = fake_program;
    entry = record(12u);
    assert(fi_log_encode(&entry, &flash.region[0]) == FI_LOG_OK);
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_CORRUPT);
    assert(fi_store_free_slots(&store) == 0u);
}

static void complete_config_and_campaign_survive_reopen(void)
{
    struct fake_flash flash;
    struct fi_store_io io;
    struct fi_store store;
    struct fi_sweep sweep;
    struct fi_predicate predicate;
    struct fi_campaign_options options;
    struct fi_config_meta meta;
    struct fi_log_record entry;
    uint32_t index;

    (void)memset(&flash, 0, sizeof(flash));
    (void)memset(flash.region, 0xFF, sizeof(flash.region));
    (void)memset(&sweep, 0, sizeof(sweep));
    (void)memset(&predicate, 0, sizeof(predicate));
    (void)memset(&options, 0, sizeof(options));
    flash.safe = 1u;
    io.safe_confirm = fake_safe;
    io.program64 = fake_program;
    sweep.total = 2u;
    sweep.base.version = FI_PLAN_VERSION;
    sweep.base.mode = FI_MODE_DAC_CONTROL;
    sweep.base.trigger = FI_TRIGGER_TIMER;
    sweep.base.baseline = 1500;
    sweep.base.point_count = 1u;
    sweep.base.points[0].delta = 100;
    predicate.kind = FI_OBS_ANALOG_RANGE;
    predicate.minimum = 1950;
    predicate.maximum = 2050;
    options.cooldown_ms = 25u;
    options.trigger_timeout_ms = 1000u;
    meta.vdda_mv = 3300u;
    meta.unwired = 1u;
    meta.firmware_id = 66u;
    meta.uptime_ms = 1234u;
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_OK);
    for (index = 0u; index < FI_CONFIG_RECORDS; ++index)
    {
        meta.index = index;
        meta.sequence = store.next_sequence;
        assert(fi_config_record(&sweep, &predicate, &options, &meta, &entry) == 1);
        assert(fi_store_append(&store, &entry) == FI_STORE_OK);
    }
    assert(store.next_sequence == FI_CONFIG_RECORDS);
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_OK);
    assert(store.next_sequence == FI_CONFIG_RECORDS);
    assert(fi_log_decode(&flash.region[0], &entry) == FI_LOG_OK);
    assert(entry.event == (uint32_t)FI_LOG_CONFIG && entry.flags == 0u);
    assert(fi_log_decode(&flash.region[(FI_CONFIG_RECORDS - 1u) * FI_LOG_BYTES], &entry) ==
           FI_LOG_OK);
    assert(entry.event == (uint32_t)FI_LOG_CONFIG && entry.flags == FI_CONFIG_RECORDS - 1u);
    (void)memset(&entry, 0, sizeof(entry));
    entry.event = (uint32_t)FI_LOG_CAMPAIGN;
    entry.sequence = store.next_sequence;
    entry.data0 = sweep.total;
    entry.data1 = sweep.base.mode;
    assert(fi_store_append(&store, &entry) == FI_STORE_OK);
    assert(fi_store_open(&store, flash.region, 0x08070000u, (uint32_t)sizeof(flash.region), &io,
                         &flash) == FI_STORE_OK);
    assert(store.next_sequence == FI_CONFIG_RECORDS + 1u);
    assert(fi_log_decode(&flash.region[FI_CONFIG_RECORDS * FI_LOG_BYTES], &entry) == FI_LOG_OK);
    assert(entry.event == (uint32_t)FI_LOG_CAMPAIGN);
}

int main(void)
{
    append_and_reopen();
    interrupted_program_is_corrupt();
    programmed_slot_after_erased_gap_is_corrupt();
    first_sequence_must_be_zero();
    complete_config_and_campaign_survive_reopen();
    (void)puts("fi_store C89 tests passed");
    return 0;
}
