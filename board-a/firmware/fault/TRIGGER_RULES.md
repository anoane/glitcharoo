# Board A bounded trigger rules

`fi_trigger_rules.h` defines a portable, allocation-free C89 evaluator. The
module is host tested and Arm compiled. The connected app includes a mixed-rule
command path. The current installed image was exercised with sampled
SENSE/PWM runs and a TIM4 event rule. The dedicated 16-step high-only pattern
also passed a targetless physical run; varied period bounds at 16 steps and
electrical trigger-to-LINE latency remain unmeasured.
`PWM_DUTY_RANGE` and `PWM_DUTY_RUN` below are source-level additions; the
archived installed image has not been flashed with these node kinds.

## Program and observations

A program has 1–32 postfix nodes partitioned into 1–8 ordered stages. Each
stage has inclusive minimum and maximum delay measured from the arm tick for
stage zero, then from the previous matched stage. One distinct call to
`fi_trigger_rules_feed` can advance at most one stage. A stage is satisfied
only when its expression evaluates TRUE inside its delay window. A call after
the maximum delay returns EXPIRED. MATCH, EXPIRED, and FAULT latch until a
successful new arm.

`fi_trigger_rules_valid_sampled` additionally checks timing reachability for a
caller with a fixed sample period and an outer timeout. It rounds each stage's
minimum delay up to a sample boundary, requires a positive sample interval
between later stages, and requires the earliest possible final match to be
strictly before the outer timeout. Board A uses a 1 ms sample period and
calls this validator before accepting a complete program. This admission
counts one baseline feed before a first-stage rise/fall predicate can be known
when its minimum delay is zero. A nonzero minimum delay may supply that
baseline before the stage window opens. Admission cannot promise a match:
input values, loop jitter and capture loss remain runtime conditions.

The caller zero-initializes `struct fi_trigger_rule_spec`, fills the active
nodes and contiguous stage slices, checks `fi_trigger_rules_valid`, then calls
`fi_trigger_rules_arm`. `fi_trigger_rules_arm` copies the spec. The caller
feeds a distinct monotonically increasing `sample_id` and `now_ticks` on
every observation, including observations with no valid inputs. The tick unit
is chosen by the caller and must be the same for all stage delays and ages;
the connected Board A integration uses milliseconds. An interval of
2^31 ticks or more faults closed. All arrays and evaluation stacks have fixed
compile-time bounds.

| Node | Parameters | Observation |
| --- | --- | --- |
| `PWM_RANGE` | `lower..upper` high counts; `auxiliary_lower..auxiliary_upper` period counts, or both zero for high only; `max_age_ticks` | High and period from the same complete PA7 PWM-IN cycle, TIM2 at 170 MHz. Valid period 8–2046 counts, high 1..period−1. |
| `PWM_DUTY_RANGE` (kind 16) | `lower..upper` duty basis points, 0–10000 inclusive; zero auxiliary fields; `max_age_ticks` | Inclusive ratio `10000 × high / period` from the same complete PA7 cycle. Compared by overflow-safe integer cross products, without rounding or floating point. |
| `SENSE_RANGE` | `lower..upper` millivolts; `max_age_ticks` | PB13 SENSE after the V4.3 2:1 divider conversion. Valid 0–7200 mV. |
| `EVENT_MASK` | `lower` mask, `upper` required masked bits; `max_age_ticks` | Caller-defined event bits in the portable core. The connected app admits only its three documented hardware bits with age zero. |
| `ELAPSED_RANGE` | `lower..upper` ticks from arm | Caller time, valid without an external signal. |
| `AND`, `OR`, `NOT` | No parameters | Postfix Boolean composition. |
| `SENSE_RISE`, `SENSE_FALL` | `lower..upper` positive mV change and `auxiliary_lower..auxiliary_upper` elapsed ticks | Two consecutive, fresh SENSE conversions. The first is a baseline; current and prior observations have age zero. Interleaved PWM-only feeds preserve the baseline. A reported stale SENSE conversion clears it. |
| `PWM_HIGH_RUN`, `SENSE_RUN` | `lower..upper` inclusive high-count or mV range; `auxiliary_lower` required observations 2–5000; `auxiliary_upper` maximum gap in ticks | Consecutive fresh observations at the evaluator feed rate. A missing or stale value, sample-ID jump, or excessive gap resets the run. The first N−1 observations evaluate UNKNOWN, even under NOT. |
| `PWM_DUTY_RUN` (kind 17) | `lower..upper` duty basis points, 0–10000 inclusive; `auxiliary_lower` required observations 2–5000; `auxiliary_upper` maximum gap in ticks; age zero | Consecutive fresh, latest-cycle duty snapshots at the 1 ms evaluator rate. Missing/stale PWM, sample-ID jump, or excessive tick gap resets the run; an incomplete run is UNKNOWN, even under NOT. |
| `PWM_HIGH_RISE`, `PWM_HIGH_FALL`, `PWM_PERIOD_RISE`, `PWM_PERIOD_FALL` | `lower..upper` positive count change; `auxiliary_lower..auxiliary_upper` elapsed ticks | Difference between two fresh PWM high or period snapshots. A stale PWM observation clears the baseline; interleaved SENSE-only feeds preserve it. |

