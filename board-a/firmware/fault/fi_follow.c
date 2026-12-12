#include "fi_follow.h"

#include <stddef.h>
#include <stdint.h>

#define FI_FOLLOW_HALF_RANGE 0x80000000u
#define FI_FOLLOW_MAX_HRTIM_PERIOD 65503u

static uint32_t fi_follow_difference(uint32_t left, uint32_t right)
{
    return left > right ? left - right : right - left;
}

static int fi_follow_capture_valid(const struct fi_pwm_capture *capture,
                                   const struct fi_follow_envelope *envelope)
{
    uint64_t count;

    if (capture->periods < 8u || capture->periods > 4096u || capture->missing_edges != 0u ||
        capture->extra_edges != 0u || capture->overrun != 0u ||
        capture->period_min_ticks < envelope->period_min_ticks ||
        capture->period_max_ticks > envelope->period_max_ticks ||
        capture->period_min_ticks > capture->period_max_ticks ||
        capture->period_max_ticks - capture->period_min_ticks > 4u ||
        capture->high_min_ticks < envelope->high_min_ticks ||
        capture->high_max_ticks > envelope->high_max_ticks ||
        capture->high_min_ticks > capture->high_max_ticks ||
        capture->high_min_ticks * FI_FOLLOW_HRTIM_SCALE < FI_FOLLOW_HRTIM_MARGIN ||
        capture->high_max_ticks + 3u > capture->period_min_ticks)
        return 0;
    count = capture->periods;
    if (capture->period_sum_ticks < count * capture->period_min_ticks ||
        capture->period_sum_ticks > count * capture->period_max_ticks ||
        capture->high_sum_ticks < count * capture->high_min_ticks ||
        capture->high_sum_ticks > count * capture->high_max_ticks ||
        capture->high_sum_ticks >= capture->period_sum_ticks)
        return 0;
    return 1;
}

enum fi_follow_status fi_follow_prepare(const struct fi_pwm_capture *input,
                                        const struct fi_pwm_capture *line,
                                        const struct fi_follow_envelope *envelope,
                                        struct fi_follow_profile *profile)
{
    uint32_t fall_gap_ticks;
    uint32_t input_mean;
    uint32_t line_mean;

    if (input == NULL || line == NULL || envelope == NULL || profile == NULL)
        return FI_FOLLOW_NULL;
    if (!fi_follow_envelope_valid(envelope))
        return FI_FOLLOW_RANGE;
    fall_gap_ticks = envelope->period_max_ticks + envelope->high_max_ticks -
                     envelope->high_min_ticks + FI_FOLLOW_TIMEOUT_GUARD_TICKS;
    if (fall_gap_ticks > FI_FOLLOW_MAX_HRTIM_PERIOD / FI_FOLLOW_HRTIM_SCALE)
        return FI_FOLLOW_RANGE;
    if (!fi_follow_capture_valid(input, envelope) || !fi_follow_capture_valid(line, envelope))
        return FI_FOLLOW_CAPTURE;
    input_mean = (uint32_t)((input->period_sum_ticks + input->periods / 2u) / input->periods);
    line_mean = (uint32_t)((line->period_sum_ticks + line->periods / 2u) / line->periods);
    if (fi_follow_difference(input_mean, line_mean) > 4u ||
        fi_follow_difference(input->high_min_ticks, line->high_min_ticks) >
            FI_FOLLOW_PASSIVE_HIGH_TOL_TICKS ||
        fi_follow_difference(input->high_max_ticks, line->high_max_ticks) >
            FI_FOLLOW_PASSIVE_HIGH_TOL_TICKS)
        return FI_FOLLOW_CAPTURE;
    profile->input_n = input->periods;
    profile->input_per_min = input->period_min_ticks;
    profile->input_per_max = input->period_max_ticks;
    profile->input_per_mean = input_mean;
    profile->input_hi_min = input->high_min_ticks;
    profile->input_hi_max = input->high_max_ticks;
    profile->line_n = line->periods;
    profile->line_per_min = line->period_min_ticks;
    profile->line_per_max = line->period_max_ticks;
    profile->line_per_mean = line_mean;
    profile->line_hi_min = line->high_min_ticks;
    profile->line_hi_max = line->high_max_ticks;
    profile->timeout_per = fall_gap_ticks * FI_FOLLOW_HRTIM_SCALE;
    return FI_FOLLOW_OK;
}

