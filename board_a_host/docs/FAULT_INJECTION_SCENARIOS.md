# Board A fault-injection simulation catalogue

12 December 2026 · WeAct Studio STM32G474 Core Board (Long), STM32G474CEU6

This catalogue turns published fault-injection experiment patterns into
reproducible development cases for the HRTIM PWM-VID V4.3 fixture. Board A
owns the trigger, finite action and stop decision. Pico 2 W provides a USB
development bridge and may supply a test trigger after a deliberate cable
reroute. Board B supplies PWM-IN and SENSE stimulus, observes LINE, and can
serve as a programmed target-response emulator. An emulator result is a test
of Board A's decision logic. It is not evidence that a target MCU or supply
rail experienced a fault.

## Patterns from published projects

| Project | Reusable experiment pattern | What V4.3 can exercise |
| --- | --- | --- |
| [ChipWhisperer glitch API](https://chipwhisperer.readthedocs.io/en/v6.0.0b/scope-api.html) | An external trigger, trigger offset, pulse width, repeat count and multiple glitch offsets are distinct settings. The documentation also distinguishes single-shot and continuous trigger behavior. | Express the same settings with explicit units in Board A plans. Quantify trigger-to-LINE latency on Board B before claiming a time resolution. |
| [ChipWhisperer Glitch Explorer](https://github.com/newaetech/wiki.newae.com/blob/master/Glitch_Explorer.mw) | Sweep ranges, steps, repeats and a normal-versus-successful response classifier are separate campaign inputs. | Exercise bounded Board A search and typed stop predicates with a deterministic Board B response emulator. |
| [Pico Glitcher and Findus](https://github.com/MKesenheimer/fault-injection-library/blob/master/docs/overview.md) | Edge and serial-pattern triggers are paired with a separate voltage stage, level shifting and target power control. | Exercise Board A's PWM-IN and SENSE trigger recognizers. A rail glitch needs a separately rated stage and a probe. |
| [pico-ga100vfi](https://github.com/dalzyu/pico-ga100vfi) and its [adaptive-search model](https://github.com/dalzyu/pico-ga100vfi/blob/main/docs/ADAPTIVE.md) | A hardware PMBus pair, reset edge, measured rail and bounded outcome-guided search are treated as different resources. The repository includes simulated target classes for planner testing. | Build simulated response classes first. Actual PMBus requires PA15/PB7 target leads and a regulator profile. |
| [FaultyCat firmware](https://github.com/ElectronicCats/faultycat-firmware) and [campaign tools](https://github.com/ElectronicCats/faultycat-tools/blob/main/docs/02-Usage-Guide.md) | Trigger acquisition, actuation, logic capture and sweep control are separate device functions. A trigger timeout ends an attempt without an output event. | Keep an explicit trigger-to-action trace and a finite timeout. Use Board B edge capture to test timing; V4.3 cannot reproduce an EMFI or crowbar waveform. |
| [ChipWhisperer CW313 target board](https://github.com/newaetech/chipwhisperer-target-cw313/blob/main/README.md) | The target exposes separate glitch, reset trigger and measurement connections. | Keep command, physical LINE capture, SENSE sample and target response as separately recorded evidence. |

The published timing and voltage numbers belong to their own circuits. No
voltage value or timing tolerance from those projects is a calibration for
this V4.3 assembly.

## Existing fixture connections and evidence classes

Board B PA8/PA5 can stimulate Board A PWM-IN. Board B PA4 can stimulate Board
A SENSE through the existing cable. Board B PA7 can observe LINE. Pico 2 W
bridges USB to the two USART3 interfaces. The V7.8 physical archive measured
LINE edge timing with Board B's 170 MHz timer, whose individual tick is about
5.88 ns. Board A's current train-window scheduler and SENSE polling use a
1 ms timebase. Pico USB and UART arrival timestamps establish message order,
not an electrical edge time. See the [V7.8 qualification](../../qualification/V78_QUALIFICATION.md)
and [interface limits](FAULT_INJECTION_INTERFACE.md).
The [C89 microsecond schedule](../../board-a/firmware/fault/MICROSECOND_SCHEDULE.md)
is linked into the optional development image currently installed on Board A.
Earlier targetless Board B captures resolved three positive and three negative LINE
action windows, each about 197–199 µs wide. The schedule's 1 µs units describe
requested TIM3 deadlines; the captures do not establish an electrical
trigger-to-LINE delay or a target rail voltage.

Earlier independently archived development images ran on all three boards.
Board A recognizes bounded 1–16-period consecutive PWM-IN high-time
patterns with optional period windows, supports four measured-SENSE stop
conditions, accepts a bounded postfix mixed-rule trigger, and adds a positive
offset with sweep axis and post-action response rules. The 16-step high-only,
offset/predicate and response-rule additions completed targetless connected
checks; the offset raw runner failed an enum postcheck and the pinned offline
regression revalidated its physical evidence. A three-step high/period pattern physically
triggered a finite LINE action at an observed 83/252 TIM2 ticks. A mixed
PWM high/period AND SENSE rule matched at 83/252 ticks and 994 mV and caused
one finite LINE action; the same PWM at a measured 1,503 mV SENSE timed out
with zero actions. Board B independently captured 202,505 LINE periods during
the matching action with zero reported capture loss. Board B also emulated a
target response by changing its SENSE stimulus on the second matching LINE
window; Board A stopped on a simulated target response in nine bounded
runs, including three on the earlier RAM campaign image. The latest two runs configured
a four-candidate, two-axis grid and stopped after candidate indices 1 and 3.
See the [development evidence](../../qualification/development-20261212/).
The mixed rule evaluates the latest complete PWM period and a fresh SENSE
conversion once per millisecond; it does not prove that the two electrical
events coincided or that every intervening PWM period matched. The target is
simulated, and electrical trigger-to-output latency, short PA4 waveform shape
and target rail voltage remain unmeasured.

## Simulation matrix

Each row specifies a reproducible experiment. `Current` means the fixture
already has the needed signal path; the implementation state below identifies
which cases have physical evidence. `Reroute` means a cable or dedicated target emulator
image is required. `External` means the V4.3 fixture lacks the actuator or
measurement hardware. The target-response emulator should use a deterministic
seed and emit one of `nominal`, `changed`, `reset`, `no_response` or `invalid`.
Board A must treat `no_response` as inconclusive unless a target-specific
protocol defines it as a valid outcome.

| ID | Connection | Stimulus and target behavior | Expected Board A decision and evidence |
| --- | --- | --- | --- |
| S01 | Current | Board B emits a stable PWM-IN carrier and observes pass-through LINE. | Log carrier period and high-time distribution. Classify no missing or extra LINE edges. |
| S02 | Current | Board B emits a stable carrier. Board A applies a finite positive high-time shift. | Board B captures the requested count and signed shift. Board A journals start, result and output-off state. |
| S03 | Current | Repeat S02 with a negative high-time shift. | Signed shift and recovery match the independently captured LINE edges. |
| S04 | Current | Board B varies PWM-IN duty while keeping carrier frequency stable. | Detect whether LINE follows each input pulse, report lag, missed periods and any stale-duty behavior. An earlier installed follower passed an aggregate variable-duty run; individual carrier-cycle identity remains unproven. |
| S05 | Current | Board B creates a short PWM-IN dropout before an armed trigger. | Trigger times out or capture loss faults. No action follows the missing input. |
| S06 | Current | Board B injects malformed PWM periods around the 8–2046 tick admission range. | Reject or fault on period/high-time bounds. Record the loss code and output-off readback. |
| S07 | Current | Board B emits a three-step PWM high-time pattern with overlapping prefixes. | The new sequence matcher fires once after the complete consecutive pattern. Compare raw input capture and first LINE change. |
| S08 | Current | Board B emits a near match with an intervening wrong period. | No action before the bounded trigger timeout. Preserve the observed pattern and timeout record. |
| S09 | Current | Board B emits a matching pattern after a long queue of PWM periods. | Bound capture backlog and measure actual trigger-to-action latency. Record any capture loss. |
| S10 | Current | Board B DAC S crosses into a configured SENSE range twice. | Arm each attempt only after the required crossing and capture two distinct LINE actions. |
| S11 | Current | Board B DAC S holds just outside an inside-range stop condition. | Exhaust a finite candidate list and log each measured SENSE value. |
| S12 | Current | Board B DAC S enters the inside range on a chosen candidate. | Stop at that candidate and append a terminal record. The selected candidate must be reproducible from the journal. |
| S13 | Current | Repeat S11 and S12 for outside, at-least and at-most stop modes. | Check inclusive boundary behavior and the logged predicate mode. |
| S14 | Current | Alternate SENSE codes around a threshold on successive 1 ms samples. | Characterize false crossing rate and the existing two-sample debounce. No sub-millisecond SENSE claim. |
| S15 | Current | Sweep signed shift, delay, window width, interval, count and lease over a small, prevalidated grid. | Confirm candidate order, cooldown, capacity reservation, stop-on-condition, exhaustion and output-off state. |
| S16 | Current | Cancel during cooldown, during a train window and after a terminal result. | No later output. The journal distinguishes abort, cancellation and completed attempts. |
| S17 | Current | Corrupt a proposed shape or axis before commit in a host simulation. | Reject the whole configuration and preserve the last valid committed state. |
| S18 | Current | Replay recorded input and SENSE traces into a software model with deterministic noise and clock drift. | Compare classifier and campaign decisions against the expected trace oracle across Python 3.9 and 3.15. |
| S19 | Current | Board B watches LINE and changes its SENSE DAC stimulus only on a selected matching window. | Board A stops on its measured SENSE predicate; preserve Board B window count and Board A attempt and flash records. The current emulator has a scalar DAC response rather than a typed `changed` protocol. |
| S20 | Reroute | Emulated target occasionally returns `no_response`, resets or malformed frames under a fixed seed. | Keep these outcomes distinct from `changed`. Confirm bounded retry, timeout and terminal logging. |
| S21 | Reroute | Pico 2 emits a reference trigger edge on an intentionally rerouted GPIO while Board B timestamps both trigger and LINE. | Measure trigger-to-action distribution and jitter. The existing Pico UART timestamp alone cannot establish this interval. |
| S22 | Reroute | Board A PA4 at J15 drives a defined high-impedance Board B analog input, with common ground and stated load. | Measure DAC offset, gain, clipping, slew and recovery for finite up/down and multi-point shapes. No target rail is implied. |
| S23 | Reroute | Board B emulates a documented PMBus regulator on a newly wired PA15/PB7 bus. | Test ACK/NACK, readback, mode entry, finite setpoint sequence and nominal restore against a bus trace before any real regulator run. |
| S24 | External | An independently rated rail stage and rail probe reproduce a target supply pulse. | Compare commanded and measured voltage minimum, duration and recovery. No such stage or probe is currently on V4.3. |
| S25 | Current | Board B supplies a PWM carrier with high/period inside configured windows and SENSE inside a range. | A three-node sampled PWM/SENSE AND rule triggers one finite LINE action; preserve exact indexed readback, full hash, both input readings, journal and independent LINE capture. |
| S26 | Current | Keep the PWM carrier matching but move Board B SENSE outside the rule range. | The same rule times out with zero attempts and output events, while recording input samples and a safe final state. |
| S27 | Current | Configure eight distinct sweep axes and a two-point action shape, each axis at one value. | Commit the extended schema, execute one finite action, capture LINE independently and verify the journal. This checks schema/actuation, not a multi-value axis search. |
| S28 | Current | Configure a four-candidate grid over baseline and signed shift. Board B changes SENSE after either its second or fourth matching LINE window. | Board A stops at candidate index 1 or 3, logs attempted candidates and the terminal condition, and preserves both axes in flash. Independently capture each candidate's LINE duty in a later run to qualify the commanded values. |
| S29 | Current | Give Board A a timer trigger, positive action offset and two-candidate SENSE predicate search; Board B changes SENSE on the selected LINE attempt. | Targetless physical run produced two LINE attempts, 999 mV valid/nonmatch then 1,502 mV valid/outside-range match, exact flash/RAM records, and safe cleanup. Raw JSON says `passed:false` because its runner expected the wrong analog-range enum; the pinned offline regression revalidated it and passed. Configured offset readback passed; electrical offset timing was not measured. |
| S30 | Current | Board B emits a 16-period PWM-IN sequence for the high-time-only matcher. | Targetless physical run passed exact indexed step readback, one finite LINE action after the sequence, independent LINE capture, and safe cleanup. A 16-step period-aware sequence and near-match rejection need separate evidence. Electrical trigger-to-LINE latency was not measured. |
| S31 | Current | Board B changes its simulated SENSE input from 1,000 to 1,300 mV on the first captured LINE attempt. Board A evaluates a post-output SENSE-delta rule. | Targetless physical run passed with Board A SENSE 999→1,301 mV/delta 302, exact rule and result readback, independent LINE capture and safe cleanup. The baseline was captured before output enable and can precede the action by the configured delay. |
| S32 | Current | Board B varies PWM-IN duty while Board A follows it, first at identity and then with a 400-count high-time extension. | Board B measured a 73,610 ps increase in mean falling-edge delay versus a 73,529 ps requested extension, with a −19 ps change in mean rising-edge delay. Both modes stopped safely. This does not prove a voltage change at a target regulator. |
| S33 | Current | Board B DAC S steps SENSE between two known levels while Board A remains disarmed and records bounded raw ADC samples. | The active-image recorder captured two complete 32-sample, 40 ms traces with eight low and 24 high samples each. Pico accepted all CRC-checked pages, including a CRC above 2³¹. A five-code regression passed with maximum three-code difference and zero relative tick jitter; Python 3.9/3.15 reports agreed byte for byte. Outputs stayed off and the flash journal was unchanged. |
| S34 | Current | Board A schedules three finite positive and negative PWM duty shifts after a 351 µs delay and −60 µs offset, with 198 µs width and 150 µs gaps. Board B records individual LINE carrier cycles. | Both directions passed on an earlier installed TIM3 development image. Board A completed six transitions and ended off; Board B resolved all three action windows in each capture. The observed window widths were about 197–199 µs. The WATCH origin is the passive-to-baseline handoff, so these captures do not establish electrical trigger-to-LINE latency or target rail voltage. |
| S35 | Current | A four-candidate, two-axis RAM-only campaign stops when Board B changes its simulated SENSE response on the fourth attempt; repeat with no matching response. | The found case stopped at the selected fourth attempt and the other exhausted its finite grid. Both left Board A off and Board B passive. Board A's application and 2,028-record flash journal remained byte-identical across full-flash readback. This qualifies the simulated stop decision, not a fault in an MCU. |
| S36 | Current | Board B varies PWM-IN duty while Board A reproduces the waveform on LINE, then repeats with a fixed 400-count high-time extension. | Board B's paired edge capture showed 64.705–76.470 ns rising delay and 105.882–123.529 ns falling delay for identity replay, then a 73,603 ps mean falling-edge shift for the extension, versus 73,529 ps requested. No capture loss was reported. Aggregate edge timing does not prove a voltage change at a regulator input. |
| S37 | Current | While disarmed, configure three post-action Boolean response rules: elapsed-only, SENSE OR elapsed, and SENSE AND elapsed. Attempt RAM-only admission without issuing RUN. | An earlier installed response guard returned `valid=0` for the two rules that could succeed without an external SENSE observation and `valid=1` for the grounded AND rule. Pico's rejected frames retained Board A's raw summaries. The grounded rule committed in RAM, but no attempt was started. Output events stayed at zero, A/B ended safe, and the flash journal was unchanged. |
| S38 | Current | Board B emits PWM-IN cycles with changing period but one exact 4,000-basis-point duty cycle. Pico contributes an event inside a bounded skew. | The installed duty-range rule compares integer high/period products. A one-tick near miss must time out with zero output. The 35-case offline suite models both paths; connected positive-trigger qualification is pending Board B UART recovery. |
| S39 | Current | Board B emits a three-observation duty run, then repeats with a missing sample ID and a stale observation. | The installed duty-run rule accepts only fresh, consecutive 1 ms rule samples and rejects gaps. The offline rig models complete cycle IDs; its cadence is not a measurement of Board A's sampler. Positive physical qualification is pending. |
| S40 | Current | Board B acts as a deterministic SENSE response emulator while a shape grid varies selected parameters. The command exposes 16 field types, including timing, duty, shape kind and piecewise anchors, with at most eight axes per finite grid. | Six [no-output COMMIT cases](../../qualification/development-20261212/shape-grid-commit-regression-py39.json) admitted 88 prevalidated candidate settings and varied every field on the installed Board A/Pico images, with all outputs off and the flash journal unchanged. Triggered LINE output and external-response stopping remain pending a working Board B observer. |

## Common per-attempt record

Store the configuration hash, firmware identity, candidate index, trigger
type, requested and effective parameter values with units, input capture
status, Board A action timestamps, independent LINE edges, SENSE samples,
emulator response, predicate result, cancellation or fault reason, and final
safe-state readback. An unavailable observer gets an explicit unavailable
value. A physical target run also needs rail samples at a rate matched to
the intended glitch width and a target-specific outcome reader.

Search completion means a recorded condition was met, the finite budget was
exhausted, or a terminal fault occurred. A recorded setpoint or absent target
response does not prove a voltage dip or a successful fault.

## Implementation state

The V7.8 archive covers S01–S03, portions of S10–S12 and S15–S16 on a
targetless fixture. The December 12 development runs add physical high-time
and period-window matches, wrong-period rejection, all four SENSE predicate
modes, nine response-driven S19 emulator searches, a combined S07 trigger
to LINE action, and S25–S28. The current-image S25 run captured 202,505
LINE periods without Board B loss; S26 processed 607,332 matching-PWM periods
and 870 mixed-rule samples with zero output. S27 physically exercised eight
one-value axes and a two-point shape. S28 configured two axes with two values
each. Its first run stopped after index 1 and exercised only the baseline
axis; its full-grid run attempted all indices 0 through 3, selecting both
values on both axes before the target emulator reported success. Configuration
and attempt indices were verified in flash, but per-candidate LINE duty was
not independently measured. The consecutive-pattern tests used the
same bounds for each step; deliberately varied step values remain untested
physically. S29–S31 completed bounded targetless physical runs. S29's raw
runner failed only its enum postcheck; the pinned
[offline regression](../../qualification/development-20261212/regression-new-features.json)
revalidated the physical evidence and passed on Python 3.9 and 3.15. S09 reaction latency
remains unmeasured. S20's distinct
`no_response` and malformed target outcomes and S21–S24's new signal paths
remain specifications. S04–S06 and S14 have offline cases but limited or no
matching physical evidence. The
[development record](../../qualification/development-20261212/) separates
measured behavior from simulations and planned tests. Its
[ten-case regression manifest](../../qualification/development-20261212/regression-ten-cases.json)
checks the archived physical outcomes and that stage's 1,780-record flash
validation and safe A/B readback; it does not represent ten new executions.
The newer [2,028-record full-flash archive](../../qualification/development-20261212/board-a-journal-epoch0-new-features-archive/manifest.json)
is the latest independently verified journal checkpoint, with only 20 free
slots. Rotation still requires an independent medium.
The later [variable-duty follower and extension comparison](../../qualification/development-20261212/physical-variable-duty-extend-400-refresh.json)
completed S04 at the aggregate capture level and S32 at one positive shift.
The separate [lease-expiry run](../../qualification/development-20261212/physical-variable-duty-lease-expiry.json)
observed Board A output off after the 100 ms software lease. Neither run
checks a hardware watchdog reset or every carrier cycle. S33 completed on the
disarmed targetless fixture. The
[saved recorder runs](../../qualification/development-20261212/physical-active-diag-sense-unsigned-fix-repeat.json)
and [regression report](../../qualification/development-20261212/physical-active-diag-regression-py39.json)
verify a slow SENSE step, not an injection waveform or target rail. A retained
[failed repeat](../../qualification/development-20261212/physical-active-diag-sense-repeat.json)
found a saturated unsigned CRC print; the
[failure analysis](../../qualification/development-20261212/diag-repeat-crc-failure-analysis.json)
shows the actual CRC exceeded 2³¹. The installed fix was qualified with a
later CRC of 4,150,454,448.

The current TIM3 development image also completed S34 in both directions:
[positive](../../qualification/development-20261212/physical-us-three-pulse-up-urs.json)
and [negative](../../qualification/development-20261212/physical-us-three-pulse-down-urs.json).
The [independent raw-capture regression](../../qualification/development-20261212/TIM3_PHYSICAL_QUALIFICATION.md)
rechecked every Board B period/high pair, command transcript, safe state and
full-flash preservation on Python 3.9 and 3.15. A later
[positive repeat](../../qualification/development-20261212/physical-us-three-pulse-up-after-b-uart-crlf.json)
passed after Board B's UART parser update. S35's
[found](../../qualification/development-20261212/physical-ccm-ram-campaign-found-after-b-crlf.json)
and [exhausted](../../qualification/development-20261212/physical-ccm-ram-campaign-exhausted-after-b-crlf.json)
runs used the CCM-backed RAM log and left the flash journal unchanged. The
current [follower](../../qualification/development-20261212/physical-variable-duty-follower-after-urs-b-crlf.json)
and [extension](../../qualification/development-20261212/physical-variable-duty-extend-after-urs-b-crlf.json)
runs cover S36. A later S33 repeat moved the observed SENSE transition by
one 40 ms sample; the [transition-aligned regression](../../qualification/development-20261212/FI_DIAG_STEP_ALIGNMENT.md)
accounted for every plateau sample and passed within a four-code tolerance.

The current [elapsed-only](../../qualification/development-20261212/physical-response-guard-elapsed-only.json),
[OR-bypass](../../qualification/development-20261212/physical-response-guard-or-bypass.json),
and [grounded-AND](../../qualification/development-20261212/physical-response-guard-sense-and-elapsed.json)
admission runs cover S37 without generating an output pulse. Their Pico
records retain Board A's raw rule summaries and independent safe recovery.
They prove configuration admission on the installed targetless image, not a
target response after an action.

A later targetless RAM-only repeat of S25/S26 used the installed combined
image without appending to flash. Its
[Python 3.9/3.15 adjudication](../../qualification/development-20261212/physical-ram-mixed-rule-adjudication-py39.json)
qualified one finite LINE action on a matching three-node PWM/SENSE AND
rule and no action on a nonmatching SENSE value. It checked the full 33-record
configuration prefix in each volatile log, terminal outcomes, exact board
identities and safe recovery. The two matching raw capture runners retain
`passed:false` because one handoff carrier period measured 794,117 ps and
another 1,752,941 ps; the nonmatch runner retains a final Pico session
expiry after its core checks. Separate recoveries found both boards safe.
The [later full-flash readback](../../qualification/development-20261212/board-a-after-ram-mixed-rule-validation.json)
found the installed application and 2,028-record journal byte-identical with
20 free slots. Board B's zero reported capture loss and aggregate extrema
do not establish every carrier cycle, electrical trigger-to-output latency
or a regulator rail response.

A later [passing trigger-centered WATCH run](../../qualification/development-20261212/physical-ram-mixed-rule-match-watch.json)
downloaded 1,153 raw LINE period/high pairs around a 500 ms delayed RAM-only
action. Board B observed a 126-tick armed baseline, 674 action periods at
155–156 high ticks (998.624 µs by summed 170 MHz timer periods), and a
76-tick passive bypass after disarm. One 273-tick period at the handoff is
retained in the raw sequence. Board A logged 33 configuration records and
four campaign/attempt/terminal records; the final A/B readback was safe.
The [post-WATCH flash validation](../../qualification/development-20261212/board-a-after-ram-watch-validation.json)
found the application and journal byte-identical, still 2,028 used and 20
free slots. This selected transition capture resolves the waveform handoff;
it is not a measurement of every campaign cycle, target rail voltage or a
common electrical trigger-to-LINE delay.
