#include "fi_ram_record_store.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

struct guarded_records
{
    uint8_t before[FI_LOG_BYTES];
    uint8_t records[FI_RAM_RECORD_MAX_CAPACITY][FI_LOG_BYTES];
    uint8_t after[FI_LOG_BYTES];
};

static struct fi_log_record record(uint32_t event)
{
    struct fi_log_record value;

    (void)memset(&value, 0, sizeof value);
    value.event = event;
    value.flags = 7u;
    value.sequence = 998u;
    value.attempt = 3u;
    value.uptime_ms = 25u;
    value.data0 = 11u;
    value.data1 = 13u;
    return value;
}

static void test_admission_bound_and_sentinels(void)
{
    struct guarded_records block;
    struct fi_ram_record_store store;
    uint32_t index;

    (void)memset(&block, 0x5a, sizeof block);
    assert(fi_ram_record_store_init(&store, block.records, FI_RAM_RECORD_MAX_CAPACITY));
    assert(fi_ram_record_store_admit(&store, 20u, 53u));
    assert(!fi_ram_record_store_admit(&store, 20u, 54u));
    /* Minimal US campaign: 20 base + 7 RULE + 5 external SENSE response
       + 1 units record, followed by campaign/terminal and two per shot. */
    assert(fi_ram_record_store_admit(&store, 33u, 46u));
    assert(!fi_ram_record_store_admit(&store, 33u, 47u));
    assert(!fi_ram_record_store_admit(&store, 127u, 1u));
    assert(!fi_ram_record_store_admit(&store, 134u, 1u));
    assert(!fi_ram_record_store_admit(&store, 0u, 1u));
    assert(!fi_ram_record_store_admit(&store, 20u, 0u));
    for (index = 0u; index < FI_LOG_BYTES; ++index)
    {
        assert(block.before[index] == 0x5au);
        assert(block.after[index] == 0x5au);
    }
}

static void test_append_crc_sequence_and_rollback(void)
{
    uint8_t slots[5][FI_LOG_BYTES];
    struct fi_ram_record_store store;
    struct fi_log_record input = record(FI_LOG_CONFIG);
    struct fi_log_record decoded;
    uint32_t index;

    assert(fi_ram_record_store_init(&store, slots, 5u));
    assert(fi_ram_record_store_admit(&store, 1u, 1u));
    assert(fi_ram_record_store_append(&store, &input));
    assert(store.used == 1u && store.next_sequence == 1u);
    assert(fi_log_decode(slots[0], &decoded) == FI_LOG_OK);
    assert(decoded.sequence == 0u && decoded.event == FI_LOG_CONFIG && decoded.attempt == 3u);
    input.event = FI_LOG_CAMPAIGN;
    assert(fi_ram_record_store_append(&store, &input));
    assert(fi_log_decode(slots[1], &decoded) == FI_LOG_OK && decoded.sequence == 1u);
    assert(!fi_ram_record_store_admit(&store, 1u, 1u));
    assert(fi_ram_record_store_truncate(&store, 0u));
    assert(store.used == 0u && store.next_sequence == 0u);
    for (index = 0u; index < FI_LOG_BYTES; ++index)
        assert(slots[0][index] == 0xffu && slots[1][index] == 0xffu);
    assert(fi_ram_record_store_admit(&store, 1u, 1u));
    assert(fi_ram_record_store_append(&store, &input));
    assert(fi_log_decode(slots[0], &decoded) == FI_LOG_OK && decoded.sequence == 0u);
}

static void test_invalid_records_never_advance(void)
{
    uint8_t slots[1][FI_LOG_BYTES];
    struct fi_ram_record_store store;
    struct fi_log_record input = record(FI_LOG_CONFIG);
    struct fi_log_record decoded;

    assert(!fi_ram_record_store_init(NULL, slots, 1u));
    assert(!fi_ram_record_store_init(&store, NULL, 1u));
    assert(!fi_ram_record_store_init(&store, slots, 0u));
    assert(fi_ram_record_store_init(&store, slots, 1u));
    input.event = UINT32_MAX;
    assert(!fi_ram_record_store_append(&store, &input));
    assert(store.used == 0u && store.next_sequence == 0u);
    input.event = FI_LOG_CONFIG;
    assert(fi_ram_record_store_append(&store, &input));
    assert(!fi_ram_record_store_append(&store, &input));
    assert(!fi_ram_record_store_truncate(&store, 2u));
    assert(store.used == 1u);
    assert(fi_log_decode(slots[0], &decoded) == FI_LOG_OK);
    assert(decoded.sequence == 0u);
}

int main(void)
{
    test_admission_bound_and_sentinels();
    test_append_crc_sequence_and_rollback();
    test_invalid_records_never_advance();
    return 0;
}
