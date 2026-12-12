#ifndef BOARD_A_FAULT_FI_SWEEP_H
#define BOARD_A_FAULT_FI_SWEEP_H

#include "fi_plan.h"

#include <stdint.h>

#define FI_SWEEP_MAX_AXES 8u
#define FI_SWEEP_MAX_SHOTS 500u

enum fi_sweep_field
{
    FI_SWEEP_BASELINE = 1,
    FI_SWEEP_DELAY_NS = 2,
    FI_SWEEP_OFFSET_NS = 3,
    FI_SWEEP_PERIOD_NS = 4,
    FI_SWEEP_INTERVAL_NS = 5,
    FI_SWEEP_COUNT = 6,
    FI_SWEEP_LEASE_NS = 7,
    FI_SWEEP_POINT_AT_NS = 8,
    FI_SWEEP_POINT_DELTA = 9
};

enum fi_sweep_result
{
    FI_SWEEP_OK = 0,
    FI_SWEEP_NULL = 1,
    FI_SWEEP_INVALID = 2,
    FI_SWEEP_TOO_LARGE = 3,
    FI_SWEEP_BAD_PLAN = 4,
    FI_SWEEP_INDEX = 5
};

struct fi_sweep_axis
{
    uint32_t field;
    uint32_t point_index;
    int64_t first;
    int64_t step;
    uint32_t choices;
};

struct fi_sweep
{
    struct fi_plan base;
    struct fi_capability capability;
    struct fi_sweep_axis axes[FI_SWEEP_MAX_AXES];
    uint32_t axis_count;
    uint32_t total;
};

/* Init checks every candidate before the first physical attempt. The caller
   must also check journal capacity and inter-attempt cooldown. */
enum fi_sweep_result fi_sweep_init(struct fi_sweep *sweep, const struct fi_plan *base,
                                   const struct fi_capability *capability,
                                   const struct fi_sweep_axis *axes, uint32_t axis_count);
enum fi_sweep_result fi_sweep_get(const struct fi_sweep *sweep, uint32_t index,
                                  struct fi_plan *plan);

#endif
