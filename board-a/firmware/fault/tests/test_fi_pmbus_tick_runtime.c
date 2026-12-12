#include "fi_pmbus_tick_runtime.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static enum fi_pmbus_tick_plan_result test_quantize(int32_t requested_ps, uint32_t maximum_error_ps,
                                                    struct fi_pmbus_tick_offset *offset)
{
    struct fi_pmbus_tick_quantize_request request;

    request.requested_ps = requested_ps;
    request.maximum_error_ps = maximum_error_ps;
    return fi_pmbus_tick_quantize(&request, offset);
}

static int test_start(struct fi_pmbus_tick_runtime *runtime, uint32_t coarse_us, uint64_t ticks)
{
    struct fi_pmbus_tick_origin origin;

    origin.coarse_us = coarse_us;
    origin.ticks = ticks;
    return fi_pmbus_tick_runtime_start(runtime, &origin);
}

struct fake_tick_bus
{
    uint64_t ticks;
    uint64_t write_duration_ticks;
    uint64_t read_duration_ticks;
    uint64_t trigger_duration_ticks;
    uint64_t first_write_tick;
    uint32_t advance_on_us_ticks;
    uint32_t write_count;
    uint32_t read_count;
    uint32_t trigger_count;
    uint16_t code;
};

static uint64_t fake_ticks(void *context)
{
    struct fake_tick_bus *bus;

    bus = (struct fake_tick_bus *)context;
    return bus->ticks;
}

static uint32_t fake_us(void *context)
{
    struct fake_tick_bus *bus;

    bus = (struct fake_tick_bus *)context;
    bus->ticks += bus->advance_on_us_ticks;
    bus->advance_on_us_ticks = 0u;
    return (uint32_t)(bus->ticks / FI_PMBUS_TICK_PLAN_TICKS_PER_US);
}

static enum fi_pmbus_us_bus_result fake_write(void *context, uint8_t address_7bit,
                                              const uint8_t *bytes, uint32_t length)
{
    struct fake_tick_bus *bus;

    bus = (struct fake_tick_bus *)context;
    assert(address_7bit == 0x25u);
    assert(bytes != NULL);
    assert(length == 3u);
    assert(bytes[0] == FI_MP2888B_VOUT_COMMAND);
    if (bus->write_count == 0u)
    {
        bus->first_write_tick = bus->ticks;
    }
    bus->write_count++;
    bus->code = (uint16_t)(((uint16_t)bytes[1]) | (((uint16_t)bytes[2]) << 8u));
    bus->ticks += bus->write_duration_ticks;
    return FI_PMBUS_US_BUS_OK;
}

static enum fi_pmbus_us_bus_result fake_read(void *context, uint8_t address_7bit, uint8_t command,
                                             uint8_t *bytes, uint32_t length)
{
    struct fake_tick_bus *bus;

    bus = (struct fake_tick_bus *)context;
    assert(address_7bit == 0x25u);
    assert(command == FI_MP2888B_VOUT_COMMAND);
    assert(bytes != NULL);
    assert(length == 2u);
    bus->read_count++;
    bytes[0] = (uint8_t)(bus->code & 0xFFu);
    bytes[1] = (uint8_t)(bus->code >> 8u);
    bus->ticks += bus->read_duration_ticks;
    return FI_PMBUS_US_BUS_OK;
}

static int fake_trigger(void *context)
{
    struct fake_tick_bus *bus;

    bus = (struct fake_tick_bus *)context;
    bus->trigger_count++;
    bus->ticks += bus->trigger_duration_ticks;
    return 1;
}

static void fixture(struct fi_pmbus_us_profile *profile, struct fi_pmbus_us_train *train,
                    struct fi_pmbus_us_io *io, struct fi_pmbus_tick_clock *clock,
                    struct fake_tick_bus *bus)
{
    (void)memset(profile, 0, sizeof(*profile));
    (void)memset(train, 0, sizeof(*train));
    (void)memset(io, 0, sizeof(*io));
    (void)memset(clock, 0, sizeof(*clock));
    (void)memset(bus, 0, sizeof(*bus));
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
    bus->ticks = 17000u;
    bus->code = 96u;
    bus->write_duration_ticks = 1700u;
    bus->read_duration_ticks = 850u;
    bus->trigger_duration_ticks = 170u;
    io->context = bus;
    io->now_us = fake_us;
    io->write = fake_write;
    io->read_command = fake_read;
    io->release_trigger = fake_trigger;
    clock->context = bus;
    clock->now_ticks = fake_ticks;
}

