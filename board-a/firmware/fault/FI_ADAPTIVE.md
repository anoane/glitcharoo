# Portable staged trigger, shape and response coordinator

`fi_adaptive.[ch]` is an allocation-free C89 control-loop adapter over the
existing `fi_trigger_rules`, `fi_us_schedule`, `fi_sweep`, `fi_campaign` and
`fi_response_rules` cores. It is **source-only**: the connected Board A
application and optional TIM3 development command do not yet call it. It
does not drive LINE, PA4, I²C or a target rail by itself.

## Accepted program

- An ordered trigger rule has 1–8 stages and at most 32 postfix Boolean
  nodes. PWM high/period, SENSE, event bits, elapsed time, runs and geometric
  changes use the existing bounded rule evaluator. Missing values remain
  unknown; a bad sample ID or clock faults the attempt.
- The action is a PWM duty-code `fi_plan` with 1–32 shape points, 1–64
  repetitions, delay, offset, period, interval and lease. The coordinator
  checks every finite sweep candidate with `fi_sweep_get` and
  `fi_us_schedule_prepare` before the first attempt, and checks each again
  when it starts. Up to eight axes and 500 candidates are available through
  `fi_sweep`, subject to log capacity. Negative RULE offsets are admitted
  only when the backend capability explicitly sets
  `allow_negative_offset=1`, are quantized, and cannot move an action before
  the observed trigger. For example, 351 µs with −60 µs starts at 291 µs.
  The connected 1 ms Board A campaign has not opted in or been bound to this
  coordinator.
- The post-action condition is a bounded `fi_response_rules` expression.
  A match returns a one-bit digital result to `fi_campaign`, which stops the
  sweep. Expiration or absence of a matching response advances to the next
  candidate after cooldown. The campaign logs start, each attempt result,
  and terminal state using its existing append callback. Logs identify the
  attempt and found/exhausted/fault outcome; the backend must separately
  record detailed waveform and measurement metadata if required.
  A shared `fi_response_rules_external_sense_guarded` admission proof rejects
  any expression whose TRUE result could arise
  without fresh external SENSE evidence. An elapsed-only rule and
  `SENSE OR elapsed` are rejected; `SENSE AND elapsed`, `SENSE OR SENSE`,
  and `NOT SENSE` retain their external-observation requirement. The proof
  tracks both TRUE and FALSE evidence through the bounded postfix tree and is
  also used by the connected campaign commit path. The current reviewed
  Board A image includes this guard. Disarmed elapsed-only, OR-bypass, and
  guarded-AND admission cases passed on the targetless bench; that does not
  establish target response accuracy.
  PA10 response nodes are rejected because PA10 is Board A's safety
  interlock, not a target-success signal.

All trigger and response sample clocks passed to this adapter are
**milliseconds**. Action plan times are **nanoseconds** and are only
validated here; an eventual hardware backend must establish its own precise
time origin. The adaptive control loop never busy-waits to time an action.

## Board A memory budget before integration

An ARM Cortex-M4 Clang record layout gives `sizeof(struct fi_adaptive) =
5,160` bytes and `sizeof(struct fi_adaptive_config) = 2,200` bytes, both
8-byte aligned. The coordinator embeds the campaign, trigger and response
states and a schedule validation scratch object. It must be statically
allocated in CCM, not declared as a local variable on Board A's current
6,668-byte static SRAM stack gap. Both objects together need 7,360 CCM
bytes; adding them to the currently used 6,092 CCM bytes would use 13,452
of 32,768 bytes, leaving 19,316 bytes before other additions. This is a
placement estimate, not a linker result for an integrated image.

The ARM `-fstack-usage` output reports 424 bytes for `fi_adaptive_init`
itself. Its deepest visible call chains add roughly 336 bytes in
`fi_campaign_init` or `fi_us_schedule_prepare`, plus up to 56–64 bytes in
their callees; a conservative source-level sum is about 880 bytes before
interrupt nesting and the caller's own frame. Those figures are compiler
estimates for this source object. An integrated Board A build must repeat
the link-map and painted-stack high-water checks across worst-case paths.

## Backend contract and safe behavior

Zero-initialize `struct fi_adaptive` before its first initialization.
Reinitialization while a campaign is WAIT or ACTIVE returns `FI_CAMPAIGN_UNSAFE`
without changing the running state, so cancellation remains available.

`fi_adaptive_io` supplies fresh trigger and response samples, an action
start/poll pair, a monotonic millisecond clock, a hard safe-off function, an
independent output-off check and a log append function. A sample callback
returns 1 for a new observation, 0
for no observation, and −1 for hardware or freshness failure. A sample with
a timestamp different from the current control-loop tick faults closed.

On a trigger match, the adapter checks that output is off before starting
the selected action. `action_poll` may return complete only after the backend
has ended the whole shape and physically disabled its output. The adapter
checks output-off **before** its redundant safe-off call and again afterward;
it arms the response rule only after both checks pass. Any backend error,
malformed sample, failed output-off check, or log failure sends the campaign
to its fault path and invokes safe-off. Trigger and response timeouts are
finite and cannot count as success. The action has its own deadline at the
rounded-up plan lease. The backend clock is read before and after each
`action_poll`; a stuck or blocking callback cannot borrow the later response
window to keep output enabled. The caller still owns an independent
physical cutoff and input/output limits; portable code cannot provide them.

For `SENSE_DELTA` response nodes, the baseline is the fresh SENSE value in
the final matching trigger sample. If that final sample lacks fresh SENSE,
the baseline is invalid and a delta node evaluates unknown. This avoids
inventing a target response from stale data, but a hardware integration
should take a checked pre-action ADC sample if delta response is required.

## Connected integration still required

The current Board A app has a 1 ms sampled mixed-rule path, RAM/flash campaign
logs, a one-point direct TIM3 UART shot, and a reviewed one-point RULE-to-TIM3
RAM campaign path. This `fi_adaptive` adapter itself remains source-only.
Binding it requires a reviewed command schema and record format for all
settings, multi-point TIM3 execution, output-off admission for each response,
and physical verification of electrical timing and safe cutoff. Pico 2 and Board B can
observe that development work; they are not required for Board A's eventual
runtime. No target MCU response or rail voltage is asserted by these tests.

## Verification

`tests/test_fi_adaptive.c` exercises a two-stage PWM/SENSE then event trigger,
a three-point biphasic/positive shape, a two-axis four-candidate finite
sweep, external SENSE-range and SENSE-delta stopping, trigger timeout without
action, malformed clock and false completion faults, time-only and OR-bypass
response rejection, active reinitialization safety, action lease expiration,
long-but-valid action completion, and 1,024 seeded variations of timing,
shape amplitude, response rule and
found index. The test runs under native ASan/UBSan with strict C89 warnings.
The module also passes freestanding Cortex-M4 C89 compilation, Clang Format,
Clang Tidy and Cppcheck in `fault/Makefile`. These source checks establish
neither MISRA compliance nor physical output accuracy.
