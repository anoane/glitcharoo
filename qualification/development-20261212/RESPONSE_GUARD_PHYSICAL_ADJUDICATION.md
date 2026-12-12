# Targetless response-guard physical adjudication

12 December 2026. The installed Board A image is the 82,040-byte
[response-guard TIM3 candidate](board-a-response-guard-tim3-candidate.bin),
SHA-256 b78fca1fcb8871c095f7355520488b48b88191acb1c5eaf49ac7ce3512c25218.
The identified Pico 2 W and C89 Board B image transported commands and
measured LINE on the unchanged development fixture. No target MCU or target
regulator rail was connected.

The independent [offline validator](regression_response_guard_physical.py)
pins every raw input by SHA-256. Its [Python 3.9 report](regression-response-guard-py39.json)
and [Python 3.15 report](regression-response-guard-py315.json) are byte-identical:
SHA-256 e9e9ad4eeb11988a70e4317251edcd6b3393a1ac7c5866bb66e6d550014bc5e2.

| Case | Independent result |
| --- | --- |
| [Positive TIM3 shot](physical-us-three-pulse-up-response-guard.json) | Re-decoded 197 CRC-valid Pico frames, 152 UART operations and all 2,048 Board B period/high pairs. Three LINE windows were 197.035, 198.518 and 198.976 µs, with 149.624 µs gaps. |
| [Negative TIM3 shot](physical-us-three-pulse-down-response-guard.json) | The same raw coverage found three LINE windows of 197.035, 197.035 and 198.588 µs, with 151.106 and 149.629 µs gaps. Board A applied six events and ended off in both directions. |
| [Elapsed-only response](physical-response-guard-elapsed-only.json) | Board A's raw UART summary was valid=0. Pico rejected it; no RUN or output event occurred. A separate Pico session confirmed A off, B passive and journal unchanged. |
| [SENSE OR elapsed](physical-response-guard-or-bypass.json) | The bypassing Boolean expression also returned raw valid=0 with no RUN or output event. |
| [SENSE AND elapsed](physical-response-guard-sense-and-elapsed.json) | The externally grounded rule returned raw valid=1 and committed to RAM-only storage. It was never run and was cleared safely. |

For the three admission cases, the validator re-decodes each primary and
recovery Pico stream, matches every request to its session and sequence, checks
recorded UART bytes, and accounts for Pico's single expected
unexpected_uart_line frame after each rejected summary. It checks every
configured node and the response hash against the raw summary. The
[found](physical-ram-campaign-found-response-guard.json) and
[exhausted](physical-ram-campaign-exhausted-response-guard.json) RAM campaign
reports are pinned supplemental checks for status, safe state and journal
count; their complete transport transcripts are not independently replayed
in this validator.

The [post-install](board-a-after-response-guard-install-full-flash.bin) and
[post-regression](board-a-after-response-guard-regression-full-flash.bin)
512 KiB ST-LINK readbacks are byte-identical. The validator checks the exact
application prefix, all 2,028 journal records for sequence and CRC, and 20
erased slots. The [painted stack dump](board-a-after-response-guard-regression-stack.bin)
has 5,108 untouched bytes of a 6,668-byte static gap across these exercised
paths. A [final readback](physical-after-response-guard-stack-safe-readback.json)
found Board A off and Board B passive. Five tamper tests pass on Python 3.9
and 3.15; Ruff, Pylint E/F, Bandit and Python-3.9-targeted mypy pass.

These captures resolve PWM LINE windows in whole carrier periods. They do
not measure target rail voltage, electrical trigger-to-LINE latency,
worst-case stack high water or a target response. The RULE-to-TIM3 API in
source is not bound into this installed image.
