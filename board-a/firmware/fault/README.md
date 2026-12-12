# WeAct STM32G474CEU6 · Board A fault-injection firmware components

The [V4.3 assembly](../../README.md) uses the WeAct Studio STM32G474 Core
Board (Long). The Raspberry Pi Pico 2 W and the second WeAct (Board B) are
bench stimulus and measurement devices. Board A owns finite PA4 and LINE duty
campaigns, PWM-IN edge-shift sweep, SENSE predicates, the flash journal and
the installed connected shape-grid binding. This inventory retains older
image-specific evidence; the [main capability reference](../README.md)
states the current installed-image and physical-qualification boundary.

## Components and qualification

| Component | State |
| --- | --- |
| `fi_plan`, `fi_sweep`, [`fi_campaign`](CAMPAIGN_PLAN_PROVIDER.md) | C89 portable plan validator, bounded iterator, cooldown, typed predicate and campaign state machine. The older fixed-plan path admits PA4/LINE points and finite axes. The installed optional shape-grid image now binds the finite provider to variable-point plans and logs every configured axis/candidate in the RAM campaign. Its positive RUN behavior remains unmeasured on this image. |
| [`fi_adaptive`](FI_ADAPTIVE.md) | Source-only C89 adapter that composes staged mixed trigger rules, finite multi-point PWM plans, a bounded sweep, and a post-action external response rule. It requires a hardware backend to prove output-off before checking the response and uses the existing campaign log callbacks. Its 1,024 seeded source scenarios pass; no connected Board A path calls it yet. |
| [`fi_shape_compile`](SHAPE_COMPILER.md) | Independently reviewed C89 compiler for rectangle, ramp, triangle and bounded piecewise PWM duty-code shapes. The installed optional shape-grid image binds it to UART and guarded RUN. It keeps pulse gap and burst interval distinct, prevalidates at most 32 points per burst and 128 total events, and requires completion within 59 ms. Six current-image no-output COMMIT cases passed; its LINE shape remains unmeasured. |
| [`fi_shape_sweep`](SHAPE_SWEEP.md) | C89 planner for up to eight axes over 16 shape fields. The installed optional binding stages and reads back every field, prevalidates all candidates, and reserves the 128-record RAM journal before RUN. Six physical COMMIT-only cases covered all 16 field types; no current-image shape RUN capture exists. |
| [`fi_us_campaign`](FI_US_CAMPAIGN.md) | Optional connected development path binds a sampled 32-node/eight-stage RULE trigger to a finite one-point TIM3 PWM duty action, guarded external-SENSE response, up to eight sweep axes, and volatile RAM attempt records. An earlier installed image passed a logically impossible trigger timeout with zero output and an unchanged full flash readback; Board B is currently UART-silent, so the current image's LINE pulse timing is unverified. |
| `fi_pwm_pulse` | C89 finite LINE duty-code scheduler. V7.4 links it to the HRTIM compare and arm gate. Host tests cover multi-point order, deadline miss, wraparound, cancellation and invalid plans. |
| `fi_pattern`, `fi_pwm_input` | C89 bounded pattern and timestamped PWM edge classifiers. Host tested; the general pattern matcher is not connected to a live Board A trigger engine. |
| `fi_pwm_sequence` | C89 bounded overlapping-prefix matcher for 1–16 consecutive PWM-IN periods, each with a high-time range and optional period range. Earlier images passed one-step and eight-step physical matches, a three-step nonmatch timeout, and a 16-step high-only match with Board B independent LINE capture. The existing journal flag ranges `0xffd0`–`0xffdf` and `0xffe0`–`0xffef` cover all 16 steps. Current-image live reaction latency, independent PA4 waveform and target behavior are unqualified. |
| [`fi_trigger_rules`](TRIGGER_RULES.md) | C89 bounded 32-node, eight-stage postfix trigger evaluator. It composes same-cycle PWM high/period, SENSE, caller event bits and elapsed time with AND/OR/NOT and ordered windows. A two-observation fresh SENSE rise/fall primitive provides a bounded geometry signature. ASan/UBSan host tests and Arm compilation pass. The current Board A app runs these rules; mixed PWM/SENSE, sampled-run and TIM4 event targetless physical checks passed. Electrical trigger-to-LINE latency and every node combination remain unqualified. |
| [`fi_response_rules`](RESPONSE_RULES.md) | C89 bounded 32-node postfix evaluator connected to Board A SENSE, campaign stopping, flash journaling, and typed Pico readback. It supports signed SENSE change from a pre-action baseline, consecutive fresh SENSE observations, elapsed time, and Boolean composition. PA10 response nodes are rejected on the installed hardware profile because PA10 is the safety interlock. Source checks and strict Arm C89 link pass; a targetless physical rule passed with SENSE 999→1,301 mV and Board B independent LINE capture. |
| Board A SENSE crossing trigger | V7.2 samples SENSE every 1 ms while waiting for each attempt, after cooldown. It requires outside then two inside samples, and faults safely on a bounded timeout. Board B drove two crossings and independently captured the two resulting LINE pulses. A missing second crossing faulted after one attempt. |
| `fi_stm32_pwm_high` | V7.4 reads raw TIM2/DMA PWM-IN edges at 170 MHz in bounded batches, detecting an outside-to-inside high-time crossing for each attempt and faulting on capture loss. The historical physical run processed 358,666 periods without loss; a second run timed out safely when no new crossing arrived. The current source passes the Arm C89 syntax build with GNU hardware extensions; reaction latency of the new sequence trigger has not been measured. |
| `fi_replay` | Stable PWM-IN snapshot conversion to HRTIM carrier and compare. V6.2–V7.8 link it; Board B measured the connected 675 kHz LINE output. V7.5–V7.8 also add an HRTIM event follower in the Board A runtime. |
| [`fi_follow`](VARIABLE_DUTY_FOLLOW.md) | C89 bounded preflight and source-loss watch for PWM-IN to LINE variable-duty identity and positive high-time extension. HRTIM follows individual input edges; admission, PA10 live guard and finite lease pass ASan/UBSan and strict Arm C89 checks. A targetless 400-count comparison measured a 73.610 ns falling-edge delay increase against 73.529 ns requested, with zero reported capture loss. Negative changing-duty shift, arbitrary voltage transforms, every-cycle envelope enforcement and independent watchdog shutdown remain open. No journal records are written. |
| [`fi_diag`](FI_DIAG.md) | C89 bounded active-image SENSE recorder. It takes 2–32 raw ADC3 codes at 10–100 ms intervals only while disarmed, with code thresholds, millisecond timestamps, paged CRC-checked readback and terminal status. Source quality and independent safety review passed; two connected 32-sample SENSE-step captures and a full unsigned CRC above `INT32_MAX` passed. Stack high-water and calibrated accuracy remain unqualified. It cannot resolve a short rail glitch or measure a target rail waveform. |
| `fi_clone_train`, `fi_train_log` | C89 finite edge-shift window scheduler and five-record persistent train schema. V7.6 physically passed ±400-count two-window trains; V7.7 logged both to the Board A flash journal, independently verified through ST-LINK. V7.8 remeasured ±400-count shifts with Board B's 5.88 ns edge timer. The scheduler selects windows at 1 ms; HRTIM follows individual stable PWM-IN edges. |
| `fi_clone_sweep` | C89 six-axis, 64-candidate train prevalidator and mixed-radix iterator. V7.8 links it to Board A's SENSE range stop, cooldown, output gate, and journal. Connected found and exhaustion runs passed; their 824-record archive preserved all 788 earlier records. |
| `fi_sense_condition` | C89 stop-condition evaluator for inside, outside, at-least, and at-most SENSE observations. The live clone sweep accepts each condition and logs its mode. Source and host checks pass. A targetless two-attempt outside-range campaign produced the expected SENSE values and match; its raw runner JSON says `passed:false` because a postcheck expected the wrong enum value. The pinned offline regression revalidated the run and passed; the raw result remains unchanged. |
| `fi_analog`, `fi_stm32_dac` | Bounded SENSE-to-DAC conversion and PA4 driver. V6.3–V7.4 link them. V6.8 three-point internal ADC readbacks were 1798, 1296 and 1998 mV for 1800, 1300 and 2000 mV commands; PA4 has no external target lead on this rig. |
| [`fi_sense_dac_replay`](SENSE_DAC_REPLAY.md) | Source-only C89 finite SENSE capture to PA4 DAC schedule with external-voltage 1:1 conversion, signed sample shapes, delay/offset, repeats, lease and stale/late failure. It has no connected application or PA4 target wire; the caller must disable PA4 on every terminal outcome. |
| `fi_journal`, `fi_config`, `fi_store`, `fi_stm32_flash` | V6.6–V7.8 link a CRC-checked 32-byte append-only journal in the reserved last 64 KB of Board A flash. V6.8 preserves the 20-record schema 1 and adds schema 2 point records for multi-point shapes. V6.9 records indexed sweep axes. V7.1 adds a SENSE trigger trailer and V7.4 a PWM high-time trigger trailer. V7.8's final independent ST-LINK readback had 834 sequential valid records. The current double readback has 2,028 valid records, preserves the earlier 1,932-record prefix, and leaves 20 slots. The scanner rejects torn records, nonzero starting sequences and programmed data after erased gaps. An interrupted campaign never resumes automatically. |
| `fi_pmbus` | C89 bounded LINEAR16 setpoint and PEC codec. It does not choose regulator commands or change voltage-control mode. |
| [`fi_pmbus_actuator`](PMBUS_ACTUATOR.md) | Independently reviewed source-only C89 finite PMBus setpoint/restore state machine with external-response stop and bounded candidates. A review fixed active restart while a setpoint was held. It is not linked or connected to a qualified regulator, and needs a periodic watchdog plus independent rail observation. |
| [`fi_pmbus_runtime`](PMBUS_RUNTIME.md) | Source-only C89 foreground adapter that refuses a missing target profile, guard, response callback or log. It logs attempt and restore transitions and cancels on late polls, guard loss, log failure or sequence exhaustion. Fake-regulator ASan/UBSan and full source quality checks pass. It has no connected Board A UART RUN path or qualified target. |
| `fi_stm32_i2c1` | I2C1 controller transport for PA15 SCL and PB7 SDA. A host register model covers pin admission, read/write framing, NACK and timeout; ARM compilation and selected clang-tidy checks pass. It is not linked into V7.8, has no target wiring, and has not performed a physical PMBus transaction. |

