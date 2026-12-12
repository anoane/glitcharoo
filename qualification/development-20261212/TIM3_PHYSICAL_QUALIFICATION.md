# Targetless TIM3 PWM pulse qualification

12 December 2026. The installed Board A image is the
[81,652-byte TIM3/CCM/UART candidate](board-a-tim3-urs-ccm-uart-safe-candidate.bin),
SHA-256 `e220b7866693f410ddd21951734fc764324317017474a63e57f1a425b75ae996`.
Board A is the WeAct Studio STM32G474CEU6 Long on HRTIM PWM-VID V4.3. The
Raspberry Pi Pico 2 W conveyed typed commands, and the second WeAct board
supplied PWM-IN and measured LINE. No target MCU or regulator rail was
connected.

The [positive](physical-us-three-pulse-up-urs.json) and
[negative](physical-us-three-pulse-down-urs.json) raw runs each requested
three 198 µs duty perturbations with a 150 µs gap, 351 µs nominal delay and
−60 µs offset. Board A's TIM3 schedule therefore had 291/489, 639/837 and
987/1185 µs apply/restore deadlines relative to its start. Board A reported
`terminal=1` (DONE), six applied events, then `armed=0,out=0`. Board B's
retained 2,048 period/high pairs resolved the following LINE behavior:

| Duty direction | Action high-time ticks; baseline 126 | Pulse widths (µs) | Gaps (µs) | Out-of-range carrier periods |
| --- | --- | --- | --- | --- |
| +331 code | 146, 146, 146 | 198.518, 198.518, 197.000 | 149.624, 149.624 | 0 |
| −331 code | 106, 106, 106 | 197.035, 197.035, 197.929 | 151.106, 149.624 | 3, at handoff/restore |

Both runs restored passive LINE high time near 76 ticks and left Board B
passive. The earlier failed
[first-IRQ attempt](TIM3_FIRST_IRQ_FAULT.md) is retained separately; the
documented TIM3 `UG`/`UIF` race is a strong explanation, not a directly
captured register trace.

The [independent offline adjudicator](regression_us_physical.py) pins SHA-256
for both raw Pico transport reports, reconstructs all 2,048 pairs from Board B
UART DUMP replies, checks every Pico request/reply frame, independently
classifies three action plateaus, checks final safe states, all 2,028 journal
record CRCs, and Board A's SRAM stack paint. Its
[Python 3.9](physical-us-adjudication-py39.json) and
[Python 3.15](physical-us-adjudication-py315.json) reports are byte-identical
at SHA-256 `e6bb0cd830f097600029761d033e4f32e91a63df4a5b0466621fa1b82d1bf581`.
The focused validator tests pass on both interpreters.

The [full 512 KiB post-run flash readback](board-a-after-tim3-urs-shots-validation.json)
matches the installed application and is byte-identical to the post-install
readback, including 2,028 CRC-valid journal records and 20 erased slots. The
[SRAM stack dump](board-a-after-tim3-urs-shots-stack.bin) from `_enoinit` to
`_estack` is 6,668 bytes; 5,860 bytes retain the startup paint after these
two shots. The final [safe readback](physical-us-urs-after-shots-safe-readback.json)
found Board A off and Board B passive.

Board B's 170 MHz timer resolves carrier period/high ticks, but its WATCH
position is the passive-to-Board A-baseline handoff, not Board A's TIM3 time
origin. The measurements do not establish electrical trigger-to-LINE latency
or a 1 µs physical timing guarantee. PWM duty codes are not measured voltage;
this evidence does not establish a target rail response, regulator safety,
target-connected fault-injection outcome, an independent cutoff, or a
worst-case stack bound.
