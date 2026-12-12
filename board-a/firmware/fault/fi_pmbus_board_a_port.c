#include "fi_pmbus_board_a_port.h"

#include <stddef.h>
#include <stdint.h>

#define FI_PMBUS_BOARD_A_PORT_PREPARED 1u
#define FI_PMBUS_BOARD_A_PORT_PROBED 2u
#define FI_PMBUS_BOARD_A_PORT_TICKS_PER_US 170u

static enum fi_pmbus_us_bus_result fi_pmbus_board_a_map_bus(enum fi_i2c1_status status)
{
    if (status == FI_I2C1_OK)
    {
        return FI_PMBUS_US_BUS_OK;
    }
    if (status == FI_I2C1_NACK)
    {
        return FI_PMBUS_US_BUS_NACK;
    }
    if (status == FI_I2C1_TIMEOUT)
    {
        return FI_PMBUS_US_BUS_TIMEOUT;
    }
    return FI_PMBUS_US_BUS_FAULT;
}

static int fi_pmbus_board_a_elapsed_ok(const struct fi_pmbus_board_a_clock_sample *before,
                                       const struct fi_pmbus_board_a_clock_sample *after,
                                       uint32_t maximum_us)
{
    return (after->ticks >= before->ticks) &&
           ((after->ticks - before->ticks) <=
            ((uint64_t)maximum_us) * FI_PMBUS_BOARD_A_PORT_TICKS_PER_US);
}

enum fi_pmbus_us_plan_result fi_pmbus_board_a_dry_run(struct fi_pmbus_us_plan *plan,
                                                      const struct fi_pmbus_us_profile *profile,
                                                      const struct fi_pmbus_us_train *train)
{
    enum fi_pmbus_us_plan_result result;
    uint32_t index;

    result = fi_pmbus_us_compile(plan, profile, train);
    if (result != FI_PMBUS_US_PLAN_OK)
    {
        return result;
    }
    for (index = 0u; index < plan->count; ++index)
    {
        if (fi_mp2888b_vid_check_step(&plan->profile.vid, plan->events[index].code,
                                      plan->nominal_code) != FI_MP2888B_VID_OK)
        {
            return FI_PMBUS_US_PLAN_STEP;
        }
    }
    return FI_PMBUS_US_PLAN_OK;
}

