#ifndef BOARD_A_FAULT_FI_PMBUS_US_H
#define BOARD_A_FAULT_FI_PMBUS_US_H

#include "fi_mp2888b_vid.h"

#include <stdint.h>

#define FI_PMBUS_US_MAX_EVENTS 128u
#define FI_PMBUS_US_MAX_PULSES 16u
#define FI_PMBUS_US_MAX_BURSTS 8u
#define FI_PMBUS_US_MAX_LEASE_US 600000000u
#define FI_PMBUS_US_MAX_RESTORE_ATTEMPTS 8u

/* All limits are target-specific measurements, not inferred from the GA100
   reference or Board A's I2C1 clock. Only VOUT_COMMAND is touched here. */
struct fi_pmbus_us_profile
{
    struct fi_mp2888b_vid_profile vid;
    uint32_t write_worst_us;
    uint32_t read_worst_us;
    uint32_t trigger_worst_us;
    uint32_t maximum_lateness_us;
    uint32_t maximum_preflight_age_us;
    uint32_t rail_lag_min_us;
    uint32_t rail_lag_max_us;
    uint32_t trigger_guard_us;
    uint32_t maximum_window_us;
    uint32_t active_lease_us;
    uint32_t restore_deadline_us;
    uint32_t restore_attempts;
};

struct fi_pmbus_us_train
{
    uint32_t v_dip_mv;
    uint32_t v_restore_mv;
    int32_t t_dip_us;
    uint32_t pulse_width_us;
    uint32_t gap_us;
    uint32_t pulse_count;
    uint32_t burst_count;
    uint32_t interval_us;
    uint32_t delay_us;
    uint32_t final_nominal_gap_us;
    uint32_t owns_trigger;
};

enum fi_pmbus_us_kind
{
    FI_PMBUS_US_DIP = 1,
    FI_PMBUS_US_PULSE_RESTORE = 2,
    FI_PMBUS_US_FINAL_NOMINAL = 3
};

struct fi_pmbus_us_event
{
    int32_t relative_us;
    uint32_t due_us;
    uint32_t requested_mv;
    uint16_t code;
    enum fi_pmbus_us_kind kind;
};

enum fi_pmbus_us_plan_result
{
    FI_PMBUS_US_PLAN_OK = 0,
    FI_PMBUS_US_PLAN_NULL = 1,
    FI_PMBUS_US_PLAN_PROFILE = 2,
    FI_PMBUS_US_PLAN_RANGE = 3,
    FI_PMBUS_US_PLAN_STEP = 4,
    FI_PMBUS_US_PLAN_OVERLAP = 5,
    FI_PMBUS_US_PLAN_TRIGGER = 6,
    FI_PMBUS_US_PLAN_LEASE = 7
};

struct fi_pmbus_us_plan
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_event events[FI_PMBUS_US_MAX_EVENTS];
    uint32_t count;
    uint32_t trigger_due_us;
    uint32_t command_window_us;
    uint16_t nominal_code;
};

enum fi_pmbus_us_plan_result fi_pmbus_us_compile(struct fi_pmbus_us_plan *plan,
                                                 const struct fi_pmbus_us_profile *profile,
                                                 const struct fi_pmbus_us_train *train);

enum fi_pmbus_us_bus_result
{
    FI_PMBUS_US_BUS_OK = 0,
    FI_PMBUS_US_BUS_NACK = 1,
    FI_PMBUS_US_BUS_TIMEOUT = 2,
    FI_PMBUS_US_BUS_FAULT = 3
};

/* Callbacks must be bounded and use exclusive ownership of the target bus.
   read_command performs a repeated-START VOUT_COMMAND read and returns two
   bytes, plus PEC when profile.vid.use_pec is set. Trigger callback is only
   used for a controlled trigger. The clock must be a monotonic 32-bit us
   counter with less than 2^31 us between calls. */
struct fi_pmbus_us_io
{
    void *context;
    uint32_t (*now_us)(void *context);
    enum fi_pmbus_us_bus_result (*write)(void *context, uint8_t address_7bit, const uint8_t *bytes,
                                         uint32_t length);
    enum fi_pmbus_us_bus_result (*read_command)(void *context, uint8_t address_7bit,
                                                uint8_t command, uint8_t *bytes, uint32_t length);
    int (*release_trigger)(void *context);
};

