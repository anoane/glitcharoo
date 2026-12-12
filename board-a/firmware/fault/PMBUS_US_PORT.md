# MP2888B GA100-style PMBus microsecond port · source only

`fi_pmbus_us.[ch]` compiles a bounded voltage-command train and executes its
**VOUT_COMMAND** writes through caller-supplied clock, bus and controlled-trigger
callbacks. It adapts the timing grammar in
[`pico-ga100vfi`](https://github.com/dalzyu/pico-ga100vfi) and the
[`cmp170hx-8gb-vfi-tools`](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools)
Pico 2 patch series for Board A's C89 firmware sources. The referenced
GA100 MP2888B voltage mapping is 6.25 mV per VOUT_COMMAND code; the address,
target voltage bounds, accepted step, bus timing and rail lag still come from
an explicit target profile. No Pico GPIO setup, regulator unlock/mode writes,
GPU fuse control, PCIe control or hardcoded target voltage is copied here.

This module is **not linked into the installed Board A application**. There
is no verified PMBus cable to a target, no measured Board A I²C1 transaction
duration, no regulator-specific approved mode-register table, and no
independent target-rail trace. It does not claim that a 198 µs dip or any
other microsecond rail waveform is achievable. The existing PA15/PB7 I²C1
transport is a separate source-only component; its configured bus speed,
rise time, target response and callback overhead must be measured before
`write_worst_us` and `read_worst_us` can be set for a physical run.
There is **no installed Board A PMBus loop**. The separate older
`fi_pmbus_runtime` uses a 1–50 ms foreground poll gap; that source-only
legacy adapter does not constrain this microsecond core. The
[PMBus timing note](../../../docs/PMBUS_TIMING.md) gives the I²C wire-time
floor and explains why HRTIM's 184 ps PWM edge increment does not apply to
PMBus transfers. A separate [source-only tick-phase wrapper](PMBUS_TICK_PORT.md)
can shift the whole command schedule on a 170 MHz grid; this core's width and
gap fields remain whole microseconds.

## Units and bounds

- `v_dip_mv` and `v_restore_mv` are requested **setpoints** in millivolts.
  The codec rounds to 6.25 mV codes and checks the target's quantization
  tolerance and maximum step from nominal to dip, dip to restore and restore
  to nominal. A setpoint is not a measured rail voltage.
- `t_dip_us` is signed relative to a trigger; `delay_us` subtracts a
  target-measured command-to-rail lag from each write START. Width, gap,
  interval and final nominal gap are in microseconds. The compiler emits at
  most 128 writes, from at most 16 pulses per burst and eight bursts.
- `owns_trigger=1` permits negative command offsets only when no write
  overlaps the measured worst trigger-callback duration plus its configured
  guard. The executor invokes `release_trigger` at its due time. With
  `owns_trigger=0`, all writes must be at or after the observed trigger's time
  origin. Caller-provided `origin_us` is checked against maximum start lateness.
- Every event is separated by at least the target-measured worst write time.
  The compiler checks an absolute active lease, total command window and
  final readback budget. The executor checks preflight age at start. These
  limits are not bus performance measurements.

## Executor contract

1. Zero-initialize the executor and call `fi_pmbus_us_prepare`. Preparation
   only validates and copies a profile and plan; it touches no bus.
2. With exclusive PMBus ownership, call `fi_pmbus_us_capture` shortly before
   the trigger. It reads VOUT_COMMAND with optional PEC and requires the
   target-profile nominal code. The exact code is stored for later restore.
3. Call `fi_pmbus_us_start` with the observed or controlled origin timestamp.
   A stale preflight or late start is refused. Poll at the required rate.
   Each poll performs at most one bus write or read, or one controlled trigger
   action. `last_measurement` records the requested bus START and the times
   immediately before and after the write callback. These are callback
   bounds, not measured wire START or target rail edges.
4. Before each scheduled write callback, `touched` is latched. If the callback
   NACKs or times out, the target may already have accepted the write. A
   pending pre-trigger write that misses its deadline aborts before trigger
   release. A missed deadline, write overrun, cancellation or lease expiry
   starts a bounded nominal VOUT_COMMAND restore. Each restore attempt gets
   an exact command readback; exhausted attempts or deadline produce
   `FI_PMBUS_US_RESTORE_UNVERIFIED`.
5. A normal train ends only after the final nominal write is read back as the
   captured code. `FI_PMBUS_US_COMMAND_VERIFIED` means this **one PMBus
   register** read back correctly. It does not prove a safe physical rail or
   restore other regulator registers.

Callbacks must each have a finite hardware timeout; the C executor cannot
recover if a callback never returns or the CPU stops polling. The caller must
provide an independent rail guard and a watchdog suitable for its target.
The separate [`fi_pmbus_profile_guard`](PMBUS_PROFILE_GUARD.md) is required
when a target-specific operation changes mode, unlock or other registers;
its snapshot and restore must be coordinated with this VOUT_COMMAND train.
There must be no second PMBus master changing these registers during the
attempt. A regulator's own readback does not establish physical rail voltage.

`fi_pmbus_us_executor` is a public mutable C struct. After `prepare`, the
caller must not modify its copied plan, profile, callbacks, counters or phase;
a live binding needs exclusive ownership of the prepared fields and validation
of every callback and return value. The object contains up to
128 events and occupies several KiB. A Board A application must allocate it
statically and measure ARM RAM and stack headroom; it must not create it as a
local RUN stack object.

The native fake-bus test covers plan bounds, controlled and observed triggers,
normal command readback, ambiguous accepted-write NACK, verified restore,
restore failure, timing miss, stale preflight, PEC and restore deadline. It
passes C89 pedantic compilation with ASan/UBSan, ARM Cortex-M4 syntax
compilation, clang-tidy and cppcheck. This is source validation, not hardware
qualification or MISRA certification.
