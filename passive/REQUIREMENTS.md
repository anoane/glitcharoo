# Passive observation contract

Baseline P1, 12 December 2026. Scope is the WeAct Studio STM32G474 Core Board
(Long) in the V4.3 assembly and an offline Python reader. This is a proposal
for review. The portable collector accepts single-channel 12-bit ADC
observations. Its dedicated STM32G474CEU6 adapter observes only the MCU's
internal temperature sensor. The deployed test image has no command input,
GPIO, external signal acquisition, output configuration or serial transport. The
offline reference input is the project's **simulated** four-code ADC example.
Switch assumptions, calibration and independent sign-offs remain open.

## Acceptance criteria set before testing

All sample comparisons require **zero** difference in raw codes, count,
sequence, relative integer ticks and terminal status. Compare the entire
canonical report byte for byte, including the input digest. Do not infer a
physical timebase, voltage, calibration or sensor accuracy from these checks.
For eventual lab review require the same digital equality and a calibrated
reference with resolution and expanded uncertainty each at most one code, absolute measured error
plus expanded uncertainty at most two codes per point. Timebase accuracy and
safe bench conditions require hardware review before physical acceptance.
These provisional tolerances are project choices, not device specifications.

| ID | Hazard and mitigation | Acceptance test | Owner |
| --- | --- | --- | --- |
| S01 | Uninitialized or reset storage could expose prior data. Begin with a nonzero recording ID, clear the record, never emit a partial record. | Empty, reset and restart, including invalid restart and reused RAM. No previous samples in an accepted recording. | C |
| S02 | Unavailable input mistaken for zero. Reject codes outside 0–4095. End an unavailable session explicitly. | Boundary codes accepted, missing is distinct from zero, an invalid observation closes collection. | C and Python |
| S03 | Stale or disconnected input. Require strictly forward 32-bit millisecond ticks with adjacent gaps at most 1,000 ms. All exports are historical. | Test zero, reversed, 1,000 and 1,001 ms, wraparound and explicit disconnect. No observation labeled live. | C and Python |
| S04 | Resource exhaustion. At most 64 observations fit. Seal full at capacity. Reader accepts only one bounded regular recording. | Capacity and excess, huge input and nonregular input. No wrap, allocation proportional to file size or overwritten record. | C and Python |
| S05 | Lost, reordered, truncated or damaged bytes. Check exact size, indexed observations and CRC-32. | Reject all truncations and single-bit changes of the reference. Reject duplicate or reordered entries even with recomputed CRC. | Python |
| S06 | Misleading reports on failure. Reject malformed format, unknown state, empty normal completion and incompatible counts. Emit no sample data on rejection. | Invalid inputs yield a nonzero CLI result with empty standard output. Report provenance and exact integer values on success. | Python |
| S07 | Unintended actuation. Isolate sources and prohibit control, device, serial and network dependencies. | Inspect source manifest, imports, include paths and undefined symbols. Repeat builds with the historical tree absent. Independent boundary review required. | Maintainer and independent reviewer |
| S08 | Unknown hardware behavior on startup, reset, unavailable inputs and disconnect. | Verify switch isolation and passive input behavior on the identified board with independent calibrated evidence under all four conditions and recovery. | Hardware reviewer |
| S09 | Unintentional external I/O during bench observation. The dedicated image may use only the ADC12 clock, ADC1 internal temperature input, core tick and RAM. | Check all peripheral addresses and written values in the linked image's exercised paths. No external pin, interrupt or transport configuration. | Firmware maintainer |
| S10 | Absent clock, calibration or conversion. Limit every hardware wait and signal failure with unavailable status. | Model a missing tick, failed calibration, missing ready indication and incomplete conversion. Never fabricate a sample. | Firmware maintainer |
| S11 | Retained RAM could expose an earlier boot. Invalidate the length first, publish only a sealed record, advance the ID on warm restart. | Verify invalidation, completion, restart, counter rollover and old data replacement. | Firmware maintainer |
| S12 | Debugger session lost on sleep. Keep the CPU awake in the idle loop. | Reject WFI and WFE in the linked image. Require successful reconnect and independent flash and RAM readback after reset. | Firmware maintainer |

