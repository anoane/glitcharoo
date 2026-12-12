#include "fi_pmbus_board_a_port.h"
#include "fi_pmbus_tick_runtime.h"
#include "fi_pmbus.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct fake_target
{
    uint64_t ticks;
    uint32_t reads;
    uint32_t writes;
    uint32_t nack_read;
    uint32_t nack_write;
    uint32_t stopped_cycles;
    uint16_t code;
};

static struct fake_target *target_owner;

static uint32_t fake_millis(void *context)
{
    struct fake_target *target;

    target = (struct fake_target *)context;
    return (uint32_t)(target->ticks / FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS);
}

static uint32_t fake_cycles(void *context)
{
    struct fake_target *target;

    target = (struct fake_target *)context;
    return target->stopped_cycles != 0u ? 0u : (uint32_t)target->ticks;
}

static int fake_enabled(void *context)
{
    (void)context;
    return 1;
}

enum fi_i2c1_status fi_stm32_i2c1_read_register(struct fi_i2c1_bus *bus,
                                                const struct fi_i2c1_register *register_target,
                                                uint8_t *bytes, uint32_t length)
{
    struct fake_target *target;
    uint8_t pec_input[5];

    target = target_owner;
    assert(bus != NULL && bus->active != 0u);
    assert(register_target->address_7bit == 0x25u);
    assert(register_target->command == FI_MP2888B_VOUT_COMMAND);
    assert((length == 2u) || (length == 3u));
    target->reads++;
    target->ticks += 170u * 5u;
    if (target->nack_read != 0u)
    {
        return FI_I2C1_NACK;
    }
    bytes[0] = (uint8_t)(target->code & 0xFFu);
    bytes[1] = (uint8_t)(target->code >> 8u);
    if (length == 3u)
    {
        pec_input[0] = (uint8_t)(register_target->address_7bit << 1u);
        pec_input[1] = register_target->command;
        pec_input[2] = (uint8_t)((((uint32_t)register_target->address_7bit) << 1u) | 1u);
        pec_input[3] = bytes[0];
        pec_input[4] = bytes[1];
        bytes[2] = fi_pmbus_pec(pec_input, 5u);
    }
    return FI_I2C1_OK;
}

enum fi_i2c1_status fi_stm32_i2c1_write(struct fi_i2c1_bus *bus, uint8_t address_7bit,
                                        const uint8_t *bytes, uint32_t length)
{
    struct fake_target *target;
    uint8_t pec_input[4];

    target = target_owner;
    assert(bus != NULL && bus->active != 0u);
    assert(address_7bit == 0x25u);
    assert(bytes[0] == FI_MP2888B_VOUT_COMMAND);
    assert((length == 3u) || (length == 4u));
    if (length == 4u)
    {
        pec_input[0] = (uint8_t)(address_7bit << 1u);
        pec_input[1] = bytes[0];
        pec_input[2] = bytes[1];
        pec_input[3] = bytes[2];
        assert(bytes[3] == fi_pmbus_pec(pec_input, 4u));
    }
    target->writes++;
    target->ticks += 170u * 10u;
    target->code = (uint16_t)(((uint16_t)bytes[2] << 8u) | bytes[1]);
    if (target->nack_write != 0u)
    {
        target->nack_write = 0u;
        return FI_I2C1_NACK;
    }
    return FI_I2C1_OK;
}

