# Offline Board A shape campaign planner

`board_a_host.shape_campaign` parses a strict JSON plan and prints every
candidate's finite TIM3 event timeline. It does **not** open USB or serial,
flash a board, arm a campaign, or drive LINE. It plans the optional Board A/Pico
2 shape capability. Those images are now installed and have passed no-output
COMMIT checks; this planner does not RUN them. Duty values are 12-bit PWM
codes, **not regulator or target-rail millivolts**.

From the project root:

```sh
python -m board_a_host.shape_campaign board_a_host/examples/shape_campaign_331.json
```

The example has three 198 µs rectangular pulses, 150 µs idle gaps, a signed
−331 duty-code shift, and a 351 µs nominal delay shifted by −60 µs. Its base
TIM3 apply/restore times are 291/489, 639/837 and 987/1185 µs. The four
preview candidates vary pulse width and duty delta; axis zero varies fastest.
The response program requires a fresh external SENSE observation. The report
also lists the base shape's typed Pico request names for design review, but
contains no commit or RUN operation.

## Input and bounds

The top level has exactly `carrier`, `shape`, `axes`, `rule`, and `response`.
`carrier` uses the period and min/max compare-count fields of the existing
microsecond campaign. `rule` and `response` use the same validated postfix
Boolean schema as [the single-point CLI](us_campaign.md), with up to 32 nodes,
eight ordered trigger stages, and a separate bounded response
window. The trigger rule is sampled at roughly 1 ms in the current Board A
application. The planner additionally rejects stage/run timing that cannot
fit that sample rate, including `pwm_duty_run` observation counts and a
first-stage rise/fall predicate without time for a baseline feed. Duty-ratio
rule kinds 16 and 17 are in the installed shape-grid Board A image, without a
positive physical trigger test on that image. It does not interpret arbitrary protocol bytes or
claim electrical input-edge timestamps.

`shape.kind` is `rectangle`, `ramp`, `triangle`, or `piecewise`. Its integer
fields are `baseline_code` 1–4094, signed `delta_code` −4095…4095,
`delay_us` 0–58000, signed `offset_us` −58000…58000, `width_us` 40–10000,
`gap_us` 0–10000, `pulse_count` 1–16, `interval_us` 0–10000,
`burst_count` 1–8, `lease_ms` 100–1000, `max_lateness_us` 0–10, `steps` 0–8,
and `anchor_count` 0–8. `anchors` supplies up to eight `at_us` and signed
`delta_code` entries; only the first `anchor_count` entries are active. Extra
entries allow an offline anchor-count sweep. A piecewise shape starts with
an active anchor at zero and maintains at least 20 µs between anchors and
the final restore. Ramp and triangle widths must divide their step count
and provide at least 20 µs per step. A single pulse requires zero gap; a
single burst requires zero interval.

An axis supplies `field`, `first`, `step`, and `choices` (1–32). An
`anchor_at_us` or `anchor_delta_code` axis also supplies `anchor_index` 0–7.
Up to eight distinct coordinates are supported. The typed bridge has a
64-candidate protocol cap, but required RULE/response configuration and the
128-record RAM journal reduce the connected grid's absolute ceiling to **49
candidates** (a two-axis 7×7 grid), with many plans admitting fewer. The scalar field names are
the shape names above plus `kind`, `steps`, and `anchor_count`. The shape kind
axis uses numeric codes 1 rectangle, 2 ramp, 3 triangle, 4 piecewise. Each
Cartesian candidate must be valid; one invalid combination rejects the
entire input before a preview is printed. A single-choice axis has zero step,
and an anchor axis must refer to an active anchor in **every** candidate.
The first event must be at least
100 µs and the final restore at most 59000 µs after TIM3 starts. Every
burst has at most 32 points, the total at most 128 events, and every event
plus lateness must fit the lease. The connected 128-record RAM reserve uses
the exact grid configuration record count and the shape compiler's minimum
record floor, then reserves a campaign, terminal and two records per candidate.
Every baseline and event
duty code is also converted with Board A's integer carrier formula and
checked against the configured HRTIM compare limits.

For `rectangle`, output jumps to `baseline_code + delta_code`; `ramp` makes
2–8 equal-time staircase increments; `triangle` starts at baseline, rises
and falls in equal-time steps; `piecewise` applies
`baseline_code + delta_code + anchor.delta_code` at each anchor. Integer
interpolation rounds half a duty code away from zero. The report lists each
apply and restore with its absolute TIM3-relative time, resulting duty code,
burst, and pulse. These are scheduled compare events, not measured LINE
edges or a characterized rail voltage shape.
The between-pulse return to baseline is an `apply` point in the C cursor;
the end of each burst is a `restore` event. Trigger wait and post-action
response timeouts are independent, finite windows.

## Connected integration status

The optional typed Pico bridge and matching Board A shape image are installed;
their [physical COMMIT-only regression](../../qualification/development-20261212/shape-grid-commit-regression-py39.json)
covers all 16 varying shape fields with no output start. The planner remains
offline. `shape_grid_typed_preview` emits each
typed axis write and explicit readback in Cartesian order; field IDs are
metadata outside the USB JSON parameters. The bridge requires a compiled
base shape, exact shape and anchor readbacks, signed axis readbacks, complete
RULE and external-SENSE response programs, RAM commit, then an exact grid
summary readback before RUN. `post_commit_typed_preview` shows the grid query.
No LINE waveform or target-rail qualification is claimed by this planner.

All supplied anchors are staged before compile. For a piecewise base, indices
below `anchor_count` use the active anchor setter; later entries use the
dormant anchor setter. Every active and dormant slot needs an explicit
readback. `anchor_count` can then rise to a pre-staged dormant slot, provided
every Cartesian candidate compiles and every anchor-coordinate axis refers
to an active anchor in every candidate. A base shape edit clears the grid.

The connected journal stores eleven grid/base records, including the active
campaign watchdog, one record per staged
anchor, two per axis, one TIM3 mode record, then complete response and RULE
records. The planner reports `ram_record_config_connected` and
`ram_record_reserve_connected`; Board A still makes the final commitment
decision using its current capability, compare limits, and RAM store state.
The `legacy_bridge_unsupported_axes` list describes the older fixed-point
axis API only; `optional_bridge_unsupported_axes` is empty for the new grid.

A saved JSON list of decoded `FI_LOG?` rows can be checked with:

```sh
python -m board_a_host.shape_campaign board_a_host/examples/shape_campaign_331.json --log saved-log.json
```

The checker verifies ordered configuration flags and encoded base, anchor,
axis, RULE and response values, including their hashes; consecutive journal
sequence numbers; campaign total; and per-attempt candidate indices. It
reconstructs each logged candidate's planned parameters from axis-0-fastest
order. Runtime VDDA is read as an opaque value. The check is over saved
records; it does not measure output timing or
target voltage.

The source planner has no target MCU, regulator transfer calibration,
independent rail probe, or measured trigger-to-LINE latency. Physical
verification remains blocked while Board B is unresponsive on the current
bench. The installed single-point campaign and its separate live gate remain
documented in [us_campaign.md](us_campaign.md).

## Source checks

The focused suite exercises the planner and saved-log validator on Python
3.9 and 3.15. The optional Pico native bridge suite also exercises typed
axis, dormant-anchor and readback behavior. These are source-level checks,
not physical timing or voltage evidence.
