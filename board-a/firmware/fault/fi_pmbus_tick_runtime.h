#ifndef BOARD_A_FAULT_FI_PMBUS_TICK_RUNTIME_H
#define BOARD_A_FAULT_FI_PMBUS_TICK_RUNTIME_H

#include "fi_pmbus_tick_plan.h"

#include <stdint.h>

/* The callback must return a monotonic 64-bit count of 170 MHz timer ticks.
   A raw 32-bit counter wraps after about 25.3 seconds and is insufficient
   for the maximum 600-second active lease. The clock must keep running
   throughout capture, execution, and restoration. */
struct fi_pmbus_tick_clock
{
    void *context;
    uint64_t (*now_ticks)(void *context);
};

struct fi_pmbus_tick_origin
{
    uint32_t coarse_us;
    uint64_t ticks;
};

enum fi_pmbus_tick_runtime_result
{
    FI_PMBUS_TICK_RUNTIME_OK = 0,
    FI_PMBUS_TICK_RUNTIME_NULL = 1,
    FI_PMBUS_TICK_RUNTIME_RANGE = 2,
    FI_PMBUS_TICK_RUNTIME_PLAN = 3
};

/* This is a binder of the microsecond PMBus safety executor to fine tick
   coordinates. It is linked but no installed command can actuate the bus.
   It does not configure an STM32 timer or prove I2C
   START-edge latency. One shared fine offset shifts every write and the
   controlled trigger equally; pulse widths and gaps remain whole us.

   A stalled tick source cannot be detected from itself: a physical binding
   needs an independent watchdog or plausibility clock. The original core's
   restore deadline remains a microsecond deadline and a faulty blocking
   callback may overrun it. Restoration is attempted after a fine-clock
   fault through the original coarse clock and bus. On Cortex-M4 this struct
   is about 3.9 KiB; allocate it statically after checking linker RAM and
   stack headroom, not on a RUN path stack. */
struct fi_pmbus_tick_runtime
{
    struct fi_pmbus_us_executor executor;
    struct fi_pmbus_tick_timeline timeline;
    struct fi_pmbus_us_io physical_io;
    struct fi_pmbus_tick_clock clock;
    uint64_t origin_ticks;
    uint64_t last_ticks;
    uint64_t last_write_enter_ticks;
    uint64_t last_write_return_ticks;
    uint32_t origin_us;
    uint32_t prepared;
    uint32_t clock_active;
    uint32_t clock_fault;
};

enum fi_pmbus_tick_runtime_result fi_pmbus_tick_runtime_prepare(
    struct fi_pmbus_tick_runtime *runtime, const struct fi_pmbus_us_profile *profile,
    const struct fi_pmbus_us_train *train, const struct fi_pmbus_us_io *physical_io,
    const struct fi_pmbus_tick_offset *fine, const struct fi_pmbus_tick_clock *clock);
int fi_pmbus_tick_runtime_capture(struct fi_pmbus_tick_runtime *runtime);
/* coarse_us and ticks in origin must describe the same observed trigger or
   locally chosen origin. The caller must capture both without ambiguity. */
int fi_pmbus_tick_runtime_start(struct fi_pmbus_tick_runtime *runtime,
                                const struct fi_pmbus_tick_origin *origin);
enum fi_pmbus_us_step fi_pmbus_tick_runtime_poll(struct fi_pmbus_tick_runtime *runtime);
enum fi_pmbus_us_step fi_pmbus_tick_runtime_cancel(struct fi_pmbus_tick_runtime *runtime);

#endif