static void fixture(struct fake_target *target, struct fi_i2c1_bus *bus,
                    struct fi_pmbus_board_a_clock *clock,
                    struct fi_pmbus_board_a_clock_source *source,
                    struct fi_pmbus_board_a_port *port, struct fi_pmbus_us_profile *profile,
                    struct fi_pmbus_us_train *train, struct fi_pmbus_us_plan *plan)
{
    (void)memset(target, 0, sizeof(*target));
    (void)memset(bus, 0, sizeof(*bus));
    (void)memset(clock, 0, sizeof(*clock));
    (void)memset(source, 0, sizeof(*source));
    (void)memset(port, 0, sizeof(*port));
    (void)memset(profile, 0, sizeof(*profile));
    (void)memset(train, 0, sizeof(*train));
    (void)memset(plan, 0, sizeof(*plan));
    target_owner = target;
    target->code = 96u;
    source->context = target;
    source->millis = fake_millis;
    source->cycles = fake_cycles;
    source->cycles_enabled = fake_enabled;
    profile->vid.address_7bit = 0x25u;
    profile->vid.minimum_mv = 300u;
    profile->vid.nominal_mv = 600u;
    profile->vid.maximum_mv = 900u;
    profile->vid.maximum_step_mv = 100u;
    profile->vid.maximum_quantization_error_uv = 3125u;
    profile->write_worst_us = 40u;
    profile->read_worst_us = 40u;
    profile->trigger_worst_us = 2u;
    profile->maximum_lateness_us = 5u;
    profile->maximum_preflight_age_us = 1000u;
    profile->rail_lag_max_us = 30u;
    profile->trigger_guard_us = 5u;
    profile->maximum_window_us = 10000u;
    profile->active_lease_us = 10000u;
    profile->restore_deadline_us = 1000u;
    profile->restore_attempts = 2u;
    train->v_dip_mv = 500u;
    train->v_restore_mv = 600u;
    train->t_dip_us = 100;
    train->pulse_width_us = 100u;
    train->pulse_count = 1u;
    train->burst_count = 1u;
    train->final_nominal_gap_us = 50u;
    assert(fi_pmbus_board_a_clock_init(clock, source) == FI_PMBUS_BOARD_A_CLOCK_OK);
    assert(fi_pmbus_board_a_dry_run(plan, profile, train) == FI_PMBUS_US_PLAN_OK);
}

static struct fi_pmbus_board_a_target_qualification qualified_target(void)
{
    struct fi_pmbus_board_a_target_qualification qualification;

    qualification.bus_wired_to_target = 1u;
    qualification.vout_command_mode_verified = 1u;
    qualification.voltage_envelope_measured = 1u;
    qualification.command_timing_measured = 1u;
    qualification.independent_rail_probe_ready = 1u;
    return qualification;
}

static void targetless_refuses(void)
{
    struct fake_target target;
    struct fi_i2c1_bus bus;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_port port;
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_plan plan;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_board_a_target_qualification qualification;

    fixture(&target, &bus, &clock, &source, &port, &profile, &train, &plan);
    assert(plan.count == 3u);
    assert(target.reads == 0u && target.writes == 0u);
    assert(fi_pmbus_board_a_port_prepare(&port, NULL, &clock, &plan, NULL) ==
           FI_PMBUS_BOARD_A_PORT_UNQUALIFIED);
    assert(fi_pmbus_board_a_port_prepare(&port, &bus, &clock, &plan, NULL) ==
           FI_PMBUS_BOARD_A_PORT_UNQUALIFIED);
    qualification = qualified_target();
    assert(fi_pmbus_board_a_port_prepare(&port, NULL, &clock, &plan, &qualification) ==
           FI_PMBUS_BOARD_A_PORT_NO_BUS);
    assert(fi_pmbus_board_a_port_prepare(&port, &bus, &clock, &plan, &qualification) ==
           FI_PMBUS_BOARD_A_PORT_NO_BUS);
    bus.active = 1u;
    assert(fi_pmbus_board_a_port_prepare(&port, &bus, &clock, &plan, NULL) ==
           FI_PMBUS_BOARD_A_PORT_UNQUALIFIED);
    assert(fi_pmbus_board_a_port_bind_io(&port, &io, NULL, NULL) == FI_PMBUS_BOARD_A_PORT_STATE);
    assert(io.write == NULL && io.read_command == NULL);
    assert(target.reads == 0u && target.writes == 0u);
}

