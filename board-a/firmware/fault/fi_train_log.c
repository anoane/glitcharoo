#include "fi_train_log.h"

#include <stddef.h>
#include <stdint.h>

#define FI_TRAIN_LOG_FLAG_CONFIG0 0x7700u
#define FI_TRAIN_LOG_FLAG_START 0x7703u
#define FI_TRAIN_LOG_FLAG_TERMINAL 0x7704u

int fi_train_log_start(const struct fi_clone_train *train,
                       const struct fi_train_log_context *context,
                       struct fi_log_record records[FI_TRAIN_LOG_START_RECORDS])
{
    const struct fi_clone_train_plan *plan;
    uint32_t index;

    if ((train == NULL) || (context == NULL) || (records == NULL) || !train->prepared ||
        train->active || (context->first_sequence > UINT32_MAX - FI_TRAIN_LOG_RESERVED_RECORDS) ||
        (context->source_period == 0u) || (context->source_period > UINT16_MAX) ||
        (context->source_compare == 0u) || (context->source_compare >= context->source_period) ||
        (context->source_samples == 0u) || (context->input_samples > UINT16_MAX) ||
        (context->line_samples > UINT16_MAX))
    {
        return 0;
    }
    plan = &train->plan;
    if ((plan->delay_ms > UINT16_MAX) || (plan->width_ms > UINT16_MAX) ||
        (plan->interval_ms > UINT16_MAX) || (plan->count > UINT16_MAX))
    {
        return 0;
    }
    for (index = 0u; index < FI_TRAIN_LOG_START_RECORDS; ++index)
    {
        records[index].event = (uint32_t)FI_LOG_CONFIG;
        records[index].flags = FI_TRAIN_LOG_FLAG_CONFIG0 + index;
        records[index].sequence = context->first_sequence + index;
        records[index].attempt = context->first_sequence;
        records[index].uptime_ms = context->uptime_ms;
    }
    records[0].data0 = (uint32_t)plan->delta_counts;
    records[0].data1 = plan->delay_ms | (plan->width_ms << 16u);
    records[1].data0 = plan->interval_ms | (plan->count << 16u);
    records[1].data1 = plan->lease_ms;
    records[2].data0 = context->source_period | (context->source_compare << 16u);
    records[2].data1 = context->source_samples;
    records[3].event = (uint32_t)FI_LOG_ATTEMPT_START;
    records[3].flags = FI_TRAIN_LOG_FLAG_START;
    records[3].data0 = train->total_ms;
    records[3].data1 = context->input_samples | (context->line_samples << 16u);
    return 1;
}

int fi_train_log_terminal(const struct fi_train_log_result *result, struct fi_log_record *record)
{
    int normal;

    if ((result == NULL) || (record == NULL) ||
        (result->first_sequence > UINT32_MAX - FI_TRAIN_LOG_RESERVED_RECORDS) ||
        (result->planned_count == 0u) || (result->completed > result->planned_count) ||
        (result->planned_count > FI_CLONE_TRAIN_MAX_COUNT) ||
        ((uint32_t)result->phase > (uint32_t)FI_CLONE_TRAIN_FAULT) || (result->cause > UINT8_MAX))
    {
        return 0;
    }
    /* Connected Board A uses cause 1 only for a normal command/completion
       disarm. A later fault must never turn a completed phase into success. */
    normal = (result->phase == FI_CLONE_TRAIN_COMPLETE) &&
             (result->completed == result->planned_count) && (result->cause == 1u);
    record->event = (uint32_t)(normal ? FI_LOG_ATTEMPT_RESULT : FI_LOG_ATTEMPT_ABORT);
    record->flags = FI_TRAIN_LOG_FLAG_TERMINAL;
    record->sequence = result->first_sequence + 4u;
    record->attempt = result->first_sequence;
    record->uptime_ms = result->uptime_ms;
    record->data0 = result->completed | ((uint32_t)result->phase << 16u) | (result->cause << 24u);
    record->data1 = result->elapsed_ms;
    return 1;
}