enum fi_pmbus_us_phase
{
    FI_PMBUS_US_EMPTY = 0,
    FI_PMBUS_US_READY = 1,
    FI_PMBUS_US_CAPTURED = 2,
    FI_PMBUS_US_ACTIVE = 3,
    FI_PMBUS_US_FINAL_VERIFY = 4,
    FI_PMBUS_US_RESTORE_WRITE = 5,
    FI_PMBUS_US_RESTORE_VERIFY = 6,
    FI_PMBUS_US_COMPLETE = 7,
    FI_PMBUS_US_ABORTED = 8,
    FI_PMBUS_US_RESTORE_FAULT = 9
};

enum fi_pmbus_us_cause
{
    FI_PMBUS_US_CAUSE_NONE = 0,
    FI_PMBUS_US_CAUSE_BUS = 1,
    FI_PMBUS_US_CAUSE_TIMING = 2,
    FI_PMBUS_US_CAUSE_READBACK = 3,
    FI_PMBUS_US_CAUSE_CANCEL = 4,
    FI_PMBUS_US_CAUSE_LEASE = 5,
    FI_PMBUS_US_CAUSE_RESTORE_DEADLINE = 6,
    FI_PMBUS_US_CAUSE_TRIGGER_UNCERTAIN = 7,
    FI_PMBUS_US_CAUSE_INVALID_STATE = 8
};

enum fi_pmbus_us_step
{
    FI_PMBUS_US_WAIT = 0,
    FI_PMBUS_US_EVENT_WRITTEN = 1,
    FI_PMBUS_US_TRIGGER_RELEASED = 2,
    FI_PMBUS_US_COMMAND_VERIFIED = 3,
    FI_PMBUS_US_ABORT_REGISTER_RESTORED = 4,
    FI_PMBUS_US_ABORT_UNTOUCHED = 5,
    FI_PMBUS_US_RESTORE_UNVERIFIED = 6,
    FI_PMBUS_US_REFUSED = 7,
    FI_PMBUS_US_ABORT_TRIGGER_UNCERTAIN = 8
};

struct fi_pmbus_us_measurement
{
    uint32_t event_index;
    uint32_t requested_start_us;
    uint32_t callback_enter_us;
    uint32_t callback_return_us;
    enum fi_pmbus_us_bus_result bus_result;
};

struct fi_pmbus_us_executor
{
    struct fi_pmbus_us_plan plan;
    struct fi_pmbus_us_io io;
    uint32_t origin_us;
    uint32_t admitted_address_7bit;
    uint32_t baseline_captured_us;
    uint32_t last_elapsed_us;
    uint32_t restore_started_us;
    uint32_t restore_tries;
    uint32_t next_event;
    uint32_t touched;
    uint32_t trigger_attempted;
    uint32_t trigger_released;
    uint16_t baseline_code;
    enum fi_pmbus_us_phase phase;
    enum fi_pmbus_us_cause cause;
    enum fi_pmbus_us_cause restore_cause;
    enum fi_pmbus_us_bus_result last_bus_result;
    struct fi_pmbus_us_measurement last_measurement;
};

/* Zero-initialize the executor before its one and only prepare. The object
   cannot be reused after a physical attempt or a failed restore.
   prepare/capture/start are distinct so reads do not shift an observed
   trigger's time origin. Capture requires VOUT_COMMAND at the profiled
   nominal code; no write occurs. A separate profile guard is needed for
   mode/unlock registers, and a rail probe is needed for physical evidence. */
enum fi_pmbus_us_plan_result fi_pmbus_us_prepare(struct fi_pmbus_us_executor *executor,
                                                 const struct fi_pmbus_us_profile *profile,
                                                 const struct fi_pmbus_us_train *train,
                                                 const struct fi_pmbus_us_io *io);
int fi_pmbus_us_capture(struct fi_pmbus_us_executor *executor);
int fi_pmbus_us_start(struct fi_pmbus_us_executor *executor, uint32_t origin_us);
enum fi_pmbus_us_step fi_pmbus_us_poll(struct fi_pmbus_us_executor *executor);
enum fi_pmbus_us_step fi_pmbus_us_cancel(struct fi_pmbus_us_executor *executor);

#endif