### Internal sensor acceptance criteria

The diagnostic obtains exactly 16 raw internal sensor readings on a nominal
10 ms grid after stabilization. It publishes only a completed or interrupted
P1 recording in SRAM, then idles until reset. Reject a physical smoke run
unless both reads of each sealed buffer match, its CRC and sample ordering
validate, no sample is saturated, and a warm reset produces a fresh ID.
This tests acquisition and publication. Nominal ticks do not establish clock
accuracy. IDs distinguish successive warm boots within retained RAM and may
recur after power loss. A reference instrument and separate calibration
evidence remain necessary for any temperature or accuracy claim.

## P1 recording

All fields are little-endian. The first 12 bytes hold ASCII `PAD1`, a nonzero
32-bit recording ID, a 16-bit count and a 16-bit terminal state. Each 8-byte
entry holds the zero-based 16-bit sequence, a 16-bit raw ADC code and a 32-bit
millisecond tick. The last 4 bytes are the standard CRC-32 used by Python
`zlib.crc32`, over all preceding bytes. Total length is 16 + 8 × count bytes.
Unsigned tick differences are modulo 2^32. First tick is arbitrary. A clock
reset or a pause spanning a whole counter cycle requires a new recording.
The caller supplies observed timestamps, signals loss of input, and starts a
new recording ID on restart. A stopped clock alone cannot signal a disconnect.

State 1 means complete (1–63 samples), 2 disconnected, 3 unavailable and
4 stale (0–63 samples each), 5 full (exactly 64). A non-complete status
preserves the valid prefix and identifies the interruption. No framing
recovery, concatenation, implied zero samples or extrapolation. CRC detects
accidental corruption only. Input origin requires separate evidence.
The reference is copied byte for byte from
[diagnostics-adc.txt](../board_a_host/examples/diagnostics-adc.txt).
Its period is 1 ms. The local fixture uses tick 100 for the first observation.

## Historical report extensions

These offline features were added after the original P1 format. They do not
change the recording bytes, the Board A image or physical measurements.
They remain subject to the open release reviews in [REVIEW.md](REVIEW.md).

| ID | Requirement | Acceptance evidence |
| --- | --- | --- |
| R01 | Validate raw-code thresholds and filter bounds before producing a report. Exclude out-of-range values and inverted bounds. | `test_invalid_analysis_options` and CLI rejection cases in [test_report.py](tests/test_report.py). |
| R02 | Keep the source digest, terminal state, original indices and applied settings in every analysis. Include threshold and sample-gap events. Never infer a step between omitted samples. | `test_analysis_thresholds_filter_and_sample_resolution`, `test_analysis_does_not_infer_steps_across_filtered_samples` and interrupted-record test. |
| R03 | Summarize selected code extrema, exact rational mean, median and population variance, adjacent steps and adjacent time intervals. Distinguish an empty selection. | The analysis tests in [test_report.py](tests/test_report.py). |
| R04 | Compare complete recordings only at matching relative ticks. Require equal count and terminal state and apply an explicit integer code tolerance. Report every aligned difference and every applicable failure condition. | `test_regression_aligns_relative_ticks_and_applies_tolerance` and `test_regression_rejects_misaligned_or_incomplete_capture`. |
| R05 | Read originals without changing them, reject malformed or ambiguous command combinations with no partial output, and emit deterministic JSON. | `test_cli_analysis_and_regression` and the existing file safety tests. |

The interval of the internal sensor image is nominally 10 ms. Statistics
describe sampled codes, not a continuous waveform or a calibrated voltage.
No analysis setting can trigger acquisition, control an output or run a sweep.
