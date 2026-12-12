#ifndef BOARD_A_FAULT_FI_REPLAY_H
#define BOARD_A_FAULT_FI_REPLAY_H

#include "fi_plan.h"

#include <stdint.h>

enum fi_replay_status
{
    FI_REPLAY_OK = 0,
    FI_REPLAY_NULL = 1,
    FI_REPLAY_CAPTURE = 2,
    FI_REPLAY_UNSTABLE = 3,
    FI_REPLAY_RANGE = 4,
    FI_REPLAY_PLAN = 5
};

struct fi_pwm_capture
{
    uint32_t periods;
    uint64_t period_sum_ticks;
    uint64_t high_sum_ticks;
    uint32_t period_min_ticks;
    uint32_t period_max_ticks;
    uint32_t high_min_ticks;
    uint32_t high_max_ticks;
    uint32_t missing_edges;
    uint32_t extra_edges;
    uint32_t overrun;
};

struct fi_replay_limits
{
    uint32_t minimum_period_ticks;
    uint32_t maximum_period_ticks;
    uint32_t maximum_period_spread_ticks;
    uint32_t maximum_high_spread_ticks;
    uint32_t minimum_compare;
    uint32_t margin_compare;
};

/* Capture ticks are 170 MHz TIM2 counts; HRTIM compare counts are 32 times
   finer. This builder admits a stable carrier for one finite takeover. */
enum fi_replay_status fi_replay_build(const struct fi_pwm_capture *capture,
                                      const struct fi_replay_limits *limits,
                                      const struct fi_plan *template_plan,
                                      const struct fi_capability *template_capability,
                                      struct fi_plan *plan, struct fi_capability *capability,
                                      uint32_t *hrtim_period);

#endif
