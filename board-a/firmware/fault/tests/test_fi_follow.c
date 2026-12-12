#include "fi_follow.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static struct fi_pwm_capture capture(uint32_t periods, uint32_t per_min, uint32_t per_max,
                                     uint32_t hi_min, uint32_t hi_max)
{
    struct fi_pwm_capture value;

    memset(&value, 0, sizeof value);
    value.periods = periods;
    value.period_min_ticks = per_min;
    value.period_max_ticks = per_max;
    value.high_min_ticks = hi_min;
    value.high_max_ticks = hi_max;
    value.period_sum_ticks = (uint64_t)periods * ((per_min + per_max) / 2u);
    value.high_sum_ticks = (uint64_t)periods * ((hi_min + hi_max) / 2u);
    return value;
}

static int start_watch(struct fi_follow_watch *watch, uint32_t now_ms, uint16_t count,
                       uint32_t lease_ms)
{
    struct fi_follow_clock clock;

    clock.now_ms = now_ms;
    clock.count = count;
    return fi_follow_watch_start(watch, &clock, lease_ms);
}

static enum fi_follow_watch_result poll_watch(struct fi_follow_watch *watch, uint32_t now_ms,
                                              uint16_t count)
{
    struct fi_follow_clock clock;

    clock.now_ms = now_ms;
    clock.count = count;
    return fi_follow_watch_poll(watch, &clock);
}

static void test_variable_high_preflight(void)
{
    struct fi_pwm_capture input = capture(512u, 250u, 253u, 55u, 185u);
    struct fi_pwm_capture line = capture(510u, 250u, 253u, 54u, 186u);
    struct fi_follow_envelope envelope = {248u, 256u, 50u, 190u};
    struct fi_follow_profile profile;
    struct fi_follow_profile unchanged;

    memset(&profile, 0xa5, sizeof profile);
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_OK);
    assert(profile.timeout_per == 12800u);
    assert(profile.input_n == 512u && profile.line_n == 510u);
    assert(profile.input_hi_min == 55u && profile.input_hi_max == 185u);
    assert(profile.line_hi_min == 54u && profile.line_hi_max == 186u);

    unchanged = profile;
    input.high_min_ticks = 2u;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_CAPTURE);
    assert(memcmp(&profile, &unchanged, sizeof profile) == 0);
    input.high_min_ticks = 55u;
    input.period_max_ticks = 255u;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_CAPTURE);
    input.period_max_ticks = 253u;
    input.missing_edges = 1u;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_CAPTURE);
    input.missing_edges = 0u;
    line.high_min_ticks = 80u;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_CAPTURE);
    line.high_min_ticks = 54u;
    line = capture(510u, 256u, 256u, 54u, 186u);
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_CAPTURE);
    line = capture(510u, 250u, 253u, 54u, 186u);
    line.period_sum_ticks = 0u;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_CAPTURE);
}

static void test_limits(void)
{
    struct fi_pwm_capture input = capture(8u, 1000u, 1002u, 3u, 900u);
    struct fi_pwm_capture line = input;
    struct fi_follow_envelope envelope = {998u, 1004u, 3u, 900u};
    struct fi_follow_profile profile;

    assert(fi_follow_prepare(NULL, &line, &envelope, &profile) == FI_FOLLOW_NULL);
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_OK);
    envelope.period_max_ticks = 2000u;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_RANGE);
    envelope.period_max_ticks = 1004u;
    envelope.high_max_ticks = 996u;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_RANGE);
    envelope.high_max_ticks = 900u;
    line.period_min_ticks = 1010u;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_CAPTURE);
    line = input;
    envelope.high_max_ticks = UINT32_MAX;
    assert(fi_follow_prepare(&input, &line, &envelope, &profile) == FI_FOLLOW_RANGE);
    assert(!fi_follow_envelope_valid(&envelope));
    envelope.high_max_ticks = INT32_MAX;
    assert(!fi_follow_envelope_valid(&envelope));
}

