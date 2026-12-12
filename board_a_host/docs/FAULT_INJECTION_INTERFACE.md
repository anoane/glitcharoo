# Fault-injection interface decision for a new MCU target

Status: targetless development rig physically exercised through 2026-12-12;
design mapping and implementation continue. No new target is connected or
qualified by this document. The V4.3 Board A, Board B, and Pico 2 rig is
described in [CONNECTED_BOARD_A.md](CONNECTED_BOARD_A.md). The latest
[development record](../../qualification/development-20261212/) covers the
16-step high-only pattern, two-attempt offset/predicate search and
post-action response-rule runs. The offset raw JSON retains `passed:false`
from a runner enum postcheck typo; the pinned offline regression revalidates it.
These runs used a simulated SENSE response and did not measure a target rail
or trigger-to-LINE latency.

## The example projects use PMBus, not a DAC

The three referenced GA100 projects use the target board's voltage regulator as
the actuator. Their Pico issues PMBus/I2C voltage commands, relates each command
to a reset release edge, and optionally samples the actual rail with an ADC.
During the glitch the regulator is placed under PMBus control; it is returned to
PWM-VID control afterward. Their host performs a bounded campaign and reads a
target-specific outcome after each attempt.

Sources:

- <https://github.com/dalzyu/pico-ga100vfi#what-it-does>
- <https://github.com/dalzyu/pico-ga100vfi#the-glitch>
- <https://github.com/portz3r0/pico-ga100vfi-console#fuse-console-this-forks-addition>
- <https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools#by-hand>

This means neither Board A LINE PWM nor Board A PA4 DAC is the required output
for that exact PMBus method. LINE PWM cannot command a regulator while its
voltage-control mode is PMBus. A DAC voltage is not a PMBus transaction.

## Choose the actuator from the new target's power topology

| Target interface | Appropriate actuator | Current rig status |
| --- | --- | --- |
| Regulator exposes PMBus/I2C voltage control | Board A hardware I2C plus a target reset/trigger lead, a rail probe, and a target-specific outcome reader | No target PMBus or reset leads. The existing Board A SCL/SDA leads do not form a hardware I2C pair; use spare PA15/PB7 with new leads. |
| Regulator accepts PWM-VID | Board A LINE, with a matching logic level, frequency, polarity, and validated duty-to-rail transfer | Connected V6.1 firmware can produce finite duty runs and playlists. Its 184 ps HRTIM count is an edge-placement increment, not a rail-voltage time resolution. |
| Regulator accepts an analog reference/control voltage | Board A PA4 DAC through a separately designed, wired, calibrated analog interface | V6.5 drives PA4 and checks it with Board A's internal ADC; the current cables do not route it to a target. The DAC cannot directly supply an MCU rail. |
| No externally controllable regulator interface | A separately rated power-rail injection stage, with current limit, return path, rail sense, and target-specific voltage limits | Neither LINE nor PA4 is a power-rail glitch source. |

For the example PMBus route, the target regulator determines the attainable
rail pulse shape and the command-to-rail delay. The example's reported
microsecond-scale lag is empirical for its GPU board; it must not be used as a
calibration for a different regulator. Arbitrary rail shapes require a source
whose measured bandwidth and current capability support them.

## Sense replay, trigger, and evidence

Board A already passes the PWM-IN logic signal through to LINE and can replace
it with its own HRTIM PWM when armed. That is a digital PWM-VID path. A 1:1
analog rail-sense replay with an added offset is a different circuit: sample
the source with known bandwidth and input protection, reproduce it through a
DAC and output buffer, and verify gain, offset, phase delay, slew, and clipping
against the actual target input. The existing Board B DAC S wire drives Board A
SENSE for bench tests; it does not drive the new target or Board A LINE.

