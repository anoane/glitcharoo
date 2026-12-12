#include "fi_ram_record_store.h"

#include <stddef.h>

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_LOG_BYTES == 32u, "RAM record size changed");
#endif

int fi_ram_record_store_init(struct fi_ram_record_store *store, uint8_t records[][FI_LOG_BYTES],
                             uint32_t capacity)
{
    uint32_t slot;
    uint32_t byte;

    if (store == NULL || records == NULL || capacity == 0u || capacity > FI_RAM_RECORD_MAX_CAPACITY)
        return 0;
    for (slot = 0u; slot < capacity; ++slot)
    {
        for (byte = 0u; byte < FI_LOG_BYTES; ++byte)
            records[slot][byte] = 0xffu;
    }
    store->records = records;
    store->capacity = capacity;
    store->used = 0u;
    store->next_sequence = 0u;
    return 1;
}

int fi_ram_record_store_admit(const struct fi_ram_record_store *store, uint32_t config_records,
                              uint32_t attempts)
{
    if (store == NULL || store->records == NULL || store->capacity < 5u ||
        store->capacity > FI_RAM_RECORD_MAX_CAPACITY || store->used != 0u ||
        store->next_sequence != 0u || config_records == 0u || attempts == 0u ||
        config_records > store->capacity - 2u)
        return 0;
    return attempts <= (store->capacity - config_records - 2u) / 2u;
}

int fi_ram_record_store_append(struct fi_ram_record_store *store,
                               const struct fi_log_record *record)
{
    struct fi_log_record actual;

    if (store == NULL || record == NULL || store->records == NULL || store->capacity == 0u ||
        store->capacity > FI_RAM_RECORD_MAX_CAPACITY || store->used >= store->capacity ||
        store->next_sequence != store->used || store->next_sequence == UINT32_MAX)
        return 0;
    actual = *record;
    actual.sequence = store->next_sequence;
    if (fi_log_encode(&actual, store->records[store->used]) != FI_LOG_OK)
        return 0;
    store->used++;
    store->next_sequence++;
    return 1;
}

int fi_ram_record_store_truncate(struct fi_ram_record_store *store, uint32_t keep)
{
    uint32_t slot;
    uint32_t byte;

    if (store == NULL || store->records == NULL || keep > store->used ||
        store->used > store->capacity || store->next_sequence != store->used)
        return 0;
    for (slot = keep; slot < store->used; ++slot)
    {
        for (byte = 0u; byte < FI_LOG_BYTES; ++byte)
            store->records[slot][byte] = 0xffu;
    }
    store->used = keep;
    store->next_sequence = keep;
    return 1;
}
