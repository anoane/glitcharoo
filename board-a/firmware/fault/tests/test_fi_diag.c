#include "fi_diag.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static struct fi_diag_config config(uint32_t interval, uint32_t count, uint32_t low, uint32_t high)
{
    struct fi_diag_config value;

    value.interval_ms = interval;
    value.expected = count;
    value.low_code = low;
    value.high_code = high;
    return value;
}

static int submit(struct fi_diag *diag, uint32_t tick, int valid, uint32_t code)
{
    struct fi_diag_observation observation;

    observation.tick_ms = tick;
    observation.code = code;
    observation.valid = valid;
    return fi_diag_submit(diag, &observation);
}

static void test_configuration_and_raw_zero(void)
{
    struct fi_diag diag;
    struct fi_diag snapshot;
    struct fi_diag_config settings = config(10u, 2u, 100u, 200u);
    uint32_t first = 99u;
    uint32_t count = 99u;

    fi_diag_init(&diag);
    assert(diag.state == FI_DIAG_EMPTY);
    assert(!fi_diag_configure(NULL, &settings));
    assert(!fi_diag_configure(&diag, NULL));
    assert(fi_diag_configure(&diag, &settings));
    assert(diag.state == FI_DIAG_READY);
    snapshot = diag;
    settings.interval_ms = 9u;
    assert(!fi_diag_configure(&diag, &settings));
    settings = config(101u, 2u, 100u, 200u);
    assert(!fi_diag_configure(&diag, &settings));
    settings = config(10u, 1u, 100u, 200u);
    assert(!fi_diag_configure(&diag, &settings));
    settings = config(10u, 33u, 100u, 200u);
    assert(!fi_diag_configure(&diag, &settings));
    settings = config(10u, 2u, 201u, 200u);
    assert(!fi_diag_configure(&diag, &settings));
    settings = config(10u, 2u, 100u, 4096u);
    assert(!fi_diag_configure(&diag, &settings));
    assert(memcmp(&diag, &snapshot, sizeof diag) == 0);

    assert(fi_diag_start(&diag, 0u));
    assert(!fi_diag_start(&diag, 0u));
    assert(!fi_diag_configure(&diag, &snapshot.config));
    assert(fi_diag_due(&diag, 9u) == FI_DIAG_WAIT);
    assert(fi_diag_due(&diag, 10u) == FI_DIAG_SAMPLE_DUE);
    assert(submit(&diag, 10u, 1, 0u));
    assert(diag.count == 1u && diag.samples[0].code == 0u && diag.below == 1u);
    assert(fi_diag_due(&diag, 19u) == FI_DIAG_WAIT);
    assert(submit(&diag, 20u, 1, 4095u));
    assert(diag.state == FI_DIAG_COMPLETE && diag.above == 1u && diag.below == 1u);
    assert(diag.crc == 1385211399u); /* zlib.crc32 of the documented FAD1 bytes. */
    assert(!submit(&diag, 21u, 1, 0u));
    assert(fi_diag_page(&diag, 0u, &first, &count));
    assert(first == 0u && count == 2u);
    assert(!fi_diag_page(&diag, 1u, &first, &count));
    assert(!fi_diag_page(&diag, 4u, &first, &count));
    assert(!fi_diag_page(NULL, 0u, &first, &count));
    assert(!fi_diag_page(&diag, 0u, NULL, &count));
    assert(!fi_diag_page(&diag, 0u, &first, NULL));
    assert(!fi_diag_cancel(&diag));
}

static void test_threshold_entries_and_pages(void)
{
    struct fi_diag diag;
    struct fi_diag_config settings = config(10u, 32u, 100u, 200u);
    uint32_t index;
    uint32_t first;
    uint32_t count;

    fi_diag_init(&diag);
    assert(fi_diag_configure(&diag, &settings));
    assert(fi_diag_start(&diag, 100u));
    for (index = 0u; index < 32u; ++index)
    {
        uint32_t code = index < 8u ? 50u : (index < 16u ? 150u : (index < 24u ? 250u : 50u));
        assert(fi_diag_due(&diag, 110u + index * 10u) == FI_DIAG_SAMPLE_DUE);
        assert(submit(&diag, 110u + index * 10u, 1, code));
    }
    assert(diag.state == FI_DIAG_COMPLETE && diag.count == 32u);
    assert(diag.below == 16u && diag.above == 8u);
    for (index = 0u; index < 4u; ++index)
    {
        assert(fi_diag_page(&diag, index, &first, &count));
        assert(first == index * 8u && count == 8u);
    }
    assert(fi_diag_start(&diag, 1000u));
    assert(diag.id == 2u && diag.count == 0u && diag.crc == 0u);
}

