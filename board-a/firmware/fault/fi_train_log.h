#ifndef BOARD_A_FAULT_FI_TRAIN_LOG_H
#define BOARD_A_FAULT_FI_TRAIN_LOG_H

#include "fi_clone_train.h"
#include "fi_journal.h"

#include <stdint.h>

#define FI_TRAIN_LOG_START_RECORDS 4u
#define FI_TRAIN_LOG_RESERVED_RECORDS 5u

struct fi_train_log_context
{
    uint32_t first_sequence;
    uint32_t uptime_ms;
    uint32_t source_period;
    uint32_t source_compare;
    uint32_t source_samples;
    uint32_t input_samples;
    uint32_t line_samples;
};

struct fi_train_log_result
{
    uint32_t first_sequence;
    uint32_t uptime_ms;
    uint32_t elapsed_ms;
    uint32_t completed;
    uint32_t planned_count;
    enum fi_clone_train_phase phase;
    uint32_t cause;
};

/* These records use the existing journal event IDs, so older firmware can
   still scan the append-only flash region. A start without a terminal record
   means reset or power loss interrupted the train; it never auto-resumes. */
int fi_train_log_start(const struct fi_clone_train *train,
                       const struct fi_train_log_context *context,
                       struct fi_log_record records[FI_TRAIN_LOG_START_RECORDS]);

int fi_train_log_terminal(const struct fi_train_log_result *result, struct fi_log_record *record);

#endif