Board B's digital edge timer resolves individual timer counts of about 5.88 ns.
Pico's current UART arrival timestamps are software timestamps, and native
Board B passive ADC frames do not resolve a single rail glitch. A campaign that
claims an actual voltage trough or shape needs a direct rail probe and a
triggered high-speed ADC or oscilloscope trace, with a common timing reference
to the command and target event. The setpoint alone is not measured voltage.

V7.7 retains bounded 1 ms PA4 and LINE duty campaigns with a Board A-resident SENSE
range stop predicate and either a sampled SENSE crossing or a captured PWM-IN
high-time crossing gate for each attempt. It also follows PWM-IN edges into
LINE with a fixed, bounded high-time shift on a stable carrier. A target
fault-injection campaign still needs a
hardware trigger interface for sub-millisecond timing, independent per-attempt waveform capture, a
target-specific outcome reader, and a complete waveform and outcome journal.
The campaign's 1 ms output updates do not implement a hardware-timed one-shot
pulse or a timed burst pattern. The edge follower does not adapt its duty
shift to an arbitrarily changing source duty.

Before a target driver is selected, record: regulator part/control mode; MCU
rail nominal/minimum/maximum voltage and peak current; available reset/event
signal and its electrical levels; allowed access to PMBus/PWM-VID/analog
reference; rail probe point and divider; expected pulse width range; and the
observable outcome that defines a successful defensive test.

## V4.3-preserving implementation contract

The operator selected two separate replay modes and ruled out major changes to
the V4.3 Board A. The existing switch and buffer circuit stays the Board A
LINE path. Added signal leads at unused MCU pins and a separately wired PA4
analog interface may be used, but each must be qualified on the real fixture.

### PWM-IN to LINE

The existing U3 path provides transparent PWM-IN to LINE pass-through while
Board A is not driving. Its propagation delay is finite, so "1:1" means each
input pulse produces one output pulse within measured tolerances, not zero
delay. When Board A takes over LINE through U1, a replay engine must first
capture PWM-IN period and duty, then emit a delayed copy with a selected duty
deviation. A variable input cannot be copied and modified in the same cycle
before its pulse width is known. The replay delay, missed-input policy,
handover behavior, and maximum input frequency are part of the command and
the measurement result.

For this mode, define each shot with explicit carrier, signed duty delta,
trigger source and edge/pattern, trigger-to-first-output delay, phase offset,
burst count, pulse width, pulse period, inter-burst interval, finite duration,
and a bounded duty-shape table or named shape. Each field needs a stated unit,
range, and quantization. A requested voltage shift is accepted only through a
target-specific, measured duty-to-rail calibration; otherwise the command and
log report duty units. The current 1 ms playlist is a slow profile, not a
one-shot fault scheduler. Faster shots require a new hardware-triggered
HRTIM/DMA or equivalent bounded engine and physical timing qualification.

### Analog SENSE to PA4

Analog SENSE replay is an independent mode. Board A samples its protected
SENSE input and emits a delayed, gain/offset-adjusted voltage from PA4 at J15
through a newly wired output interface. Admission must check source and output
voltage ranges, load impedance, sample rate, bandwidth, slew and clipping.
Sampling and regeneration introduce delay and error; the result must report
both. A separate analog pass-through/summing stage is required if the target
needs near-zero-latency analog identity while adding an offset. PA4 alone does
not drive a power rail.

### Triggers, observers, and campaign

The existing Board A inputs can detect PWM-IN edges, LINE edges, and SENSE
threshold events. Additional target status/reset wires can reach spare Board A
MCU pins without redesigning the buffer circuit. Simple edges/counts
can be handled in hardware; multi-edge or sampled patterns need bounded capture
and a recognition step with its measured reaction latency. A host-derived
trigger is allowed only with its coarser, measured timing class. No command may
silently promote a software event to a hardware-timed event.

During bench qualification, before a physical shot is reported as verified,
record the commanded plan,
actual output transitions from Board B's digital capture, Pico's independent
physical probe capture, target-rail samples from both where practical, timing
reference and calibration, capture loss/overrun counters, final output-off
readback, and the external outcome. Current Pico UART arrival time is not a
physical probe capture, and the current Board B passive stream is too sparse
for a single rail glitch. Both observer firmwares need triggered, bounded
capture paths and new probe leads. If a probe cannot resolve a requested shot,
the result is explicitly inconclusive.

