#include "fi_store.h"

#include <stddef.h>
#include <stdint.h>

enum fi_store_status fi_store_open(struct fi_store *store, const uint8_t *region,
                                   uint32_t address_base, uint32_t length,
                                   const struct fi_store_io *io, void *context)
{
    struct fi_log_scan_result scan;

    if ((store == NULL) || (region == NULL) || (io == NULL) || (io->safe_confirm == NULL) ||
        (io->program64 == NULL))
    {
        return FI_STORE_NULL;
    }
    store->failed = 1u;
    if ((length == 0u) || (length > FI_STORE_MAX_BYTES) || ((length % FI_LOG_BYTES) != 0u) ||
        ((address_base % 8u) != 0u) || (address_base > UINT32_MAX - length))
    {
        return FI_STORE_INVALID;
    }
    if (fi_log_scan(region, length, &scan) != FI_LOG_OK)
    {
        return FI_STORE_INVALID;
    }
    if ((scan.torn != 0u) || (scan.valid != scan.first_empty) ||
        ((scan.valid != 0u) && (scan.last_sequence != scan.valid - 1u)) ||
        ((scan.valid != 0u) && (scan.last_sequence == UINT32_MAX)))
    {
        return FI_STORE_CORRUPT;
    }
    store->region = region;
    store->io = *io;
    store->context = context;
    store->address_base = address_base;
    store->capacity = scan.capacity;
    store->next_slot = scan.first_empty;
    store->next_sequence = (scan.valid == 0u) ? 0u : (scan.last_sequence + 1u);
    store->failed = 0u;
    return FI_STORE_OK;
}

uint32_t fi_store_free_slots(const struct fi_store *store)
{
    if ((store == NULL) || (store->failed != 0u) || (store->next_slot > store->capacity))
    {
        return 0u;
    }
    return store->capacity - store->next_slot;
}

enum fi_store_status fi_store_append(struct fi_store *store, const struct fi_log_record *record)
{
    uint8_t bytes[FI_LOG_BYTES];
    struct fi_log_record decoded;
    uint32_t part;
    uint32_t address;
    const uint8_t *slot;

    if ((store == NULL) || (record == NULL))
    {
        return FI_STORE_NULL;
    }
    if ((store->failed != 0u) || (record->sequence != store->next_sequence))
    {
        return FI_STORE_INVALID;
    }
    if (store->next_slot >= store->capacity)
    {
        return FI_STORE_FULL;
    }
    if (store->io.safe_confirm(store->context) == 0)
    {
        return FI_STORE_UNSAFE;
    }
    slot = &store->region[(size_t)store->next_slot * FI_LOG_BYTES];
    if (fi_log_erased(slot) == 0)
    {
        store->failed = 1u;
        return FI_STORE_CORRUPT;
    }
    if (fi_log_encode(record, bytes) != FI_LOG_OK)
    {
        return FI_STORE_INVALID;
    }
    address = store->address_base + (store->next_slot * FI_LOG_BYTES);
    for (part = 0u; part < (FI_LOG_BYTES / 8u); ++part)
    {
        if (store->io.program64(store->context, address + (part * 8u), &bytes[(size_t)part * 8u]) ==
            0)
        {
            store->failed = 1u;
            return FI_STORE_PROGRAM;
        }
    }
    if (fi_log_decode(slot, &decoded) != FI_LOG_OK)
    {
        store->failed = 1u;
        return FI_STORE_PROGRAM;
    }
    store->next_slot += 1u;
    store->next_sequence += 1u;
    return FI_STORE_OK;
}
