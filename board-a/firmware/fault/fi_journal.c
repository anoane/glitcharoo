#include "fi_journal.h"

#include <stddef.h>
#include <stdint.h>

#ifndef FI_LOG_MAX_EVENT
#define FI_LOG_MAX_EVENT FI_LOG_CONFIG
#endif

static uint32_t fi_crc32(const uint8_t *bytes, uint32_t length)
{
    uint32_t crc;
    uint32_t index;
    uint32_t bit;

    crc = 0xFFFFFFFFu;
    for (index = 0u; index < length; ++index)
    {
        crc ^= bytes[index];
        for (bit = 0u; bit < 8u; ++bit)
        {
            if ((crc & 1u) != 0u)
            {
                crc = (crc >> 1u) ^ 0xEDB88320u;
            }
            else
            {
                crc >>= 1u;
            }
        }
    }
    return ~crc;
}

static void fi_put32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)(value & 0xFFu);
    bytes[1] = (uint8_t)((value >> 8u) & 0xFFu);
    bytes[2] = (uint8_t)((value >> 16u) & 0xFFu);
    bytes[3] = (uint8_t)((value >> 24u) & 0xFFu);
}

static uint32_t fi_get32(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0]) | (((uint32_t)bytes[1]) << 8u) | (((uint32_t)bytes[2]) << 16u) |
           (((uint32_t)bytes[3]) << 24u);
}

static int fi_valid_event(uint32_t event)
{
    return (event >= (uint32_t)FI_LOG_CAMPAIGN) && (event <= (uint32_t)FI_LOG_MAX_EVENT);
}

int fi_log_erased(const uint8_t bytes[FI_LOG_BYTES])
{
    uint32_t index;

    if (bytes == NULL)
    {
        return 0;
    }
    for (index = 0u; index < FI_LOG_BYTES; ++index)
    {
        if (bytes[index] != 0xFFu)
        {
            return 0;
        }
    }
    return 1;
}

enum fi_log_status fi_log_encode(const struct fi_log_record *record, uint8_t bytes[FI_LOG_BYTES])
{
    uint32_t tag;

    if ((record == NULL) || (bytes == NULL))
    {
        return FI_LOG_NULL;
    }
    if ((!fi_valid_event(record->event)) || (record->flags > 0xFFFFu))
    {
        return FI_LOG_INVALID;
    }
    tag = (FI_LOG_VERSION << 24u) | (record->event << 16u) | record->flags;
    fi_put32(&bytes[0], FI_LOG_MAGIC);
    fi_put32(&bytes[4], tag);
    fi_put32(&bytes[8], record->sequence);
    fi_put32(&bytes[12], record->attempt);
    fi_put32(&bytes[16], record->uptime_ms);
    fi_put32(&bytes[20], record->data0);
    fi_put32(&bytes[24], record->data1);
    fi_put32(&bytes[28], fi_crc32(bytes, 28u));
    return FI_LOG_OK;
}

enum fi_log_status fi_log_decode(const uint8_t bytes[FI_LOG_BYTES], struct fi_log_record *record)
{
    uint32_t tag;
    uint32_t event;

    if ((bytes == NULL) || (record == NULL))
    {
        return FI_LOG_NULL;
    }
    if (fi_get32(&bytes[0]) != FI_LOG_MAGIC)
    {
        return FI_LOG_INVALID;
    }
    if (fi_get32(&bytes[28]) != fi_crc32(bytes, 28u))
    {
        return FI_LOG_CRC;
    }
    tag = fi_get32(&bytes[4]);
    event = (tag >> 16u) & 0xFFu;
    if (((tag >> 24u) != FI_LOG_VERSION) || (!fi_valid_event(event)))
    {
        return FI_LOG_INVALID;
    }
    record->event = event;
    record->flags = tag & 0xFFFFu;
    record->sequence = fi_get32(&bytes[8]);
    record->attempt = fi_get32(&bytes[12]);
    record->uptime_ms = fi_get32(&bytes[16]);
    record->data0 = fi_get32(&bytes[20]);
    record->data1 = fi_get32(&bytes[24]);
    return FI_LOG_OK;
}

enum fi_log_status fi_log_scan(const uint8_t *bytes, size_t length,
                               struct fi_log_scan_result *result)
{
    size_t slots;
    size_t index;
    int empty_seen;
    struct fi_log_record record;
    enum fi_log_status status;

    if ((bytes == NULL) || (result == NULL))
    {
        return FI_LOG_NULL;
    }
    if ((length == 0u) || ((length % FI_LOG_BYTES) != 0u) || ((length / FI_LOG_BYTES) > UINT32_MAX))
    {
        return FI_LOG_SIZE;
    }
    slots = length / FI_LOG_BYTES;
    result->capacity = (uint32_t)slots;
    result->valid = 0u;
    result->torn = 0u;
    result->first_empty = (uint32_t)slots;
    result->last_sequence = 0u;
    result->full = 1u;
    empty_seen = 0;
    for (index = 0u; index < slots; ++index)
    {
        if (fi_log_erased(&bytes[index * FI_LOG_BYTES]) != 0)
        {
            if (empty_seen == 0)
            {
                result->first_empty = (uint32_t)index;
                result->full = 0u;
                empty_seen = 1;
            }
            continue;
        }
        if (empty_seen != 0)
        {
            result->torn += 1u;
            continue;
        }
        status = fi_log_decode(&bytes[index * FI_LOG_BYTES], &record);
        if (status == FI_LOG_OK)
        {
            if ((result->valid != 0u) && ((result->last_sequence == UINT32_MAX) ||
                                          (record.sequence != (result->last_sequence + 1u))))
            {
                result->torn += 1u;
            }
            else
            {
                result->last_sequence = record.sequence;
                result->valid += 1u;
            }
        }
        else
        {
            result->torn += 1u;
        }
    }
    return FI_LOG_OK;
}