enum fi_pmbus_board_a_port_result
fi_pmbus_board_a_port_prepare(struct fi_pmbus_board_a_port *port, struct fi_i2c1_bus *bus,
                              struct fi_pmbus_board_a_clock *clock,
                              const struct fi_pmbus_us_plan *plan,
                              const struct fi_pmbus_board_a_target_qualification *qualification)
{
    struct fi_pmbus_board_a_clock_sample sample;
    uint16_t nominal_code;
    uint32_t actual_uv;
    uint32_t index;
    uint32_t approved_count;
    uint32_t frame_length;
    uint16_t approved_codes[2];
    uint16_t frame_code;

    if ((port == NULL) || (clock == NULL) || (plan == NULL))
    {
        return FI_PMBUS_BOARD_A_PORT_NULL;
    }
    if (port->state != 0u)
    {
        return FI_PMBUS_BOARD_A_PORT_STATE;
    }
    if ((plan->count == 0u) || (plan->count > FI_PMBUS_US_MAX_EVENTS) ||
        (fi_mp2888b_vid_validate(&plan->profile.vid) != FI_MP2888B_VID_OK) ||
        (fi_mp2888b_vid_from_mv(&plan->profile.vid, plan->profile.vid.nominal_mv, &nominal_code,
                                &actual_uv) != FI_MP2888B_VID_OK) ||
        (nominal_code != plan->nominal_code) || (plan->profile.read_worst_us == 0u) ||
        (plan->profile.write_worst_us == 0u))
    {
        return FI_PMBUS_BOARD_A_PORT_PLAN;
    }
    approved_count = 0u;
    approved_codes[0] = nominal_code;
    approved_codes[1] = nominal_code;
    for (index = 0u; index < plan->count; ++index)
    {
        if ((fi_mp2888b_vid_to_uv(&plan->profile.vid, plan->events[index].code, &actual_uv) !=
             FI_MP2888B_VID_OK) ||
            (fi_mp2888b_vid_check_step(&plan->profile.vid, plan->events[index].code,
                                       nominal_code) != FI_MP2888B_VID_OK))
        {
            return FI_PMBUS_BOARD_A_PORT_PLAN;
        }
        if ((plan->events[index].code != nominal_code) &&
            ((approved_count == 0u) || (plan->events[index].code != approved_codes[0])) &&
            ((approved_count < 2u) || (plan->events[index].code != approved_codes[1])))
        {
            if (approved_count >= 2u)
            {
                return FI_PMBUS_BOARD_A_PORT_PLAN;
            }
            approved_codes[approved_count] = plan->events[index].code;
            approved_count++;
        }
    }
    if ((qualification == NULL) || (qualification->bus_wired_to_target != 1u) ||
        (qualification->vout_command_mode_verified != 1u) ||
        (qualification->voltage_envelope_measured != 1u) ||
        (qualification->command_timing_measured != 1u) ||
        (qualification->independent_rail_probe_ready != 1u))
    {
        return FI_PMBUS_BOARD_A_PORT_UNQUALIFIED;
    }
    if ((bus == NULL) || (bus->active == 0u))
    {
        return FI_PMBUS_BOARD_A_PORT_NO_BUS;
    }
    if (fi_pmbus_board_a_clock_sample(clock, &sample) != FI_PMBUS_BOARD_A_CLOCK_OK)
    {
        return FI_PMBUS_BOARD_A_PORT_CLOCK;
    }
    port->bus = bus;
    port->clock = clock;
    port->vid = plan->profile.vid;
    port->nominal_code = nominal_code;
    port->last_code = nominal_code;
    port->approved_codes[0] = approved_codes[0];
    port->approved_codes[1] = approved_codes[1];
    port->approved_count = approved_count;
    port->command_length = port->vid.use_pec != 0u ? 4u : 3u;
    port->maximum_step_codes = (port->vid.maximum_step_mv * 1000u) / FI_MP2888B_UV_PER_CODE;
    for (index = 0u; index <= approved_count; ++index)
    {
        frame_code = index == 0u ? nominal_code : approved_codes[index - 1u];
        if ((fi_mp2888b_vid_write_command(&port->vid, frame_code, port->approved_frames[index],
                                          &frame_length) != FI_MP2888B_VID_OK) ||
            (frame_length != port->command_length))
        {
            return FI_PMBUS_BOARD_A_PORT_PLAN;
        }
    }
    port->read_worst_us = plan->profile.read_worst_us;
    port->write_worst_us = plan->profile.write_worst_us;
    port->trigger_context = NULL;
    port->release_trigger = NULL;
    port->uncertain = 0u;
    port->restore_only = 0u;
    port->reads = 0u;
    port->writes = 0u;
    port->denied = 0u;
    port->last_i2c_status = FI_I2C1_OK;
    port->state = FI_PMBUS_BOARD_A_PORT_PREPARED;
    return FI_PMBUS_BOARD_A_PORT_OK;
}

