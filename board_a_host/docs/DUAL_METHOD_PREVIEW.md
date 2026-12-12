# Offline PWM-VID and PMBus method preview

The [method preview](../method_preview.py) accepts one strict JSON plan and
prints a canonical, fingerprinted result. It never opens a serial port or
starts a Board A output. The two examples show the separate actuator units:

| Method | Example | Preview command | Timing and amplitude units |
| --- | --- | --- | --- |
| PWM-VID | [method_pwm_vid.json](../examples/method_pwm_vid.json) | `python -m board_a_host.method_preview board_a_host/examples/method_pwm_vid.json` | Carrier periods and 12-bit HRTIM duty codes |
| PMBus | [method_pmbus_synthetic.json](../examples/method_pmbus_synthetic.json) | `python -m board_a_host.method_preview board_a_host/examples/method_pmbus_synthetic.json` | Microseconds and regulator VOUT_COMMAND codes/millivolts |

The PMBus example is **synthetic**. Its identity, calibration digest, 47 µs
write budget, 331 mV setpoint and 117 µs rail-delay compensation are test
inputs. They are not measurements of Board A, a regulator or a target MCU.

## PWM-VID plan

[pwmvid_sequence.py](../pwmvid_sequence.py) adapts the cumulative
absolute-period rounding from the local Kate GA100VFI planner. It accepts
1–32 positive-duration segments, explicit background/post levels, a bounded
12-bit duty-code envelope and an arithmetic Board A HRTIM carrier range of
83,050 Hz–21.25 MHz, with a requested duration of at most 29.999 seconds to
leave at least 1 ms under Board A's current 30-second lease. A target
millivolt request requires a two-point measured
duty-to-rail profile; the compiler rejects a voltage request without it.
Its SHA-256 and CRC32 describe the **offline plan**, not installed Board A
bytes. The result is marked
`offline_requires_HRTIM_period_binding`: no HRTIM DMA output engine or
exact carrier register mapping has been bound to this format.

The [source-only C89 HRTIM period core](../../board-a/firmware/fault/HRTIM_PERIOD_SEQUENCE.md)
accepts the compiled start/end period indices and duty codes, validates
Board A compare mapping and finite lease, and models exact-boundary
transitions. It has no HRTIM DMA adapter or installed upload. A real adapter
must preload the next compare before the boundary; foreground polling cannot
execute a carrier-period sequence.

## PMBus plan

[pmbus_timeline.py](../pmbus_timeline.py) adapts the upstream finite
voltage-command pulse grammar into a separately typed plan. The
`MP2888B_GA100` label selects the **reference 6.25 mV/code VOUT_COMMAND
mapping**; the seven-bit bus address remains target configurable. This label
does not assert that every MP2888B board uses the same mode or limits.

The profile requires an identity and calibration digest; allowed setpoints,
maximum step, quantization error, measured worst PMBus write and trigger
callback durations, rail-lag range, trigger guard and trigger-relative lease.
The train independently
specifies dip and inter-pulse restore setpoints, signed `t_dip_us`, width,
gap, pulse count, burst count, inter-burst interval, lag compensation and
final nominal-write gap. The planner calculates one VOUT_COMMAND write start
per transition. It refuses overlapping writes, a write crossing the
controlled trigger callback duration plus guard, negative pre-trigger writes
for an observed-only trigger,
unrepresentable voltage codes, excessive steps and any command outside the
trigger-relative lease. `planned_rail_at_us` is command time plus the
provided compensation; it is **not a measured rail edge**.

The [C89 GA100-compatible MP2888B codec](../../board-a/firmware/fault/fi_mp2888b_vid.c)
encodes VOUT_COMMAND 0x21 with the reference 6.25 mV code quantum, a
target-configured address, optional PEC and explicit voltage/step bounds.
Its readback decoder checks VOUT_COMMAND itself, not the physical rail.
The [PMBus register profile guard](../../board-a/firmware/fault/PMBUS_PROFILE_GUARD.md)
adds a source-only captured-register restore path. A separate [C89 microsecond
plan and executor core](../../board-a/firmware/fault/PMBUS_US_PORT.md) accepts
target-measured transaction and rail-lag budgets, schedules bounded
VOUT_COMMAND writes through callbacks, measures callback enter/return times,
and attempts to restore the captured nominal command. It has no live
Board A timer or I²C binding. Its 128-event storage requires static allocation
in a future Board A app and measured ARM RAM/stack headroom; a local RUN stack
allocation is unsuitable. The current connected Board A firmware has **no
PMBus loop or RUN command**, no PMBus target wiring, no bound microsecond bus
executor and no target mode/unlock sequence. The older source-only generic
PMBus adapter uses millisecond holds; it is not the installed loop. The preview
therefore reports `offline_no_Board_A_microsecond_backend`.

The [upstream port map](../../docs/UPSTREAM_PORT.md) records source revisions,
license notices, hardware differences and the remaining physical
qualification work. The [attempt receipts](ATTEMPT_RECEIPTS.md) can bind a
reviewed plan to one-use source identities before a future physical issuer.
