# Post-attempt response rules

`fi_response_rules.[ch]` evaluates a bounded postfix Boolean expression after
a finite Board A campaign action has ended. The portable evaluator is C89 and
has at most 32 nodes. Board A and the typed Pico 2 bridge connect it to SENSE
readings, campaign stopping, and the flash journal. A bounded targetless
physical response-rule run passed; target rail behavior remains untested.

## Rule model

The inclusive observation window is `window_start_ms..window_end_ms` after the
output-off tick recorded in the 1 ms interrupt. The first completed SENSE
sample must arrive within 5 ms of that tick or the campaign faults. Samples
at `timeout_ms` or later cannot match; timeout is 1–5000 ms and exceeds the
window end. Samples are attempted once per main-loop millisecond; UART work
and ADC conversions can delay them. This is a millisecond decision path, not
an oscilloscope or a promise to detect submillisecond transients.

| Kind | Parameters | Meaning |
| --- | --- | --- |
| 1 `SENSE_RANGE` | `lower..upper` 0–7200 mV | Fresh PB13 SENSE inside an inclusive range. |
| 2 `SENSE_DELTA` | `lower..upper` −7200..7200 mV | Fresh SENSE minus the pre-attempt SENSE baseline. |
| 3 `PA10_LEVEL` | `lower` 0 or 1 | Portable evaluator only; the connected Board A configuration rejects this kind because PA10 is the protection interlock. |
| 4 `ELAPSED_RANGE` | `lower..upper` ms | Milliseconds since recorded output off. |
| 5 `SENSE_RUN` | SENSE range, `run_length` 2–5000, `maximum_gap_ms` 1–5000 | Consecutive qualifying observations. An absent sample, ID gap, or time gap resets the run. |
| 6–8 `AND`, `OR`, `NOT` | unused fields zero | Postfix Boolean composition with three-valued logic. |

Unavailable SENSE, baseline, or PA10 values evaluate UNKNOWN. `NOT UNKNOWN`
remains UNKNOWN. `FALSE AND UNKNOWN` is FALSE, and `TRUE OR UNKNOWN` is TRUE.
An ADC hardware failure faults the campaign; it is never treated as an
ordinary unavailable target response. Duplicate or backward sample IDs or
timestamps, ambiguous half-range wraps, invalid values, and corrupt
expressions fault closed. Valid 32-bit wraps are accepted. MATCH, EXPIRED,
and FAULT latch until a new arm.

`fi_response_rules_valid_sampled(spec, 1)` checks that each run can fit in a
1 ms sampled window and each elapsed range overlaps it. It cannot guarantee
that the main loop obtains every possible sample. A run counts observations,
not waveform points between observations.

## Connected configuration

After a finite `FI_CAMP_PLAN` or `FI_CAMP_PWM_PLAN`, configure:

```text
FI_CAMP_RESPONSE_BEGIN nodes window_start_ms window_end_ms timeout_ms cooldown_ms active_watchdog_ms
FI_CAMP_RESPONSE_NODE index kind lower upper run_length maximum_gap_ms
FI_CAMP_RESPONSE_NODE? index
FI_CAMP_RESPONSE?
FI_CAMP_COMMIT
```

`nodes` is 1–32. `cooldown_ms` is 0–10000. `active_watchdog_ms` is between
`timeout_ms` and 5000; it is the existing campaign active-attempt watchdog
setting. The response rule and the legacy `FI_CAMP_PRED` modes are mutually
exclusive. `FI_CAMP_CLEAR` and a new plan clear prior response configuration.
Commit requires every indexed node, a valid expression, and enough journal
space for `2 + 3*nodes` response configuration records plus ordinary campaign
reserve. PA10 response nodes are rejected on the installed hardware profile.
Current source also rejects any expression whose TRUE result could occur
without a fresh external SENSE observation. Thus an elapsed-only rule and
`SENSE OR elapsed` cannot be used as a target-success condition, while
`SENSE AND elapsed`, `SENSE OR SENSE`, and `NOT SENSE` retain their external
observation requirement. The installed shape-grid Board A image contains this
admission check; its positive RUN behavior has not been measured on that image.

