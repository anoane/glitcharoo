#ifndef BOARD_A_FAULT_FI_STORE_H
#define BOARD_A_FAULT_FI_STORE_H

#include "fi_journal.h"

#include <stdint.h>

#define FI_STORE_MAX_BYTES 65536u

enum fi_store_status
{
    FI_STORE_OK = 0,
    FI_STORE_NULL = 1,
    FI_STORE_INVALID = 2,
    FI_STORE_CORRUPT = 3,
    FI_STORE_FULL = 4,
    FI_STORE_UNSAFE = 5,
    FI_STORE_PROGRAM = 6
};

struct fi_store_io
{
    int (*safe_confirm)(void *context);
    int (*program64)(void *context, uint32_t address, const uint8_t bytes[8]);
};

struct fi_store
{
    const uint8_t *region;
    struct fi_store_io io;
    void *context;
    uint32_t address_base;
    uint32_t capacity;
    uint32_t next_slot;
    uint32_t next_sequence;
    uint32_t failed;
};

/* A store never erases live records. A corrupt or interrupted append prevents
   further shots until the operator archives and erases the region. */
enum fi_store_status fi_store_open(struct fi_store *store, const uint8_t *region,
                                   uint32_t address_base, uint32_t length,
                                   const struct fi_store_io *io, void *context);
enum fi_store_status fi_store_append(struct fi_store *store, const struct fi_log_record *record);
uint32_t fi_store_free_slots(const struct fi_store *store);

#endif