static void probe_and_allowlisted_frames(void)
{
    struct fake_target target;
    struct fi_i2c1_bus bus;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_port port;
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_plan plan;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_board_a_target_qualification qualification;
    uint8_t frame[4];
    uint32_t length;

    fixture(&target, &bus, &clock, &source, &port, &profile, &train, &plan);
    bus.active = 1u;
    qualification = qualified_target();
    assert(fi_pmbus_board_a_port_prepare(&port, &bus, &clock, &plan, &qualification) ==
           FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_pmbus_board_a_port_bind_io(&port, &io, NULL, NULL) == FI_PMBUS_BOARD_A_PORT_STATE);
    target.nack_read = 1u;
    assert(fi_pmbus_board_a_port_probe_nominal(&port) == FI_PMBUS_BOARD_A_PORT_READBACK);
    target.nack_read = 0u;
    target.code = 95u;
    assert(fi_pmbus_board_a_port_probe_nominal(&port) == FI_PMBUS_BOARD_A_PORT_READBACK);
    target.code = 96u;
    assert(fi_pmbus_board_a_port_probe_nominal(&port) == FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_pmbus_board_a_port_bind_io(&port, &io, NULL, NULL) == FI_PMBUS_BOARD_A_PORT_OK);
    assert(io.now_us != NULL && io.write != NULL && io.read_command != NULL);
    assert(io.release_trigger == NULL);
    assert(io.now_us(io.context) == 15u);
    assert(io.read_command(io.context, 0x24u, FI_MP2888B_VOUT_COMMAND, frame, 2u) ==
           FI_PMBUS_US_BUS_FAULT);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 80u, frame, &length) == FI_MP2888B_VID_OK);
    assert(io.write(io.context, 0x24u, frame, length) == FI_PMBUS_US_BUS_FAULT);
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_OK);
    assert(target.code == 80u && target.writes == 1u);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 88u, frame, &length) == FI_MP2888B_VID_OK);
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_FAULT);
    assert(target.writes == 1u);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 96u, frame, &length) == FI_MP2888B_VID_OK);
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_OK);
    assert(target.code == 96u && target.writes == 2u);
    fi_pmbus_board_a_port_restore_only(&port);
    assert(port.restore_only == 1u);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 80u, frame, &length) == FI_MP2888B_VID_OK);
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_FAULT);
    assert(target.writes == 2u);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 96u, frame, &length) == FI_MP2888B_VID_OK);
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_OK);
    assert(port.restore_only == 1u);
}

static void uncertain_write_still_allows_nominal_restore(void)
{
    struct fake_target target;
    struct fi_i2c1_bus bus;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_port port;
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_plan plan;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_board_a_target_qualification qualification;
    uint8_t dip[4];
    uint8_t nominal[4];
    uint32_t length;

    fixture(&target, &bus, &clock, &source, &port, &profile, &train, &plan);
    bus.active = 1u;
    qualification = qualified_target();
    assert(fi_pmbus_board_a_port_prepare(&port, &bus, &clock, &plan, &qualification) ==
           FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_pmbus_board_a_port_probe_nominal(&port) == FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_pmbus_board_a_port_bind_io(&port, &io, NULL, NULL) == FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 80u, dip, &length) == FI_MP2888B_VID_OK);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 96u, nominal, &length) == FI_MP2888B_VID_OK);
    target.nack_write = 1u;
    assert(io.write(io.context, 0x25u, dip, length) == FI_PMBUS_US_BUS_NACK);
    assert(port.uncertain == 1u);
    assert(io.write(io.context, 0x25u, dip, length) == FI_PMBUS_US_BUS_FAULT);
    assert(io.write(io.context, 0x25u, nominal, length) == FI_PMBUS_US_BUS_OK);
    assert(port.uncertain == 0u && target.code == 96u);
    target.stopped_cycles = 1u;
    target.ticks += FI_PMBUS_BOARD_A_CLOCK_TICKS_PER_MS * 3u;
    assert(io.write(io.context, 0x25u, dip, length) == FI_PMBUS_US_BUS_FAULT);
    assert(io.write(io.context, 0x25u, nominal, length) == FI_PMBUS_US_BUS_OK);
}

