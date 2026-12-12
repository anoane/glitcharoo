#ifndef BOARD_A_FAULT_FI_PMBUS_TICK_PLAN_H
#define BOARD_A_FAULT_FI_PMBUS_TICK_PLAN_H

#include "fi_pmbus_us.h"

#include <stdint.h>

#define FI_PMBUS_TICK_PLAN_CPU_HZ 170000000u
#define FI_PMBUS_TICK_PLAN_TICKS_PER_US 170u
#define FI_PMBUS_TICK_PLAN_PS_PER_US 1000000u
#define FI_PMBUS_TICK_PLAN_MAX_FINE_PS 1000000000u
#define FI_PMBUS_TICK_PLAN_MAX_ERROR_PS 6000u

enum fi_pmbus_tick_plan_result
{
    FI_PMBUS_TICK_PLAN_OK = 0,
    FI_PMBUS_TICK_PLAN_NULL = 1,
    FI_PMBUS_TICK_PLAN_RANGE = 2,
    FI_PMBUS_TICK_PLAN_QUANTIZATION = 3,
    FI_PMBUS_TICK_PLAN_SEQUENCE = 4
};

/* A requested picosecond offset is rounded toward a later 170 MHz tick.
   The nonnegative error in picoseconds is error_numerator_ps / 170, strictly
   less than one tick (about 5882.353 ps). These are arithmetic timing
   coordinates, not I2C START accuracy or rail response. */
struct fi_pmbus_tick_offset
{
    int32_t requested_ps;
    int32_t ticks;
    int64_t error_numerator_ps;
    uint32_t maximum_error_ps;
};

struct fi_pmbus_tick_quantize_request
{
    int32_t requested_ps;
    uint32_t maximum_error_ps;
};

/* Relative tick coordinates can be negative when fine offset is negative.
   A future hardware binder must choose and validate a nonnegative timer
   origin and its measured callback/transaction latency. */
struct fi_pmbus_tick_timeline
{
    int64_t event_due_ticks[FI_PMBUS_US_MAX_EVENTS];
    int64_t trigger_due_ticks;
    struct fi_pmbus_tick_offset fine;
    uint32_t count;
};

enum fi_pmbus_tick_plan_result
fi_pmbus_tick_quantize(const struct fi_pmbus_tick_quantize_request *request,
                       struct fi_pmbus_tick_offset *offset);
enum fi_pmbus_tick_plan_result
fi_pmbus_tick_compile(const struct fi_pmbus_us_plan *microsecond_plan,
                      const struct fi_pmbus_tick_offset *fine,
                      struct fi_pmbus_tick_timeline *timeline);

#endif
