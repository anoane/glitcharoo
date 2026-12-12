#ifndef BOARD_A_FAULT_FI_PMBUS_RUNTIME_H
#define BOARD_A_FAULT_FI_PMBUS_RUNTIME_H

/* Legacy generic LINEAR16 foreground adapter. Its millisecond poll gap is
   local to this source-only path; the installed Board A image has no PMBus
   loop, and fi_pmbus_us is the separate microsecond command core. */
#include "fi_pmbus_actuator.h"

#include <stdint.h>

#define FI_PMBR_MAX_POLL_GAP_MS 50u

enum fi_pmbr_status
{
    FI_PMBR_RUNNING = 0,
    FI_PMBR_DONE = 1,
    FI_PMBR_MATCHED = 2,
    FI_PMBR_FAILED = 3,
    FI_PMBR_RESTORE_UNVERIFIED = 4,
    FI_PMBR_REFUSED = 5
};

enum fi_pmbr_event_kind
{
    FI_PMBR_EVENT_BEGIN = 1,
    FI_PMBR_EVENT_TRANSITION = 2,
    FI_PMBR_EVENT_TERMINAL = 3
};

struct fi_pmbr_event
{
    uint32_t sequence;
    uint32_t now_ms;
    uint32_t kind;
    uint32_t candidate_index;
    uint32_t repeat_index;
    uint32_t point_index;
    uint32_t attempts_started;
    uint32_t verified_setpoints;
    uint32_t expected_mv;
    uint32_t touched;
    uint32_t restore_verified;
    enum fi_pmba_phase phase;
    enum fi_pmba_result result;
    enum fi_pmba_result cause;
    enum fi_i2c1_status bus_status;
};

/* A value of exactly 1 permits operation. Any other value requests a
   bounded nominal restore. This callback must sample an independent guard,
   be nonblocking, and remain callable during an I2C failure. */
struct fi_pmbr_guard
{
    void *context;
    int (*permitted)(void *context);
};

/* The append callback must complete promptly and retain each accepted
   transition. A failed append requests cancel and latches log_failed. */
struct fi_pmbr_log
{
    void *context;
    int (*append)(void *context, const struct fi_pmbr_event *event);
};

struct fi_pmbr_timing
{
    uint32_t maximum_poll_gap_ms;
    uint32_t now_ms;
};

struct fi_pmbr_runtime
{
    struct fi_pmba_actuator actuator;
    struct fi_pmbr_guard guard;
    struct fi_pmbr_log log;
    uint32_t maximum_poll_gap_ms;
    uint32_t last_poll_ms;
    uint32_t next_sequence;
    uint32_t active;
    uint32_t guard_lost;
    uint32_t poll_late;
    uint32_t log_failed;
    enum fi_pmba_phase last_phase;
    enum fi_pmba_result last_result;
    uint32_t last_attempts;
    uint32_t last_verified_setpoints;
    uint32_t last_touched;
    uint32_t last_restore_verified;
};

/* Zero-initialize before the first begin. Begin performs no I2C operation.
   A target-specific, validated profile and a durable log are mandatory. */
enum fi_pmbr_status fi_pmbr_begin(struct fi_pmbr_runtime *runtime,
                                  const struct fi_pmba_target_profile *profile,
                                  const struct fi_pmba_plan *plan, const struct fi_pmba_bus *bus,
                                  const struct fi_pmba_stop *stop,
                                  const struct fi_pmbr_guard *guard, const struct fi_pmbr_log *log,
                                  const struct fi_pmbr_timing *timing);

/* Call from a regularly scheduled foreground loop, including after cancel
   or a failure, until terminal. The underlying core uses at most one bus
   transaction per call. Firmware must keep polling through restore. */
enum fi_pmbr_status fi_pmbr_poll(struct fi_pmbr_runtime *runtime, uint32_t now_ms);
void fi_pmbr_request_cancel(struct fi_pmbr_runtime *runtime);

#endif
