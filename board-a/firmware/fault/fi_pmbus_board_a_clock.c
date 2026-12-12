#include "fi_pmbus_board_a_clock.h"

#include <stddef.h>
#include <stdint.h>

#define FI_PMBUS_BOARD_A_CLOCK_READ_TRIES 3u
#define FI_PMBUS_BOARD_A_CLOCK_FAST_MS 24000u
#define FI_PMBUS_BOARD_A_CLOCK_WRAP ((uint64_t)1u << 32u)
#define FI_PMBUS_BOARD_A_CLOCK_INVALID_TICKS (~(uint64_t)0u)

struct fi_pmbus_board_a_raw_sample
{
    uint32_t ms;
    uint32_t cycles;
};

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(FI_PMBUS_BOARD_A_CLOCK_HZ == 170u * 1000000u,
               "The PMBus fine clock must match the Board A HCLK");
_Static_assert(FI_PMBUS_BOARD_A_CLOCK_FAST_MS <= (UINT32_MAX / FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS),
               "The short-attempt cycle count must fit in 32 bits");
#endif

static int fi_pmbus_board_a_clock_read(const struct fi_pmbus_board_a_clock_source *source,
                                       struct fi_pmbus_board_a_raw_sample *sample)
{
    uint32_t first_ms;
    uint32_t last_ms;
    uint32_t attempt;

    for (attempt = 0u; attempt < FI_PMBUS_BOARD_A_CLOCK_READ_TRIES; ++attempt)
    {
        first_ms = source->millis(source->context);
        sample->cycles = source->cycles(source->context);
        last_ms = source->millis(source->context);
        if (first_ms == last_ms)
        {
            sample->ms = first_ms;
            return 1;
        }
    }
    return 0;
}

static uint64_t fi_pmbus_board_a_clock_error(uint64_t a, uint64_t b)
{
    return a >= b ? a - b : b - a;
}

enum fi_pmbus_board_a_clock_result
fi_pmbus_board_a_clock_init(struct fi_pmbus_board_a_clock *clock,
                            const struct fi_pmbus_board_a_clock_source *source)
{
    struct fi_pmbus_board_a_raw_sample sample;

    if ((clock == NULL) || (source == NULL) || (source->millis == NULL) ||
        (source->cycles == NULL) || (source->cycles_enabled == NULL))
    {
        return FI_PMBUS_BOARD_A_CLOCK_NULL;
    }
    if ((clock->active != 0u) || (clock->fault != 0u))
    {
        return FI_PMBUS_BOARD_A_CLOCK_SOURCE;
    }
    if ((source->cycles_enabled(source->context) != 1) ||
        (fi_pmbus_board_a_clock_read(source, &sample) == 0))
    {
        return FI_PMBUS_BOARD_A_CLOCK_SOURCE;
    }
    clock->source = *source;
    clock->base_ms = sample.ms;
    clock->base_cycles = sample.cycles;
    clock->last_ms = sample.ms;
    clock->last_ticks = 0u;
    clock->active = 1u;
    return FI_PMBUS_BOARD_A_CLOCK_OK;
}

enum fi_pmbus_board_a_clock_result
fi_pmbus_board_a_clock_sample(struct fi_pmbus_board_a_clock *clock,
                              struct fi_pmbus_board_a_clock_sample *sample)
{
    struct fi_pmbus_board_a_raw_sample raw;
    uint32_t elapsed_ms;
    uint32_t residue;
    uint32_t expected_fast;
    uint32_t error_fast;
    uint64_t expected;
    uint64_t wraps;
    uint64_t candidate;
    uint64_t alternative;