`make quality` runs host test binaries under ASan/UBSan, ARM compilation,
clang-format, selected clang-tidy and Cppcheck checks. The portable core uses C89 syntax
and fixed arrays. The current hardware adapters pass `-std=c89 -pedantic-errors`
with the GNU Arm toolchain and STM32 hardware extensions.
This is not a full MISRA-C compliance claim.

`platform/parse_i32.h` now rejects signed-decimal overflow without changing the
output value. Its boundary tests cover both signed extremes and malformed
inputs. Board A's common UART parser calls it before any command-specific
range check.

## Next integration boundary

I2C1 requires two rerouted target leads, a common return, pull-ups at the target's bus
voltage, a timing register value calculated for the measured rise and fall
times, and a regulator profile with documented command, readback and nominal
restore sequences. Earlier images passed bounded targetless 16-step and
response-rule checks with independent LINE capture. The currently installed
shape-grid image passed no-output COMMIT cases only; no trigger-to-LINE latency
has been measured for it.
Its PMBus transport
has only host register tests.
The I2C1 driver does not run on the connected fixture.

Board A still needs an arbitrary signed changing-duty PWM transformation,
physical qualification of its TIM3 shot engine, independent high-resolution
waveform and rail captures, an
external target outcome input, target-loaded PA4 calibration, a direct Board A
USB runtime command interface, and a verified target-level power-loss recovery
policy. The
[interface decision](../../../board_a_host/docs/FAULT_INJECTION_INTERFACE.md) states
the physical limits and acceptance tests. The [development record](../../../qualification/development-20261212/)
contains current fixture evidence.