static void test_late_missing_and_cancelled(void)
{
    struct fi_diag diag;
    struct fi_diag_config settings = config(10u, 4u, 100u, 200u);
    uint32_t first;
    uint32_t count;

    fi_diag_init(&diag);
    assert(fi_diag_configure(&diag, &settings));
    assert(fi_diag_start(&diag, 100u));
    assert(submit(&diag, 110u, 1, 150u));
    assert(fi_diag_due(&diag, 122u) == FI_DIAG_TERMINAL);
    assert(diag.state == FI_DIAG_STALE && diag.count == 1u && diag.crc != 0u);
    assert(fi_diag_page(&diag, 0u, &first, &count) && count == 1u);
    assert(fi_diag_start(&diag, 200u));
    assert(!submit(&diag, 210u, 0, 0u));
    assert(diag.state == FI_DIAG_UNAVAILABLE && diag.count == 0u);
    assert(fi_diag_start(&diag, 300u));
    assert(!submit(&diag, 310u, 1, 4096u));
    assert(diag.state == FI_DIAG_UNAVAILABLE);
    assert(fi_diag_start(&diag, 350u));
    assert(fi_diag_unavailable(&diag));
    assert(diag.state == FI_DIAG_UNAVAILABLE && diag.count == 0u);
    assert(!fi_diag_unavailable(&diag));
    assert(fi_diag_start(&diag, 400u));
    assert(submit(&diag, 410u, 1, 150u));
    assert(fi_diag_cancel(&diag));
    assert(diag.state == FI_DIAG_CANCELLED && diag.count == 1u && diag.crc != 0u);
    assert(fi_diag_page(&diag, 0u, &first, &count) && count == 1u);
}

static void test_tick_and_id_wrap(void)
{
    struct fi_diag diag;
    struct fi_diag_config settings = config(10u, 2u, 0u, 4095u);

    fi_diag_init(&diag);
    assert(fi_diag_configure(&diag, &settings));
    diag.id = UINT32_MAX;
    assert(fi_diag_start(&diag, UINT32_MAX - 5u));
    assert(diag.id == 1u);
    assert(fi_diag_due(&diag, 4u) == FI_DIAG_SAMPLE_DUE);
    assert(submit(&diag, 4u, 1, 0u));
    assert(fi_diag_due(&diag, 14u) == FI_DIAG_SAMPLE_DUE);
    assert(submit(&diag, 14u, 1, 4095u));
    assert(diag.state == FI_DIAG_COMPLETE);
}

static void test_corrupt_state_fails_closed(void)
{
    struct fi_diag diag;
    struct fi_diag_config settings = config(10u, 32u, 0u, 4095u);
    uint32_t first = 0u;
    uint32_t count = 0u;

    fi_diag_init(&diag);
    assert(fi_diag_configure(&diag, &settings));
    assert(fi_diag_start(&diag, 0u));
    diag.count = UINT32_MAX;
    assert(fi_diag_due(&diag, 10u) == FI_DIAG_TERMINAL);
    assert(diag.state == FI_DIAG_UNAVAILABLE && diag.count == 0u);
    assert(!fi_diag_page(&diag, 0u, &first, &count));

    assert(fi_diag_start(&diag, 0u));
    diag.config.expected = UINT32_MAX;
    assert(!submit(&diag, 10u, 1, 123u));
    assert(diag.state == FI_DIAG_UNAVAILABLE && diag.count == 0u);
    assert(!fi_diag_start(&diag, 20u));
    assert(!fi_diag_page(&diag, 0u, &first, &count));
}

static void test_state_names(void)
{
    assert(strcmp(fi_diag_state_name(FI_DIAG_EMPTY), "empty") == 0);
    assert(strcmp(fi_diag_state_name(FI_DIAG_READY), "ready") == 0);
    assert(strcmp(fi_diag_state_name(FI_DIAG_RUNNING), "running") == 0);
    assert(strcmp(fi_diag_state_name(FI_DIAG_COMPLETE), "complete") == 0);
    assert(strcmp(fi_diag_state_name(FI_DIAG_CANCELLED), "cancelled") == 0);
    assert(strcmp(fi_diag_state_name(FI_DIAG_STALE), "stale") == 0);
    assert(strcmp(fi_diag_state_name(FI_DIAG_UNAVAILABLE), "unavailable") == 0);
    assert(strcmp(fi_diag_state_name((enum fi_diag_state)7), "invalid") == 0);
}

int main(void)
{
    test_configuration_and_raw_zero();
    test_threshold_entries_and_pages();
    test_late_missing_and_cancelled();
    test_tick_and_id_wrap();
    test_corrupt_state_fails_closed();
    test_state_names();
    return 0;
}