int fi_follow_envelope_valid(const struct fi_follow_envelope *envelope)
{
    uint32_t fall_gap_ticks;

    if (envelope == NULL || envelope->period_min_ticks < 8u ||
        envelope->period_min_ticks > envelope->period_max_ticks ||
        envelope->period_max_ticks > 2046u || envelope->high_min_ticks < 3u ||
        envelope->high_min_ticks > envelope->high_max_ticks ||
        envelope->high_max_ticks > envelope->period_min_ticks - 3u)
        return 0;
    fall_gap_ticks = envelope->period_max_ticks + envelope->high_max_ticks -
                     envelope->high_min_ticks + FI_FOLLOW_TIMEOUT_GUARD_TICKS;
    return fall_gap_ticks <= FI_FOLLOW_MAX_HRTIM_PERIOD / FI_FOLLOW_HRTIM_SCALE;
}

int fi_follow_extend_valid(const struct fi_follow_envelope *envelope, uint32_t extend_counts)
{
    uint32_t low_min_counts;
    uint32_t half_low_counts;

    if (!fi_follow_envelope_valid(envelope) || extend_counts < FI_FOLLOW_HRTIM_MARGIN)
        return 0;
    low_min_counts =
        (envelope->period_min_ticks - envelope->high_max_ticks) * FI_FOLLOW_HRTIM_SCALE;
    half_low_counts = low_min_counts / 2u;
    return half_low_counts >= FI_FOLLOW_HRTIM_MARGIN &&
           extend_counts <= half_low_counts - FI_FOLLOW_HRTIM_MARGIN;
}

int fi_follow_live_guard(int armed, int owns_output, int edge_sync, int output_on, int unwired,
                         int protection_enabled, int pa10_high)
{
    return armed == 1 && owns_output == 1 && edge_sync == 1 && output_on == 1 && unwired == 1 &&
           protection_enabled == 1 && pa10_high == 1;
}

int fi_follow_watch_start(struct fi_follow_watch *watch, const struct fi_follow_clock *clock,
                          uint32_t lease_ms)
{
    if (watch == NULL || clock == NULL || lease_ms < 100u || lease_ms > 30000u)
        return 0;
    watch->started_ms = clock->now_ms;
    watch->lease_ms = lease_ms;
    watch->previous_poll_ms = clock->now_ms;
    watch->last_edge_ms = clock->now_ms;
    watch->source_edges = 0u;
    watch->previous_count = clock->count;
    watch->active = 1u;
    return 1;
}

enum fi_follow_watch_result fi_follow_watch_poll(struct fi_follow_watch *watch,
                                                 const struct fi_follow_clock *clock)
{
    uint32_t elapsed;
    uint32_t poll_gap;
    uint32_t edges;

    if (watch == NULL || clock == NULL || watch->active != 1u || watch->lease_ms < 100u ||
        watch->lease_ms > 30000u)
        return FI_FOLLOW_WATCH_FAULT;
    elapsed = clock->now_ms - watch->started_ms;
    poll_gap = clock->now_ms - watch->previous_poll_ms;
    if (elapsed >= FI_FOLLOW_HALF_RANGE || poll_gap >= FI_FOLLOW_HALF_RANGE ||
        poll_gap > FI_FOLLOW_MAX_POLL_GAP_MS)
    {
        watch->active = 0u;
        return FI_FOLLOW_WATCH_SOURCE_LOST;
    }
    if (elapsed >= watch->lease_ms)
    {
        watch->active = 0u;
        return FI_FOLLOW_WATCH_LEASE_EXPIRED;
    }
    edges = (uint16_t)(clock->count - watch->previous_count);
    watch->previous_count = clock->count;
    watch->previous_poll_ms = clock->now_ms;
    if (edges != 0u)
    {
        if (watch->source_edges > UINT32_MAX - edges)
        {
            watch->active = 0u;
            return FI_FOLLOW_WATCH_FAULT;
        }
        watch->source_edges += edges;
        watch->last_edge_ms = clock->now_ms;
    }
    if (clock->now_ms - watch->last_edge_ms > FI_FOLLOW_MAX_POLL_GAP_MS)
    {
        watch->active = 0u;
        return FI_FOLLOW_WATCH_SOURCE_LOST;
    }
    return FI_FOLLOW_WATCH_ACTIVE;
}

void fi_follow_watch_stop(struct fi_follow_watch *watch)
{
    if (watch != NULL)
        watch->active = 0u;
}
