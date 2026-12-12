# Board A HRTIM carrier-period sequence core

`fi_hrtim_period_sequence.[ch]` is the C89 Board A timing core for the portable
PWM-VID sequence technique in `board_a_host/pwmvid_sequence.py`. The technique
originates in the MIT-licensed `kate-land/ga100vfi` project; Glitcharoo does
not reuse its STM32G431 TIM1 DMA registers or 240-count GPIO assumptions.
See [`docs/UPSTREAM_PORT.md`](../../../docs/UPSTREAM_PORT.md) and
[`THIRD_PARTY_NOTICES.md`](../../../THIRD_PARTY_NOTICES.md).

## Units and host mapping

Each host `start_period`, `end_period`, `duty_code` step copies directly into
one C `fi_hrtim_period_step`. `end_period` is exclusive; the first step starts
at period zero, and adjacent steps must share a boundary. The C plan also
requires the current HRTIM `PER`, current compare limits, an admitted duty-code
envelope and a lease in carrier periods. The final step must end before the
lease expires. The source core admits at most 32 steps and at most 30 seconds
at the **nominal** 5.44 GHz internal HRTIM count rate.

The 12-bit duty code maps to `CMP1xR` using the existing connected Board A
rounding rule: `floor((code * PER + 2047) / 4095)`. The result must lie between
the configured LIM values and at least 96 HRTIM counts from either period end.
The code represents logic high time, **not** voltage. A millivolt request still
needs a target-specific measured duty-to-rail calibration.

The host `carrier_hz` is an integer planning value. Real carrier frequency is
set by HRTIM clock and `PER`; `5,440,000,000 / PER` is often noninteger.
No binding currently checks that the host planning frequency matches the
configured Board A carrier. Such a binding must quantify cumulative timing
error and reject a plan that exceeds its measured tolerance.

## State and hardware boundary

`prepare` validates and copies a plan. `start` emits the first compare for
preloading before period zero. `next_due` exposes the next exclusive period
boundary. `poll` is a deterministic model that accepts an observed period at
or before the next boundary; a late boundary, elapsed lease, clock reversal or
missing transition sink moves it to FAULT. Completion and cancellation request
output disable. The transition's post code is retained for logging and
restoration policy; it does not itself switch the output off.

**This is source-only.** No HRTIM DMA channel, period counter, upload command,
timer ISR, watchdog or LINE rail confirmation is connected to this module.
Calling `poll` at a boundary cannot write the preloaded compare in time to
affect that boundary. A future HRTIM DMA adapter must preload each compare
before its due period, prove exact boundary ownership and gate the output on
every terminal or watchdog fault. Foreground 1 ms polling cannot meet a
carrier-period deadline.

The strict C89 test compares every 12-bit code at three representative `PER`
values against `connected_duty_compare`, and exercises exact transitions,
missed boundaries, cancellation and lease edges under ASan/UBSan.
