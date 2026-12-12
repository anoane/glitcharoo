#include "observation.h"
#include <stddef.h>
#if !defined(P1_SIMULATION)
#include <stdlib.h>
#include <stdio.h>
#else
/* Only the test translation unit uses these variables. No peripheral I/O. */
static volatile unsigned char simulation_results[664];
static unsigned int produced;
static int failed_line;
#endif

static void check(int success, int line)
{
    if (success == 0)
    {
#if defined(P1_SIMULATION)
        failed_line = line;
#else
        (void)fprintf(stderr, "Collector check failed at line %d\n", line);
        exit(EXIT_FAILURE);
#endif
    }
}

#define CHECK(expression) check((expression), __LINE__)

static obs_state sample_at(obs_record *record, unsigned int tick_ms, unsigned int code)
{
    obs_sample sample;
    sample.tick_ms = tick_ms;
    sample.code = code;
    return obs_append(record, sample);
}

static void check_restart(void)
{
    obs_record record;
    unsigned int pos;
    CHECK(obs_begin(NULL, 1U) == OBS_EMPTY);
    CHECK(obs_end(NULL, OBS_COMPLETE) == OBS_EMPTY);
    CHECK(sample_at(NULL, 1U, 0U) == OBS_EMPTY);
    CHECK(obs_begin(&record, 1U) == OBS_OPEN);
    CHECK(sample_at(&record, 1U, 42U) == OBS_OPEN);
    CHECK(record.length == 0U);
    CHECK(obs_end(&record, OBS_DISCONNECTED) == OBS_DISCONNECTED);
    CHECK(record.length == 24U);
    CHECK(obs_begin(&record, 0U) == OBS_EMPTY);
    CHECK(record.length == 0U);
    CHECK(sample_at(&record, 1U, 1U) == OBS_EMPTY);
    for (pos = 0U; pos < OBS_MAX_BYTES; ++pos)
    {
        CHECK(record.bytes[pos] == 0U);
    }
    CHECK(obs_begin(&record, 2U) == OBS_OPEN);
    CHECK(obs_end(&record, OBS_COMPLETE) == OBS_UNAVAILABLE);
    CHECK(record.length == 16U);
    CHECK(obs_begin(&record, 3U) == OBS_OPEN);
    CHECK(sample_at(&record, 80U, 4096U) == OBS_UNAVAILABLE);
    CHECK(record.count == 0U);
    CHECK(obs_begin(&record, 4U) == OBS_OPEN);
    CHECK(obs_end(&record, OBS_UNAVAILABLE) == OBS_UNAVAILABLE);
    CHECK(obs_begin(&record, 5U) == OBS_OPEN);
    CHECK(obs_end(&record, OBS_FULL) == OBS_UNAVAILABLE);
    CHECK(obs_begin(&record, 6U) == OBS_OPEN);
    CHECK(obs_end(&record, OBS_STALE) == OBS_STALE);
}

static void check_ticks(void)
{
    obs_record record;
    CHECK(obs_begin(&record, UINT_MAX) == OBS_OPEN);
    CHECK(sample_at(&record, UINT_MAX, 0U) == OBS_OPEN);
    CHECK(sample_at(&record, 0U, 4095U) == OBS_OPEN);
    CHECK(sample_at(&record, 1000U, 1U) == OBS_OPEN);
    CHECK(sample_at(&record, 2001U, 1U) == OBS_STALE);
    CHECK(record.count == 3U);
    CHECK(obs_end(&record, OBS_COMPLETE) == OBS_STALE);
    CHECK(obs_begin(&record, 8U) == OBS_OPEN);
    CHECK(sample_at(&record, 10U, 1U) == OBS_OPEN);
    CHECK(sample_at(&record, 10U, 1U) == OBS_STALE);
    CHECK(obs_begin(&record, 9U) == OBS_OPEN);
    CHECK(sample_at(&record, 10U, 1U) == OBS_OPEN);
    CHECK(sample_at(&record, 9U, 1U) == OBS_STALE);
}

