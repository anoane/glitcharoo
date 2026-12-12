# Board A sampled RULE to TIM3 PWM campaign (source candidate)

This is the optional `BOARD_A_FI_US_DEV` build for the WeAct STM32G474CEU6 on
Board A. The reviewed optional image is installed on the targetless bench. It drives one finite
HRTIM PA8 duty excursion on LINE after a sampled RULE match. Pico 2 and Board B
are development stimulus and measurement devices; the Board A campaign owns
its trigger, action, response decision, and stop.

## Clock and electrical meaning

- RULE inputs are sampled by the Board A main loop at **1 ms cadence**. This
  path has no electrical edge timestamp. A matching sample and campaign
  attempt are paired with a DWT cycle-counter reading. The baseline PWM setup
  and TIM3 start must finish within **250 us** of that software match and no
  more than one SysTick rollover. DWT must still be enabled. Unsigned cycle
  subtraction handles its 32-bit wrap. Expired or mismatched evidence aborts
  safely and is logged.
- **TIM3 start is time zero** for `delay_us + offset_us`, pulse widths, and
  gaps. The first event is at least 100 us after this start. This is a
  software match-to-TIM3 latency class of at most 250 us, plus the 1 ms RULE
  sampling uncertainty; it makes no claim about trigger edge-to-LINE latency.
- `baseline_code` and `delta_code` are 12-bit PWM duty codes constrained by
  the configured HRTIM carrier and limits. They are **not rail volts or
  millivolts**. SENSE is ADC feedback; a match says the observed SENSE value
  met the configured rule, not that any rail reached a requested voltage.
- Each accepted action has one point, 1..64 repetitions, a 100..1000 ms
  hardware lease, a last event before 59 ms, and a 60 ms TIM3 update cutoff.
  Every applied event rechecks PA10, PA9, HRTIM TA1/TA2, the output owner,
  and fault state. Failure, cancellation, or lease expiry gates the output
  off. Response evaluation starts only after TA1 and TIM3 are confirmed off.

## UART contract

Arguments are space-separated decimal integers. `OK` fields below are in
exact order. The existing `FI_CAMP?` status reply includes `us_mode=1`,
`offset_us`, `us_terminal`, `us_fault`, and `us_detail` when this mode is
staged.

| Request | Action or reply |
| --- | --- |
| `FI_CAMP_PWM_PLAN_US <baseline_code> <delta_code> <delay_us> <width_us> <gap_us> <count> <lease_ms>` | Stages a one-point RULE plan. On success: `OK unit=us baseline_code=... delta_code=... delay_us=... offset_us=0 width_us=... gap_us=... count=... lease_ms=... points=1 trig=8` |
| `FI_CAMP_OFFSET_US <signed_offset_us>` | Sets `-58000..58000`; returns the same exact ordered plan reply with the new offset. |
| `FI_CAMP_US_PLAN?` | Returns the same ordered plan reply. |
| `FI_CAMP_AXIS <field> <first> <step> <choices>` | Adds one axis. Accepted fields: `baseline_code`, `delta_code`, `delay_us`, `offset_us`, `width_us`, `gap_us`, `count`, `lease_ms`. At most eight distinct axes and the full candidate matrix are validated before commit. The 128-record RAM capacity can admit far fewer than the generic 500-shot sweep limit. Unsupported millisecond time fields are rejected in US mode. |
| `FI_CAMP_US_AXIS? <index>` | Exact ordered reply: `OK index=... field=... first=... step=... choices=...`; a missing index is an error. |
| `FI_CAMP_COMMIT_RAM_UNWIRED 1` | Admits all candidates only if Board A hardware guards, RULE, external SENSE response proof, and RAM log capacity pass. Flash commit is rejected. |
| `FI_CAMP_RUN_RAM_UNWIRED 1` | Starts the finite campaign under the existing `fi_camp` owner. |
| `FI_CAMP_CANCEL` | Cancels and gates off output. `FI_US_CANCEL` is rejected while a campaign owns TIM3. |

