# Host campaign outcome predicates

`board_a_host.fault_campaign` can stop a finite development sweep when an
external outcome matches a typed predicate. The predicate is evaluated only
after a backend has fired an attempt, restored the output, and supplied complete
Pico 2 and Board B raw traces. This is host-side evaluation, not a real-time
Board A trigger or a substitute for a connected target outcome reader.

Every leaf reads a field under `external`. The existing `eq`, `ne`, `lt`,
`le`, `gt`, `ge`, and `contains` operators remain available. `all`, `any`,
and `not` combine leaves, with at most four nested levels and 16 children
per group.

Two additional operators support measured numeric outcomes:

| Operator | `value` | Match |
| --- | --- | --- |
| `in_range` | `[minimum, maximum]` | A finite numeric field lies within both inclusive bounds. |
| `sample_pattern` | `[[min_0, max_0], [min_1, max_1], ...]` | A list of finite numeric samples contains the entire pattern as a contiguous sequence. Each sample must lie within its corresponding inclusive range. |

For `sample_pattern`, configure 2 to 64 ranges; the observed list must have
2 to 4096 samples. These bounds keep matching work finite. The backend must
report the samples in a known order and provide its sample interval and
calibration separately as evidence. This operator compares sample values and
order; it does not infer a pulse duration, timing resolution, or actual rail
voltage from an uncalibrated setpoint.

Example success condition for a target reader that reports a passing status,
a SENSE value in millivolts, and calibrated rail samples in millivolts:

```json
{
  "all": [
    {"path": "external.target_passed", "operator": "eq", "value": true},
    {"path": "external.sense_mv", "operator": "in_range", "value": [900, 1100]},
    {
      "path": "external.rail_samples_mv",
      "operator": "sample_pattern",
      "value": [[990, 1010], [850, 900], [990, 1010]]
    }
  ]
}
```

Malformed or missing numeric outcome fields make the campaign incomplete,
including under `not`. A present, well-formed field that fails a condition
allows the bounded search to continue. Each completed attempt stores the
external outcome, commands, and both raw observer artifacts in the campaign
record. The physical backend remains responsible for target-specific limits,
calibration, and independent waveform admission.
