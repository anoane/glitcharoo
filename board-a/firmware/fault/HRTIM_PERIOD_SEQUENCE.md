# Board A HRTIM carrier-period sequence core

`fi_hrtim_period_sequence.[ch]` is the C89 Board A timing core for the portable
PWM-VID sequence technique in `board_a_host/pwmvid_sequence.py`. The technique
originates in the MIT-licensed `kate-land/ga100vfi` project; Glitcharoo does
not reuse its STM32G431 TIM1 DMA registers or 240-count GPIO assumptions.
See [`docs/UPSTREAM_PORT.md`](../../../docs/UPSTREAM_PORT.md) and
[`THIRD_PARTY_NOTICES.md`](../../../THIRD_PARTY_NOTICES.md).

## Units and host mapping

Each host `start_period`, `end_period`, `duty_code` step copies directly into
one C `fi_hrtim_period_step`. `end_period` is exclusive; the first step starts
at period zero, and adjacent steps must share a boundary. The C plan also
requires the current HRTIM `PER`, current compare limits, an admitted duty-code
envelope and a lease in carrier periods. The final step must end before the
lease expires. The source core admits at most 32 steps and at most 30 seconds
at the **nominal** 5.44 GHz internal HRTIM count rate.

The 12-bit duty code maps to `CMP1xR` using the existing connected Board A
rounding rule: `floor((code * PER + 2047) / 4095)`. The result must lie between
the configured LIM values and at least 96 HRTIM counts from either period end.
The code represents logic high time, **not** voltage. A millivolt request still
needs a target-specific measured duty-to-rail calibration.

The host `carrier_hz` is an integer planning value. Real carrier frequency is
set by HRTIM clock and `PER`; `5,440,000,000 / PER` is often noninteger.
No binding currently checks that the host planning frequency matches the
configured Board A carrier. Such a binding must quantify cumulative timing
error and reject a plan that exceeds its measured tolerance.

## State and hardware boundary

`prepare` validates and copies a plan. `start` emits the first compare for
preloading before period zero. `next_due` exposes the next exclusive period
boundary. `poll` is a deterministic model that accepts an observed period at
or before the next boundary; a late boundary, elapsed lease, clock reversal or
missing transition sink moves it to FAULT. Completion and cancellation request
output disable. The transition's post code is retained for logging and
restoration policy; it does not itself switch the output off.

`fi_hrtim_period_dma.[ch]` now expands a validated plan into a finite DMA
buffer. `fi_stm32_hrtim_period_dma.[ch]` stages that buffer into **DMA1
Channel 4**, with DMAMUX request **HRTIM1_A = 96** and Timer A CMP2 as an early
DMA trigger. These are source modules; the installed image and command path
must be checked separately. Foreground 1 ms polling does not service
carrier-period boundaries.

The Board A command path validates all **1–1,025** comparison words at
`COMMIT`, while normal interrupts remain enabled. `prepare` records the
compiled plan's nonzero generation and fixed metadata. A later `arm` rejects a
missing or stale preparation, checks the two tail words and live peripheral
ownership under PRIMASK, and consumes the preparation. Its interrupt-masked
work is therefore independent of the number of carrier periods. Recompiling
the plan changes its generation; the only Board A writer of the static DMA
buffer is the foreground command path, and no ISR mutates it between
preparation and arm. This removes the prior up-to-1,025-word scan from the
interrupt-masked interval. It does **not** make UART command dispatch or the
first LINE edge instantaneous, and there is no measured trigger-to-LINE cycle
count for this image.

At most **1,024 programmed carrier periods** are accepted, about **1.52 ms**
at `PER=8059` and the nominal 5.44 GHz internal count rate. The compiler
expands one 32-bit compare per period into ordinary SRAM. DMA cannot read
STM32G4 CCM, so the hardware adapter rejects buffers outside Board A's linked
`0x20000000..0x20017fff` SRAM. The effective DMA count is final programmed
period plus one, including two post-code writes. Long pulse trains need a
reviewed refill design or separate bounded bursts; the 30 s portable lease
does not imply a 30 s live DMA burst.

The adapter admits only Timer A continuous mode with preloading, reset update,
the normal PA8 PWM set/reset sources, PA9 active-low arm gate inactive/high,
PA8/PA9 AF13, and no existing Timer A DMA request or DMA1 Channel 4 owner.
It also requires the HRTIM delay-locked flag, no HRTIM fault flag, the gate
output enabled, PWM output disabled, and `PER >= 4096`. The application must
give the adapter exclusive ownership of Timer A CMP1, PA8, PA9 and DMA1
Channel 4 until completion. In particular, its 1 ms `hrpwm_tick`, TIM3 shot,
follower, and clone-sync writes must be excluded. A register check alone
cannot enforce that application invariant.

`arm` disables Timer A preload transfer while staging the first CMP1, CMP2
trigger, PA9 period-gate source and DMA. It then enables DMA, releases preload,
and enables PA8 while PA9 is still high. In the intended event order, period
zero begins when those preloads transfer and PA9 goes low. CMP2 occurs 256
HRTIM counts later, nominally **47 ns**, requesting the DMA write for the
*next* carrier. The final programmed carrier is period `end_period-1`.
Period `end_period` should contain the post code, and a second post write at
its CMP2 event completes DMA. The DMA IRQ then disables PA8 and PA9. The
extra write prevents a DMA TC before the final programmed carrier ends.
If the interrupt and SysTick cannot run after DMA stops, PA9 remains armed at
the post-code baseline until the MCU's independent reset path fires; the
10 ms watchdog is software-serviced, not a separate hardware cutoff. A
connected run must use an admitted, measured post-code baseline.

**This first/last period timing is a hardware hypothesis, not a measured
guarantee.** HRTIM preload and PA9 set-event ordering, DMA bus latency,
interrupt latency, and LINE switch propagation must be checked with a
full-resolution Board B/Pico capture over short transitions and boundary
cases. A one-carrier slip must fail qualification. Until then, reports should
identify this as a provisional live adapter, without claiming an exact pulse
count or trigger-to-LINE latency. DMA transfer error, cancellation, an HRTIM
fault, unexpected output loss or the 10 ms watchdog gates both outputs and
leaves the arm gate disabled. The application must explicitly restore PA9 to
its inactive/high state before another command.

Hardware mapping and preload behavior are from ST's
[RM0440 HRTIM section](https://www.st.com/resource/en/reference_manual/dm00355726.pdf)
and the [STM32G4 HAL DMAMUX request definitions](https://github.com/STMicroelectronics/stm32g4xx-hal-driver/blob/master/Inc/stm32g4xx_hal_dma.h).

The strict C89 tests compare every 12-bit code at three representative `PER`
values against `connected_duty_compare`, exercise exact transitions, missed
boundaries, cancellation and lease edges, verify bounded DMA expansion and
tail semantics, and use mocked STM32G474 registers to check owner refusal,
arming, DMA TC/error, cancellation and watchdog gating under ASan/UBSan. They
do not reproduce HRTIM event ordering or analog board behavior.