    if ((clock == NULL) || (sample == NULL))
    {
        return FI_PMBUS_BOARD_A_CLOCK_NULL;
    }
    if ((clock->active == 0u) || (clock->fault != 0u))
    {
        return FI_PMBUS_BOARD_A_CLOCK_FAULT;
    }
    if ((clock->source.cycles_enabled(clock->source.context) != 1) ||
        (fi_pmbus_board_a_clock_read(&clock->source, &raw) == 0))
    {
        clock->fault = 1u;
        return FI_PMBUS_BOARD_A_CLOCK_FAULT;
    }
    elapsed_ms = (uint32_t)(raw.ms - clock->base_ms);
    if ((elapsed_ms > FI_PMBUS_BOARD_A_CLOCK_MAX_MS) ||
        ((uint32_t)(raw.ms - clock->last_ms) > FI_PMBUS_BOARD_A_CLOCK_MAX_MS))
    {
        clock->fault = 1u;
        return FI_PMBUS_BOARD_A_CLOCK_FAULT;
    }
    residue = (uint32_t)(raw.cycles - clock->base_cycles);
    /* A 24-second burst cannot span one full relative CYCCNT wrap at
       170 MHz. Keep the common short-attempt path in 32-bit arithmetic;
       the independent SysTick plausibility check is still applied. */
    if (elapsed_ms <= FI_PMBUS_BOARD_A_CLOCK_FAST_MS)
    {
        expected_fast = elapsed_ms * FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS;
        error_fast = residue >= expected_fast ? residue - expected_fast : expected_fast - residue;
        if ((error_fast > FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS) ||
            ((uint64_t)residue < clock->last_ticks))
        {
            clock->fault = 1u;
            return FI_PMBUS_BOARD_A_CLOCK_FAULT;
        }
        clock->last_ms = raw.ms;
        clock->last_ticks = residue;
        sample->ticks = residue;
        sample->now_us = clock->base_ms * 1000u + residue / 170u;
        return FI_PMBUS_BOARD_A_CLOCK_OK;
    }
    expected = ((uint64_t)elapsed_ms) * FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS;
    wraps = expected / FI_PMBUS_BOARD_A_CLOCK_WRAP;
    candidate = wraps * FI_PMBUS_BOARD_A_CLOCK_WRAP + (uint64_t)residue;
    if (wraps != 0u)
    {
        alternative = candidate - FI_PMBUS_BOARD_A_CLOCK_WRAP;
        if (fi_pmbus_board_a_clock_error(alternative, expected) <
            fi_pmbus_board_a_clock_error(candidate, expected))
        {
            candidate = alternative;
        }
    }
    alternative = candidate + FI_PMBUS_BOARD_A_CLOCK_WRAP;
    if (fi_pmbus_board_a_clock_error(alternative, expected) <
        fi_pmbus_board_a_clock_error(candidate, expected))
    {
        candidate = alternative;
    }
    if ((fi_pmbus_board_a_clock_error(candidate, expected) > FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS) ||
        (candidate < clock->last_ticks))
    {
        clock->fault = 1u;
        return FI_PMBUS_BOARD_A_CLOCK_FAULT;
    }
    clock->last_ms = raw.ms;
    clock->last_ticks = candidate;
    sample->ticks = candidate;
    sample->now_us =
        clock->base_ms * 1000u + (uint32_t)(candidate / (FI_PMBUS_BOARD_A_CLOCK_HZ / 1000000u));
    return FI_PMBUS_BOARD_A_CLOCK_OK;
}

uint64_t fi_pmbus_board_a_clock_now_ticks(void *context)
{
    struct fi_pmbus_board_a_clock_sample sample;

    if (fi_pmbus_board_a_clock_sample((struct fi_pmbus_board_a_clock *)context, &sample) !=
        FI_PMBUS_BOARD_A_CLOCK_OK)
    {
        return FI_PMBUS_BOARD_A_CLOCK_INVALID_TICKS;
    }
    return sample.ticks;
}

uint32_t fi_pmbus_board_a_clock_now_us(void *context)
{
    struct fi_pmbus_board_a_clock *clock;
    struct fi_pmbus_board_a_clock_sample sample;

    clock = (struct fi_pmbus_board_a_clock *)context;
    if (fi_pmbus_board_a_clock_sample(clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK)
    {
        return sample.now_us;
    }
    return fi_pmbus_board_a_clock_fallback_us(clock);
}

uint32_t fi_pmbus_board_a_clock_fallback_us(const struct fi_pmbus_board_a_clock *clock)
{
    if ((clock == NULL) || (clock->active == 0u))
    {
        return 0u;
    }
    return clock->source.millis(clock->source.context) * 1000u;
}
