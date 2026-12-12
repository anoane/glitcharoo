# Active-image Board A SENSE diagnostics

`FI_DIAG` is a small, disarmed-only raw SENSE ADC recorder in the active Board A
firmware. Its `FAD1` UART capture format is separate from the historical
`PAD1` passive-trial recording. This host tool analyzes completed UART replies
offline; it does not start a capture, drive an output, or infer a calibrated
voltage.

Configure with `FI_DIAG_CFG SENSE <interval_ms> <count> <low_code>
<high_code>`. The interval is 10–100 ms, count is 2–32, and the low and high
thresholds are inclusive 12-bit ADC codes with low ≤ high. `FI_DIAG_START`
starts the bounded capture. `FI_DIAG?` returns its state and cumulative counts
of samples strictly below/above the configured thresholds. Once terminal,
read `FI_DIAG_PAGE 0` through the final page. A page contains up to eight
`code:tick_ms` pairs. `FI_DIAG_CANCEL` ends an in-progress capture; `STOP`
also seals it as cancelled.

Save exactly the terminal `OK diag=status ...` reply followed by every
`OK diag=page ...` reply, one line per reply, in page order. Then run:

```text
python3 -m board_a_host.fi_diag_report capture.txt
python3 -m board_a_host.fi_diag_report capture.txt --start-ms 20 --end-ms 200 --min-code 800 --max-code 1300 --gap-ms 40
python3 -m board_a_host.fi_diag_report new.txt --baseline baseline.txt --max-abs-delta-code 4 --max-tick-jitter-ms 1
python3 -m board_a_host.fi_diag_report new.txt --baseline baseline.txt --transition-aligned --max-transition-shift-samples 1 --max-plateau-delta-code 4 --max-tick-jitter-ms 0
```

The host requires a terminal capture, exact page count/order, matching IDs,
states and CRCs, 12-bit codes, monotone sample ticks, and consistent below/above
totals. Each consecutive tick must equal the configured interval within 1 ms;
the first sample has no preceding tick to compare. It computes the standard
CRC32 over `FAD1`, seven little-endian 32-bit
fields (`id`, `interval_ms`, `expected`, `low_code`, `high_code`, `count`, state),
then every little-endian `(uint16 index, uint16 code, uint32 tick_ms)` sample.
State values are complete=3, cancelled=4, stale=5, unavailable=6. Only a
fully verified capture produces a report.

Analysis filters select existing samples without changing the source record.
Zone changes, rising and falling sample steps, peak-to-peak code, exact rational
mean and variance, and observed sample gaps are reported. All times are
millisecond sample ticks. Inter-sample behavior and voltage cannot be derived
from this recording. Regression requires both captures complete, matching
configuration and count, and code/tick differences within explicit integer
limits. A failed comparison lists each reason.

The separate `--transition-aligned` regression is for two recordings of one
threshold-crossing step whose stimulus moved by a whole sample. It requires
complete captures with matching count, interval and thresholds; exactly one
rising or falling crossing from below the low threshold to above the high
threshold, or the reverse; no samples inside the configured threshold band;
and at least three samples on each side. The explicit shift limit admits only
a bounded difference in the two crossing indices. Samples before and after
the crossing are paired within their respective plateaus. Every extra sample
is checked against the opposite plateau's median, so alignment cannot hide
an outlier. The code and relative-tick tolerances are independent limits.
The report pins both capture hashes, both crossing indices, the shift, all
paired differences, any extra samples and every failure reason. The ordinary
index-by-index regression remains unchanged. A shifted crossing is only known
to have occurred between recorded sample instants; this mode cannot establish
an electrical transition time or voltage.

The source implementation and device tests are tracked in the
[project review](../../REVIEW.md). The installed firmware and bridge passed
two [connected SENSE-step captures](../../qualification/development-20261212/README.md#active-image-sense-recorder-and-combined-image-regression).
Their [Python 3.9/3.15 regression](../../qualification/development-20261212/physical-active-diag-regression-py39.json)
passed with a maximum three-code difference and zero relative tick jitter.
The source transcript and Board A image digest remain part of the evidence;
the report never infers an unmeasured voltage waveform.

On the later installed TIM3/UART image, the [targetless SENSE-step capture](../../qualification/development-20261212/physical-active-diag-sense-after-urs-b-crlf.json)
again passed with 32 samples and Board A disarmed. Its transition moved from
index 8 in the prior repeat to index 9. The exact-index
[comparison](../../qualification/development-20261212/physical-active-diag-regression-after-urs-b-crlf-py315.json)
correctly fails with a 374-code mismatch at the shifted edge. The explicit
[transition-aligned comparison](../../qualification/development-20261212/physical-active-diag-transition-regression-py39.json)
passes with shift 1, maximum plateau difference 4 codes and zero relative
tick jitter. Python 3.9 and 3.15 emitted byte-identical reports at SHA-256
`9258a6955f3f3a0eec8baafa33758ef93369a32ce11fb9438134f41c66a29286`.
