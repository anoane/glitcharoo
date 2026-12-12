#ifndef BOARD_A_FAULT_FI_CLONE_SWEEP_H
#define BOARD_A_FAULT_FI_CLONE_SWEEP_H

#include "fi_clone_train.h"

#include <stdint.h>

#define FI_CLONE_SWEEP_MAX_AXES 6u
#define FI_CLONE_SWEEP_MAX_ATTEMPTS 64u

enum fi_clone_sweep_field
{
    FI_CLONE_SWEEP_DELTA = 1,
    FI_CLONE_SWEEP_DELAY = 2,
    FI_CLONE_SWEEP_WIDTH = 3,
    FI_CLONE_SWEEP_INTERVAL = 4,
    FI_CLONE_SWEEP_COUNT = 5,
    FI_CLONE_SWEEP_LEASE = 6
};

enum fi_clone_sweep_status
{
    FI_CLONE_SWEEP_OK = 0,
    FI_CLONE_SWEEP_NULL = 1,
    FI_CLONE_SWEEP_INVALID = 2,
    FI_CLONE_SWEEP_TOO_LARGE = 3,
    FI_CLONE_SWEEP_BAD_PLAN = 4,
    FI_CLONE_SWEEP_INDEX = 5
};

struct fi_clone_sweep_axis
{
    uint32_t field;
    int32_t first;
    int32_t step;
    uint32_t choices;
};

struct fi_clone_sweep
{
    struct fi_clone_train_plan base;
    struct fi_clone_sweep_axis axes[FI_CLONE_SWEEP_MAX_AXES];
    uint32_t axis_count;
    uint32_t total;
};

/* Validate every candidate before an output is armed. The caller must also
   reserve journal space and enforce cooldown and an external stop condition. */
enum fi_clone_sweep_status fi_clone_sweep_init(struct fi_clone_sweep *sweep,
                                               const struct fi_clone_train_plan *base,
                                               const struct fi_clone_sweep_axis *axes,
                                               uint32_t axis_count);
enum fi_clone_sweep_status fi_clone_sweep_get(const struct fi_clone_sweep *sweep, uint32_t index,
                                              struct fi_clone_train_plan *plan);

#endif
