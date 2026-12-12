#ifndef BOARD_A_FAULT_FI_PLAN_H
#define BOARD_A_FAULT_FI_PLAN_H

#include <stdint.h>

#define FI_PLAN_VERSION 1u
#define FI_MAX_POINTS 32u

enum fi_mode
{
    FI_MODE_PWM_DUTY = 1,
    FI_MODE_SENSE_DAC = 2,
    FI_MODE_DAC_CONTROL = 3,
    FI_MODE_PMBUS = 4,
    FI_MODE_EXTERNAL_CONTROL = 5,
    FI_MODE_PWM_REPLAY = 6
};

enum fi_trigger
{
    FI_TRIGGER_PWM_EDGE = 1,
    FI_TRIGGER_SENSE_THRESHOLD = 2,
    FI_TRIGGER_LINE_EDGE = 3,
    FI_TRIGGER_TARGET_EDGE = 4,
    FI_TRIGGER_PATTERN = 5,
    FI_TRIGGER_TIMER = 6,
    FI_TRIGGER_SELF_RESET = 7,
    FI_TRIGGER_RULE = 8
};

enum fi_result
{
    FI_OK = 0,
    FI_ERR_POINTER = 1,
    FI_ERR_VERSION = 2,
    FI_ERR_MODE = 3,
    FI_ERR_TRIGGER = 4,
    FI_ERR_CAPABILITY = 5,
    FI_ERR_RANGE = 6,
    FI_ERR_QUANTIZATION = 7,
    FI_ERR_SHAPE = 8,
    FI_ERR_OVERFLOW = 9,
    FI_ERR_LEASE = 10
};

enum fi_event_kind
{
    FI_EVENT_APPLY = 1,
    FI_EVENT_RESTORE = 2
};

/* A value means a PWM timer compare count, DAC code, millivolts, or an external-control code
   according to mode and the selected, separately validated hardware profile. */
struct fi_point
{
    uint32_t at_ns;
    int32_t delta;
};

struct fi_plan
{
    uint32_t version;
    uint32_t mode;
    uint32_t trigger;
    int32_t baseline;
    int32_t offset_ns;
    uint32_t delay_ns;
    uint32_t period_ns;
    uint32_t interval_ns;
    uint32_t count;
    uint32_t lease_ns;
    uint32_t point_count;
    struct fi_point points[FI_MAX_POINTS];
};

/* A backend supplies exact physical bounds. This core never assumes a duty
   code is a rail voltage or that all modes have the same timing resolution. */
struct fi_capability
{
    uint32_t mode;
    uint32_t quantum_ns;
    uint32_t min_dwell_ns;
    uint32_t max_delay_ns;
    uint32_t max_period_ns;
    uint32_t max_count;
    uint32_t max_total_ns;
    int32_t value_min;
    int32_t value_max;
    /* Explicit opt-in for signed early offsets on SELF_RESET or RULE plans.
       The effective start must remain at or after the observed origin. */
    uint32_t allow_negative_offset;
};

struct fi_event
{
    uint32_t at_ns;
    int32_t value;
    uint32_t kind;
    uint32_t repetition;
    uint32_t point_index;
};

struct fi_cursor
{
    struct fi_plan plan;
    uint32_t start_ns;
    uint32_t end_ns;
    uint32_t repetition;
    uint32_t point_index;
    uint32_t restore_next;
};

enum fi_result fi_plan_validate(const struct fi_plan *plan, const struct fi_capability *capability,
                                uint32_t *start_ns, uint32_t *end_ns);
enum fi_result fi_cursor_init(struct fi_cursor *cursor, const struct fi_plan *plan,
                              const struct fi_capability *capability);
int fi_cursor_next(struct fi_cursor *cursor, struct fi_event *event);

#endif
