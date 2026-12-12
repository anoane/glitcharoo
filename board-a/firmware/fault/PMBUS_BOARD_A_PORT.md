# Board A PMBus port status

`fi_pmbus_board_a_clock.[ch]`, `fi_pmbus_board_a_clock_stm32.c`, and
`fi_pmbus_board_a_port.[ch]` bind the source-only microsecond planner and
170 MHz tick executor to the WeAct Studio STM32G474 Core Board Long. The code
is C89 with guarded C11 static assertions. It introduces no PMBus GPIO or
I²C activity merely by linking or querying it.

## Current hardware and execution boundary

The presently connected Board A uses PB10/PB11 for the Pico UART link. Board
A's I²C1 PMBus pins are **PA15 SCL and PB7 SDA**. These pins are not connected
to a target regulator in the current cable setup, and no regulator electrical
profile or target rail trace is available. Therefore the only admissible
current-hardware operation is a **targetless dry run**:

```c
result = fi_pmbus_board_a_dry_run(&plan, &simulated_profile, &train);
```

The caller must label the profile and result as simulated. The call compiles
command times and 6.25 mV VOUT_COMMAND codes, and checks that every planned
code can return directly to the nominal code within the profile's stated
maximum step. It does not initialize I²C1, touch PA15/PB7, send a command,
or authorize `RUN`. A missing qualified target profile or unopened bus causes
`fi_pmbus_board_a_port_prepare` to refuse. A status/query command must never
call `fi_stm32_i2c1_open`.

## Physical integration when a target is wired and characterized

1. Measure the regulator address, VOUT_COMMAND coding and mode, voltage
   envelope, maximum step, bus rise/fall time, command and read duration,
   command-to-rail lag, and independent rail response. Enter these as a
   target-specific profile. A compiled plan is only a request schedule.
2. With the target bus electrically verified, open `fi_stm32_i2c1` using a
   TIMINGR calculated for its pull-ups and rise/fall time. The existing
   driver's `poll_budget` limits iterations, **not calibrated wall time**.
3. Initialize a static `fi_pmbus_board_a_clock` using
   `fi_pmbus_board_a_clock_stm32_source`. This samples the platform's
   millisecond counter together with DWT CYCCNT. It extends the 32-bit cycle
   count through wraps using the independent millisecond count and latches a
   fault when the two sources disagree by more than 1 ms. A brief SysTick
   delay or clock change can remain undetected until that bound is crossed.
4. Supply a `fi_pmbus_board_a_target_qualification` from target review. Its
   five fields explicitly attest the bus wiring, regulator VOUT_COMMAND
   mode, measured voltage envelope and timing, and independent rail probe.
   A simulated dry-run profile has no such qualification. Call
   `fi_pmbus_board_a_port_prepare(&port, &bus, &clock, &plan,
   &qualification)` and
   `fi_pmbus_board_a_port_probe_nominal(&port)`. The probe is one read-only
   VOUT_COMMAND transaction with optional PEC; it must return the exact
   profiled nominal code within the measured read budget. A failed probe
   never exposes write callbacks.
5. Call `fi_pmbus_board_a_port_bind_io`, then prepare the static
   `fi_pmbus_tick_runtime` with that IO, a tick clock whose `now_ticks` is
   `fi_pmbus_board_a_clock_now_ticks`, and a quantized phase. Capture the
   baseline, then sample a `fi_pmbus_board_a_clock_sample`. Supply its
   `now_us` and `ticks` together as `fi_pmbus_tick_origin` for the same
   observed or locally chosen origin. Poll the runtime through completion or
   verified restoration. Log its phase, cause, measurements, and the port's
   I²C status and counters.

The port accepts only the plan's two possible nonnominal codes and the
nominal code, at the profiled 7-bit address, in an exact VOUT_COMMAND frame
with the expected PEC. A failed or overlong write marks the command state
uncertain and blocks further nonnominal writes. It still permits nominal
restoration. An independent rail monitor can call
`fi_pmbus_board_a_port_restore_only` to latch the same restriction while the
executor cancels and restores. A DWT fault likewise blocks nonnominal writes; the millisecond
clock remains available for best-effort restore accounting. A controlled
trigger callback is optional; the application must own and characterize it.

Plan admission now precomputes the exact nominal and at most two nonnominal
VOUT_COMMAND frames, including PEC. The time-critical callback compares a
bounded three- or four-byte frame and a precomputed code-step limit before
starting I²C1. It no longer reruns voltage-profile validation or PEC
generation for each scheduled write. An invalid frame still cannot reach the
bus. The common first 24 seconds of a train use 32-bit cycle arithmetic and
the Cortex-M4's 32-bit divide; long leases retain the wrap-aware 64-bit path.

## Precision and limits

- The 170 MHz grid is **5.882 ns per tick**. It schedules callback entry,
  not the on-wire START edge. The current I²C driver does not timestamp that
  edge. At the STM32G474 I²C Fast-mode Plus maximum of 1 Mbit/s, a
  command-plus-two-data-byte write needs at least **36 µs of wire clocking**
  without PEC, or **45 µs with PEC**, before software and regulator delay.
  Neither picosecond PMBus transitions nor an exact rail pulse width is
  achievable from the tick grid alone.
- The clock can represent the existing executor's 600-second active lease
  despite the raw DWT counter wrapping about every 25.3 seconds. It requires
  the SysTick millisecond source to keep advancing. Its independent source
  can detect many DWT failures, but a stalled CPU or a simultaneous loss of
  both clocks cannot be detected or restored by software. The 1.2-million-ms
  clock window covers execution and restoration and then fails closed. On a
  DWT fault, the millisecond fallback can shift reported time by roughly
  1 ms; it cannot provide microsecond restoration timing.
- The I²C port measures callback duration after each transfer. The existing
  I²C polling transport cannot preempt a transfer at its exact microsecond
  deadline. A NACK or BUSY can leave the actual regulator register uncertain;
  the executor reports restoration as verified only after an exact readback.
  A register readback still does not prove a physical rail transition.
- The I²C1 flag-polling loop keeps its remaining iteration budget in a
  register and checks normal readiness before decoding rare error flags. Its
  budget is still an iteration count, not a time deadline. The faster loop
  changes the wall time represented by any fixed budget, so a target profile
  must measure transfer and timeout behavior before active use.
- Physical `RUN` additionally needs an independent rail guard and a
  measured target-specific profile. No current-cabling PMBus run qualifies.

The native fake-register and fake-target tests exercise no-target refusal,
read-only probe failure, wrong-address/command/code rejection, an uncertain
write with nominal restoration, clock wrap and stall, and one complete
tick-executor command train. They are source tests, not target measurements.