enum fi_pmbus_board_a_port_result
fi_pmbus_board_a_port_probe_nominal(struct fi_pmbus_board_a_port *port)
{
    struct fi_pmbus_board_a_clock_sample before;
    struct fi_pmbus_board_a_clock_sample after;
    struct fi_i2c1_register target;
    enum fi_i2c1_status status;
    uint8_t bytes[3];
    uint32_t length;
    uint32_t actual_uv;
    uint16_t code;

    if (port == NULL)
    {
        return FI_PMBUS_BOARD_A_PORT_NULL;
    }
    if (port->state != FI_PMBUS_BOARD_A_PORT_PREPARED)
    {
        return FI_PMBUS_BOARD_A_PORT_STATE;
    }
    if ((port->bus->active == 0u) ||
        (fi_pmbus_board_a_clock_sample(port->clock, &before) != FI_PMBUS_BOARD_A_CLOCK_OK))
    {
        return FI_PMBUS_BOARD_A_PORT_CLOCK;
    }
    target.address_7bit = (uint8_t)port->vid.address_7bit;
    target.command = (uint8_t)FI_MP2888B_VOUT_COMMAND;
    length = port->vid.use_pec != 0u ? 3u : 2u;
    status = fi_stm32_i2c1_read_register(port->bus, &target, bytes, length);
    port->last_i2c_status = status;
    port->reads++;
    if ((fi_pmbus_board_a_clock_sample(port->clock, &after) != FI_PMBUS_BOARD_A_CLOCK_OK) ||
        (fi_pmbus_board_a_elapsed_ok(&before, &after, port->read_worst_us) == 0))
    {
        return FI_PMBUS_BOARD_A_PORT_CLOCK;
    }
    if ((status != FI_I2C1_OK) ||
        (fi_mp2888b_vid_check_command_read(&port->vid, bytes, length, &code, &actual_uv) !=
         FI_MP2888B_VID_OK) ||
        (code != port->nominal_code))
    {
        return FI_PMBUS_BOARD_A_PORT_READBACK;
    }
    port->state = FI_PMBUS_BOARD_A_PORT_PROBED;
    return FI_PMBUS_BOARD_A_PORT_OK;
}

static enum fi_pmbus_us_bus_result fi_pmbus_board_a_port_write(void *context, uint8_t address_7bit,
                                                               const uint8_t *bytes,
                                                               uint32_t length)
{
    struct fi_pmbus_board_a_port *port;
    struct fi_pmbus_board_a_clock_sample before;
    struct fi_pmbus_board_a_clock_sample after;
    enum fi_i2c1_status status;
    uint32_t index;
    uint32_t frame_slot;
    uint32_t distance_codes;
    uint16_t code;
    int clock_ok;

    port = (struct fi_pmbus_board_a_port *)context;
    if ((port == NULL) || (bytes == NULL) || (port->state != FI_PMBUS_BOARD_A_PORT_PROBED) ||
        (port->bus->active == 0u) || (address_7bit != port->vid.address_7bit) ||
        (length != port->command_length) || (bytes[0] != FI_MP2888B_VOUT_COMMAND))
    {
        if (port != NULL)
        {
            port->denied++;
        }
        return FI_PMBUS_US_BUS_FAULT;
    }
    code = (uint16_t)(((uint32_t)bytes[2] << 8u) | (uint32_t)bytes[1]);
    frame_slot = 0u;
    if (code != port->nominal_code)
    {
        if ((port->approved_count > 0u) && (code == port->approved_codes[0]))
        {
            frame_slot = 1u;
        }
        else if ((port->approved_count > 1u) && (code == port->approved_codes[1]))
        {
            frame_slot = 2u;
        }
        else
        {
            port->denied++;
            return FI_PMBUS_US_BUS_FAULT;
        }
    }
    for (index = 0u; index < length; ++index)
    {
        if (port->approved_frames[frame_slot][index] != bytes[index])
        {
            port->denied++;
            return FI_PMBUS_US_BUS_FAULT;
        }
    }
    distance_codes =
        (uint32_t)(code > port->last_code ? code - port->last_code : port->last_code - code);
    if ((code != port->nominal_code) && ((port->uncertain != 0u) || (port->restore_only != 0u) ||
                                         (distance_codes > port->maximum_step_codes)))
    {
        port->denied++;
        return FI_PMBUS_US_BUS_FAULT;
    }
    clock_ok = fi_pmbus_board_a_clock_sample(port->clock, &before) == FI_PMBUS_BOARD_A_CLOCK_OK;
    if ((clock_ok == 0) && (code != port->nominal_code))
    {
        port->denied++;
        return FI_PMBUS_US_BUS_FAULT;
    }
    status = fi_stm32_i2c1_write(port->bus, address_7bit, bytes, length);
    port->last_i2c_status = status;
    port->writes++;
    if (clock_ok != 0)
    {
        if ((fi_pmbus_board_a_clock_sample(port->clock, &after) != FI_PMBUS_BOARD_A_CLOCK_OK) ||
            (fi_pmbus_board_a_elapsed_ok(&before, &after, port->write_worst_us) == 0))
        {
            port->uncertain = 1u;
            return FI_PMBUS_US_BUS_TIMEOUT;
        }
    }
    if (status != FI_I2C1_OK)
    {
        port->uncertain = 1u;
        return fi_pmbus_board_a_map_bus(status);
    }
    port->last_code = code;
    if (code == port->nominal_code)
    {
        port->uncertain = 0u;
    }
    return FI_PMBUS_US_BUS_OK;
}

