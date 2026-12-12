# Finite PWM duty shape compiler

`fi_shape_compile.[ch]` converts a bounded shape specification into the
existing `fi_plan` representation and calls `fi_us_schedule_prepare` before
returning the plan. The optional `shape-dev` Board A image now binds this
compiler to UART staging, a finite RAM grid and guarded RUN; that image is
installed and has passed no-output COMMIT checks. Its LINE waveform has not
been electrically verified. The compiler itself neither drives LINE nor
measures a target rail; see [the connected binding](CONNECTED_SHAPE_GRID.md).

## Units and timeline

All amplitude fields are **12-bit PWM duty codes**, not millivolts or measured
rail voltage. `delta_code` is signed. For rectangular, ramp and triangle
shapes, the peak is `baseline_code + delta_code`. For a piecewise shape, each
anchor's output is `baseline_code + delta_code + anchor.delta_code`.
The selected hardware profile must admit every resulting code.

The first pulse origin is `delay_us + offset_us` relative to the TIM3 start.
A negative offset shifts this scheduled time earlier, but the first compiled
event must still be at least 100 us after TIM3 starts. The direct TIMER mode
already accepts signed offsets under this guarded rule. RULE starts from a
fresh **software-sampled match**, not the electrical edge. Other trigger kinds
are rejected by this compiler because the TIM3 executor cannot start them.
For TIMER with a negative offset, the returned plan is specific to
`fi_us_schedule_prepare` and the direct TIM3 executor: the generic
`fi_plan_validate` and `fi_sweep` policy still reject that combination. The
connected shape-grid integration uses the RULE path and validates its offset
axes against the TIM3 schedule. The generic fixed-point sweep still has its
own admission path.

One pulse occupies `width_us`; `pulse_count` pulses form a burst. `gap_us` is
the idle time between the end of one pulse and the start of the next. The
burst is repeated `burst_count` times, with `interval_us` idle time between
bursts. A single pulse requires `gap_us=0`; a single burst requires
`interval_us=0`. Each pulse restores the baseline at its end. Thus `gap_us`
and `interval_us` never change the active pulse width.

Example: baseline 2048, delta +331, delay 351 us, offset -60 us,
width 198 us, three pulses, gap 150 us, one burst. Compiled event times are
291/489, 639/837 and 987/1185 us for apply/restore. This is the same
finite three-pulse event schedule that the existing rectangular TIM3 path
uses. A negative delta makes a duty dip.

## Shapes

| Shape | Points within one pulse | Parameter |
| --- | --- | --- |
| Rectangle | Peak at start, baseline restore at end | `steps=0`, no anchors |
| Ramp | `N` equal-time stair steps from `delta/N` through peak; baseline restore at end | `steps=N`, 2–8 |
| Triangle | Baseline at start, `N` rising steps to the midpoint peak, `N-1` falling steps; baseline restore at end | `steps=N`, 2–8 |
| Piecewise | 1–8 specified `(at_us, delta_code)` step anchors; baseline restore at end | `steps=0`, first anchor at 0 |

Ramp width must divide by `N`, triangle width by `2N`, and each step must be
at least the selected profile's minimum dwell. Integer interpolation rounds
half a duty code away from zero for both signs. The absolute peak delta must
be at least `N` codes so every interpolated rise is distinct. Piecewise
anchors must be strictly increasing, at least one minimum dwell apart, and
leave one minimum dwell before the final restore. Anchors are step values,
not an interpolated analog curve. A PWM regulator and load will filter the
carrier; this compiler makes no claim about the target rail shape.

## Hard limits and admission

- PWM duty mode only; hardware profile quantum exactly 1 us, minimum dwell at
  least 20 us and duty bounds within 0–4095. The hardware profile may narrow
  these limits further.
- `delay_us` 0–58,000; signed `offset_us` -58,000..58,000; `width_us`
  40–10,000; `gap_us` and `interval_us` 0–10,000 each. Nonzero gaps and
  intervals are at least the profile's minimum dwell.
- `pulse_count` 1–16; `burst_count` 1–8; up to 32 compiled points per burst
  and 128 total events including restores. A shape with too many points is
  rejected before output.
- `lease_ms` 100–1000; `max_lateness_us` 0–10. All candidates must finish by
  59 ms after TIM3 start and satisfy the existing scheduler's lease margin.
  The existing executor owns timer deadline checks, cancellation and safe-off.
- The compiler writes neither `out_plan` nor `event_count` on failure. It
  checks every result and the full finite event count before returning.

This compiles with strict C89 translation settings and gates its static
assertion behind a C11 version check. Toolchain `stdint.h`, native sanitizer
tests, ARM cross compilation, format, tidy and cppcheck are checked by the
fault-module Makefile. These checks do not establish MISRA certification or
electrical timing accuracy.

A targeted Cppcheck 2.22 MISRA C:2012 addon scan with one C89 configuration
is retained at
[`fi-shape-compiler-misra.xml`](../../../qualification/development-20261212/fi-shape-compiler-misra.xml).
It reports 31 diagnostics in this source: 30 for rule 15.5 (multiple exits in
bounded admission guards) and one rule 8.7 suggestion for this intentionally
external API. It reports 17 more 2.4/2.5 findings in included headers. There
are no 10.x essential-type or 12.1 precedence findings in this targeted
scan. These counts are diagnostic occurrences, not a compliance assessment.
