#ifndef BOARD_A_FAULT_FI_RAM_RECORD_STORE_H
#define BOARD_A_FAULT_FI_RAM_RECORD_STORE_H

#include "fi_journal.h"

#include <stdint.h>

#define FI_RAM_RECORD_MAX_CAPACITY 128u

/* Volatile records are kept in caller-owned SRAM. This module has no flash
   pointer, flash callback, or persistent side effect. Sequence numbers start
   at zero and equal the physical slot index. */
struct fi_ram_record_store
{
    uint8_t (*records)[FI_LOG_BYTES];
    uint32_t capacity;
    uint32_t used;
    uint32_t next_sequence;
};

int fi_ram_record_store_init(struct fi_ram_record_store *store, uint8_t records[][FI_LOG_BYTES],
                             uint32_t capacity);
/* Exact campaign bound: configuration records, one campaign start, two
   records per possible attempt, and one terminal record. A trigger fault
   substitutes that terminal record. The store must be empty. */
int fi_ram_record_store_admit(const struct fi_ram_record_store *store, uint32_t config_records,
                              uint32_t attempts);
int fi_ram_record_store_append(struct fi_ram_record_store *store,
                               const struct fi_log_record *record);
int fi_ram_record_store_truncate(struct fi_ram_record_store *store, uint32_t keep);

#endif