static void prepared_pec_frames_and_second_code(void)
{
    struct fake_target target;
    struct fi_i2c1_bus bus;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_port port;
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_plan plan;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_board_a_target_qualification qualification;
    uint8_t frame[4];
    uint32_t length;

    fixture(&target, &bus, &clock, &source, &port, &profile, &train, &plan);
    profile.vid.use_pec = 1u;
    train.v_restore_mv = 550u;
    (void)memset(&plan, 0, sizeof(plan));
    assert(fi_pmbus_board_a_dry_run(&plan, &profile, &train) == FI_PMBUS_US_PLAN_OK);
    qualification = qualified_target();
    bus.active = 1u;
    assert(fi_pmbus_board_a_port_prepare(&port, &bus, &clock, &plan, &qualification) ==
           FI_PMBUS_BOARD_A_PORT_OK);
    assert(port.approved_count == 2u);
    assert(port.command_length == 4u);
    assert(port.maximum_step_codes == 16u);
    assert(fi_pmbus_board_a_port_probe_nominal(&port) == FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_pmbus_board_a_port_bind_io(&port, &io, NULL, NULL) == FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 80u, frame, &length) == FI_MP2888B_VID_OK);
    assert(length == 4u);
    frame[3] ^= 1u;
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_FAULT);
    assert(target.writes == 0u);
    frame[3] ^= 1u;
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_OK);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 88u, frame, &length) == FI_MP2888B_VID_OK);
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_OK);
    assert(fi_mp2888b_vid_write_command(&profile.vid, 96u, frame, &length) == FI_MP2888B_VID_OK);
    assert(io.write(io.context, 0x25u, frame, length) == FI_PMBUS_US_BUS_OK);
    assert(target.writes == 3u && target.code == 96u);
}

static void complete_tick_executor_path(void)
{
    struct fake_target target;
    struct fi_i2c1_bus bus;
    struct fi_pmbus_board_a_clock clock;
    struct fi_pmbus_board_a_clock_source source;
    struct fi_pmbus_board_a_port port;
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_plan plan;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_board_a_target_qualification qualification;
    struct fi_pmbus_tick_runtime runtime;
    struct fi_pmbus_tick_clock tick_clock;
    struct fi_pmbus_tick_origin origin;
    struct fi_pmbus_tick_offset fine;
    struct fi_pmbus_tick_quantize_request quantize;
    struct fi_pmbus_board_a_clock_sample sample;
    uint32_t polls;

    fixture(&target, &bus, &clock, &source, &port, &profile, &train, &plan);
    (void)memset(&runtime, 0, sizeof(runtime));
    bus.active = 1u;
    qualification = qualified_target();
    assert(fi_pmbus_board_a_port_prepare(&port, &bus, &clock, &plan, &qualification) ==
           FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_pmbus_board_a_port_probe_nominal(&port) == FI_PMBUS_BOARD_A_PORT_OK);
    assert(fi_pmbus_board_a_port_bind_io(&port, &io, NULL, NULL) == FI_PMBUS_BOARD_A_PORT_OK);
    quantize.requested_ps = 0;
    quantize.maximum_error_ps = 0u;
    assert(fi_pmbus_tick_quantize(&quantize, &fine) == FI_PMBUS_TICK_PLAN_OK);
    tick_clock.context = &clock;
    tick_clock.now_ticks = fi_pmbus_board_a_clock_now_ticks;
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &tick_clock) ==
           FI_PMBUS_TICK_RUNTIME_OK);
    assert(fi_pmbus_tick_runtime_capture(&runtime) == 1);
    assert(fi_pmbus_board_a_clock_sample(&clock, &sample) == FI_PMBUS_BOARD_A_CLOCK_OK);
    origin.coarse_us = sample.now_us;
    origin.ticks = sample.ticks;
    assert(fi_pmbus_tick_runtime_start(&runtime, &origin) == 1);
    polls = 0u;
    while ((runtime.executor.phase != FI_PMBUS_US_COMPLETE) &&
           (runtime.executor.phase != FI_PMBUS_US_ABORTED) &&
           (runtime.executor.phase != FI_PMBUS_US_RESTORE_FAULT) && (polls < 1000u))
    {
        (void)fi_pmbus_tick_runtime_poll(&runtime);
        target.ticks += 170u;
        polls++;
    }
    assert(runtime.executor.phase == FI_PMBUS_US_COMPLETE);
    assert(runtime.executor.next_event == plan.count);
    assert(target.code == 96u && target.writes == plan.count);
    assert(runtime.last_write_return_ticks >= runtime.last_write_enter_ticks);
}

int main(void)
{
    targetless_refuses();
    probe_and_allowlisted_frames();
    uncertain_write_still_allows_nominal_restore();
    prepared_pec_frames_and_second_code();
    complete_tick_executor_path();
    (void)puts("fi_pmbus_board_a_port tests passed");
    return 0;
}
