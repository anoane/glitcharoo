#ifndef BOARD_A_FAULT_FI_PMBUS_ACTUATOR_H
#define BOARD_A_FAULT_FI_PMBUS_ACTUATOR_H

#include "fi_pmbus.h"
#include "fi_stm32_i2c1.h"

#include <stdint.h>

#define FI_PMBA_MAX_CANDIDATES 16u
#define FI_PMBA_MAX_POINTS 8u
#define FI_PMBA_MAX_ATTEMPTS 256u

/* Only PMBus LINEAR VOUT_MODE, VOUT_COMMAND and READ_VOUT are supported.
   Every bus transaction, including reads, must use PEC. READ_VOUT is a
   regulator report, not an independent measurement of the target rail. */
struct fi_pmba_target_profile
{
    struct fi_pmbus_profile codec;
    uint32_t maximum_step_mv;
    uint32_t readback_tolerance_mv;
    uint32_t settle_ms;
    uint32_t maximum_lease_ms;
    uint32_t maximum_restore_ms;
    uint32_t maximum_attempts;
    uint32_t restore_attempts;
};

struct fi_pmba_point
{
    int32_t offset_mv;
    uint32_t hold_ms;
};

/* In this older generic actuator, offset is relative to nominal voltage
   and finite point holds use milliseconds. The separate fi_pmbus_us core
   schedules command starts in microseconds. */
struct fi_pmba_candidate
{
    uint32_t delay_ms;
    uint32_t repeat_count;
    uint32_t interval_ms;
    uint32_t observe_ms;
    uint32_t point_count;
    struct fi_pmba_point points[FI_PMBA_MAX_POINTS];
};

struct fi_pmba_plan
{
    uint32_t candidate_count;
    struct fi_pmba_candidate candidates[FI_PMBA_MAX_CANDIDATES];
};

struct fi_pmba_bus
{
    void *context;
    enum fi_i2c1_status (*write)(void *context, uint8_t address_7bit, const uint8_t *bytes,
                                 uint32_t length);
    enum fi_i2c1_status (*read_register)(void *context, const struct fi_i2c1_register *target,
                                         uint8_t *bytes, uint32_t length);
};

/* Return 1 when the external response condition is met, 0 to continue, or
   a negative value to abort. It is called during delay, hold, gap and
   observation states. The callback must be bounded and nonblocking. */
struct fi_pmba_stop
{
    void *context;
    int (*check)(void *context, uint32_t candidate_index, uint32_t attempts_started);
};

enum fi_pmba_result
{
    FI_PMBA_RUNNING = 0,
    FI_PMBA_DONE = 1,
    FI_PMBA_MATCHED = 2,
    FI_PMBA_CANCELED = 3,
    FI_PMBA_BAD_ARGUMENT = 4,
    FI_PMBA_BAD_PROFILE = 5,
    FI_PMBA_BAD_PLAN = 6,
    FI_PMBA_MODE_MISMATCH = 7,
    FI_PMBA_PRECHECK = 8,
    FI_PMBA_BROWNOUT = 9,
    FI_PMBA_READBACK = 10,
    FI_PMBA_PEC = 11,
    FI_PMBA_NACK = 12,
    FI_PMBA_TIMEOUT = 13,
    FI_PMBA_BUS = 14,
    FI_PMBA_LEASE = 15,
    FI_PMBA_STOP_ERROR = 16,
    FI_PMBA_RESTORE_FAILED = 17,
    FI_PMBA_BAD_STATE = 18,
    FI_PMBA_PREEXISTING_RESPONSE = 19
};

enum fi_pmba_phase
{
    FI_PMBA_PHASE_IDLE = 0,
    FI_PMBA_PHASE_MODE = 1,
    FI_PMBA_PHASE_BASELINE = 2,
    FI_PMBA_PHASE_DELAY = 3,
    FI_PMBA_PHASE_APPLY = 4,
    FI_PMBA_PHASE_SETTLE = 5,
    FI_PMBA_PHASE_VERIFY = 6,
    FI_PMBA_PHASE_HOLD = 7,
    FI_PMBA_PHASE_RESTORE_WRITE = 8,
    FI_PMBA_PHASE_RESTORE_SETTLE = 9,
    FI_PMBA_PHASE_RESTORE_VERIFY = 10,
    FI_PMBA_PHASE_GAP = 11,
    FI_PMBA_PHASE_OBSERVE = 12,
    FI_PMBA_PHASE_TERMINAL = 13
};

struct fi_pmba_actuator
{
    struct fi_pmba_target_profile profile;
    struct fi_pmba_plan plan;
    struct fi_pmba_bus bus;
    struct fi_pmba_stop stop;
    enum fi_pmba_phase phase;
    enum fi_pmba_result result;
    enum fi_pmba_result cause;
    enum fi_pmba_result restore_goal;
    enum fi_i2c1_status last_bus_status;
    uint32_t started_ms;
    uint32_t last_poll_ms;
    uint32_t phase_started_ms;
    uint32_t restore_started_ms;
    uint32_t candidate_index;
    uint32_t repeat_index;
    uint32_t point_index;
    uint32_t attempts_started;
    uint32_t verified_setpoints;
    uint32_t candidate_verified_setpoints;
    uint32_t expected_mv;
    uint32_t touched;
    uint32_t restore_verified;
    uint32_t restore_tries;
    uint32_t cancel_requested;
};

enum fi_pmba_result fi_pmba_validate_profile(const struct fi_pmba_target_profile *profile);
enum fi_pmba_result fi_pmba_validate_plan(const struct fi_pmba_target_profile *profile,
                                          const struct fi_pmba_plan *plan);
/* Zero-initialize the actuator before its first begin. Rebegin is rejected
   while a campaign is active or a prior restore remains unverified. */
enum fi_pmba_result fi_pmba_begin(struct fi_pmba_actuator *actuator,
                                  const struct fi_pmba_target_profile *profile,
                                  const struct fi_pmba_plan *plan, const struct fi_pmba_bus *bus,
                                  const struct fi_pmba_stop *stop, uint32_t now_ms);
enum fi_pmba_result fi_pmba_poll(struct fi_pmba_actuator *actuator, uint32_t now_ms);
void fi_pmba_request_cancel(struct fi_pmba_actuator *actuator);

#endif
