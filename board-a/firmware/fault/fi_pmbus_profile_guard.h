#ifndef BOARD_A_FAULT_FI_PMBUS_PROFILE_GUARD_H
#define BOARD_A_FAULT_FI_PMBUS_PROFILE_GUARD_H

#include <stdint.h>

#define FI_PMBUS_GUARD_MAX_REGISTERS 8u
#define FI_PMBUS_GUARD_MAX_RESTORE_ATTEMPTS 8u
#define FI_PMBUS_GUARD_MAX_RESTORE_MS 60000u
#define FI_PMBUS_GUARD_MAX_ACTIVE_MS 600000u
#define FI_PMBUS_GUARD_MAX_PRECHECK_GAP_MS 50u

/* The caller must provide an explicit, target-reviewed register allowlist.
   The guard never supplies MP2888B registers or voltage-control values. */
struct fi_pmbus_guard_register
{
    uint8_t command;
    uint8_t width;
    uint16_t override_value;
};

struct fi_pmbus_guard_config
{
    uint32_t address_7bit;
    uint32_t register_count;
    uint32_t restore_attempts;
    uint32_t restore_deadline_ms;
    uint32_t maximum_active_ms;
    uint32_t maximum_precheck_gap_ms;
    uint32_t use_pec;
    uint8_t restore_order[FI_PMBUS_GUARD_MAX_REGISTERS];
    struct fi_pmbus_guard_register registers[FI_PMBUS_GUARD_MAX_REGISTERS];
};

enum fi_pmbus_guard_bus_result
{
    FI_PMBUS_GUARD_BUS_OK = 0,
    FI_PMBUS_GUARD_BUS_NACK = 1,
    FI_PMBUS_GUARD_BUS_TIMEOUT = 2,
    FI_PMBUS_GUARD_BUS_FAULT = 3
};

/* write receives command + one/two data bytes and, when use_pec is set,
   a PEC byte. read_register must use a repeated START and return one/two data
   bytes, plus PEC when requested. Each callback needs a finite timeout. */
struct fi_pmbus_guard_bus
{
    void *context;
    enum fi_pmbus_guard_bus_result (*write)(void *context, uint8_t address_7bit,
                                            const uint8_t *frame, uint32_t length);
    enum fi_pmbus_guard_bus_result (*read_register)(void *context, uint8_t address_7bit,
                                                    uint8_t command, uint8_t *bytes,
                                                    uint32_t length);
};

enum fi_pmbus_guard_phase
{
    FI_PMBUS_GUARD_IDLE = 0,
    FI_PMBUS_GUARD_CAPTURE = 1,
    FI_PMBUS_GUARD_READY = 2,
    FI_PMBUS_GUARD_APPLY_PRECHECK = 3,
    FI_PMBUS_GUARD_APPLY_WRITE = 4,
    FI_PMBUS_GUARD_APPLY_VERIFY = 5,
    FI_PMBUS_GUARD_ACTIVE = 6,
    FI_PMBUS_GUARD_RESTORE_WRITE = 7,
    FI_PMBUS_GUARD_RESTORE_VERIFY = 8,
    FI_PMBUS_GUARD_RESTORED = 9,
    FI_PMBUS_GUARD_CAPTURE_FAULT = 10,
    FI_PMBUS_GUARD_RESTORE_FAULT = 11
};

enum fi_pmbus_guard_cause
{
    FI_PMBUS_GUARD_CAUSE_NONE = 0,
    FI_PMBUS_GUARD_CAUSE_BUS = 1,
    FI_PMBUS_GUARD_CAUSE_PEC = 2,
    FI_PMBUS_GUARD_CAUSE_READBACK = 3,
    FI_PMBUS_GUARD_CAUSE_CANCEL = 4,
    FI_PMBUS_GUARD_CAUSE_DEADLINE = 5,
    FI_PMBUS_GUARD_CAUSE_LEASE = 6,
    FI_PMBUS_GUARD_CAUSE_STALE_PRECHECK = 7,
    FI_PMBUS_GUARD_CAUSE_INVALID_STATE = 8
};

enum fi_pmbus_guard_result
{
    FI_PMBUS_GUARD_RUNNING = 0,
    FI_PMBUS_GUARD_SNAPSHOT_READY = 1,
    FI_PMBUS_GUARD_OVERRIDE_ACTIVE = 2,
    FI_PMBUS_GUARD_RESTORE_VERIFIED = 3,
    FI_PMBUS_GUARD_ABORT_RESTORED = 4,
    FI_PMBUS_GUARD_CAPTURE_FAILED = 5,
    FI_PMBUS_GUARD_RESTORE_UNVERIFIED = 6,
    FI_PMBUS_GUARD_REFUSED = 7
};

struct fi_pmbus_profile_guard
{
    struct fi_pmbus_guard_config config;
    struct fi_pmbus_guard_bus bus;
    uint32_t config_stamp;
    uint16_t snapshot[FI_PMBUS_GUARD_MAX_REGISTERS];
    uint8_t restore_tries[FI_PMBUS_GUARD_MAX_REGISTERS];
    uint32_t captured_mask;
    uint32_t selected_mask;
    uint32_t touched_mask;
    uint32_t applied_mask;
    uint32_t restore_verified_mask;
    uint32_t restore_failed_mask;
    uint32_t restore_started_ms;
    uint32_t active_started_ms;
    uint32_t precheck_at_ms;
    uint32_t next_index;
    enum fi_pmbus_guard_phase phase;
    enum fi_pmbus_guard_cause cause;
    enum fi_pmbus_guard_cause restore_cause;
    enum fi_pmbus_guard_bus_result last_bus_result;
};

/* Zero-initialize the guard before its one and only begin. Begin performs no
   bus transaction. It refuses to overwrite an active or failed snapshot. */
enum fi_pmbus_guard_result fi_pmbus_profile_guard_begin(struct fi_pmbus_profile_guard *guard,
                                                        const struct fi_pmbus_guard_config *config,
                                                        const struct fi_pmbus_guard_bus *bus);

/* Select a nonzero subset of the captured allowlist. It is copied once and
   cannot change while writes or restore are in progress. */
enum fi_pmbus_guard_result fi_pmbus_profile_guard_select(struct fi_pmbus_profile_guard *guard,
                                                         uint32_t selected_mask);

/* One call performs at most one PMBus transaction. Apply failure or an
   expired active lease starts bounded restore automatically. Keep polling. */
enum fi_pmbus_guard_result fi_pmbus_profile_guard_poll(struct fi_pmbus_profile_guard *guard,
                                                       uint32_t now_ms);

/* End a completed bounded action and restore the exact captured values.
   This is the only path that can report a normal verified restore. */
enum fi_pmbus_guard_result fi_pmbus_profile_guard_finish(struct fi_pmbus_profile_guard *guard,
                                                         uint32_t now_ms);

/* Cancel an action and restore the exact captured values. A verified restore
   after this call is classified as ABORT_RESTORED, even if already ACTIVE. */
enum fi_pmbus_guard_result
fi_pmbus_profile_guard_request_restore(struct fi_pmbus_profile_guard *guard, uint32_t now_ms);

#endif
