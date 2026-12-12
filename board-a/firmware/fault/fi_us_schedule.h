#ifndef BOARD_A_FAULT_FI_US_SCHEDULE_H
#define BOARD_A_FAULT_FI_US_SCHEDULE_H

#include "fi_plan.h"

#include <stdint.h>

#define FI_US_SCHEDULE_QUANTUM_NS 1000u
#define FI_US_SCHEDULE_MAX_COUNT 64u

enum fi_us_schedule_step
{
    FI_US_SCHEDULE_WAIT = 0,
    FI_US_SCHEDULE_EVENT = 1,
    FI_US_SCHEDULE_DONE = 2,
    FI_US_SCHEDULE_MISSED = 3,
    FI_US_SCHEDULE_STOPPED = 4,
    FI_US_SCHEDULE_FAULT = 5,
    FI_US_SCHEDULE_IDLE = 6
};

enum fi_us_schedule_state
{
    FI_US_SCHEDULE_EMPTY = 0,
    FI_US_SCHEDULE_READY = 1,
    FI_US_SCHEDULE_ACTIVE = 2,
    FI_US_SCHEDULE_COMPLETE = 3,
    FI_US_SCHEDULE_CANCELLED = 4,
    FI_US_SCHEDULE_FAILED = 5
};

struct fi_us_schedule
{
    struct fi_cursor cursor;
    struct fi_event pending;
    uint32_t max_lateness_ns;
    uint32_t last_elapsed_ns;
    uint32_t emitted;
    uint32_t state;
};

/* For TIMER, SELF_RESET or RULE, a permitted negative offset shifts the
   nominal delay earlier, never before origin. Other triggers reject it.
   This is a hardware-neutral event schedule. It does not assert that a
   preloaded HRTIM compare changes on a clean carrier boundary. */
enum fi_result fi_us_schedule_prepare(struct fi_us_schedule *schedule, const struct fi_plan *plan,
                                      const struct fi_capability *capability,
                                      uint32_t max_lateness_ns);
int fi_us_schedule_begin(struct fi_us_schedule *schedule);
int fi_us_schedule_due_ns(const struct fi_us_schedule *schedule, uint32_t *due_ns);
/* EVENT and DONE both write an event. DONE carries the final baseline restore. */
enum fi_us_schedule_step fi_us_schedule_poll(struct fi_us_schedule *schedule, uint32_t elapsed_ns,
                                             struct fi_event *event);
void fi_us_schedule_cancel(struct fi_us_schedule *schedule);

#endif