Board A firmware must validate a finite search space before output, journal
every attempt including failures, enforce voltage/duty/time bounds and
cooldown, stop on a typed external predicate, and restore the target's nominal
state after each shot and on cancellation. It must not infer success from a
setpoint or from a missing target response alone. A host may configure and
read a run, but Pico 2 and Board B must not be required for target operation.

### Other actuator modes

PMBus can be added if the target regulator exposes a writable, documented
voltage-control interface. Board A's existing SCL lead reaches PB10 and SDA
lead reaches PB1; those pins are not a hardware I2C pair on STM32G474. The
accessible spare PA15 (I2C1_SCL) and PB7 (I2C1_SDA) can provide a hardware
I2C bus using two new target leads without changing the LINE circuit. This
pin choice still needs electrical qualification, and the current UART/Pico
wires must not be driven as a PMBus interface. Regulator-specific command
codes, mode changes, limits, and command-to-rail response belong in a target
profile. The same Board A campaign journal and outcome predicate can be
reused, but the PWM timing engine and arbitrary duty shapes do not map
directly to PMBus.

If the target has no controllable regulator input, an external rail-injection
module is required. It must be rated for the target rail voltage and peak
current, include a controlled return to nominal voltage, and expose a rail
probe point. Board A may command and time that module; neither LINE
nor PA4 can supply the MCU rail directly. This module can be separate from
V4.3 Board A, preserving the existing board.

## Implementation status