static enum fi_pmbus_us_bus_result fi_pmbus_board_a_port_read(void *context, uint8_t address_7bit,
                                                              uint8_t command, uint8_t *bytes,
                                                              uint32_t length)
{
    struct fi_pmbus_board_a_port *port;
    struct fi_i2c1_register target;
    enum fi_i2c1_status status;

    port = (struct fi_pmbus_board_a_port *)context;
    if ((port == NULL) || (bytes == NULL) || (port->state != FI_PMBUS_BOARD_A_PORT_PROBED) ||
        (port->bus->active == 0u) || (address_7bit != port->vid.address_7bit) ||
        (command != FI_MP2888B_VOUT_COMMAND) || (length != (port->vid.use_pec != 0u ? 3u : 2u)))
    {
        if (port != NULL)
        {
            port->denied++;
        }
        return FI_PMBUS_US_BUS_FAULT;
    }
    target.address_7bit = address_7bit;
    target.command = command;
    status = fi_stm32_i2c1_read_register(port->bus, &target, bytes, length);
    port->last_i2c_status = status;
    port->reads++;
    return fi_pmbus_board_a_map_bus(status);
}

static int fi_pmbus_board_a_port_trigger(void *context)
{
    struct fi_pmbus_board_a_port *port;

    port = (struct fi_pmbus_board_a_port *)context;
    if ((port == NULL) || (port->state != FI_PMBUS_BOARD_A_PORT_PROBED) ||
        (port->release_trigger == NULL) || (port->clock->fault != 0u))
    {
        return 0;
    }
    return port->release_trigger(port->trigger_context);
}

static uint32_t fi_pmbus_board_a_port_now_us(void *context)
{
    struct fi_pmbus_board_a_port *port;

    port = (struct fi_pmbus_board_a_port *)context;
    return fi_pmbus_board_a_clock_now_us(port->clock);
}

enum fi_pmbus_board_a_port_result
fi_pmbus_board_a_port_bind_io(struct fi_pmbus_board_a_port *port, struct fi_pmbus_us_io *io,
                              int (*release_trigger)(void *context), void *trigger_context)
{
    if (io == NULL)
    {
        return FI_PMBUS_BOARD_A_PORT_NULL;
    }
    io->context = NULL;
    io->now_us = NULL;
    io->write = NULL;
    io->read_command = NULL;
    io->release_trigger = NULL;
    if (port == NULL)
    {
        return FI_PMBUS_BOARD_A_PORT_NULL;
    }
    if (port->state != FI_PMBUS_BOARD_A_PORT_PROBED)
    {
        return FI_PMBUS_BOARD_A_PORT_STATE;
    }
    port->release_trigger = release_trigger;
    port->trigger_context = trigger_context;
    io->context = port;
    io->now_us = fi_pmbus_board_a_port_now_us;
    io->write = fi_pmbus_board_a_port_write;
    io->read_command = fi_pmbus_board_a_port_read;
    if (release_trigger != NULL)
    {
        io->release_trigger = fi_pmbus_board_a_port_trigger;
    }
    return FI_PMBUS_BOARD_A_PORT_OK;
}

void fi_pmbus_board_a_port_restore_only(struct fi_pmbus_board_a_port *port)
{
    if (port != NULL)
    {
        port->restore_only = 1u;
    }
}
