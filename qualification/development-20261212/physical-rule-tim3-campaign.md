# Targetless RULE-to-TIM3 RAM campaign qualification

Runner: `physical_rule_tim3_campaign.py`; arithmetic oracle:
`../physical_rule_tim3_analysis.py`.

The runner pins the reviewed Board A binary and Pico UF2 SHA-256 values,
requires the exact Pico 2 W USB identity, checks the selected UART identities,
stages and reads back every plan/rule/response field, checks the volatile RAM
record schema, compares the Board A flash-journal checkpoint before and after,
and stops active outputs in `finally`. It writes a JSON report even when an
experiment or cleanup fails. Candidate hashes attest local files; the separate
flash readback evidence attests installation.

| Case | Source and observation | Expected terminal |
| --- | --- | --- |
| `no_match` | Board A only. `SENSE_RANGE 0..7200 AND NOT SENSE_RANGE 0..7200` is false for every valid sample. The 3-pulse action is staged but cannot run. | RULE timeout, fault state 6/error 7, no added TIM3 events, RAM log 44 records |
| `elapsed_a_only` | Board A only. `ELAPSED_RANGE 5..10 ms` triggers three +331 duty-code pulses. A 7100..7200 mV external-SENSE response rule should remain unmet. | Exhausted state 4, six TIM3 events, RAM log 37 records. This does **not** independently verify the LINE waveform. |
| `watch_up`, `watch_down` | Board B sources PWM-IN and SENSE; Board A uses sampled PWM_RANGE AND SENSE_RANGE; Board B WATCH retains all 2,048 raw 170 MHz period/high pairs. | Exhausted state 4, three ±331 duty-code pulses, no WATCH capture loss, RAM log 43 records. |
| `sweep_found`, `sweep_exhausted` | Board B emulates a target response and records each matched LINE window at 170 MHz. Board A tries a two-axis delay/width grid with one pulse per candidate and an external SENSE stop rule. | Success on candidate 4 or exhausted after 4; four Board B attempt captures, RAM log 43 records. |

## Current physical gate

Board B became UART-silent after a Pico reinstall and its power state is
unknown while signal cables remain connected. **Only `no_match` may be run**
under this condition. `elapsed_a_only` remains source-complete but the runner
requires `--board-b-power-verified` before it can energize LINE. Use that flag
only after Board B power/status has been independently confirmed. The other
four cases require a verified Board B UART session and safe status before any
source or simulator operation. The unrelated ESP32-S3 is outside this rig.

All action values are PWM duty codes and microseconds. The runner does not
measure a target MCU or supply rail, and its WATCH handoff is not a shared
electrical trigger-to-output timestamp. Pico GP11 LINE IRQ counts have been
zero even during earlier successful Board B captures, so they are not used as
LINE waveform evidence.

Run one case per invocation from the repository root, with a new report path:

```sh
PYTHONPATH=. python3.9 qualification/development-20261212/physical_rule_tim3_campaign.py \
  no_match --output qualification/development-20261212/no-match-qualification.json
```

The offline oracle tests load archived up/down WATCH captures and reject
missing pulses, spurious excursions, period loss, changed configuration
metadata, and inconsistent response or terminal records. They run under
Python 3.9 and 3.15 without opening hardware.

The saved `physical-rule-tim3-no-match-a-only-final.json` was independently
adjudicated by `adjudicate_rule_tim3_no_match.py`. Its 120 Pico frames, 111
Board A UART operations, 44 RAM records, and full 512 KiB flash images before
and after the no-match run agree. The candidate application prefix matches,
the remaining application region is erased, and the 0x70000..0x80000 flash
journal region is byte-identical. The adjudicator's Python 3.9 and 3.15
results are byte-identical in
`physical-rule-tim3-no-match-a-only-adjudication.json`.

After the offset-admission Board A image was installed, the second A-only
`no_match` report was adjudicated with the separate `offset_admission` profile
of the same script. It ties the new candidate hash, its 86,856-byte application
prefix, the pre/post full-flash SHA-256, 119 Pico frames, and 44 RAM records to
`physical-rule-tim3-no-match-offset-admission-adjudication.json`. Both runs
kept the same 0x70000..0x80000 flash journal bytes.

`unattended_rule_tim3_campaign.py` is a source-only plan for the four Board B
cases. Its default invocation is a dry run and never opens hardware. Actual
execution requires `--execute-reviewed-cases`. Until Board B answers, the
watcher performs only exact-Pico discovery and read-only Board B UART identity,
status, and HEALTH queries. A matching identity, passive status, healthy ADC
and watchdog, measured Board B VDDA of 3.0..3.6 V, and a full A/B safe preflight
establish that Board B is powered
before any LINE-driving case. A failed or silent preflight stops the campaign.
The default 180-second interval and 40-probe cap bound polling to two hours
and preserve Pico's 128-session-per-boot budget. Once all gates pass, it runs
each case once, stops at the first failure, and writes unique per-case evidence
and a summary. It has not been started while Board B is UART-silent.