| Capability | Status |
| --- | --- |
| Transparent PWM-IN to LINE pass-through | Existing V4.3 circuit; physically exercised on the connected bench. |
| Finite connected HRTIM duty and 1 ms playlist | Existing V6.1 firmware and native host/Pico path; physically exercised on the connected bench. |
| Board A 16-step PWM-IN high-only pattern to finite LINE action | Current development image passed a targetless physical run with Board B independent LINE capture, exact indexed readback and safe cleanup. Varied period bounds at 16 steps and electrical reaction latency remain unmeasured. |
| Board A offset/predicate search | Current development image completed two targetless LINE attempts, ending in an outside-range SENSE match, with flash/RAM records and safe cleanup. The raw runner says `passed:false` from an enum postcheck typo; the pinned offline regression revalidated it. Configured offset values were read back, but their electrical timing was not measured. |
| Board A post-action SENSE response rule | Current development image passed one targetless simulated response run: Board A logged 999→1,301 mV, delta 302 mV, and Board B independently captured LINE. No target rail response was measured. |
| PWM-IN stable-carrier capture and modified LINE output | V6.2–V7.4 captures PWM-IN and passive LINE, then takes over LINE with a bounded free-running HRTIM compare offset. Board B measured that snapshot at 675 kHz and found phase drift. V7.5 adds event-driven edge replay and signed high-time shift; see the V7.5 row below. Arbitrary changing-duty shape transformation remains pending. |
| Board A variable-duty PWM-IN to LINE identity and positive extension | The installed HRTIM mode follows rising/falling input edges or adds a bounded positive delay to each falling edge. A targetless 400-count comparison on the current combined image measured a 73.624 ns falling-edge delay increase against 73.529 ns requested, with a −0.013 ns mean rising-edge difference and zero reported capture loss. Admission uses a bounded preflight, 100–30000 ms software lease, live PA10 recheck and 1 ms TIM4 rising-edge watch. It writes no journal records. Negative changing-duty shift, per-cycle envelope enforcement, independent watchdog shutdown and target rail behavior remain unqualified. [Mode contract](../../board-a/firmware/fault/VARIABLE_DUTY_FOLLOW.md). |
| Board A disarmed SENSE diagnostic and offline reports | The installed active image records 2–32 raw ADC3 codes at 10–100 ms intervals with configured code thresholds, millisecond ticks and CRC-checked pages. Two connected 32-sample Board B SENSE-step captures passed; the second exercised a CRC above the signed 32-bit maximum. The host derives event lists, waveform statistics, filters and bounded two-capture regressions. These samples cannot resolve a short rail glitch or provide calibrated target voltage. [Recorder protocol](../../board-a/firmware/fault/FI_DIAG.md) and [host reports](ACTIVE_FI_DIAG.md). |
| Board A timer-triggered PA4 pulse sequence | V6.4–V6.6 implements a validated finite square pulse train with signed voltage step, delay, width, interval, count, 1 ms scheduling, event count, lease and automatic off. Positive and negative pulses passed Board A internal ADC readback; actual edge timing and target voltage were not independently measured. Sub-millisecond shapes remain pending. |
| Analog SENSE capture to PA4 with gain/offset | V6.3–V6.6 firmware samples SENSE through its V4.3 1:2 divider from the 1 ms SysTick interrupt at a 1–100 ms interval, applies bounded gain/offset and delay, and drives the internal PA4 DAC pin under a finite lease. Fixed and changing source tests passed internal ADC2_IN17 readback with zero sample overrun. The target output wire and load qualification remain pending. |
| Target PMBus voltage-control driver | The portable LINEAR16/PEC codec and a bounded I2C1 register transport for PA15/PB7 pass host register tests, ARM compilation and selected static checks. The transport is not linked into V7.7 and has no target connection. Regulator-specific command, mode-switch, readback and nominal-restore sequences remain unimplemented. |
| Triggered Board B LINE shot capture | The installed Pico bridge admits bounded, typed Board B `WATCH LINE` during a verified Board A RAM campaign. A [targetless matching run](../../qualification/development-20261212/physical-ram-mixed-rule-match-watch.json) retained 1,153 raw 170 MHz period/high pairs around a 674-period, 998.624 µs action and one 273-tick handoff period, with zero reported capture loss and safe final readback. Pico has no independent electrical LINE probe; the rig has no shared trigger/LINE time reference or target rail probe. |
| Board A RAM-only mixed-rule campaign | A three-node PWM high/period AND SENSE rule caused one finite LINE action on matching synthetic inputs and timed out with zero output on nonmatch. [Offline adjudication](../../qualification/development-20261212/physical-ram-mixed-rule-adjudication-py39.json) preserves the raw finite-capture handoff anomalies and Pico session-expiry failure. The [post-WATCH flash validation](../../qualification/development-20261212/board-a-after-ram-watch-validation.json) found the 2,028-record journal byte-identical with 20 slots free. This is targetless development evidence. |
| Standalone C89 microsecond event schedule | The [unlinked schedule core](../../board-a/firmware/fault/MICROSECOND_SCHEDULE.md) validates bounded 1 µs PWM deadlines, including a 351 µs nominal delay, −60 µs offset, 198 µs width, 150 µs gap and three pulses. Native sanitizer, Arm C89 and C11 builds, and independent source review passed. No TIM3 campaign driver, electrical microsecond timing or target-qualified output is installed. |
| Per-attempt physical waveform qualification and external condition reader | The host development core can evaluate bounded external numeric ranges and contiguous sample patterns after an attempt; no connected target response or calibrated per-attempt waveform has been qualified. Board A does not read arbitrary external outcomes. |
| Development campaign control and per-attempt journal | `board_a_host/fault_campaign.py` implements a host backend contract, finite grid, bounded nested external predicates including numeric ranges and sample patterns, two required raw observer artifacts, safe-off checks, cooldown, and cancellation. This is a simulated and bench-development tool; it does not meet the Board A-only runtime requirement. |
| Board A-resident finite PA4 development campaign | V6.6 prevalidates up to 63 DAC pulse attempts, runs them on Board A without Pico or Board B decisions, measures SENSE after each attempt, stops on a typed analog range, and appends CRC-checked 32-byte records to reserved on-chip flash. Full campaign plan and predicate records precede each run. Exhaustion, early stop, cancellation, signed downward settings, reset persistence and firmware-update persistence passed on the connected bench. There is no target connection or independent waveform/rail capture; interrupted runs remain incomplete and do not resume. |
| Board A-resident finite LINE duty campaign | V6.7 applies the bounded sweep and flash journal to 12-bit HRTIM duty codes. An upward one-shot stopped on a 1992 mV SENSE input; a two-attempt downward sweep exhausted on 999/1004 mV. Board B measured all duty plateaus at a stable 675 kHz carrier. Its independent 1 ms duty log measured 501/700 ms for a requested 500/700 ms delay/width, and 201 ms first delay, three 100 ms widths and two 150 ms intervals for a 200/100/150 ms plan, with zero logging overrun. Board A returned LINE off and the arm gate high. Sub-millisecond transitions and rail voltage remain unqualified. |
| Board A-resident multi-point LINE and PA4 shapes | V6.8 adds up to 32 ordered points per attempt and a second journal schema that records every point. Board B measured the three-point LINE sequence at a 200 ms delay and 100/101/100 ms dwells in 1,200 consecutive 1 ms windows with zero overrun. Board A internal ADC measured its three PA4 levels at 1798/1296/1998 mV against 1800/1300/2000 mV requests. Both attempts stopped on the Board A SENSE predicate, disarmed, and persisted in a 322-record flash archive. External PA4 load, target rail and sub-millisecond timing remain unqualified. |
| Board A-resident indexed shape sweep | V6.9 adds an axis for the signed delta or time of any existing shape point. Board B measured two finite LINE duty attempts at 2600/2800 final point codes and another two attempts with point 2 shifted from 200 to 220 ms. Both 1,600-window, 1 ms logs had zero overrun, and Board A stopped after exhausting each search. ST-LINK independently read 378 sequential CRC-valid flash records, including both indexed axes. |
| Board A cancellation during cooldown | V7.0 makes plain `STOP` cancel the waiting campaign before disarming LINE. The physical run had no second output in 1,379 later 1 ms Board B windows, and the cancellation terminal persisted to flash. |
| Board A SENSE crossing trigger | V7.1 gates the first attempt on an outside-to-inside SENSE range crossing, requiring two inside 1 ms samples. An autonomous Board B SENSE waveform triggered one LINE shot; Board B measured a 101 ms delay and 200 ms pulse. The same trigger started a PA4 DAC shot with 1497/1797 mV internal ADC readbacks against 1500/1800 mV requests. A constant outside-range SENSE faulted after 300 ms with zero output events and 650 passive LINE windows. ST-LINK independently read 548 sequential CRC-valid flash records, including the trigger configuration and terminal fault. Later sweep attempts remain timer based. |
| Board A SENSE trigger for each sweep attempt | V7.2 re-arms the crossing gate after cooldown for every attempt. Board B drove distinct SENSE crossings and captured two LINE duty shots at 101 ms delays and 200 ms widths in 2,200 consecutive 1 ms windows with zero overrun. A one-crossing fixture produced one 300 ms shot followed by a missing-second-crossing timeout; Board B captured no further pulse in 1,900 windows. Board A faulted with code 7, disarmed, and persisted the terminal. ST-LINK read 650 sequential CRC-valid records. |
| Board A PWM-IN high-time crossing trigger | V7.4 captures PWM-IN edges into TIM2/DMA at 170 MHz and gates every attempt on an outside-to-inside high-time crossing. The fast reader processed 358,666 periods without capture loss in the physical crossing run. Board B measured a 100 ms delay and 200 ms LINE pulse. A separate one-crossing fixture made one 301 ms shot, then timed out before the second attempt; Board B captured no further pulse in 1,900 windows. ST-LINK read 748 sequential CRC-valid records. Input edge resolution is 5.88 ns, but trigger-to-output scheduling and independent LINE measurements remain 1 ms. |
| Board A PWM-IN event replay and fixed high-time shift | V7.5 follows PWM-IN rising edges via HRTIM and resets LINE on each falling edge or at a bounded signed shift. Board B captured seven 100 ms modes at 675 kHz with 67,502–67,506 matched source-to-LINE periods per run and zero missing/extra pairs or DMA loss. The ±96, ±400 and ±800 count settings changed averaged LINE high time by 17–147 ns relative to the measured sync bias, within 1.1 ns of the requested shift. Sync LINE high time is 41.8 ns wider than source. The hardware missing-falling-edge fallback is configured but not physically isolated. No target rail was measured. Physical evidence (historical sibling: `unattended-2026-12-10/V75_QUALIFICATION.md`). |
| Board A finite PWM-IN high-time shift train | V7.6 adds 1 ms scheduled windows of ±96–4,096 HRTIM counts while HRTIM follows every stable PWM-IN edge. Positive and negative two-window 400-count trains measured 149–150 ms delay, 100 ms windows and 100 ms interval on Board B. Separate 100 ms captures contained about 67,505 matched source-to-LINE edges without loss and measured ±73.5 ns averaged high-time change. The scheduler quantum is 1 ms; each edge is hardware timed. Physical evidence (historical sibling: `unattended-2026-12-10/V76_QUALIFICATION.md`). |
| Board A persistent finite-train attempt log | V7.7 reserves five slots per train and writes plan, captured source, start, and result/abort in the reserved CRC-checked flash journal. Two physical ±400-count trains completed and a third was stopped during its shift window; each produced exactly five records. ST-LINK independently read 788 valid sequential records, including 15 new train records; 773 preexisting records were byte-identical. An interrupted start remains visible and does not auto-resume. Physical evidence (historical sibling: `unattended-2026-12-10/V77_QUALIFICATION.md`). |
| Board A-resident live, resumable physical fault campaign | Not implemented; no target fault actuator, high-resolution triggered capture or target outcome driver is connected. The flash log preserves commanded plans and decisions, not actual target waveforms. |

