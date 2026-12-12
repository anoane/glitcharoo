# Microsecond PWM schedule and TIM3 development executor

`fi_us_schedule` is a hardware-neutral wrapper around `fi_plan` and `fi_cursor`.
It accepts a 1,000 ns quantum, up to 32 shape points and 64 repetitions, and
returns ordered apply/restore deadlines relative to an observed trigger. A
negative offset shifts a nonnegative nominal delay earlier. For example,
351 us delay with -60 us offset starts at 291 us; it cannot start before the
trigger. The complete three-pulse example (198 us width, 150 us gap) has
apply/restore deadlines at 291/489, 639/837, and 987/1185 us.
Negative offsets require the backend capability's explicit
`allow_negative_offset=1` permission. This wrapper normalizes the shift against
the delay after an observed trigger. The wrapper accepts that shift only for
`TIMER`, `SELF_RESET` or `RULE`. `TIMER` is an explicit exception for the
connected direct-start `FI_US_RUN_UNWIRED` command; the base
`fi_plan_validate` accepts negative offsets for `SELF_RESET` or `RULE` when
the selected capability opts in. Other trigger kinds cannot enter this
wrapper with a negative offset, even though normalization would otherwise
erase the sign before base validation. The reviewed optional Board A image
containing this admission check is installed and matched a full-flash
readback. No event is scheduled before the observed trigger.
The example's -331 value is a PWM compare-count delta, not a measured rail
voltage.

Preparation rejects invalid modes, count, quantization, shape, PWM compare
values, overflow, and plans without lease headroom. Polling fails closed on a
missed deadline, reversed time, expired lease, or missing event pointer. STOP
invalidates the schedule. The hardware caller must restore a safe LINE
state on STOP, missed deadline, or fault; the pure library cannot drive LINE.
The final `DONE` result includes the baseline restore event and must be applied.

## Optional development executor

`fi_stm32_us_executor` is a TIM3 compare-1 deadline executor. The separate
`make us-dev` image defines `BOARD_A_FI_US_DEV=1`; the default `make` image
compiles this path out. TIM3 is configured at
1 MHz from the 170 MHz APB1 clock (prescaler 169), with its first update at
60 ms. Admission requires a first event at or after 100 us, 20 us minimum
dwell, at most 10 us lateness, and the final restore at or before 59 ms.
There is no timer overflow extension. The source excludes a simultaneous
`BOARD_A_V2_TIM3_DIAGNOSTICS` build.

The development UART entry point is
`FI_US_RUN_UNWIRED 1 baseline_code delta_code delay_us offset_us width_us gap_us count lease_ms`.
For example, `FI_US_RUN_UNWIRED 1 2048 -331 351 -60 198 150 3 100`
represents three 198 us PWM duty-code perturbations starting 291 us after
the guarded start. `FI_US?` reports state and `FI_US_CANCEL` stops it. The
literal `1` is an explicit acknowledgement of the existing unwired Board A
guard. The start path uses the normal interlock, ADC, duty-range, and lease
checks, then atomically rechecks output state before enabling TIM3. Its
trigger is the admitted UART start, not an external signal edge. It exposes
one flat shape point; the underlying schedule supports up to 32 points but
the development UART parser does not yet expose them.

TIM3 has higher interrupt priority than SysTick and USART3 during a shot.
While active, the command gate admits only `FI_US?`, `FI_US_CANCEL`, `STOP`,
`RESET`, and `ARM 0`; other UART commands return `FI_US_BUSY`. The callback
updates HRTIM compare and checks the existing arm/interlock state. A late or
missing compare, timer update, invalid output state, STOP, or lease disarm
gates PA9 and TA1 immediately, then main-loop cleanup clears logical `armed`
and records the normal disarm event. A serviced TIM3 update at 60 ms also
gates output. This is a bounded *scheduled action*, not an independent
physical 60 ms cutoff: if the CPU or all interrupts stop, neither TIM3 nor
SysTick can execute the gate callback. A separate hardware watchdog or fault
route would be required for that stronger guarantee.
During a development shot, PA10-low is also checked every SysTick and each
main-loop pass, as well as at every TIM3 event. Its nominal serviced response
is within one 1 ms SysTick interval plus interrupt latency. HRTIM trips retain
their existing hardware cutoff and fault classification path.

