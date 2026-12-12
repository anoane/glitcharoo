# Board A TIM3 development shot: targetless qualification plan

## Execution result · 12 December 2026

The first corrected Pico-host attempt reached Board A but ended with
`terminal=4,applied=0` before any scheduled duty change. The
[fault analysis](TIM3_FIRST_IRQ_FAULT.md) records the likely STM32G4
`UG`/`UIF` startup race and the unchanged flash journal. The reviewed
[81,652-byte replacement image](board-a-tim3-urs-ccm-uart-safe-candidate.manifest.json)
sets `CR1.URS` before `EGR.UG`, preserves it when starting TIM3, and keeps
the Pico's exact `FI_US?` response compatible. It was programmed through
the identified ST-LINK and [fully read back](board-a-after-tim3-urs-install-validation.json)
before the physical retry.

Both targetless runs passed: the [positive](physical-us-three-pulse-up-urs.json)
and [negative](physical-us-three-pulse-down-urs.json) 331-code duty changes
each produced three resolved LINE plateaus, with Board A reporting six
apply/restore events and `DONE`. Board B recorded all 2,048 retained
170 MHz TIM2 period/high pairs per run. Positive widths were 198.518,
198.518 and 197.000 us, with 149.624 us gaps; negative widths were
197.035, 197.035 and 197.929 us, with 151.106 and 149.624 us gaps. The
positive trace had zero period outliers; the negative trace retained three
handoff outliers, all within the allowed handoff windows. Both boards ended
off/passive. The [post-run full-flash check](board-a-after-tim3-urs-shots-validation.json)
found the application and all 2,028 journal records byte-identical to the
post-install readback. A halted RAM dump found 5,860 painted stack bytes
unused after these paths.

After Board B's UART parser update, a fresh
[positive regression](physical-us-three-pulse-up-after-b-uart-crlf.json)
also passed with widths 197.035, 198.512 and 198.712 us and two
149.629 us gaps. Board A completed six events, both boards ended off/passive,
and the [full Board A flash readback](board-a-after-b-uart-crlf-regression-validation.json)
remained byte-identical with 2,028 journal records and 20 free slots.

These observations resolve bounded duty changes on LINE, not target-rail
voltage. Board B's WATCH trigger marked the passive-to-baseline handoff,
not the TIM3 start, so the trace does not measure electrical start-to-LINE
latency or establish a 1 us physical resolution. Target-connected use and
unattended microsecond sweeping remain unqualified.

## Historical reviewed starting state

The exact ST-LINK V2J37S7 serial `000000000000000000000001` programmed
Board A with the corrected 77,080-byte candidate SHA-256
`1e5967f5bee4f0f14eeb1c14aa2fc7173f55cf6893881d0e90d0a69aa3ff9e8f`.
It prevents the 1 ms HRTIM maintenance tick from overwriting the optional
TIM3 pulse compare write. The [full-flash readback](board-a-after-us-dev-race-fix-validation.json) matched
that image and the preceding 512 KiB read preserved all 2,028 CRC-valid
journal records byte for byte, leaving 20 free slots. The
[post-install readback](physical-us-dev-race-fix-postinstall-safe-readback.json)
identified Pico 2, Board A and Board B and found A off and B passive.
Only the existing Pico 2 and Board B debug wiring is connected to LINE;
there is no target MCU or target rail.

The independent source review allowed bounded targetless bring-up of this
exact candidate. It did not qualify target-connected injection or unattended
microsecond sweeping.

## First measured shot

Use the typed Pico 2 bridge to verify A off/B passive, then start Board B's
finite PWM-IN source lease and high-resolution LINE WATCH. Admit one Board A
`FI_US_RUN_UNWIRED` shot with a 2,048 duty-code baseline, a positive 331-code
change, 351 us nominal delay, -60 us offset, 198 us width, 150 us gap, three
pulses and a 100 ms Board A lease. The TIM3 scheduler's expected apply/restore
deadlines relative to its own start are 291/489, 639/837 and 987/1185 us.
They are software deadlines, not measured LINE transition times. The UART
start itself is not a common electrical trigger observable by Board B.

Board B WATCH should retain individual 170 MHz TIM2 period/high-time pairs
around the first high-time increase. A 90 ns trigger delta corresponds to
roughly 15 timer ticks. The passive PWM-IN bypass is about 30% duty and the
admitted Board A baseline is 50%, so WATCH will likely trigger on that
baseline handoff *before* the first TIM3 action. Its trigger index is not the
TIM3 start or pulse onset. The later requested 331-code change is expected
to be visible as a second high-time plateau. Download all 2,048 retained
period/high pairs in 128 bounded DUMP requests, with Pico session keepalives.
Validate the first
through third pulse lengths and gaps from raw pairs, including the actual
transition and handoff periods. Keep any outliers in the report. WATCH covers
only a finite portion of the run and its zero-loss counters cannot prove
unrecorded cycles.

Require Board A terminal `DONE`, six applied events, armed/out both zero and
Board B passive at the end. On any failure, issue STOP/cancel through the
guarded bridge, check both boards off, and preserve the raw transport record.
Read all 512 KiB of Board A flash after the run and compare the application
and entire journal with the pre-shot readback. A passing test qualifies only
the measured targetless profile; it does not convert duty codes to rail
millivolts or prove a 1 us physical resolution.

## Follow-up cases

After the first trace, use the same guarded targetless setup for cancel before
the first event, interlock-low and lease-expiry cutoffs, minimum admitted
100 us onset/20 us dwell, larger signed offsets, and command-load timing.
Each case needs independent raw LINE capture and an off/passive end state.
The existing TIM3 update at 60 ms is a serviced-interrupt cutoff; a CPU stall
or disabled interrupt can prevent it from gating LINE. A hardware-level
cutoff and target-specific electrical calibration remain separate work.
