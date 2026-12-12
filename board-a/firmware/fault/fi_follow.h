#ifndef BOARD_A_FAULT_FI_FOLLOW_H
#define BOARD_A_FAULT_FI_FOLLOW_H

#include "fi_replay.h"

#include <stdint.h>

#define FI_FOLLOW_MAX_POLL_GAP_MS 2u
#define FI_FOLLOW_HRTIM_SCALE 32u
#define FI_FOLLOW_HRTIM_MARGIN 96u
#define FI_FOLLOW_TIMEOUT_GUARD_TICKS 4u
#define FI_FOLLOW_PASSIVE_HIGH_TOL_TICKS 16u

enum fi_follow_status
{
    FI_FOLLOW_OK = 0,
    FI_FOLLOW_NULL = 1,
    FI_FOLLOW_RANGE = 2,
    FI_FOLLOW_CAPTURE = 3
};

enum fi_follow_watch_result
{
    FI_FOLLOW_WATCH_ACTIVE = 0,
    FI_FOLLOW_WATCH_LEASE_EXPIRED = 1,
    FI_FOLLOW_WATCH_SOURCE_LOST = 2,
    FI_FOLLOW_WATCH_FAULT = 3
};

struct fi_follow_envelope
{
    uint32_t period_min_ticks;
    uint32_t period_max_ticks;
    uint32_t high_min_ticks;
    uint32_t high_max_ticks;
};

struct fi_follow_profile
{
    uint32_t input_n;
    uint32_t input_per_min;
    uint32_t input_per_max;
    uint32_t input_per_mean;
    uint32_t input_hi_min;
    uint32_t input_hi_max;
    uint32_t line_n;
    uint32_t line_per_min;
    uint32_t line_per_max;
    uint32_t line_per_mean;
    uint32_t line_hi_min;
    uint32_t line_hi_max;
    uint32_t timeout_per;
};

struct fi_follow_watch
{
    uint32_t started_ms;
    uint32_t lease_ms;
    uint32_t previous_poll_ms;
    uint32_t last_edge_ms;
    uint32_t source_edges;
    uint16_t previous_count;
    uint16_t active;
};

struct fi_follow_clock
{
    uint32_t now_ms;
    uint16_t count;
};

/* Admit a variable-duty input with stable period. The envelope must contain
   both separate preflight captures; every observed high and low interval
   retains at least a 96-count HRTIM margin. The HRTIM period bounds the
   worst fall-to-fall interval, including duty changes. */
enum fi_follow_status fi_follow_prepare(const struct fi_pwm_capture *input,
                                        const struct fi_pwm_capture *line,
                                        const struct fi_follow_envelope *envelope,
                                        struct fi_follow_profile *profile);
int fi_follow_envelope_valid(const struct fi_follow_envelope *envelope);
/* A delayed reset after the observed falling edge extends each input high
   interval without predicting its duration. Preserve half the admitted
   minimum low time and another HRTIM margin. Zero is reserved for identity. */
int fi_follow_extend_valid(const struct fi_follow_envelope *envelope, uint32_t extend_counts);
/* Every live follower tick requires a consistent output and interlock state.
   Treat any non-binary or false input as a request to disarm. */
int fi_follow_live_guard(int armed, int owns_output, int edge_sync, int output_on, int unwired,
                         int protection_enabled, int pa10_high);

/* TIM4 is 16-bit. At the admitted minimum period of 8 ticks, fewer than
   65,536 rising edges can occur in two milliseconds. Poll gaps over two
   milliseconds therefore fault rather than allowing an ambiguous wrap. */
int fi_follow_watch_start(struct fi_follow_watch *watch, const struct fi_follow_clock *clock,
                          uint32_t lease_ms);
enum fi_follow_watch_result fi_follow_watch_poll(struct fi_follow_watch *watch,
                                                 const struct fi_follow_clock *clock);
void fi_follow_watch_stop(struct fi_follow_watch *watch);

#endif