The schedule also passes 10,000 seeded C89 ASan/UBSan property cases that vary
delay, signed offset, width, gap, count, baseline and duty shift, compare all
accepted event deadlines with an independent arithmetic oracle, and exercise
late-event rejection. This checks software scheduling, not timer or LINE
timing. The executor has native register-mock C89 sanitizer tests and a strict
ARM C89 build. A first targetless shot failed before its first scheduled
change when a software `UG` could have left a delayed `UIF`; the
[fault analysis](../../../qualification/development-20261212/TIM3_FIRST_IRQ_FAULT.md)
records the evidence. The corrected image sets `TIM3_CR1.URS` before `UG`
and retains it while the timer runs. Two later
[targetless physical shots](../../../qualification/development-20261212/PHYSICAL_US_DEV_TEST_PLAN.md)
resolved three positive and three negative LINE duty changes at about
198 us widths and 150 us gaps. Each ended with six applied events, safe
outputs, and an unchanged full flash journal. This direct `FI_US_RUN_UNWIRED`
UART mode remains separate from the campaign sweeper and attempt journal; the
optional `FI_CAMP_PWM_PLAN_US` path described below binds a RULE-triggered
one-point schedule to those components and the typed Pico bridge.
Its 1 us timer quantum is a deadline representation, not a measured LINE
resolution. The HRTIM compare register is preloaded at a carrier boundary.
The source does not align TIM3 to the carrier phase or eliminate the
asynchronous HRTIM-to-passive-bypass handoff.

## Rule-matched timer origin in the optional campaign build

The executor also has a `fi_stm32_us_executor_start_rule` entry point for a
previously admitted `FI_TRIGGER_RULE` PWM-duty plan. The caller passes the
trigger engine state, the final matching sample and a separately read current
control-loop tick immediately after `fi_trigger_rules_feed` returns `MATCH`.
The entry point requires the final stage to have matched, and checks that
the sample ID and timestamp agree with the state and current tick. A stale,
incomplete or mismatched match fails closed through `safe_off`; calling the
ordinary TIMER `start` on a RULE plan also fails closed. RULE plans with a
negative offset require the capability's explicit opt-in and still need a
first event at or after 100 us. The 351 us delay and -60 us offset example
therefore has a 291 us first deadline after **TIM3 starts**, with no output
before the software match. The executor checks the exact number of applied
shape and restore events before reporting DONE.

The optional `BOARD_A_FI_US_DEV` build now binds this API to the Board A
`FI_CAMP_PWM_PLAN_US`/RAM campaign path. A logically impossible RULE has
physically timed out with zero output events and an unchanged full-flash
readback. A matching RULE-to-LINE waveform still needs Board B capture.
The API gives a defined software timer origin, not an electrical edge
timestamp; the existing RULE evaluator samples once per millisecond. The
connected caller keeps trigger state coherent while starting, holds TIM3 IRQ
masked until the guarded start returns, checks the baseline PWM, and retains
the PA10, HRTIM and lease guards. The module cannot independently
prove that a supplied platform tick came from the clock, or cut output if
the CPU stops servicing all interrupts. Native register-mock C89 sanitizer
tests cover a matching six-event plan, a two-point biphasic shape, wrong start
API, stale or incomplete match evidence, early-offset rejection, cancellation
and event-count fault.

Board B WATCH measurements on the existing installed campaign captured
approximately 76/252 ticks high in passive PWM-IN bypass (30%), 126/252
while armed at campaign baseline (50%), and 155/156 ticks during the action
(about 61.5%). It measured 674 action periods over 998.624 us and one
273-tick period at disarm handoff. Thus the current campaign baseline does
not clone PWM-IN before perturbing it. The TIM3 development executor also
starts from a user-selected baseline; it does not yet implement finite
follower perturbation or 1:1 PWM-IN replay. The observed handoff anomaly and
the lack of electrical timing validation remain blockers for claiming
microsecond-accurate physical output or target-qualified operation.