static void test_extend_bounds(void)
{
    struct fi_follow_envelope envelope = {248u, 256u, 50u, 140u};
    const uint32_t low_min_counts = (248u - 140u) * FI_FOLLOW_HRTIM_SCALE;
    const uint32_t max_extend = low_min_counts / 2u - FI_FOLLOW_HRTIM_MARGIN;

    assert(!fi_follow_extend_valid(NULL, 400u));
    assert(!fi_follow_extend_valid(&envelope, 0u));
    assert(!fi_follow_extend_valid(&envelope, FI_FOLLOW_HRTIM_MARGIN - 1u));
    assert(fi_follow_extend_valid(&envelope, FI_FOLLOW_HRTIM_MARGIN));
    assert(fi_follow_extend_valid(&envelope, 400u));
    assert(fi_follow_extend_valid(&envelope, max_extend));
    assert(!fi_follow_extend_valid(&envelope, max_extend + 1u));
    assert(!fi_follow_extend_valid(&envelope, UINT32_MAX));

    envelope.high_max_ticks = 236u;
    assert(fi_follow_extend_valid(&envelope, FI_FOLLOW_HRTIM_MARGIN));
    envelope.high_max_ticks = 237u;
    assert(!fi_follow_extend_valid(&envelope, FI_FOLLOW_HRTIM_MARGIN));
    envelope.high_max_ticks = UINT32_MAX;
    assert(!fi_follow_extend_valid(&envelope, 400u));
}

static void test_live_interlock_guard(void)
{
    int values[7] = {1, 1, 1, 1, 1, 1, 1};
    unsigned index;

    assert(fi_follow_live_guard(values[0], values[1], values[2], values[3], values[4], values[5],
                                values[6]));
    for (index = 0u; index < 7u; ++index)
    {
        values[index] = 0;
        assert(!fi_follow_live_guard(values[0], values[1], values[2], values[3], values[4],
                                     values[5], values[6]));
        values[index] = 2;
        assert(!fi_follow_live_guard(values[0], values[1], values[2], values[3], values[4],
                                     values[5], values[6]));
        values[index] = 1;
    }
}

static void test_watch_wrap_and_loss(void)
{
    struct fi_follow_watch watch;

    memset(&watch, 0, sizeof watch);
    assert(start_watch(&watch, UINT32_MAX - 2u, UINT16_MAX - 5u, 100u));
    assert(poll_watch(&watch, UINT32_MAX - 1u, UINT16_MAX - 2u) == FI_FOLLOW_WATCH_ACTIVE);
    assert(poll_watch(&watch, 0u, 4u) == FI_FOLLOW_WATCH_ACTIVE);
    assert(watch.source_edges == 10u);
    assert(poll_watch(&watch, 1u, 4u) == FI_FOLLOW_WATCH_ACTIVE);
    assert(poll_watch(&watch, 3u, 4u) == FI_FOLLOW_WATCH_SOURCE_LOST);
    assert(watch.active == 0u);

    assert(start_watch(&watch, 10u, 100u, 100u));
    assert(poll_watch(&watch, 13u, 101u) == FI_FOLLOW_WATCH_SOURCE_LOST);
    assert(poll_watch(&watch, 14u, 102u) == FI_FOLLOW_WATCH_FAULT);
    assert(!start_watch(&watch, 0u, 0u, 99u));
}

static void test_finite_lease(void)
{
    struct fi_follow_watch watch;
    uint32_t time;

    assert(start_watch(&watch, 1000u, 0u, 100u));
    for (time = 1001u; time < 1100u; ++time)
        assert(poll_watch(&watch, time, (uint16_t)(time - 1000u)) == FI_FOLLOW_WATCH_ACTIVE);
    assert(poll_watch(&watch, 1100u, 100u) == FI_FOLLOW_WATCH_LEASE_EXPIRED);
    assert(watch.active == 0u);
    assert(poll_watch(&watch, 1101u, 101u) == FI_FOLLOW_WATCH_FAULT);
    assert(start_watch(&watch, 0u, 0u, 30000u));
    fi_follow_watch_stop(&watch);
    assert(watch.active == 0u);
}

int main(void)
{
    test_variable_high_preflight();
    test_limits();
    test_extend_bounds();
    test_live_interlock_guard();
    test_watch_wrap_and_loss();
    test_finite_lease();
    return 0;
}
