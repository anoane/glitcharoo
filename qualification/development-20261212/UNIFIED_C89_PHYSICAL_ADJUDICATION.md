# Unified C89 targetless physical adjudication

12 December 2026. The [offline validator](regression_unified_c89_physical.py)
independently checked the saved Board A TIM3 captures on Python 3.9 and
3.15. Its two [reports](regression-unified-c89-full-py39.json) are
[byte-identical](regression-unified-c89-full-py315.json), SHA-256
`3462b15c37054efe88dd8d9f58680c6ba6d6648296ee2d93b843525116047a7b`.
The focused [tamper tests](test_regression_unified_c89_physical.py) pass under
both interpreters. Ruff lint/format, mypy targeting 3.9, Pylint E/F, and
Bandit pass for the validator.

## Pinned installed images

| Board | Candidate | SHA-256 | Installation evidence |
| --- | --- | --- | --- |
| A · WeAct Studio STM32G474 Core Board (Long) | [81,668-byte strict C89 TIM3 image](board-a-unified-c89-source-only-us-dev.bin) | `63c12dea7694c79e8455e77ce4e7602578531c4e0d3aa8b1e7a4ca5e6a328599` | [ST-LINK program/verify](board-a-unified-c89-tim3-install.log) and [full 512 KiB readback](board-a-after-unified-c89-install-validation.json) |
| B · WeAct Studio STM32G474 Core Board (Long) | [80,584-byte strict C89 loader app](board-b-c89-source-only-candidate.bin) | `171f55af24f18b80789a3962ab05133eb3de2aa6fded70d8b2ec2cc60166d310` | [Pico resident-loader record](board-b-c89-install.json) and [safe readback](physical-after-b-unified-c89-install-safe-readback.json) |

The Board B validator decoded all 2,371 CRC-valid Pico frames, rebuilt the
entire candidate from 1,679 contiguous loader-write requests, checked each
acknowledged length, and matched the loader's full-image CRC and running
application identity. There is no independent full Board B flash readback.

## LINE capture

Each [positive A-only](physical-us-three-pulse-up-unified-c89.json),
[negative A-only](physical-us-three-pulse-down-unified-c89.json), and
[positive after B update](physical-us-three-pulse-up-both-unified-c89.json)
run requested a 351 µs delay, −60 µs offset, 198 µs pulse width, 150 µs
gap, three pulses, 100 ms lease, and signed 331 duty-code shift. Board A
reported TIM3 terminal DONE and six applied events every time. The validator
decoded 197 Pico frames and 152 UART operations per run, reconstructed all
2,048 Board B period/high pairs from the UART dump pages, and recomputed the
following from the individual 170 MHz timer counts:

| Run | Pulse widths (µs) | Gaps (µs) | LINE duty high ticks |
| --- | --- | --- | --- |
| A C89 positive | 197.035, 198.512, 197.029 | 149.629, 149.629 | 146 action; 126 baseline; 76 passive |
| A C89 negative | 198.518, 198.518, 198.594 | 149.624, 149.624 | 106 action; 126 baseline; 76 passive |
| A+B C89 positive | 197.035, 197.035, 197.035 | 151.106, 151.106 | 146 action; 126 baseline; 76 passive |

The retained carrier-period outliers are confined to the baseline or
output-off handoffs. Board B reported no capture loss. The WATCH trigger
observes the passive-to-Board A-baseline handoff, not Board A TIM3's origin.
These records do not measure electrical trigger-to-LINE latency or a target
rail waveform.

The [final full-flash validation](board-a-after-both-unified-c89-regression-validation.json)
compares the installation, immediate post-shot, and final 512 KiB readbacks
byte for byte. They match, including 2,028 CRC-valid journal records and 20
erased slots. The [halted stack dump](board-a-after-both-unified-c89-regression-stack.bin)
contains 5,284 painted bytes untouched in a 6,668-byte static stack gap;
this exceeds the local 2,048-byte observation criterion, but is not a
worst-case stack bound. After the halt/reset, the [safe readback](physical-after-both-unified-c89-stack-safe-readback.json)
confirmed Board A output off, Board B passive, and the same journal status.

The validator also pins the subsequent [found](physical-ram-campaign-found-both-unified-c89.json)
and [exhausted](physical-ram-campaign-exhausted-both-unified-c89.json)
RAM-only searches, [variable-duty follower](physical-variable-duty-follower-both-unified-c89.json),
[fixed extension](physical-variable-duty-extend-both-unified-c89.json), and
[disarmed SENSE recording](physical-active-diag-sense-both-unified-c89.json).
For these supplemental runs it checks their reported pass state, final safe
states, journal status, and the found/exhausted terminal indices. Their
complete waveform and transport transcripts are not independently
re-adjudicated by this validator.

No target MCU, regulator rail, or calibrated rail probe was connected. The
three-board fixture qualified Board A's finite LINE duty behavior and
development instrumentation only.
