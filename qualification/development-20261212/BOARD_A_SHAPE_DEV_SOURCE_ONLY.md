# Board A TIM3 shape campaign: source-only development integration

Status: **source-only, opt-in, not physically qualified or installed**. Board A
still runs the installed 86,856-byte `us-dev` image with SHA-256
`bc66e16f3fb58cb4643c36c5cdfc7dde6692e8b35d172fa9e12954387a8bd23e`.
The original unflashed shape candidate was 91,004 bytes with SHA-256
`c419cb6a8e1d1f1d6abb3bca14d97345a04926a8a4c8b05b9b671d28b53954fd`.
Independent review then found three shared app defects; the corrected current
source builds [87,032-byte `us-dev` and 91,112-byte `shape-dev` candidates](BOARD_A_SOURCE_SAFETY_FIXES.md).
No Board A, Pico 2, or Board B firmware was flashed for this source update.
This document records the first fixed-shape integration checkpoint. The later
[connected 16-field shape grid](board-a-connected-shape-grid-source-only-manifest.md)
supersedes those candidate hashes while remaining source-only until its own
physical installation and qualification.

## Interface and scope

`FI_CAMP_SHAPE_PLAN kind baseline_code delta_code delay_us offset_us width_us lease_ms`
stages a rectangle (`kind=1`), ramp (`2`), triangle (`3`), or piecewise (`4`)
RULE-triggered PWM duty shape. `FI_CAMP_SHAPE_TIMING pulse_count gap_us
burst_count interval_us steps` separately stages pulses within a burst, idle
time between pulses, burst count, idle time between bursts, and ramp/triangle
steps. `FI_CAMP_SHAPE_ANCHOR index at_us delta_code` sets contiguous piecewise
anchors. `FI_CAMP_SHAPE_LATENESS_US value` sets the executor's maximum allowed
TIM3 lateness, from 0 to 10 microseconds. `FI_CAMP_SHAPE_COMPILE` validates the
complete shape before making it available to the existing campaign commands.
`FI_CAMP_SHAPE?` and `FI_CAMP_SHAPE_ANCHOR? index` read back all staged values.

For example, the following commands stage three 198-microsecond duty dips per
burst, with 150-microsecond gaps, in two bursts separated by 250 microseconds:

```text
FI_CAMP_SHAPE_PLAN 1 2048 -331 351 -60 198 100
FI_CAMP_SHAPE_TIMING 3 150 2 250 0
FI_CAMP_SHAPE_COMPILE
FI_CAMP_SHAPE?
```

After compile, the existing RULE node/stage commands, externally sampled SENSE
response rule, RAM-only unwired commit/run commands, cancellation, lease, and
safe-off gates still apply. The software RULE match is sampled at 1 ms cadence.
TIM3 starts after the guarded baseline handoff, not at a timestamped electrical
trigger edge.

The installed Pico 2 W bridge (`f278c404...`) has no `FI_CAMP_SHAPE_*`
operations. An [opt-in typed Pico shape bridge](../../other-dev-boards/pico2/PROTOCOL.md)
now builds and passes native tests, but it has not been installed or physically
qualified. The example above is a Board A USART3 interface description, not a
command sequence currently available through the installed Pico USB bridge.

Supported shape sweep axes are `baseline_code`, `delay_us`, `offset_us`,
`burst_interval_us`, `burst_count`, and `lease_ms`. The legacy `count` spelling
also means burst count. `delta_code` can be swept only for a single-pulse
rectangle. Each candidate is recompiled from the shape specification and its
entire schedule and compare table are checked before campaign admission.
Shape kind, pulse width, pulse gap, pulse count, ramp/triangle steps,
piecewise anchors, and general multipoint delta remain excluded from this
**connected** campaign path. A separate [bounded source-only shape sweep](../../board-a/firmware/fault/SHAPE_SWEEP.md)
and [offline host planner](../../board_a_host/docs/shape_campaign.md) now
prevalidate every candidate across those 16 configurable shape fields. The
new sweep has not been bound to the Board A application or Pico RUN protocol;
the existing `fi_sweep` edits only fixed fields in one compiled `fi_plan`.

## Bounds and safety review

The shape compiler admits at most 32 points per burst, 8 bursts, and 128 TIM3
events. Each event is quantized to 1 microsecond, with a minimum 20-microsecond
dwell, first event at or after 100 microseconds, final event by 59 ms, and a
100–1000 ms lease. The action-time path recomputes all point compares against
the current HRTIM duty limits before preparing TIM3. The interrupt callback
indexes only the validated point count. The executor handles cancel, timer
fault, lease expiry, and output safe-off. An over-late RULE handoff is rejected
by the existing 250-microsecond DWT freshness check after baseline handoff.
Its physical timing remains unmeasured for the opt-in shape image.

The 128-slot RAM journal admits a campaign only if
`config_records + 2 * attempts + 2 <= 128`. Config records include the existing
base plan/axes/points, RULE and response configurations, one TIM3 format record,
four shape records, and one record per piecewise anchor. At most 44 attempts
fit with one point, one RULE node/stage, one response node, and at most two
axes; more complex triggers, responses, points, or anchors reduce this limit.
The capacity gate checks every candidate before output. Event timestamps are
not separately journaled; their compiled point schedule is recorded as plan
configuration.

The current source linker map places `_eimage=0x080163e8`, leaving 367,640 bytes before
the reserved flash journal at `0x08070000`. Static SRAM and `.noinit` end at
`0x200166b4`, leaving 6,476 bytes before `_estack=0x20018000`; the linker
enforces a 6,144-byte stack reserve, leaving 332 bytes beyond that reserve.
CCM use is 6,456 of 32,768 bytes. The earlier uncorrected shape candidate's GCC
`-fstack-usage` run reported 592 bytes for
`fi_camp_commit`, 424 for `connected_campaign_command`, 624 for
`connected_command`, and 192 for `main`; the largest individual frame in
`main.c` was 824 bytes in unrelated clone capture. The shape module reports
464 bytes for candidate recompile, 176 for action-time compare conversion,
and the compiler reports 728 bytes. A manual sum of the known commit path is
under 3.5 KB before interrupt nesting; this is a source review estimate, not
a measured stack high-water mark.

## Verification and remaining gates

- ARM GCC strict C89 `shape-dev` build: pass.
- Before the shared app safety corrections, a forced ARM GCC strict-C89 `us-dev`
  rebuild reproduced the installed SHA-256. The corrected current source
  intentionally produces the new source-only hashes in
  [the safety record](BOARD_A_SOURCE_SAFETY_FIXES.md).
- Native ASan/UBSan shape campaign tests: pass, including all four shapes,
  compare-table failure atomicity, 128-event limit, sweep semantics, and RAM
  journal boundary.
- Fault module quality target: pass (native tests, ARM Clang compile,
  clang-format, clang-tidy, and cppcheck); Board A firmware `check`: pass.
- C11 syntax/static-assert compile for shape modules: pass.
- MISRA-C: **not certified**. Cppcheck's MISRA add-on reports style deviations
  in the new module, including multiple returns and braces conventions.

Before enabling this image on hardware, independently review the integration,
measure stack high-water and RULE-to-TIM3 handoff under the maximum 128-event
shape, and obtain Board B/Pico 2 evidence of compare sequence, event count,
terminal safe-off, and response logging. The opt-in image remains unflashed.
