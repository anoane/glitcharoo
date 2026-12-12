# Connected Board A shape grid

This opt-in `make shape-dev` firmware binds the finite 16-field shape planner
to Board A's existing guarded RAM campaign. The default and `us-dev` images
do not include these commands. The optional image has compiled, passed native
planner tests, been flashed and passed six [no-output COMMIT cases](../../../qualification/development-20261212/shape-grid-commit-regression-py39.json).
Its LINE waveform has not been electrically verified. A PWM duty
code is an HRTIM compare value, not a measured rail voltage.

## Staging and readback

Stage a valid `FI_CAMP_SHAPE_PLAN`, `FI_CAMP_SHAPE_TIMING`, and any active
`FI_CAMP_SHAPE_ANCHOR` slots. Optional
`FI_CAMP_SHAPE_DORMANT_ANCHOR <slot> <at_us> <delta_code>` stores a slot at or
above the current active `anchor_count` without changing that count. Its
readback is `FI_CAMP_SHAPE_DORMANT_ANCHOR? <slot>`. The command works with a
non-piecewise base, so all future anchor slots can be staged before a sweep.
Only explicitly staged slots appear in `anchor_mask`; a candidate with
`anchor_count=N` requires all slots `0..N-1` to be staged. Existing active
anchor readback stays unchanged. Shape base, timing, anchor, and lateness
edits invalidate the compiled campaign and clear its shape axes. Stage all
anchors before compiling and adding axes.

After `FI_CAMP_SHAPE_COMPILE`, append up to eight typed axes:

```
FI_CAMP_SHAPE_AXIS <field> <anchor_index> <first> <step> <choices>
FI_CAMP_SHAPE_AXIS? <index>
FI_CAMP_SHAPE_AXIS_CLEAR
FI_CAMP_SHAPE_GRID?
```

The setter and axis query return
`OK index=I field=F anchor_index=A first=S step=S choices=N`. Values `first`
and `step` are signed 32-bit decimal. Fields 1..16 are `kind`,
`baseline_code`, `delta_code`, `delay_us`, `offset_us`, `width_us`, `gap_us`,
`pulse_count`, `interval_us`, `burst_count`, `lease_ms`, `max_lateness_us`,
`steps`, `anchor_count`, `anchor_at_us`, `anchor_delta_code`. Fields 15 and 16
use `anchor_index` 0..7; the others require zero. Axis zero varies fastest.
Each axis sets `first + step * choice` for choice `0..choices-1`. Each axis
has at most 32 choices and duplicate field/anchor pairs are rejected.
Axis syntax and scalar endpoints are checked at the setter; all geometry,
compare conversions, schedules, and candidate-specific lateness are checked
at commit. The whole Cartesian product must be valid; no invalid combination
is skipped. Thus a ramp-to-triangle kind axis with `steps=2` may be valid,
while combinations that require both zero and nonzero `anchor_count` or
incompatible `steps` fail admission.

`FI_CAMP_SHAPE_GRID?` returns
`OK axes=N total=T ready=0|1 anchor_mask=M`. `total` is zero until a successful
commit, then is the admitted product. `FI_CAMP_SHAPE_AXIS_CLEAR` returns the
same shape of reply with zero axes and readiness. Legacy `FI_CAMP_AXIS` and
typed shape axes cannot be mixed. The existing RULE trigger and external
SENSE response program, including the response guard, must be complete.
Only `FI_CAMP_COMMIT_RAM_UNWIRED 1` and `FI_CAMP_RUN_RAM_UNWIRED 1` admit a
shape grid. All ordinary health, interlock, carrier snapshot, output-off,
unwired, response, and RAM journal guards apply again at RUN.

## Finite log and timing

The connected fingerprint arrays have 128 entries in CCM. The RAM journal
also has 128 slots, so journal admission gives a much lower practical
candidate count than the portable planner's 500-candidate mathematical limit.
Exactly
`12 + popcount(anchor_mask) + 2*axes + RULE_records + response_records`
configuration records are written. Admission also reserves one campaign,
two records per candidate, and one terminal record. The portable planner's
conservative configuration floor is checked separately. The typed Pico bridge
caps its protocol at 64 candidates; required RULE/response records and RAM
admission reduce the actual connected ceiling to 49 candidates (a two-axis
7×7 grid), often fewer. The portable core's 500-candidate limit is not a
connected Board A limit.
No target-response match means the finite grid exhausts; missing or lost
response acquisition does not authorize a successful stop.

The new configuration record flags are `0xfa80..0xfa8a` for eleven base/grid
records, `0xfa90+slot` for every explicit anchor, and `0xfaa0+2*axis_index`
and the following flag for each axis. They precede the existing `0xfd00`
TIM3 mode record and full RULE and response records. Each record is
`FI_LOG_CONFIG` with the following unsigned `data0,data1` words; signed
values use their two's-complement 32-bit representation:

| Flag | data0 | data1 |
| --- | --- | --- |
| fa80 | `0x53475244` (`SGRD`) | `total | axes<<16` |
| fa81 | firmware ID | measured VDDA in mV |
| fa82 | unwired flag | cooldown in ms |
| fa83 | trigger timeout in ms | carrier period compare |
| fa84 | carrier low compare | carrier high compare |
| fa85 | `kind | steps<<16` | `pulse_count | burst_count<<16` |
| fa86 | `width_us | gap_us<<16` | `interval_us | lease_ms<<16` |
| fa87 | `delay_us` | signed `offset_us` |
| fa88 | signed `delta_code` | `anchor_count | max_lateness_us<<16` |
| fa89 | `baseline_code` | explicit `anchor_mask` |
| fa8a | active attempt watchdog timeout in ms | reserved zero |
| fa90+slot | `anchor.at_us` | signed `anchor.delta_code` |
| faa0+2i | `field | anchor_index<<16 | choices<<24` | signed `first` |
| faa1+2i | signed `step` | axis index `i` |

The attempt index and saved base/axis records reconstruct the selected
candidate. At commit, every candidate is compiled and checked against the
current carrier compare limits. Plan fingerprints and all-field shape-spec
fingerprints are stored in RAM. The next candidate is compiled and cached
before its trigger is armed. After a RULE match, the campaign validates the
cached plan fingerprint; action start checks the cached spec fingerprint,
candidate index, exact plan fields, current carrier snapshot, compare table,
health and interlocks, and uses that candidate's `max_lateness_us`. This
avoids shape compilation after the match. TIM3's 1 us grid is relative to
TIM3 start. Electrical trigger-to-LINE latency remains unmeasured.

The 50 ms IWDG normally refreshes only at the end of the main loop. During
opt-in, output-off grid admission, a scoped progress callback refreshes it
once at each finite candidate boundary in the three admission passes.
A compile or validation that stalls inside one candidate still trips the
watchdog. No added refresh runs in the trigger/action path. Worst-case
per-candidate RUN time and active-RUN stack high-water have not been measured
on hardware. Same-boot ST-LINK SRAM painting after the six COMMIT cases found
at least 1,676 untouched bytes in the 6,372-byte linked reserve; this bounds
only the observed COMMIT path. Per-candidate RUN timing and targetless
trigger-to-LINE verification are still required before treating this as a
physically qualified image.
