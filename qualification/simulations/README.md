# Offline fault-injection rig simulations

This folder runs deterministic software models of the **Pico 2 observer** and
**Board B PWM/SENSE source, LINE observer and target response** against the
project's real `board_a_host.fault_campaign.run_campaign` planner, predicate
evaluator and SQLite event/artifact store. It does not open serial ports,
flash boards, write Board A's journal, execute Board A firmware, or measure
electrical signals. Every stored trace and report is classified `simulated`.
The model's 1 ns trace grid is an arithmetic choice, not a physical timing
claim for Pico 2, Board B, LINE, or a target rail.

The case design borrows *experiment structure* from
[ChipWhisperer's distinct trigger offset and repeat settings](https://chipwhisperer.readthedocs.io/en/latest/scope-api.html),
[pico-ga100vfi's bounded outcome-guided campaigns and per-attempt logging](https://github.com/dalzyu/pico-ga100vfi),
[its console fork's live campaign view](https://github.com/portz3r0/pico-ga100vfi-console),
[the CMP 170HX toolkit's hunt/watch separation](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools),
and [FaultyCat's external trigger timeout and campaign ranges](https://github.com/ElectronicCats/faultycat-tools/blob/main/docs/03-Quick-Reference.md).
Their published voltages, regulator interfaces and timings are **not** Board
A calibrations. This model never asserts a voltage response from a PWM duty
code. The synthetic `rail_samples_mv` field is only a target-emulator oracle
used to exercise the host `sample_pattern` stop predicate.

## Scenarios

| Case | Stimulus and expected result |
| --- | --- |
| `mixed_pattern_found` | Board B emits three consecutive PWM high/period windows, a SENSE rise and a Pico event within a bounded skew. A four-candidate delay/shift grid stops on a simulated `changed` response and synthetic rail pattern at index 3. |
| `missing_cycle_timeout` | A PWM sample-ID gap invalidates the geometric pattern. Two attempted candidates time out without any modeled LINE pulse, then the finite campaign exhausts. |
| `malformed_response_then_found` | The target emulator returns a malformed class on candidate 1. The campaign keeps that separate from success and later finds the response at index 3. |
| `bounded_exhaustion` | Three valid candidates miss the target window; no later candidate is fired. |
| `near_period_timeout` | The final PWM period is one tick outside the configured range. The trigger never completes and no LINE pulse is modeled. |
| `missing_event_timeout` | Pico's required event bit never appears although PWM and SENSE match; the action remains off. |
| `sense_fall_reset` | A falling SENSE condition fires a large signed shift. The emulator classifies a reset, which does not satisfy the changed-response predicate. |
| `sense_run_biphasic` | Two consecutive in-range SENSE observations trigger a finite two-pulse, opposite-sign shape. The nominal response exhausts the one-attempt budget. |
| `signed_offset_target_response` | A mixed PWM/SENSE/Pico trigger starts a three-pulse negative duty shift with 351 µs nominal delay and −60 µs offset. The synthetic target responds to the 291 µs effective delay, and the campaign stops after one attempt. |
| `staged_mixed_found` | A PWM high-time pattern and Pico event form a preamble. A later three-sample in-range SENSE run completes stage two within its 2–3 µs window. A four-candidate plan stops on the simulated target response. |
| `staged_noise_timeout` | One out-of-range SENSE sample interrupts the three-sample run. The stage times out and no LINE pulse is modeled. |
| `later_event_alignment_found` | An early Pico event is too far from the PWM/SENSE match, but a later event aligns. The recognizer considers all bounded matches and stops the finite search on the synthetic response. |
| `pwm_high_period_ramp_found` | Three complete PWM cycles increase in both high time and period. The last cycle completes the geometric pattern and the finite plan finds the target response. |
| `staircase_sweep_external_stop` | A three-axis delay/shape/shift grid has eight possible candidates. A four-pulse staircase at candidate five satisfies the external outcome and synthetic rail-pattern predicate; the planner stops after six attempts. |
| `triangle_overstress_reset` | A five-pulse triangular duty shift reaches the synthetic reset threshold. The response is logged as reset and does not satisfy the changed-response predicate. |
| `width_gap_window_found` | A two-axis pulse-width/gap grid checks four combinations. Only the 198 µs width with a 150 µs gap satisfies the synthetic response window. |
| `interval_count_window_found` | A two-axis inter-pulse interval/count grid checks four combinations. The emulator responds to the longer interval and three-pulse combination. |
| `negative_offset_amplitude_window_found` | A signed-offset/negative-amplitude grid reaches the response window at effective delay 291 µs and shift −331. The other three combinations remain nominal. |
| `external_reset_condition_stops_scan` | The stop predicate explicitly selects a reset plus a five-sample synthetic rail pattern. It stops at the second candidate, rather than treating reset as a changed-response success. |
| `overlapping_preamble_later_match` | A false PWM prefix overlaps a later complete five-cycle stream. The recognizer uses the later PWM/SENSE/Pico alignment at 8.2 µs and the finite campaign finds the response. |
| `sixteen_cycle_gap_timeout` | A maximum-length 16-cycle PWM pattern contains a missing sample ID at its midpoint. The simulated trigger stays unknown and no LINE pulse is modeled. |
| `geometric_late_match_found` | An early partial rise/fall sequence is followed by a complete six-cycle high-time geometry. The later full pattern triggers and the finite search finds the synthetic response. |
| `stale_sense_gap_timeout` | A large SENSE rise occurs beyond its allowed observation gap. It cannot authorize action despite the amplitude. |
| `rail_pattern_without_outcome_rejected` | A nominal attempt is given a synthetic rail sequence that resembles the desired response. The conjunctive predicate rejects it because the independent outcome is still nominal, then later stops on a valid response. |
| `missing_external_field_aborts` | An attempt omits the required external outcome. The campaign records an incomplete result and restores the actuator after one attempt. |
| `board_b_capture_loss_aborts` | Board B's modeled trace reports one lost observation. Evidence admission rejects it, records an incomplete campaign and restores the actuator. |
| `cancel_after_one_attempt` | A cancellation flag is set before the second candidate. The finite run stops after one nominal attempt and records a cancelled terminal state. |
| `time_budget_after_one_attempt` | A deterministic simulated clock exceeds the campaign budget before the second candidate, producing a time-budget terminal state. |
| `eight_axis_biphasic_search_found` | The host prevalidates a 256-candidate grid across delay, signed offset, width, gap, interval, count, amplitude and shape; the synthetic condition is met at index 7, so only eight candidates fire. |
| `pwm_duty_exact_ratio_event_found` | Board B's second complete PWM cycle is exactly 4,000 basis points by integer cross-product. A Pico event within the configured skew completes the trigger, and the finite search stops at candidate 3. |
| `pwm_duty_run_event_found` | Three consecutive Board B cycles have 3,000–5,000 basis point duty and a nearby Pico event; the finite search stops at candidate 3. |
| `pwm_duty_run_sample_gap_timeout` | A missing Board B cycle ID breaks the three-cycle duty run. Two bounded attempts time out without modeled LINE pulses. |
| `staged_geometric_duty_response_found` | Board B emits a three-cycle high-time/period ramp whose last complete cycle also meets a 4,400–4,500 basis-point duty rule. A Pico event completes the preamble; a later SENSE rise completes stage two. An eight-candidate delay/signed-offset/duty-code scan stops at index 7 on the simulated changed outcome and independent synthetic rail pattern. |
| `staged_geometric_wrong_period_exhausted` | The final carrier period is one tick outside the geometric window while duty still fits. The two-attempt search exhausts without modeled LINE pulses. |
| `staged_geometric_stale_sense_exhausted` | The later SENSE rise exceeds its allowed observation gap even though the stage time window is broadened. No action is modeled and the two-attempt search exhausts. |

`offset_ns` may be negative only when `delay_ns + offset_ns` is nonnegative.
It shifts the nominal delay after an observed trigger; it never schedules a
pre-trigger action. The example's 198 µs pulse width, 150 µs gap and three
repetitions have relative apply/restore times of 291/489, 639/837 and
987/1185 µs. The signed shift of −331 is a PWM compare-count change, not a
measured voltage dip. The target-response window is evaluated against the
effective delay, including the offset.

The staged model has at most eight stages. Each stage is a bounded conjunction
of PWM pattern, SENSE rule and Pico event observations; its first complete
match must fit a minimum/maximum delay from a possible prior-stage match.
It retains later aligned observations, so an early unrelated event does not
hide a valid later match. Its timestamps are synthetic model values. The
physical Board A rule engine and UART path do not use this Python recognizer.

Additional unit cases check near-match high and period windows, SENSE noise,
rise/fall/range/run rules, mixed-rule skew, rectangular, biphasic, staircase
and triangular pulses,
count/width/gap/offset/interval and lease bounds, reset versus malformed
outcomes, and rejection of malformed inputs before `ready` or output. The
stored campaign events are audited and each synthetic attempt has both role
artifacts. A missing trigger is represented as `no_response` plus zero LINE
pulses; neither a reset nor a malformed response meets the `changed` stop
condition.

## Reproduce

From the project root, with the intended Python interpreter:

```text
PYTHONPATH=. python -m pytest -q qualification/simulations/test_rig.py
PYTHONPATH=. python -m qualification.simulations.rig --seed 1701
```

The current 35-case seed-1701 reports are
[`suite-staged-py39.json`](suite-staged-py39.json) and
[`suite-staged-py315.json`](suite-staged-py315.json). Both have SHA-256
`0de89f5d4fb7166ae0c45c24cc02213088bdbd9575ed9b90688dbabae69f6e87`.
The earlier 32-case reports remain archived as
[`suite-duty-py39.json`](suite-duty-py39.json) and
[`suite-duty-py315.json`](suite-duty-py315.json).
The earlier 29-case reports remain archived as
[`suite-round2-py39.json`](suite-round2-py39.json) and
[`suite-round2-py315.json`](suite-round2-py315.json).
The previous 20-case reports remain archived as
[`suite-expanded-py39.json`](suite-expanded-py39.json) and
[`suite-expanded-py315.json`](suite-expanded-py315.json).
The earlier 15-case reports remain archived as [`suite-py39.json`](suite-py39.json)
and [`suite-py315.json`](suite-py315.json).
Python 3.9 and 3.15 each pass 21 focused simulation tests. The new duty
recognizer uses complete synthetic PWM cycles; Board A's `PWM_DUTY_RUN`
evaluates fresh 1 ms rule samples, so this model does not verify its physical
sampling cadence or trigger latency. Ruff lint/format, mypy targeting 3.9,
Pylint E/F and Bandit pass for the new source. The offline result is a check
of host campaign decisions and a scenario oracle. Physical trigger latency,
PWM-to-voltage mapping, rail accuracy, high-speed glitch shape and on-device
classification require separate targetless and target-specific evidence.
