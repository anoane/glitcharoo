#include "fi_journal.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static struct fi_log_record sample_record(void)
{
    struct fi_log_record record;

    (void)memset(&record, 0, sizeof(record));
    record.event = (uint32_t)FI_LOG_ATTEMPT_START;
    record.flags = 3u;
    record.sequence = 12u;
    record.attempt = 4u;
    record.uptime_ms = 876543u;
    record.data0 = 0x12345678u;
    record.data1 = 0xABCDEF01u;
    return record;
}

static void codec_and_damage(void)
{
    struct fi_log_record record;
    struct fi_log_record decoded;
    uint8_t bytes[FI_LOG_BYTES];

    record = sample_record();
    assert(fi_log_encode(&record, bytes) == FI_LOG_OK);
    assert(bytes[0] == 0x47u);
    assert(bytes[1] == 0x4Cu);
    assert(bytes[2] == 0x49u);
    assert(bytes[3] == 0x46u);
    assert(fi_log_decode(bytes, &decoded) == FI_LOG_OK);
    assert(decoded.event == record.event);
    assert(decoded.flags == record.flags);
    assert(decoded.sequence == record.sequence);
    assert(decoded.attempt == record.attempt);
    assert(decoded.uptime_ms == record.uptime_ms);
    assert(decoded.data0 == record.data0);
    assert(decoded.data1 == record.data1);
    bytes[20] ^= 0x01u;
    assert(fi_log_decode(bytes, &decoded) == FI_LOG_CRC);
    bytes[20] ^= 0x01u;
    bytes[0] ^= 0x01u;
    assert(fi_log_decode(bytes, &decoded) == FI_LOG_INVALID);
    record.flags = 0x10000u;
    assert(fi_log_encode(&record, bytes) == FI_LOG_INVALID);
    record = sample_record();
    record.event = 99u;
    assert(fi_log_encode(&record, bytes) == FI_LOG_INVALID);
    assert(fi_log_encode(NULL, bytes) == FI_LOG_NULL);
    assert(fi_log_decode(NULL, &decoded) == FI_LOG_NULL);
}

static void scan_torn_and_full(void)
{
    struct fi_log_record record;
    struct fi_log_scan_result result;
    uint8_t region[FI_LOG_BYTES * 4u];

    (void)memset(region, 0xFF, sizeof(region));
    assert(fi_log_erased(region) == 1);
    record = sample_record();
    assert(fi_log_encode(&record, &region[0]) == FI_LOG_OK);
    record.sequence = 13u;
    record.event = (uint32_t)FI_LOG_ATTEMPT_RESULT;
    assert(fi_log_encode(&record, &region[FI_LOG_BYTES]) == FI_LOG_OK);
    region[2u * FI_LOG_BYTES] = 0x47u;
    assert(fi_log_scan(region, sizeof(region), &result) == FI_LOG_OK);
    assert(result.capacity == 4u);
    assert(result.valid == 2u);
    assert(result.torn == 1u);
    assert(result.first_empty == 3u);
    assert(result.last_sequence == 13u);
    assert(result.full == 0u);
    record.sequence = 12u;
    assert(fi_log_encode(&record, &region[3u * FI_LOG_BYTES]) == FI_LOG_OK);
    assert(fi_log_scan(region, sizeof(region), &result) == FI_LOG_OK);
    assert(result.valid == 2u);
    assert(result.torn == 2u);
    assert(result.full == 1u);
    assert(result.first_empty == 4u);
    assert(fi_log_scan(region, sizeof(region) - 1u, &result) == FI_LOG_SIZE);
    assert(fi_log_scan(NULL, sizeof(region), &result) == FI_LOG_NULL);
}

static void sequence_gap_is_torn(void)
{
    struct fi_log_record record;
    struct fi_log_scan_result result;
    uint8_t region[FI_LOG_BYTES * 3u];

    (void)memset(region, 0xFF, sizeof(region));
    record = sample_record();
    assert(fi_log_encode(&record, &region[0]) == FI_LOG_OK);
    record.sequence = 14u;
    assert(fi_log_encode(&record, &region[FI_LOG_BYTES]) == FI_LOG_OK);
    assert(fi_log_scan(region, sizeof(region), &result) == FI_LOG_OK);
    assert(result.valid == 1u);
    assert(result.torn == 1u);
}

static void programmed_slot_after_erased_gap_is_torn(void)
{
    struct fi_log_record record;
    struct fi_log_scan_result result;
    uint8_t region[FI_LOG_BYTES * 4u];

    (void)memset(region, 0xFF, sizeof(region));
    record = sample_record();
    assert(fi_log_encode(&record, &region[0]) == FI_LOG_OK);
    record.sequence = 13u;
    assert(fi_log_encode(&record, &region[2u * FI_LOG_BYTES]) == FI_LOG_OK);
    assert(fi_log_scan(region, sizeof(region), &result) == FI_LOG_OK);
    assert(result.valid == 1u);
    assert(result.torn == 1u);
    assert(result.first_empty == 1u);
    assert(result.full == 0u);
}

int main(void)
{
    codec_and_damage();
    scan_torn_and_full();
    sequence_gap_is_torn();
    programmed_slot_after_erased_gap_is_torn();
    (void)puts("fi_journal C89 tests passed");
    return 0;
}
