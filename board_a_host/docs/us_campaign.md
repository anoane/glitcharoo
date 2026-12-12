# WeAct Studio STM32G474 Core Board (Long) microsecond RAM campaigns

`board_a_host.us_campaign` configures the connected V4.3 Board A development
firmware through the **identified Pico 2 W USB bridge**. Board A evaluates the
trigger, changes the LINE PWM duty code, checks an external SENSE response, and
stops. The Pico is a transport. On the currently connected development rig,
Board B is a required passive presence gate, never an actuator for this CLI.

## Validate and inspect

From `board-a-fault-injection`:

```sh
python -m board_a_host.us_campaign board_a_host/examples/us_campaign_331.json
```

This default path parses a strict JSON document, enumerates every axis
candidate, checks the finite event window and RAM record reserve, and prints
the ordered typed Pico requests and expected readbacks. It opens no serial
port. Unknown JSON keys, booleans in numeric fields, duplicate axes, Boolean
stack errors, SENSE-free response success paths, and an overflowing sweep are
rejected. Board A firmware performs final electrical and resource admission.

The example requests a duty-code shift of `−331` from baseline code `2048`,
three `198 µs` pulses with `150 µs` gaps, a `351 µs` delay and `−60 µs`
offset. Two axes vary delay and width, producing four candidate plans. These
are **TIM3/HRTIM duty codes**, not millivolts or a promise of target rail
movement. The LINE regulator transfer function is not calibrated here.

## Explicit live execution

```sh
python -m board_a_host.us_campaign \
  board_a_host/examples/us_campaign_331.json \
  --run --ack-reduced-protection \
  --output qualification/results/my-us-campaign.json
```

The live command requires the Pico 2 W USB identity
`2E8A:000A/B182FB16D12053F4`, the Board A development profile and exact
WeAct firmware identity, an off/safe Board A status, and a clean flash
journal. It also requires the exact WeAct Board B target simulator identity
and a powered, passive Board B status before any LINE-driving operation. If
Board B UART is silent or its status is active, the live run fails closed.
The host requires measured Board B VDDA in `3000–3600 mV`, `HEALTH?`
confirming its ADC and watchdog, and agreement between status and HEALTH
on passive/drive state. These checks run at session open and again immediately
before RAM RUN.
This connected rig gate does not imply that a production target requires
Board B: a separate qualified Board A-only target profile and rail limits are
needed before removing Board B from a live setup. The current protocols do
not report installed binary hashes, so firmware identity is verified by
profile and tokens, not a byte-for-byte installed-image attestation.
Before connecting, the host pins the reviewed local Board A `bc66e16f…`
and Pico 2 W `f278c404…` candidate files and records those hashes as local
file evidence only.

The host reads back the microsecond plan, every sweep axis, every RULE node
and stage, the RULE hash, every response node and response hash. It commits
and runs **RAM only**, checks that flash metadata is unchanged, records all
UART replies and raw Pico bytes, reads the finite RAM log, and issues `stop`
in cleanup. Before opening USB, it creates a new `in_progress` JSON report
and a sibling `.events.jsonl` journal. Every request intent is written before
the USB send, and each accepted reply is flushed to that journal; the final
JSON replaces the pending report atomically. The report path must be new.
Ctrl-C and a host deadline cancel
through the same cleanup path. `--port` can select only the identified Pico.

The Pico and firmware retain their own admission and watchdogs. The current
Board A action is one bounded TIM3 duty-code point. Trigger and SENSE response
evaluation are software sampled; this host has no calibrated rail voltage or
shared electrical timestamp from the external trigger to LINE. The RAM log is
lost on Board A reset. Physical timing/voltage claims require independent
probes and a calibrated target-specific setup.

## JSON fields

The top level has exactly `carrier`, `plan`, `axes`, `rule`, and `response`.
`plan` has `baseline_code`, signed `delta_code`, `delay_us`, signed
`offset_us`, `width_us`, `gap_us`, `count`, and `lease_ms`. Each of up to eight
distinct axes has a plan `field`, signed `first`, signed `step`, and `choices`
(1–32). The cross product must fit the volatile 128-record journal; the
validated example has four candidates. Each candidate has an effective start
at least `100 µs` and last restore no later than `59,000 µs`.

`rule.nodes` is a postfix Boolean program. Supported `kind` names are
`pwm_range`, `sense_range`, `event_mask`, `elapsed_range`, `sense_rise`,
`sense_fall`, `pwm_high_run`, `sense_run`, `pwm_high_rise`, `pwm_high_fall`,
`pwm_period_rise`, `pwm_period_fall`, `pwm_duty_range`, `pwm_duty_run`,
`and`, `or`, `not`. Each node explicitly
supplies `lo`, `hi`, `aux_lo`, `aux_hi`, and `age_ms`. The aux fields express
period bounds, run count/gap, or edge window according to kind; zero unused
fields. `rule.stages` partitions the node list into 1–8 postfix expressions
with `first`, `count`, `min_ms`, `max_ms`. The trigger timeout is bounded to
`1–5000 ms`. Duty bounds are 0–10000 basis points, inclusive, using high and
period from the same complete PWM-IN cycle. `pwm_duty_run` counts 2–5000
fresh **1 ms evaluator observations**, with `aux_hi` as the maximum tick gap;
it does not inspect every intervening carrier cycle. A RULE is evaluated by
Board A while armed. Duty kinds 16 and 17 are present in the current installed
shape-grid Board A image, but have no positive physical trigger capture on it.

`response.nodes` is a separate postfix program with `sense_range`, signed
`sense_delta`, `elapsed_range`, `sense_run`, `and`, `or`, `not`. Each node
supplies `lower`, `upper`, `run_length`, and `maximum_gap_ms`. The response
also sets `window_start_ms`, `window_end_ms`, `timeout_ms`, `cooldown_ms`, and
`active_watchdog_ms`. Every success path must depend on fresh external SENSE
evidence. The PA10 interlock is never accepted as target evidence.
