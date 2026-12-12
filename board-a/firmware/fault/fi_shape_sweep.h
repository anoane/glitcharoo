#ifndef BOARD_A_FAULT_FI_SHAPE_SWEEP_H
#define BOARD_A_FAULT_FI_SHAPE_SWEEP_H

#include "fi_shape_compile.h"

#include <stdint.h>

#define FI_SHAPE_SWEEP_MAX_AXES 8u
#define FI_SHAPE_SWEEP_MAX_CHOICES 32u
#define FI_SHAPE_SWEEP_MAX_CANDIDATES 500u
#define FI_SHAPE_SWEEP_FIELD_COUNT 16u

enum fi_shape_sweep_field
{
    FI_SHAPE_SWEEP_KIND = 1,
    FI_SHAPE_SWEEP_BASELINE_CODE = 2,
    FI_SHAPE_SWEEP_DELTA_CODE = 3,
    FI_SHAPE_SWEEP_DELAY_US = 4,
    FI_SHAPE_SWEEP_OFFSET_US = 5,
    FI_SHAPE_SWEEP_WIDTH_US = 6,
    FI_SHAPE_SWEEP_GAP_US = 7,
    FI_SHAPE_SWEEP_PULSE_COUNT = 8,
    FI_SHAPE_SWEEP_INTERVAL_US = 9,
    FI_SHAPE_SWEEP_BURST_COUNT = 10,
    FI_SHAPE_SWEEP_LEASE_MS = 11,
    FI_SHAPE_SWEEP_MAX_LATENESS_US = 12,
    FI_SHAPE_SWEEP_STEPS = 13,
    FI_SHAPE_SWEEP_ANCHOR_COUNT = 14,
    FI_SHAPE_SWEEP_ANCHOR_AT_US = 15,
    FI_SHAPE_SWEEP_ANCHOR_DELTA_CODE = 16
};

enum fi_shape_sweep_result
{
    FI_SHAPE_SWEEP_OK = 0,
    FI_SHAPE_SWEEP_POINTER = 1,
    FI_SHAPE_SWEEP_INVALID = 2,
    FI_SHAPE_SWEEP_TOO_LARGE = 3,
    FI_SHAPE_SWEEP_NO_LOG_SPACE = 4,
    FI_SHAPE_SWEEP_BAD_CANDIDATE = 5,
    FI_SHAPE_SWEEP_INDEX = 6
};

/* Only anchor fields use anchor_index. Axis zero varies fastest. A choice
   applies first + step * choice, with choice in [0, choices). */
struct fi_shape_sweep_axis
{
    uint32_t field;
    uint32_t anchor_index;
    int64_t first;
    int64_t step;
    uint32_t choices;
};

struct fi_shape_sweep_candidate
{
    struct fi_shape_spec spec;
    struct fi_plan plan;
    uint32_t event_count;
};

struct fi_shape_sweep
{
    struct fi_shape_spec base;
    struct fi_capability capability;
    struct fi_shape_sweep_axis axes[FI_SHAPE_SWEEP_MAX_AXES];
    uint32_t axis_count;
    uint32_t total;
};

struct fi_shape_sweep_ram_budget
{
    uint32_t capacity;
    uint32_t used;
    uint32_t config_records;
};

/* Syntax and scalar range check before a connected command stages an axis.
   Full geometry and every candidate are validated by fi_shape_sweep_init. */
int fi_shape_sweep_axis_check(const struct fi_shape_sweep_axis *axis);

/* Prevalidate every candidate with the finite shape compiler and the RAM
   journal admission rule. The caller counts all config records, requires
   used=0 and rechecks journal space at the eventual connected RUN gate.
   No output is changed on failure. Only RULE-triggered campaigns are
   admitted; a TIMER shape has a different direct-run policy. */
enum fi_shape_sweep_result
fi_shape_sweep_init(struct fi_shape_sweep *out, const struct fi_shape_spec *base,
                    const struct fi_capability *capability, const struct fi_shape_sweep_axis *axes,
                    uint32_t axis_count, const struct fi_shape_sweep_ram_budget *ram_budget);

/* Optional foreground progress hook for a platform watchdog during the
   finite admission loop. The callback must not mutate the supplied grid. */
enum fi_shape_sweep_result
fi_shape_sweep_init_progress(struct fi_shape_sweep *out, const struct fi_shape_spec *base,
                             const struct fi_capability *capability,
                             const struct fi_shape_sweep_axis *axes, uint32_t axis_count,
                             const struct fi_shape_sweep_ram_budget *ram_budget,
                             void (*progress)(void *), void *progress_context);

/* Return the exact shape and compiled schedule for a prevalidated index.
   The result is untouched on failure. The caller still checks hardware
   health, interlocks, compare conversion and RAM space before actuation.
   Do not mutate base, capability, axes or total after init: get recompiles
   one candidate but cannot re-prove the grid-wide log reserve. Re-run init
   and RAM admission after any change. */
enum fi_shape_sweep_result fi_shape_sweep_get(const struct fi_shape_sweep *sweep, uint32_t index,
                                              struct fi_shape_sweep_candidate *out);

#endif
