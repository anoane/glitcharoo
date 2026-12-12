# Bounded PMBus actuator core

`fi_pmbus_actuator.[ch]` is a source-only, strict-C89 state machine for a
**specified, characterized PMBus regulator**. It is not linked into Board A's
connected firmware and has not been run against a physical PMBus target. The
native tests use a fake regulator. `fi_pmbus_i2c1_adapter.[ch]` can bind an
already-opened `fi_stm32_i2c1` bus after target qualification.
The [source-only runtime adapter](PMBUS_RUNTIME.md) adds foreground poll-gap,
guard and event-log gates without exposing a target-agnostic UART RUN command.

## Supported target and limits

The target profile names a seven-bit address and a LINEAR16 VOUT exponent.
`VOUT_MODE` (`0x20`) must report that exact linear exponent. The only setpoint
write is `VOUT_COMMAND` (`0x21`); every setpoint is checked with `READ_VOUT`
(`0x8B`). PEC is required on all reads and writes. The profile supplies the
nominal, minimum and maximum setpoints, quantization limit, readback tolerance,
maximum step, settle time, campaign lease, restore deadline, total attempt
limit and restore retry limit.

| Profile value | Hard upper bound |
| --- | ---: |
| Setpoint | 5,000 mV |
| Codec quantization error | 50 mV |
| Step from nominal and between points | 1,000 mV |
| READ_VOUT tolerance | 50 mV |
| Settle interval | 1,000 ms |
| Campaign lease | 600,000 ms |
| Restore deadline | 60,000 ms |
| Repeated attempts | 256 |
| Nominal restore writes | 3 |

The plan is copied into the actuator at `fi_pmba_begin`. It has at most 16
candidates and eight points per candidate. Each point has a signed offset from
nominal and a hold time in milliseconds. Candidates also specify a start
delay, repetition count, interval and post-attempt observation time. Validation
checks the entire finite plan, quantization, setpoint limits, step limits and
the minimum scheduled duration against the lease before any bus transaction.
An offset that is too small to distinguish from the configured readback
tolerance is rejected.

## Control loop contract

1. Zero-initialize the actuator once, open a qualified I²C1 bus, populate the
   target profile, then call `fi_pmba_begin` with bus callbacks and an optional
   bounded stop callback. A new begin is rejected while a campaign is active
   or a previous restore remains unverified.
2. Call `fi_pmba_poll` regularly with a millisecond monotonic tick, including
   after a cancellation request, until it returns a terminal result. One poll
   performs at most one bus transaction. A returned `FI_PMBA_RUNNING` means
   more polls are required.
3. Before any setpoint write, the state machine reads `VOUT_MODE` and verifies
   nominal `READ_VOUT`. A mode mismatch, bad PEC, out-of-range baseline, or
   preexisting response stops with no setpoint write.
4. It writes and checks each point, then writes nominal and verifies it after
   every attempt. A match, cancellation, readback failure, bus NACK, timeout,
   or lease expiry after a possible setpoint write enters the same bounded
   nominal-restore path. `restore_verified` is set only after nominal
   `READ_VOUT` is within tolerance. `FI_PMBA_RESTORE_FAILED` means nominal
   was **not verified**; the original cause remains in `cause`.

The stop callback can inspect a separate target-response probe and return
`1` to end the sweep or a negative value to abort. A match observed before
any verified setpoint **in the current candidate** returns
`FI_PMBA_PREEXISTING_RESPONSE` so it cannot be reported as a successful
injection. Each completed candidate can have a bounded observation window
before the next candidate.

This core depends on a **periodic control loop and an external watchdog or
interlock**. If polling stops while a setpoint is active, software cannot
restore nominal. A broken or disconnected I²C bus can also prevent the
restore write; the core reports this instead of claiming the rail is safe.
`READ_VOUT` is the regulator's own report and does not prove the physical rail
waveform. Independent rail sensing and timing instrumentation are required for
physical validation, and this older millisecond actuator cannot provide a
microsecond pulse schedule. The separate [microsecond command core](PMBUS_US_PORT.md)
can schedule command starts in microseconds, but neither core establishes the
target's rail pulse precision.

On the current WeAct STM32G474CEU6 Board A, the I²C1 transport uses **PA15
(SCL) and PB7 (SDA)**, with external pull-ups at the target's I/O voltage and
a common return. The current external SCL/SDA leads are on **PB10/PB11**, so
cables must be rerouted before any physical PMBus trial. No PMBus target
profile, regulator wiring, or independent rail probe has been qualified here.

Independent source review found and fixed an active-restart bug that could
otherwise abandon a nonnominal setpoint. The reviewed source passed the
[full C89 quality gate](../../../qualification/development-20261212/fi-pmbus-actuator-independent-quality.log).
Target-specific electrical and timing validation, a configured periodic
watchdog, and a reviewed connected integration are required before this mode
can be used on a regulator.