The typed Pico operations are `a_campaign_response_begin`,
`a_campaign_response_node`, `a_campaign_response_node_readback`, and
`a_campaign_response_readback`. The begin object fields are `nodes`,
`window_start_ms`, `window_end_ms`, `timeout_ms`, `cooldown_ms`, and
`active_watchdog_ms`. The node fields are `index`, `kind`, `lower`, `upper`,
`run_length`, and `maximum_gap_ms`; signed kind-2 bounds use positive
magnitudes with **both** `lower_direction` and `upper_direction` set to
`up` or `down` as appropriate. Pico verifies
every field, the node mask, and the complete 32-bit summary hash before
allowing `a_campaign_run_unwired`.

The summary hash starts at 2166136261. For each 32-bit word, update
`hash = (hash XOR word) * 16777619` modulo 2^32. The words are `nodes`,
`window_start_ms`, `window_end_ms`, `timeout_ms`, then, in index order,
`kind`, signed `lower` as uint32, signed `upper` as uint32, `run_length`,
`maximum_gap_ms`. The hash excludes cooldown and watchdog; their values are
checked separately in the summary readback. The journal stores summary at
flag `0xfe70`, hash at `0xfe71`, and three records per node beginning at
`0xfe00 + 3*index`.

## Measurement and timing limits

Immediately before enabling a campaign output, Board A takes two checked
PB13 SENSE conversions and keeps the second as the **pre-attempt baseline**.
The action may begin after a configured delay and offset, so this baseline
can be seconds older than the programmed glitch. `SENSE_DELTA` is relative to
that baseline. For externally triggered campaigns, these conversions and
main-loop scheduling occur after trigger recognition and before the pulse
time origin. The configured delay and offset therefore do not include that
unmeasured trigger-to-origin latency. Neither trigger-to-LINE electrical
delay nor analog voltage accuracy is calibrated by this feature.

When LINE PWM or PA4 DAC is confirmed off, the 1 ms interrupt records the
output-off tick. The main loop arms the evaluator against that tick and takes
two checked SENSE conversions per observation. If the first completed
sample is more than 5 ms late, an ADC health check fails, the rule state
faults, or a backend output check fails, the campaign terminates as a fault.
A rule match stops the sweep; expiration advances to the next candidate
after cooldown. The connected PA10 wire remains a safety interlock, not a
decoded target outcome. The current bench SENSE is driven by Board B's
target simulator; it proves decision logic only. A real target response
requires a separate appropriately wired and qualified sense path.

## Journal result encoding

The attempt result has `data0 = FI_OBS_RESPONSE_RULE = 5`. `data1` packs
pre-attempt baseline SENSE mV in bits 0–12, final post-action SENSE mV in
bits 13–25, and the rule-match flag in bit 26. All other bits are zero;
both mV values must be at most 7200. The predicate tests only bit 26.
Malformed packed results are terminal attempt faults. Flash configuration
records and RAM campaign records are separate: `FI_CAMP? log_used` counts
only RAM campaign records, while the flash `used` counter includes both.

## Verification status

The portable evaluator has strict C89 source tests under ASan and UBSan,
a freestanding Cortex-M4 object check, and selected Clang-Tidy and
Cppcheck checks. The connected Board A image links under strict C89; the
typed Pico bridge native suite covers exact readback and blocked RUN on
mismatch. A dedicated one-attempt Board B simulator [physical run](../../../qualification/development-20261212/physical-response-rule-smoke.json)
passed: Board A logged SENSE 999→1,301 mV (delta 302 mV), Board B simulated
1,000→1,300 mV and independently captured LINE, and both boards ended safe.
The run added 29 flash records, ending at 2,028 valid records. These checks do
not establish MISRA certification, rail fidelity, or target response accuracy.