static void test_tick_gate_and_64_bit_origin(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_tick_clock clock;
    struct fi_pmbus_tick_offset fine;
    struct fi_pmbus_tick_runtime runtime;
    struct fake_tick_bus bus;
    uint64_t origin_ticks;
    uint32_t origin_us;

    fixture(&profile, &train, &io, &clock, &bus);
    bus.ticks = (uint64_t)UINT32_MAX - 100u;
    (void)memset(&runtime, 0, sizeof(runtime));
    assert(test_quantize(351000, 2000u, &fine) == FI_PMBUS_TICK_PLAN_OK);
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &clock) ==
           FI_PMBUS_TICK_RUNTIME_OK);
    assert(fi_pmbus_tick_runtime_capture(&runtime) == 1);
    origin_ticks = bus.ticks;
    origin_us = fake_us(&bus);
    assert(test_start(&runtime, origin_us, origin_ticks) == 1);
    bus.ticks = origin_ticks + 100u * 170u + 59u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    assert(bus.write_count == 0u);
    bus.ticks++;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
    assert(bus.first_write_tick == origin_ticks + 100u * 170u + 60u);
    assert(bus.first_write_tick > (uint64_t)UINT32_MAX);
    bus.ticks = origin_ticks + 200u * 170u + 60u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
    bus.ticks = origin_ticks + 250u * 170u + 60u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_COMMAND_VERIFIED);
    assert(bus.write_count == 3u);
    assert(bus.code == 96u);
}

static void test_negative_offset_and_late_bus_refusal(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_tick_clock clock;
    struct fi_pmbus_tick_offset fine;
    struct fi_pmbus_tick_runtime runtime;
    struct fake_tick_bus bus;
    uint64_t origin_ticks;

    fixture(&profile, &train, &io, &clock, &bus);
    (void)memset(&runtime, 0, sizeof(runtime));
    assert(test_quantize(-351000, 4000u, &fine) == FI_PMBUS_TICK_PLAN_OK);
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &clock) ==
           FI_PMBUS_TICK_RUNTIME_OK);
    assert(fi_pmbus_tick_runtime_capture(&runtime) == 1);
    origin_ticks = bus.ticks;
    assert(test_start(&runtime, fake_us(&bus), origin_ticks) == 1);
    bus.ticks = origin_ticks + 100u * 170u - 60u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    bus.ticks++;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
    assert(bus.first_write_tick == origin_ticks + 100u * 170u - 59u);

    fixture(&profile, &train, &io, &clock, &bus);
    (void)memset(&runtime, 0, sizeof(runtime));
    assert(test_quantize(351000, 2000u, &fine) == FI_PMBUS_TICK_PLAN_OK);
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &clock) ==
           FI_PMBUS_TICK_RUNTIME_OK);
    assert(fi_pmbus_tick_runtime_capture(&runtime) == 1);
    origin_ticks = bus.ticks;
    assert(test_start(&runtime, fake_us(&bus), origin_ticks) == 1);
    bus.ticks = origin_ticks + 100u * 170u + 60u + 5u * 170u + 1u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    assert(bus.write_count == 0u);
    assert(runtime.executor.cause == FI_PMBUS_US_CAUSE_BUS);
    assert(runtime.executor.phase == FI_PMBUS_US_RESTORE_WRITE);
}

static void test_tick_duration_guard_and_clock_fault_restore(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_tick_clock clock;
    struct fi_pmbus_tick_offset fine;
    struct fi_pmbus_tick_runtime runtime;
    struct fake_tick_bus bus;
    uint64_t origin_ticks;

    fixture(&profile, &train, &io, &clock, &bus);
    bus.write_duration_ticks = 40u * 170u + 1u;
    (void)memset(&runtime, 0, sizeof(runtime));
    assert(test_quantize(351000, 2000u, &fine) == FI_PMBUS_TICK_PLAN_OK);
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &clock) ==
           FI_PMBUS_TICK_RUNTIME_OK);
    assert(fi_pmbus_tick_runtime_capture(&runtime) == 1);
    origin_ticks = bus.ticks;
    assert(test_start(&runtime, fake_us(&bus), origin_ticks) == 1);
    bus.ticks = origin_ticks + 100u * 170u + 60u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    assert(runtime.executor.phase == FI_PMBUS_US_RESTORE_WRITE);
    assert(bus.write_count == 1u);

    fixture(&profile, &train, &io, &clock, &bus);
    (void)memset(&runtime, 0, sizeof(runtime));
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &clock) ==
           FI_PMBUS_TICK_RUNTIME_OK);
    assert(fi_pmbus_tick_runtime_capture(&runtime) == 1);
    origin_ticks = bus.ticks;
    assert(test_start(&runtime, fake_us(&bus), origin_ticks) == 1);
    bus.ticks = origin_ticks + 100u * 170u + 60u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
    bus.ticks = origin_ticks;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    assert(runtime.clock_fault == 1u);
    assert(runtime.executor.phase == FI_PMBUS_US_RESTORE_WRITE);
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    assert(bus.write_count == 2u);
    assert(bus.code == 96u);
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_ABORT_REGISTER_RESTORED);
}

