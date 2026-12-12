#ifndef BOARD_A_FAULT_FI_PMBUS_BOARD_A_PORT_H
#define BOARD_A_FAULT_FI_PMBUS_BOARD_A_PORT_H

#include "fi_pmbus_board_a_clock.h"
#include "fi_pmbus_us.h"
#include "fi_stm32_i2c1.h"

#include <stdint.h>

enum fi_pmbus_board_a_port_result
{
    FI_PMBUS_BOARD_A_PORT_OK = 0,
    FI_PMBUS_BOARD_A_PORT_NULL = 1,
    FI_PMBUS_BOARD_A_PORT_PLAN = 2,
    FI_PMBUS_BOARD_A_PORT_NO_BUS = 3,
    FI_PMBUS_BOARD_A_PORT_CLOCK = 4,
    FI_PMBUS_BOARD_A_PORT_READBACK = 5,
    FI_PMBUS_BOARD_A_PORT_STATE = 6,
    FI_PMBUS_BOARD_A_PORT_UNQUALIFIED = 7
};

/* Explicit physical-run authorization, supplied only after target-specific
   engineering review. A simulated dry-run profile does not satisfy it. */
struct fi_pmbus_board_a_target_qualification
{
    uint32_t bus_wired_to_target;
    uint32_t vout_command_mode_verified;
    uint32_t voltage_envelope_measured;
    uint32_t command_timing_measured;
    uint32_t independent_rail_probe_ready;
};

struct fi_pmbus_board_a_port
{
    struct fi_i2c1_bus *bus;
    struct fi_pmbus_board_a_clock *clock;
    struct fi_mp2888b_vid_profile vid;
    void *trigger_context;
    int (*release_trigger)(void *context);
    uint16_t nominal_code;
    uint16_t last_code;
    uint16_t approved_codes[2];
    uint8_t approved_frames[3][4];
    uint32_t approved_count;
    uint32_t command_length;
    uint32_t maximum_step_codes;
    uint32_t read_worst_us;
    uint32_t write_worst_us;
    uint32_t state;
    uint32_t uncertain;
    uint32_t restore_only;
    uint32_t reads;
    uint32_t writes;
    uint32_t denied;
    enum fi_i2c1_status last_i2c_status;
};

/* Pure simulation. It does not initialize I2C1, configure PA15/PB7, or
   authorize a physical run. It also checks that direct nominal restoration
   is inside the target's maximum step from every planned command code. */
enum fi_pmbus_us_plan_result fi_pmbus_board_a_dry_run(struct fi_pmbus_us_plan *plan,
                                                      const struct fi_pmbus_us_profile *profile,
                                                      const struct fi_pmbus_us_train *train);

/* The bus must have been opened separately with measured TIMINGR and bounded
   poll budget. No active I2C transfer occurs until probe_nominal. A dry-run
   plan or a profile alone cannot enable writes. Zero-initialize before use. */
enum fi_pmbus_board_a_port_result
fi_pmbus_board_a_port_prepare(struct fi_pmbus_board_a_port *port, struct fi_i2c1_bus *bus,
                              struct fi_pmbus_board_a_clock *clock,
                              const struct fi_pmbus_us_plan *plan,
                              const struct fi_pmbus_board_a_target_qualification *qualification);

/* One read-only VOUT_COMMAND transaction with optional PEC. The returned
   code must equal the profile's nominal code. Only success enables bind_io. */
enum fi_pmbus_board_a_port_result
fi_pmbus_board_a_port_probe_nominal(struct fi_pmbus_board_a_port *port);

/* io is only for fi_pmbus_tick_runtime; the plain us executor cannot provide
   accurate microsecond write timing with this physical transport. A NULL
   trigger callback is valid for an externally observed trigger. */
enum fi_pmbus_board_a_port_result
fi_pmbus_board_a_port_bind_io(struct fi_pmbus_board_a_port *port, struct fi_pmbus_us_io *io,
                              int (*release_trigger)(void *context), void *trigger_context);

/* A rail monitor, lease, or operator stop can latch this at any time. It
   blocks all further nonnominal commands while leaving nominal restoration
   available. Discard the port object after the attempt; this latch cannot
   be cleared in place. */
void fi_pmbus_board_a_port_restore_only(struct fi_pmbus_board_a_port *port);

#endif
