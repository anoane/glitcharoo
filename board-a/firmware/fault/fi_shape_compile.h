#ifndef BOARD_A_FAULT_FI_SHAPE_COMPILE_H
#define BOARD_A_FAULT_FI_SHAPE_COMPILE_H

#include "fi_plan.h"

#include <stdint.h>

#define FI_SHAPE_MAX_ANCHORS 8u
#define FI_SHAPE_MAX_STEPS 8u
#define FI_SHAPE_MAX_PULSES 16u
#define FI_SHAPE_MAX_BURSTS 8u
#define FI_SHAPE_MAX_EVENTS 128u

enum fi_shape_kind
{
    FI_SHAPE_RECTANGLE = 1,
    FI_SHAPE_RAMP = 2,
    FI_SHAPE_TRIANGLE = 3,
    FI_SHAPE_PIECEWISE = 4
};

struct fi_shape_anchor
{
    uint32_t at_us;
    int32_t delta_code;
};

/* A pulse lasts width_us. gap_us is idle time between pulses in a burst;
   interval_us is idle time between complete bursts. All times are relative
   to TIM3 start, not an electrical trigger edge. Codes are PWM duty units. */
struct fi_shape_spec
{
    uint32_t kind;
    uint32_t trigger;
    int32_t baseline_code;
    int32_t delta_code;
    uint32_t delay_us;
    int32_t offset_us;
    uint32_t width_us;
    uint32_t gap_us;
    uint32_t pulse_count;
    uint32_t interval_us;
    uint32_t burst_count;
    uint32_t lease_ms;
    uint32_t max_lateness_us;
    uint32_t steps;
    uint32_t anchor_count;
    struct fi_shape_anchor anchors[FI_SHAPE_MAX_ANCHORS];
};

/* Compile a complete, bounded burst into the existing fi_plan/fi_us_schedule
   representation. No output is driven and out_plan is untouched on failure.
   The existing TIM3 executor owns cancellation, lease expiry and safe-off. */
enum fi_result fi_shape_compile(const struct fi_shape_spec *spec,
                                const struct fi_capability *capability, struct fi_plan *out_plan,
                                uint32_t *event_count);

#endif