The host development campaign core requires Pico 2 and Board B traces for
bench qualification. V7.7 independently prevalidates finite candidates,
drives LINE or PA4, checks its own SENSE input, and writes its on-chip flash
journal. Its edge follower is hardware timed, but campaign shot timing is
still 1 ms. Hardware-timed external campaign triggers, Board A rail/LINE
captures, and a target outcome input remain to be integrated. A simulated host backend is reported
as `classification=simulated`.

### Board A-only control and USB wiring

The [WeAct long-board schematic](https://github.com/WeActStudio/WeActStudio.STM32G474CoreBoard/blob/master/Hardware/QFN48/WeAct-STM32G474CoreBoard_Long/WeAct-STM32G474CoreBoard_Long_V10%20SchDoc.pdf)
connects the USB-C receptacle's D− and D+ to STM32 PA11 and PA12. The
[STM32G474 datasheet](https://www.st.com/resource/en/datasheet/stm32g474pb.pdf)
lists those pins as USB_DM and USB_DP. This verifies electrical capability for
USB device communication; the current development firmware does not
implement USB CDC, and the charger's power-only connection cannot establish a
PC data link. Existing ST-LINK SWD can flash a prepared image and later
retrieve the journal. The current firmware accepts campaign configuration
over USART3, which the Pico bridge presently carries; a direct 3.3 V
USB-to-UART adapter on the same leads could carry those commands without
Pico after cable qualification. A boot-time SWD-staged configuration reader
and USB CDC are not implemented. Once configured, Board A executes the
bounded PA4 or LINE duty run and SENSE stop decision without a host or Pico command.
`board_a_host/direct_board_a.py` now provides an identity-checked direct USART3
command transport and a finite campaign wait directive. It always requests
campaign cancel, DAC off and STOP at the end, then checks the Board A output
state. Its fake-serial tests pass on Python 3.9 and 3.15. It has not been
physically tested because a direct USB-to-UART adapter is not connected.

Pico 2 and Board B are bench stimulus and independent measuring instruments
only. The deployed run must continue if either is absent. The operator permits
rerouting their signal cables for a target run. For hardware I²C, PA15 at A15
and PB7 at A22 provide I2C1_SCL and I2C1_SDA respectively according to the
[STM32G474 pin tables](https://www.st.com/resource/en/datasheet/stm32g474pb.pdf);
they require two signal leads plus a common return and suitable pull-ups at
the target voltage. The existing PB10/PB11 SCL/SDA leads are not an STM32G474
hardware-I²C pair.

### Current implementation boundary

`board-a/firmware/fault/` now contains strict C89 portable components for finite
shot plans, timestamped PWM edge classification and steady-carrier replay
conversion, exhaustive prevalidation of sweeps (maximum 500 attempts), typed
external predicates and cooldown/timeout state transitions, a bounded digital
timing-pattern matcher, analog SENSE-to-DAC code conversion with explicit
gain/offset/delay/slew, PMBus LINEAR16 setpoint and PEC encoding, and a
CRC-protected 32-byte journal record codec. Host sanitizer tests, ARM
cross-compilation, clang-format, selected clang-tidy and Cppcheck checks pass via
`make quality` in that directory. The V6.2–V7.4 flashable Board A runtimes link
the replay core; V6.3–V7.4 also link the analog converter and PA4 DAC driver.
V6.4 links the plan validator into its live PA4 pulse scheduler. V6.5 also
links the finite sweep, campaign state machine and CRC record codec into a
RAM-backed development campaign. V6.6 links the reserved-flash append driver,
store and complete campaign configuration codec. V6.7 adds a C89 finite
LINE duty pulse scheduler. V6.8 extends both PA4 and LINE campaigns to
multi-point shapes and journals all point definitions. V6.9 adds indexed
point-delta and point-time sweeps. V7.0 closes the cooldown cancellation gap.
V7.1 adds a sampled SENSE threshold trigger for the first attempt and logs its
thresholds and timeout. V7.2 re-arms that gate for every sweep attempt after
cooldown. V7.4 adds a PWM-IN high-time crossing gate with a fast TIM2/DMA
capture reader and capture-loss detection. ST-LINK independently read 748 valid
records after V6.6–V7.4 campaigns, resets and firmware
updates. The scanner also rejects a programmed slot after an erased gap.
Board B measured stable LINE duty plateaus and Board A measured its own PA4
pin internally.
USB CDC, target integration of the compile-only I2C1 transport, ADC-to-DAC DMA,
hardware-timed trigger-to-output scheduling, and changing-duty HRTIM
transformation remain pending. Variable-duty identity and a 400-count positive
high-time extension passed targetless waveform checks, with no target rail attached.
The V6.1 electrical layout remains the tested LINE baseline.

## Acceptance before a mode is called working

1. On the existing Board B PWM source, prove transparent pass-through and
   delayed modified replay at the declared frequency and input-duty bounds.
   Count every input and LINE period; report missing, extra, and shortened
   pulses as failures. Keep a direct trigger-to-output timing distribution,
   not only a mean.
2. Record the same shot with Board B's digital edge capture and a new Pico
   physical probe. State each probe's clock, timestamp quantization, trigger
   alignment, capture window, loss count, and measured uncertainty. A Pico
   UART packet timestamp does not satisfy this requirement.
3. For a target board, capture actual regulator output voltage and recovery
   around the shot. Compare it with the requested rail envelope after a
   target-specific calibration. Missing or aliased rail samples make the
   voltage result inconclusive, even when LINE duty is correct.
4. Inject a recognized target event and an external success/failure response
   into the campaign. Show that the run stops only on a complete, validated
   response, writes one record for every attempted shot, and leaves each
   actuator off or at the nominated baseline after success, timeout,
   disconnect, cancellation, and internal fault.
