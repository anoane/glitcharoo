# Bounded Board A shape parameter sweep

`fi_shape_sweep.[ch]` is a strict-C89 planner for the optional multi-point
LINE PWM shape compiler. The optional `shape-dev` image now binds it to UART
staging and guarded RUN; this optional image is installed and has passed
no-output COMMIT checks. The default and `us-dev` builds omit it. The
planner itself does not drive LINE, decide whether a target responded, or
replace the campaign's output-off and logging checks. Its purpose is to reject
an entire finite parameter grid before the first physical attempt if any
candidate has an invalid shape, schedule, duty code, event count or timing.

The caller supplies a valid RULE-triggered base `fi_shape_spec`, a hardware
capability and up to eight axes. Axis zero varies fastest. Each axis sets one
field to `first + step * choice` for `choice=0..choices-1`. The supported
fields are `kind`, `baseline_code`, `delta_code`, `delay_us`, `offset_us`,
`width_us`, `gap_us`, `pulse_count`, `interval_us`, `burst_count`, `lease_ms`,
`max_lateness_us`, `steps`, `anchor_count`, `anchor_at_us` and
`anchor_delta_code`. The last two select an `anchor_index` from 0 to 7;
other fields require index zero. Duplicate field/index pairs, zero-choice
axes, redundant zero-step axes, out-of-range endpoints, and grids of more
than 500 mathematical candidates are rejected. The RAM journal's 128-record
limit normally gives a much lower practical attempt count.

Every Cartesian combination is compiled through `fi_shape_compile`, which
enforces duty bounds, point and event budgets, minimum dwell, the first event
at least 100 µs after TIM3 starts, last event no later than 59 ms, and the
finite lease. The planner also rejects an axis addressing an anchor that is
inactive in a particular candidate. If a ramp and triangle sweep share valid
`steps` and divisible `width_us`, both may be admitted. Changing from a
rectangle to a ramp with an incompatible `steps` value rejects the entire
grid; the planner never silently skips invalid combinations. A negative
`offset_us` only advances the scheduled event relative to the sampled RULE
handoff and cannot schedule an event before that handoff.

`fi_shape_sweep_init` leaves its output unchanged on any failure.
`fi_shape_sweep_get` likewise returns a candidate specification, compiled
plan and event count only on success. A zero-axis sweep contains one validated
candidate. Treat the initialized sweep as immutable; any change to the base,
hardware capability, axes or RAM budget requires a fresh `init` and complete
candidate/log admission. `get` checks the axis product and duplicate
coordinates again and recompiles its selected candidate, but it does not
revalidate the whole grid after a caller mutates the public structure. At the
connected Board A RUN gate, the caller still checks current
power, interlocks, compare conversion, output-off state, flash cleanliness,
RAM space and the external-response rule immediately before actuation.
Acquisition loss or a missing external response must never be treated as a
successful stop condition.

## RAM record accounting

The caller passes the **worst-case configuration record count** for the
whole campaign, including the staged base shape, candidate shape points,
anchor/axis definitions, RULE and
response programs, and any firmware-specific metadata. The planner computes
the maximum compiled point count and anchor count across the staged base and
*all* candidates.
It requires at least the existing Board A base record size (20 records for up
to two axes, 41 records for three to eight), plus maximum points minus one,
four shape metadata records, maximum anchors, and one mandatory microsecond
mode record. This is a floor, not a
replacement for the caller's exact serialization count. It then applies the
RAM admission equation `config + 1 campaign + 2 × attempts + 1 terminal ≤
128` with an empty RAM log. A connected implementation must count and write
the actual records before RUN and recheck admission against that count; this
portable planner cannot verify a future UART/storage schema.

For example, a three-pulse two-step ramp compiles eight points and a matching
triangle compiles fourteen. Their shape-kind sweep requires at least 38
configuration records under the current short base schema; passing 36 is
rejected even though the base ramp alone would fit 32. This protects a sweep
that grows shape complexity after its initial candidate.

The existing Board A connected campaign has its own narrower fixed-`fi_plan`
axes. A portable finite [plan provider](CAMPAIGN_PLAN_PROVIDER.md) feeds this
sweep's variable-point candidates to the C89 campaign state machine,
including stop-on-response. The optional connected binding, UART commands,
exact RAM record schema, and remaining physical verification are documented
in [CONNECTED_SHAPE_GRID.md](CONNECTED_SHAPE_GRID.md).

Native ASan/UBSan tests cover two-axis order and geometry, all scalar fields,
shape and anchor changes, every-candidate rejection, arithmetic extremes,
record exhaustion, inactive anchors and untouched outputs on failure. The
fault-module quality gate compiles strict C89 and C11 ARM objects and runs
Clang Format, Clang Tidy and Cppcheck. These checks do not establish MISRA
certification, active-RUN stack high-water or electrical rail accuracy. Duty
codes are not rail millivolts.

ARM `-fstack-usage` reports 920 bytes for `init` and 536 bytes for `get` in
isolation. Their nested compiler/scheduler path is about 2.6 KB before the
connected caller's own frames. The installed binding places its working
objects and has a COMMIT-path stack-paint measurement; active-RUN high-water
still needs a separate measurement before physical qualification.

A targeted Cppcheck MISRA C:2012 addon scan is retained in
[`fi-shape-sweep-misra.xml`](../../../qualification/development-20261212/fi-shape-sweep-misra.xml).
It reports no 10.x essential-type or 12.1 precedence diagnostics in this
source. It still reports 25 rule 15.5 advisories for explicit safety exits
and one rule 8.7 suggestion when the public API is scanned as one translation
unit; included headers have their own 2.4/2.5 findings. This is diagnostic
output, not a guideline-by-guideline compliance assessment.