static void check_storage(void)
{
    obs_record record;
    unsigned int pos;
    unsigned char saved[OBS_MAX_BYTES];
    CHECK(obs_begin(&record, 10U) == OBS_OPEN);
    for (pos = 0U; pos < (OBS_CAPACITY - 1U); ++pos)
    {
        CHECK(sample_at(&record, pos, pos) == OBS_OPEN);
    }
    CHECK(sample_at(&record, pos, pos) == OBS_FULL);
    CHECK(record.length == OBS_MAX_BYTES);
    for (pos = 0U; pos < OBS_MAX_BYTES; ++pos)
    {
        saved[pos] = record.bytes[pos];
    }
    CHECK(sample_at(&record, 999U, 42U) == OBS_FULL);
    CHECK(obs_end(&record, OBS_COMPLETE) == OBS_FULL);
    for (pos = 0U; pos < OBS_MAX_BYTES; ++pos)
    {
        CHECK(saved[pos] == record.bytes[pos]);
    }
    CHECK(obs_begin(&record, 11U) == OBS_OPEN);
    record.count = UINT_MAX;
    CHECK(sample_at(&record, 0U, 1U) == OBS_EMPTY);
    CHECK(record.length == 0U);
    CHECK(obs_begin(&record, 12U) == OBS_OPEN);
    record.count = OBS_CAPACITY;
    CHECK(obs_end(&record, OBS_COMPLETE) == OBS_EMPTY);
    CHECK(record.length == 0U);
}

static void emit(const obs_record *record)
{
    CHECK(record->length > 0U);
#if defined(P1_SIMULATION)
    if ((record->length <= OBS_MAX_BYTES) &&
        (record->length <= (sizeof(simulation_results) - produced)))
    {
        unsigned int i;
        for (i = 0U; i < record->length; ++i)
        {
            simulation_results[produced] = record->bytes[i];
            ++produced;
        }
    }
    else
    {
        failed_line = __LINE__;
    }
#else
    CHECK(fwrite(record->bytes, 1U, record->length, stdout) == record->length);
#endif
}

int main(void)
{
    obs_record record;
    unsigned int i;
    const unsigned int samples[4] = {0U, 1365U, 2730U, 4095U};
    check_restart();
    check_ticks();
    check_storage();
    CHECK(obs_begin(&record, 1U) == OBS_OPEN);
    for (i = 0U; i < 4U; ++i)
    {
        CHECK(sample_at(&record, 100U + i, samples[i]) == OBS_OPEN);
    }
    CHECK(obs_end(&record, OBS_COMPLETE) == OBS_COMPLETE);
    CHECK(record.length == 48U);
    emit(&record);
    CHECK(obs_begin(&record, 2U) == OBS_OPEN);
    CHECK(obs_end(&record, OBS_DISCONNECTED) == OBS_DISCONNECTED);
    emit(&record);
    CHECK(obs_begin(&record, 3U) == OBS_OPEN);
    CHECK(sample_at(&record, 10U, 4096U) == OBS_UNAVAILABLE);
    emit(&record);
    CHECK(obs_begin(&record, 4U) == OBS_OPEN);
    CHECK(sample_at(&record, 1U, 0U) == OBS_OPEN);
    CHECK(sample_at(&record, 1002U, 2U) == OBS_STALE);
    emit(&record);
    CHECK(obs_begin(&record, 5U) == OBS_OPEN);
    for (i = 0U; i < OBS_CAPACITY; ++i)
    {
        (void)sample_at(&record, i, i);
    }
    CHECK(record.state == OBS_FULL);
    emit(&record);
    CHECK(obs_begin(&record, 6U) == OBS_OPEN);
    CHECK(sample_at(&record, UINT_MAX, 4095U) == OBS_OPEN);
    CHECK(sample_at(&record, 0U, 0U) == OBS_OPEN);
    CHECK(obs_end(&record, OBS_COMPLETE) == OBS_COMPLETE);
    emit(&record);
#if defined(P1_SIMULATION)
    CHECK(produced == sizeof(simulation_results));
    return failed_line;
#else
    return 0;
#endif
}
