#include "observation.h"
#include <stddef.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(OBS_MAX_BYTES == 528U, "P1 size changed");
#endif

static void store16(obs_record *record, unsigned int pos, unsigned int value)
{
    record->bytes[pos] = (unsigned char)(value & 255U);
    record->bytes[pos + 1U] = (unsigned char)((value >> 8U) & 255U);
}

static void store32(obs_record *record, unsigned int pos, unsigned int value)
{
    store16(record, pos, value);
    store16(record, pos + 2U, value >> 16U);
}

static unsigned int checksum(const obs_record *record, unsigned int size)
{
    unsigned int i;
    unsigned int bit;
    unsigned int crc = 0xFFFFFFFFU;
    for (i = 0U; i < size; ++i)
    {
        crc ^= (unsigned int)record->bytes[i];
        for (bit = 0U; bit < 8U; ++bit)
        {
            if ((crc & 1U) != 0U)
            {
                crc = (crc >> 1U) ^ 0xEDB88320U;
            }
            else
            {
                crc >>= 1U;
            }
        }
    }
    return ~crc;
}

static void seal(obs_record *record, obs_state reason)
{
    const unsigned int pos = 12U + (8U * record->count);
    store16(record, 8U, record->count);
    store16(record, 10U, (unsigned int)reason);
    store32(record, pos, checksum(record, pos));
    record->state = reason;
    record->length = pos + 4U;
}

obs_state obs_begin(obs_record *record, unsigned int id)
{
    obs_state result = OBS_EMPTY;
    if (record != NULL)
    {
        unsigned int i;
        record->length = 0U;
        record->count = 0U;
        record->last_ms = 0U;
        for (i = 0U; i < OBS_MAX_BYTES; ++i)
        {
            record->bytes[i] = 0U;
        }
        if (id != 0U)
        {
            store32(record, 0U, 0x31444150U);
            store32(record, 4U, id);
            result = OBS_OPEN;
        }
        record->state = result;
    }
    return result;
}

obs_state obs_append(obs_record *record, obs_sample sample)
{
    obs_state result = OBS_EMPTY;
    if (record != NULL)
    {
        if (record->state == OBS_OPEN)
        {
            /* The unsigned difference intentionally spans a single tick wrap. */
            const unsigned int interval = sample.tick_ms - record->last_ms;
            if (record->count >= OBS_CAPACITY)
            {
                record->state = OBS_EMPTY;
                record->length = 0U;
            }
            else if (sample.code > 4095U)
            {
                seal(record, OBS_UNAVAILABLE);
            }
            else if ((record->count != 0U) && ((interval == 0U) || (interval > 1000U)))
            {
                seal(record, OBS_STALE);
            }
            else
            {
                const unsigned int pos = 12U + (8U * record->count);
                store16(record, pos, record->count);
                store16(record, pos + 2U, sample.code);
                store32(record, pos + 4U, sample.tick_ms);
                record->last_ms = sample.tick_ms;
                ++record->count;
                if (record->count == OBS_CAPACITY)
                {
                    seal(record, OBS_FULL);
                }
            }
        }
        result = record->state;
    }
    return result;
}

obs_state obs_end(obs_record *record, obs_state reason)
{
    obs_state result = OBS_EMPTY;
    if (record != NULL)
    {
        if (record->state == OBS_OPEN)
        {
            if (record->count >= OBS_CAPACITY)
            {
                record->length = 0U;
                record->state = OBS_EMPTY;
            }
            else if ((reason == OBS_DISCONNECTED) || (reason == OBS_UNAVAILABLE) ||
                     (reason == OBS_STALE) || ((reason == OBS_COMPLETE) && (record->count > 0U)))
            {
                seal(record, reason);
            }
            else
            {
                seal(record, OBS_UNAVAILABLE);
            }
        }
        result = record->state;
    }
    return result;
}
