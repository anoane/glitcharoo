#include "fi_pmbus_board_a_clock.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct fake_clock
{
    uint32_t base_ms;
    uint32_t base_cycles;
    uint64_t ticks;
    uint32_t ms_reads;
    uint32_t unstable_ms;
    uint32_t stopped_ms;
    uint32_t stopped_cycles;
    int enabled;
};

static uint32_t fake_millis(void *context)
{
    struct fake_clock *fake;

    fake = (struct fake_clock *)context;
    fake->ms_reads++;
    if (fake->unstable_ms != 0u)
    {
        return fake->base_ms + fake->ms_reads;
    }
    if (fake->stopped_ms != 0u)
    {
        return fake->base_ms;
    }
    return fake->base_ms + (uint32_t)(fake->ticks / FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS);
}

static uint32_t fake_cycles(void *context)
{
    struct fake_clock *fake;

    fake = (struct fake_clock *)context;
    if (fake->stopped_cycles != 0u)
    {
        return fake->base_cycles;
    }
    return fake->base_cycles + (uint32_t)fake->ticks;
}

static int fake_enabled(void *context)
{
    struct fake_clock *fake;

    fake = (struct fake_clock *)context;
    return fake->enabled;
}

static void fixture(struct fake_clock *fake, struct fi_pmbus_board_a_clock *clock,
                    struct fi_pmbus_board_a_clock_source *source)
{
    (void)memset(fake, 0, sizeof(*fake));
    (void)memset(clock, 0, sizeof(*clock));
    (void)memset(source, 0, sizeof(*source));
    fake->base_ms = 1234u;
    fake->base_cycles = 0xFFFFFF00u;
    fake->enabled = 1;
    source->context = fake;
    source->millis = fake_millis;
    source->cycles = fake_cycles;
    source->cycles_enabled = fake_enabled;
}

static void wraps_and_microseconds(void)
{
    struct fake_clock fake;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_clock_sample sample;

    fixture(&fake, &clock, &source);
    assert(fi_pmbus_board_a_clock_init(&clock, &source) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(fi_pmbus_board_a_clock_init(&clock, &source) == FI_PMBUS_BOARD_A_CLOCK_SOURCE);
    fake.ticks = 170u * 20u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(sample.ticks == fake.ticks);
    assert(sample.now_us == fake.base_ms * 1000u + 20u);
    fake.ticks = ((uint64_t)FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS) * 23999u + 169u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(sample.ticks == fake.ticks);
    fake.ticks = ((uint64_t)FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS) * 24000u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(sample.ticks == fake.ticks);
    assert(sample.now_us == fake.base_ms * 1000u + 24000000u);
    fake.ticks = ((uint64_t)FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS) * 24001u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(sample.ticks == fake.ticks);
    assert(sample.now_us == fake.base_ms * 1000u + 24001000u);
    fake.ticks = ((uint64_t)1u << 32u) + 170u * 10u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(sample.ticks == fake.ticks);
    fake.ticks = ((uint64_t)FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS) * 600000u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(sample.ticks == fake.ticks);
    assert(sample.now_us == fake.base_ms * 1000u + 600000000u);
}

static void millisecond_wrap_and_clock_faults(void)
{
    struct fake_clock fake;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_clock_sample sample;

    fixture(&fake, &clock, &source);
    fake.base_ms = 0xFFFFFFFEu;
    assert(fi_pmbus_board_a_clock_init(&clock, &source) == FI_PMBUS_BOARD_A_CLOCK_OK);
    fake.ticks = FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS * 3u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(sample.ticks == fake.ticks);
    assert(sample.now_us == (uint32_t)(fake.base_ms * 1000u + 3000u));
    fake.stopped_cycles = 1u;
    fake.ticks += FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS * 3u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_FAULT);
    assert(clock.fault == 1u);
    assert(fi_pmbus_board_a_clock_now_ticks(&clock) == ~(uint64_t)0u);
    assert(fi_pmbus_board_a_clock_fallback_us(&clock) == fake_millis(&fake) * 1000u);

    fixture(&fake, &clock, &source);
    fake.unstable_ms = 1u;
    assert(fi_pmbus_board_a_clock_init(&clock, &source) == FI_PMBUS_BOARD_A_CLOCK_SOURCE);
    fixture(&fake, &clock, &source);
    fake.enabled = 0;
    assert(fi_pmbus_board_a_clock_init(&clock, &source) == FI_PMBUS_BOARD_A_CLOCK_SOURCE);
    fixture(&fake, &clock, &source);
    assert(fi_pmbus_board_a_clock_init(&clock, &source) == FI_PMBUS_BOARD_A_CLOCK_OK);
    fake.stopped_ms = 1u;
    fake.ticks = FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS * 3u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_FAULT);
}

static void regression_and_range(void)
{
    struct fake_clock fake;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_clock_sample sample;

    fixture(&fake, &clock, &source);
    assert(fi_pmbus_board_a_clock_init(&clock, &source) == FI_PMBUS_BOARD_A_CLOCK_OK);
    fake.ticks = 170u * 100u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    fake.ticks = 170u * 50u;
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_FAULT);

    fixture(&fake, &clock, &source);
    assert(fi_pmbus_board_a_clock_init(&clock, &source) == FI_PMBUS_BOARD_A_CLOCK_OK);
    fake.ticks =
        ((uint64_t)FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS) * (FI_PMBUS_BOARD_A_CLOCK_MAX_MS + 1u);
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_FAULT);
}

int main(void)
{
    wraps_and_microseconds();
    millisecond_wrap_and_clock_faults();
    regression_and_range();
    (void)puts("fi_pmbus_board_a_clock tests passed");
    return 0;
}
