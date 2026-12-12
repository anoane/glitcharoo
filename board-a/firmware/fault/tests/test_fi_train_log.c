#include "fi_train_log.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    struct fi_clone_train_plan plan;
    struct fi_clone_train train;
    struct fi_train_log_context context;
    struct fi_train_log_result result;
    struct fi_log_record start[FI_TRAIN_LOG_START_RECORDS];
    struct fi_log_record decoded;
    struct fi_log_record terminal;
    uint8_t bytes[FI_LOG_BYTES];
    uint32_t index;

    plan.delta_counts = -400;
    plan.delay_ms = 150u;
    plan.width_ms = 100u;
    plan.interval_ms = 100u;
    plan.count = 2u;
    plan.lease_ms = 700u;
    assert(fi_clone_train_prepare(&train, &plan));
    context.first_sequence = 773u;
    context.uptime_ms = 500u;
    context.source_period = 8059u;
    context.source_compare = 2418u;
    context.source_samples = 1337u;
    context.input_samples = 1350u;
    context.line_samples = 1349u;
    assert(fi_train_log_start(&train, &context, start));
    for (index = 0u; index < FI_TRAIN_LOG_START_RECORDS; ++index)
    {
        assert(start[index].sequence == 773u + index);
        assert(start[index].attempt == 773u);
        assert(fi_log_encode(&start[index], bytes) == FI_LOG_OK);
        assert(fi_log_decode(bytes, &decoded) == FI_LOG_OK);
        assert(decoded.data0 == start[index].data0);
        assert(decoded.data1 == start[index].data1);
    }
    assert(start[0].data0 == (uint32_t)-400);
    assert(start[0].data1 == (150u | (100u << 16u)));
    assert(start[1].data0 == (100u | (2u << 16u)));
    assert(start[2].data0 == (8059u | (2418u << 16u)));
    assert(start[3].data1 == (1350u | (1349u << 16u)));
    result.first_sequence = 773u;
    result.uptime_ms = 850u;
    result.elapsed_ms = 350u;
    result.completed = 2u;
    result.planned_count = 2u;
    result.phase = FI_CLONE_TRAIN_COMPLETE;
    result.cause = 1u;
    assert(fi_train_log_terminal(&result, &terminal));
    assert(terminal.event == (uint32_t)FI_LOG_ATTEMPT_RESULT);
    assert(terminal.sequence == 777u);
    assert(terminal.data1 == 350u);
    assert(fi_log_encode(&terminal, bytes) == FI_LOG_OK);
    result.cause = 8u;
    assert(fi_train_log_terminal(&result, &terminal));
    assert(terminal.event == (uint32_t)FI_LOG_ATTEMPT_ABORT);
    result.uptime_ms = 650u;
    result.elapsed_ms = 150u;
    result.completed = 1u;
    result.phase = FI_CLONE_TRAIN_SHIFT;
    result.cause = 8u;
    assert(fi_train_log_terminal(&result, &terminal));
    assert(terminal.event == (uint32_t)FI_LOG_ATTEMPT_ABORT);
    assert((terminal.data0 & 0xFFFFu) == 1u);
    result.completed = 3u;
    assert(!fi_train_log_terminal(&result, &terminal));
    context.first_sequence = UINT32_MAX;
    assert(!fi_train_log_start(&train, &context, start));
    (void)puts("fi_train_log C89 tests passed");
    return 0;
}
