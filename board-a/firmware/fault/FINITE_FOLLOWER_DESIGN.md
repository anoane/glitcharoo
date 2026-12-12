# Finite PWM-IN follower action design

Status: design record for the WeAct STM32G474CEU6 Long Board A on the V4.3
fixture. The installed firmware has an edge-synchronized follower and a
separate finite clone train, but it does not run the mixed-rule campaign as a
finite deviation from the live PWM-IN waveform. This document proposes that
integration; it is not an implemented or qualified target mode.

## Measured reason for the change

In the [RAM-only mixed-rule WATCH run](../../../qualification/development-20261212/physical-ram-mixed-rule-match-watch.json),
Board B generated PWM-IN and SENSE while Board A controlled LINE. Board B's
170 MHz TIM2 retained 1,153 individual LINE period/high-time pairs across the
action. The passive PWM-IN bypass had a 76-tick high interval in a roughly
252-tick period (about 30%). The armed campaign baseline was 126 ticks (50%),
and the action was 155–156 ticks (about 61.5–61.9%) for 674 periods, or
998.624 µs by summed timer periods. **The current mixed-rule PWM action is
therefore an absolute duty plan, not a clone-relative change to the incoming
30% duty.** Its baseline itself changes the signal before the finite action.

One 273-tick period appeared at the action-to-passive-bypass handoff. The
[independent WATCH adjudication](../../../qualification/development-20261212/physical-ram-watch-adjudication-py39.json)
checks every retained pair, transport frames, RAM records and the exact
post-run flash readback. The handoff period is observed; the capture alone
does not identify which gate or clock phase caused it. Earlier finite
captures recorded one shortened and one lengthened handoff period. No target
MCU, regulator, rail probe or shared physical trigger-to-LINE time reference
was connected.

## Existing source boundaries

The [variable-duty follower](VARIABLE_DUTY_FOLLOW.md) sets HRTIM Timer A
output 1 on each observed PWM-IN rise and resets it on each observed fall. Its
positive extension resets after the fall. The
[`fi_clone_train` scheduler](fi_clone_train.c) and Board A application support
finite signed compare shifts, including physically checked positive and
negative 400-count windows. They select windows on a 1 ms software tick and
disarm after the final window, switching LINE to the passive path without a
measured input-edge alignment. These modes do not share the
[mixed PWM/SENSE trigger rules](TRIGGER_RULES.md), campaign response rules,
or the RAM-only campaign journal.

The installed campaign accepts absolute PWM duty or PA4 DAC plans. Its
`fi_campaign` IO starts an actuator after a trigger and restores it per
attempt. `FI_MODE_PWM_REPLAY` is defined in `fi_plan.h`, but the campaign's
Board A commit path does not admit it. Connecting a follower to the campaign
requires a persistent identity-carrier lifecycle across trigger wait,
action, gaps, response observation and cooldown; a per-attempt start/stop
callback is insufficient.

## Proposed Board A-only path

1. Admit a bounded source envelope with PWM-IN period and high-time minima
   and maxima, capture-loss checks, finite lease, explicit signed shift in
   **HRTIM counts**, and a stated policy for missing or changing input edges.
   A duty code or HRTIM count must not be reported as a target rail voltage.
2. Keep the identity follower active from before trigger recognition through
   every action and response window. Modify only its HRTIM reset/compare
   selection for a finite window, then restore identity. The input rises
   remain the timing reference, so the action does not need a free-running
   PWM takeover.
3. For a positive high-time shift, reset after the *observed* falling edge.
   This can follow changing duty if the admitted low-time margin and compare
   bounds remain valid. For a negative same-cycle shift, the reset precedes
   the as-yet-unseen fall; it must use a predicted fall from an earlier
   stable period and a strict live envelope. Arbitrary changing-duty negative
   shifts require a delayed replay or additional hardware and cannot be
   promised as zero-delay 1:1 following.
4. On normal completion, restore identity through an HRTIM update at an
   observed input edge, confirm at least two complete identity cycles, and
   change the PA9 gate at a later PWM-IN falling event when both active and
   bypass outputs should be low. This is a candidate sequence, not a proven
   glitch-free handoff; HRTIM event ordering and U1/U3/U4 overlap must be
   measured on the V4.3 fixture. Fault, STOP, lease expiry and input loss
   must still disable output immediately, even if a normal edge-aligned
   release is pending.
5. Add a dedicated replay actuator to the mixed-rule campaign with the same
   finite sweep admission, explicit candidate order, response predicate,
   per-attempt log and terminal state. Count actual affected input cycles.
   A 1 ms tick cannot specify an exact number of cycles at roughly 675 kHz;
   cycle-based bursts need an edge counter and proven HRTIM preload or DMA
   timing. The standalone [1 µs schedule](MICROSECOND_SCHEDULE.md) represents
   deadlines but is not a measured electrical resolution.

## Implementation and qualification order

| Stage | Acceptance evidence |
| --- | --- |
| Pure C89 actuator state machine | Validate signed shift, delay, count, gap, lease, missed deadlines, wraparound, every terminal path and no output before a complete trigger. Use units and ranges that the hardware can enforce. |
| Identity gate admission and normal release | On the targetless rig, capture PWM-IN and LINE simultaneously on Board B's TIM2 through both handoffs. Confirm one output pulse per admitted input pulse, bounded edge offsets and no missing or extra edge. Keep immediate fault release distinct. |
| Finite positive and stable-source negative windows | Begin with one positive 400-count window, then a negative 400-count window on a verified stable carrier. Record actual affected cycles, first/last shifted cycle, high-time extrema, period extrema and capture loss. |
| Campaign integration | Prove mixed PWM/SENSE match, near miss, timeout, found and exhausted sweeps, cancellation, cooldown, logging and safe final states while identity following persists between attempts. |
| Independent waveform and cutoff review | Board B measures PWM-IN and LINE on a common timer; Pico independently observes LINE if wired for that role. Exercise missing fall, high/period drift, late trigger, source loss, reset, STOP, lease and CPU fault. Require a measured cutoff bound before target-rail operation. |

The current follower has no independent pulse-level cutoff. Its HRTIM fallback
period can allow a missing-fall high interval beyond the admitted high-time
envelope; its TIM4 watcher counts rising edges but does not check every live
fall or high time. The independent watchdog is not started at boot, so a CPU
stall has no proven finite output-off latency. The V4.3 LINE circuit has no
calibrated duty-to-rail map or target rail probe. These gaps block a claim of
hard voltage safety, nanosecond-clean handoffs, or target fault success.