static void test_controlled_trigger_tick_gate(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_tick_clock clock;
    struct fi_pmbus_tick_offset fine;
    struct fi_pmbus_tick_runtime runtime;
    struct fake_tick_bus bus;
    uint64_t origin_ticks;

    fixture(&profile, &train, &io, &clock, &bus);
    train.owns_trigger = 1u;
    train.t_dip_us = -200;
    train.pulse_width_us = 50u;
    (void)memset(&runtime, 0, sizeof(runtime));
    assert(test_quantize(351000, 2000u, &fine) == FI_PMBUS_TICK_PLAN_OK);
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &clock) ==
           FI_PMBUS_TICK_RUNTIME_OK);
    assert(fi_pmbus_tick_runtime_capture(&runtime) == 1);
    origin_ticks = bus.ticks;
    assert(test_start(&runtime, fake_us(&bus), origin_ticks) == 1);
    bus.ticks = origin_ticks + 59u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    assert(bus.write_count == 0u);
    bus.ticks++;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
    bus.ticks = origin_ticks + 50u * 170u + 60u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
    bus.ticks = origin_ticks + 100u * 170u + 60u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
    bus.ticks = origin_ticks + 200u * 170u + 59u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    assert(bus.trigger_count == 0u);
    bus.ticks++;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_TRIGGER_RELEASED);
    assert(bus.trigger_count == 1u);
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_COMMAND_VERIFIED);

    fixture(&profile, &train, &io, &clock, &bus);
    train.owns_trigger = 1u;
    train.t_dip_us = -200;
    train.pulse_width_us = 50u;
    (void)memset(&runtime, 0, sizeof(runtime));
    assert(test_quantize(-351000, 4000u, &fine) == FI_PMBUS_TICK_PLAN_OK);
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &clock) ==
           FI_PMBUS_TICK_RUNTIME_RANGE);
}

static void test_coarse_clock_boundary_at_start(void)
{
    struct fi_pmbus_us_profile profile;
    struct fi_pmbus_us_train train;
    struct fi_pmbus_us_io io;
    struct fi_pmbus_tick_clock clock;
    struct fi_pmbus_tick_offset fine;
    struct fi_pmbus_tick_runtime runtime;
    struct fake_tick_bus bus;
    uint64_t origin_ticks;
    uint32_t origin_us;

    fixture(&profile, &train, &io, &clock, &bus);
    bus.ticks += 169u;
    (void)memset(&runtime, 0, sizeof(runtime));
    assert(test_quantize(351000, 2000u, &fine) == FI_PMBUS_TICK_PLAN_OK);
    assert(fi_pmbus_tick_runtime_prepare(&runtime, &profile, &train, &io, &fine, &clock) ==
           FI_PMBUS_TICK_RUNTIME_OK);
    assert(fi_pmbus_tick_runtime_capture(&runtime) == 1);
    origin_ticks = bus.ticks;
    origin_us = fake_us(&bus);
    bus.advance_on_us_ticks = 1u;
    assert(test_start(&runtime, origin_us, origin_ticks) == 1);
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_WAIT);
    assert(runtime.executor.phase == FI_PMBUS_US_ACTIVE);
    bus.ticks = origin_ticks + 100u * 170u + 60u;
    assert(fi_pmbus_tick_runtime_poll(&runtime) == FI_PMBUS_US_EVENT_WRITTEN);
}

int main(void)
{
    test_tick_gate_and_64_bit_origin();
    test_negative_offset_and_late_bus_refusal();
    test_tick_duration_guard_and_clock_fault_restore();
    test_controlled_trigger_tick_gate();
    test_coarse_clock_boundary_at_start();
    (void)puts("fi_pmbus_tick_runtime C89 tests passed");
    return 0;
}