Each node range is inclusive. Unused node fields and inactive array entries
must be zero. `fi_trigger_rules_valid` rejects malformed postfix expressions,
noncontiguous stage slices, impossible PWM bounds, invalid event masks,
unbounded time spans, and invalid geometry windows. A malformed sample or
duplicate/backward sample ID yields FAULT. The evaluator checks its stack
bounds again during execution.

Absent or too-old sources evaluate UNKNOWN. `NOT UNKNOWN` stays UNKNOWN;
`FALSE AND UNKNOWN` is FALSE and `TRUE OR UNKNOWN` is TRUE. This permits
explicitly valid evidence to decide a branch but prevents missing input from
appearing as a valid negative observation. For SENSE geometry, two conversions
with the same caller tick or a gap beyond the configured maximum also yield
UNKNOWN. ADC
millivolt conversion quantizes the amplitude; a millisecond polling tick
quantizes the elapsed window. This primitive measures change between two
observations, not an analog slew rate inside that interval.

A run node counts consecutive **evaluator observations**, not every PWM
carrier cycle. A `PWM_HIGH_RUN` or `PWM_DUTY_RUN` of three on the connected
Board A can prove three qualifying latest-cycle snapshots on successive 1 ms
feeds when there is no capture loss; it does not prove that the intervening
carrier cycles matched.
`PWM_HIGH_RUN` constrains high count only. `PWM_DUTY_RUN` constrains the duty
ratio of each observed high/period pair. A `PWM_RANGE` AND can constrain the
period of the final observation, but it does not constrain every period in
the run. Use the dedicated `FI_CAMP_TRIG_PWM_PATTERN` matcher for a consecutive
per-cycle high/period sequence. The PWM geometry nodes likewise compare
two sampled snapshots, not adjacent carrier cycles.

## Source-level simulation coverage

`tests/test_fi_trigger_rules.c` runs under ASan/UBSan and covers:

- Same-cycle PWM high/period plus SENSE AND, wrong carrier period, and stale
  SENSE. This extends the S08/S14 near-match cases with a mixed observation.
- Three ordered mixed stages with OR and NOT branches, elapsed window, event
  bit alternative, and stage delay constraints. The PWM prefix is analogous
  to S07/S09, but a full eight-cycle real-time stream is tested separately by
  the existing `fi_pwm_sequence` simulation.
- Missing/stale SENSE under NOT, including 10,000 absent observations and
  finite timeout. This is the loss/unknown analogue of S08/S10.
- Fresh two-observation SENSE rise/fall amplitude and time windows,
  interleaved PWM-only feeds, stale baseline, long gap, and 32-bit
  tick/sample-ID wrap.
- Configurable fresh PWM and SENSE observation runs, missing/stale reset,
  sample-ID and time gaps, NOT UNKNOWN, and sampled admission of a run whose
  count cannot fit the stage window or outer timeout.
- Duty-ratio range and sampled run against varying carrier periods, inclusive
  integer ratio bounds, stale/missing PWM, sample-ID gaps, and invalid fields.
- Two-snapshot PWM high and period rise/fall signatures with stale baseline
  rejection, strict positive count/time bounds, and first-stage baseline
  admission.
- Invalid programs and samples, terminal latching, and corrupted expression
  bounds failing closed.

