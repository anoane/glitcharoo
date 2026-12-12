#ifndef BOARD_A_FAULT_FI_JOURNAL_H
#define BOARD_A_FAULT_FI_JOURNAL_H

#include <stddef.h>
#include <stdint.h>

#define FI_LOG_BYTES 32u
#define FI_LOG_MAGIC 0x46494C47u
#define FI_LOG_VERSION 1u

enum fi_log_event
{
    FI_LOG_CAMPAIGN = 1,
    FI_LOG_ATTEMPT_START = 2,
    FI_LOG_ATTEMPT_RESULT = 3,
    FI_LOG_ATTEMPT_ABORT = 4,
    FI_LOG_TERMINAL = 5,
    FI_LOG_CONFIG = 6
};

enum fi_log_status
{
    FI_LOG_OK = 0,
    FI_LOG_NULL = 1,
    FI_LOG_INVALID = 2,
    FI_LOG_CRC = 3,
    FI_LOG_SIZE = 4
};

/* Fixed 32-byte append-only record. A flash driver must program each 64-bit
   double word once, and only while all outputs are in their safe state. */
struct fi_log_record
{
    uint32_t event;
    uint32_t flags;
    uint32_t sequence;
    uint32_t attempt;
    uint32_t uptime_ms;
    uint32_t data0;
    uint32_t data1;
};

struct fi_log_scan_result
{
    uint32_t capacity;
    uint32_t valid;
    uint32_t torn;
    uint32_t first_empty;
    uint32_t last_sequence;
    uint32_t full;
};

enum fi_log_status fi_log_encode(const struct fi_log_record *record, uint8_t bytes[FI_LOG_BYTES]);
enum fi_log_status fi_log_decode(const uint8_t bytes[FI_LOG_BYTES], struct fi_log_record *record);
enum fi_log_status fi_log_scan(const uint8_t *bytes, size_t length,
                               struct fi_log_scan_result *result);
int fi_log_erased(const uint8_t bytes[FI_LOG_BYTES]);

#endif