The legacy RULE commands (`FI_CAMP_RULE_BEGIN`, `FI_CAMP_RULE_NODE`,
`FI_CAMP_RULE_STAGE`) configure a bounded postfix trigger expression. The
legacy `FI_CAMP_RESPONSE_BEGIN` and `FI_CAMP_RESPONSE_NODE` commands configure
the response expression. US commit requires an expression that **cannot be
TRUE without fresh external SENSE evidence**. An elapsed-only or PA10-only
success rule is rejected. `FI_CAMP_PRED` and `FI_CAMP_PRED_MODE` cannot replace
the response predicate while a US plan is staged.

An example two-axis, four-candidate plan for a connected development
stimulus uses the following commands. The example SENSE ranges require an
actual external signal within those ranges; they are not assertions of a
measured result.

```text
FI_CAMP_PWM_PLAN_US 2048 -331 351 198 150 3 100
FI_CAMP_OFFSET_US -60
FI_CAMP_AXIS delay_us 351 10 2
FI_CAMP_AXIS delta_code -331 662 2
FI_CAMP_US_PLAN?
FI_CAMP_US_AXIS? 0
FI_CAMP_US_AXIS? 1
FI_CAMP_RULE_BEGIN 1 1 5000
FI_CAMP_RULE_NODE 0 2 900 1100 0 0 0
FI_CAMP_RULE_STAGE 0 0 1 0 5000
FI_CAMP_RESPONSE_BEGIN 1 0 50 100 0 5000
FI_CAMP_RESPONSE_NODE 0 1 1200 1400 0 0
FI_CAMP_COMMIT_RAM_UNWIRED 1
FI_CAMP_RUN_RAM_UNWIRED 1
FI_CAMP?
```

The plan readback for this example is exactly
`OK unit=us baseline_code=2048 delta_code=-331 delay_us=351 offset_us=-60 width_us=198 gap_us=150 count=3 lease_ms=100 points=1 trig=8`.
The axis readbacks are respectively
`OK index=0 field=delay_us first=351 step=10 choices=2` and
`OK index=1 field=delta_code first=-331 step=662 choices=2`.

## Records and limits

US campaigns use the 128-record volatile RAM journal. They never append to
the 20 remaining on-chip flash log slots. Configuration records include
units and software-origin metadata (`flags=0xfd00`, `data0=1000` ns quantum,
`data1=1`). Each attempt uses START and RESULT/ABORT records; a terminal
record closes the run. `FI_LOG_ATTEMPT_ABORT.data1` carries a bounded backend
detail: 1 stale match, 2 schedule preparation, 3 output guard, 4 timer start,
5 timer fault, 6 output still on, 7 invalid match. Zero retains the old log
encoding for other campaigns. A RAM log disappears after reset.

The smallest admissible one-point US campaign has 33 configuration records:
20 base, 7 for a one-node/one-stage RULE, 5 for one external SENSE response
node, and 1 units record. Two records are reserved for campaign and terminal,
and each attempt reserves two more. Thus the maximum with this minimal
configuration is **46 attempts**, with fewer attempts when rules or response
expressions use more nodes. `FI_CAMP_COMMIT_RAM_UNWIRED 1` rejects an oversized
grid before any run; the generic 500-shot sweep limit is not a US RAM capacity.

The source candidate has native strict-C89 sanitizer and register-model
tests for finite schedule generation, two-axis admission, RULE evidence,
cycle-counter wrap and SysTick rollover, expiry, cancellation, event count,
and safe-off. Actual Board A command, LINE waveform, and SENSE response
traces require independent targetless physical qualification before this
mode is treated as validated hardware behavior. The exact installed image is
recorded in the [source tree review](../../../REVIEW.md). Board B stopped
answering Pico UART after the Pico update; a rollback to the prior Pico bridge
reproduced the timeout, so Board B-dependent new captures remain pending.