These are deterministic source-level fixtures. They do not measure Board A
trigger latency, same-cycle ADC timing, the complete GPIO/DMA/ADC path, or
target response. Arbitrary sampled waveform templates, interpolation and
cross-channel electrical coincidence are not implemented by this primitive.

## Connected integration contract

The current PA7 observer uses COMP2, TIM2 and DMA1 channels 1/2. PB13 SENSE
uses ADC3 channel 5. They use distinct capture and conversion peripherals,
so both can be observed while Board A waits, subject to measured loop/DMA
capacity. The existing `fi_stm32_pwm_high_poll` processes up to 512 complete
cycles per call and exports only the **last** high/period pair. A live rule
mode that promises every-cycle pattern matching needs a bounded per-cycle
callback or queue in that reader, with capture loss faulting the campaign.
Publishing the last pair with a fresh sample ID only provides latest-cycle
sampling; it cannot prove that intervening cycles satisfied a pattern.
PWM and SENSE validity both refer to the current 1 ms polling iteration;
their age fields are zero for valid observations. They do not prove an
electrical same-cycle coincidence between the PWM period and ADC conversion,
and the `max_age_ticks` field does not add finer live timing resolution.
The connected `EVENT_MASK` bit map is:

| Bit | Meaning at the 1 ms rule observation |
| --- | --- |
| `0x01` | PA10 interlock input is high. PA10 is pulled up, so high also covers an open interlock wire. |
| `0x02` | COMP2 output is high when sampled; COMP2 observes PA7 PWM-IN. This is an instantaneous comparator level, not a held edge. |
| `0x04` | TIM4 counter changed since the preceding rule observation. TIM4 counts the COMP2 input transitions selected by its trigger configuration. This records at least one counter change, not the number or timing of edges. |

`lower` must be a nonzero subset of `0x07`, `upper` must be a subset of
`lower`, and auxiliary fields and age must be zero. For example, mask `0x03`
with required bits `0x02` means COMP2 high and PA10 low on the same sampled
iteration. Board A samples all enabled event sources once per rule feed and
sets `EVENTS_VALID` with age zero. It faults the campaign if a requested COMP2
or TIM4 source is disabled. The TIM4 counter is 16-bit; an exact full-counter
wrap between observations can look unchanged. An absence-of-edge predicate
therefore has that sampling limit. No connected bit represents a decoded
target protocol message or a target response.

The sampled `SENSE_RUN`, `PWM_HIGH_RUN` and TIM4 changed-counter `EVENT_MASK`
nodes have connected targetless match evidence on the archived rule/ADC
image. A nonmatching `SENSE_RUN` timed out with zero output. The PWM rise/fall
geometry nodes remain source checked without matching physical evidence.
The dedicated per-cycle sequence matcher accepts 1–16 high/period steps in
the installed image; a 16-step high-only connected case passed. These observations do not
measure electrical trigger-to-LINE latency or every-cycle behavior of the
sampled rule evaluator. See the [development evidence](../../../qualification/development-20261212/).

Current UART schema, within the 12-token/128-byte parser:

```text
FI_CAMP_RULE_BEGIN <node_count> <stage_count> <timeout_ms>
FI_CAMP_RULE_NODE <index> <kind> <lower> <upper> <aux_lower> <aux_upper> <max_age_ms>
FI_CAMP_RULE_STAGE <index> <first_node> <node_count> <min_delay_ms> <max_delay_ms>
FI_CAMP_RULE_NODE? <index>  (reply contains node_kind=<kind>)
FI_CAMP_RULE_STAGE? <index>
FI_CAMP_RULE?
FI_CAMP_COMMIT
```

The app rejects edits while a campaign runs, requires every declared node and
stage before commit, validates the sampled timing schedule, reserves flash
slots, and journals the canonical program before a run. It uses trigger enum
`FI_TRIGGER_RULE=8`. On each arm or rearm, it calls `fi_trigger_rules_arm`
after cooldown. During WAIT, it feeds fresh SENSE and the latest available
PWM pair once per millisecond. MATCH releases the campaign wait gate. EXPIRED
or FAULT calls the safe output-off and terminal-journal path. Capture loss or
ADC safety failure also faults the campaign. Query output includes stage
index, samples seen, last valid values and capture-loss count.

The rule core does not itself drive LINE/PA4, inspect a target outcome, or
advance a sweep. Those remain the responsibility of the connected campaign
runtime and its separate safety guards.
