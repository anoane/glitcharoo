# WeAct Studio STM32G474 Core Board (Long) · Test instrument firmware (Board B)

This firmware targets the **STM32G474CEU6** on
[breadboard 2](../README.md).

This document records the earlier fixture release. Its build references predate the [source reorganization](../../../REVIEW.md).

The current source adds a finite LINE-to-SENSE target-response emulator and
reports `ext=weact_stm32g474ceu6_target_sim_dev` in `ID?`. Its 78,680-byte
development image (SHA-256
`1ca0cbda4cfdc456d4830a7f0813a5f99a06449b050749ab9163f231437443ab`)
was installed on 12 December 2026 through Board B's resident loader. The
loader verified its full-image CRC and the running application returned the
exact new identity. The connected emulator and independent LINE capture have
physical bench records below; no actual target rail or MCU was connected.

This connected target is installed on the existing V4.3 Board A + second
WeAct + Pico 2 bench. It preserves the V3 `fw=tester ver=3` tester command
dispatcher and adds bounded V6.1 passive acquisition. The old
`fw-src/build/tester_app.bin` rollback image is untouched. The resident loader
write/readback, 37/37 standard V2 fixed-switch tests, native acquisition,
source window, DAC playlist and final off-state readbacks passed on 10 December
2026. Optional X19 passed; optional X46 retained a narrow 20.1 MHz slope
failure. See the
run report (historical sibling: `unattended-2026-12-10/RUN_REPORT.md`). The December
10 application SHA-256 was
`0e25b21104824cfc6f8fb2883426b15428518d146f4fbc55d629ae3abf3c400b`.

## Identity and UART

`ID?` retains the V3 tokens and appends
`ext=weact_stm32g474ceu6_target_sim_dev profile=dual_mode acq=1` in the
development source. USART3 remains on PC10/PC11
at 921600 baud. `CAPS?` advertises `channels=LINE,OUT,SENSE`,
`simultaneous=0`, current `drive=0|1`, and the V6.1 acquisition bounds.
`HEALTH?` reports current `passive`, `drive`, `adc_ok`, and
`watchdog_configured`. Legacy `ST?` retains the V3 output fields and adds
source lease and acquisition state fields (`acq_busy`, `acq_state`). `CAPS?`
also advertises `source_lease_supported=1`, `dac_s_program=1` and
`dac_s_output_unit=dac_code_12bit`. `ACQ STATUS?` is the canonical
capture status. The native Pico and host must require the exact extension
tokens before enabling this profile.
`BOOT` answers at the application baud of 921600, turns sources off, sets
the unchanged resident-loader handoff word, and resets. The loader then uses
115200 baud. The native Pico update route switches its Board B UART to this
baud after the exact loader identity is established.

## Source and passive modes

All V3 tester commands in the copied `main.c` remain available outside an
active or undrained acquisition, including GPU HRTIM, DAC S/G, edge capture,
ADC/SCOPE/LOG, diagnostics, boot and reset. `ACQ START` requires GPU OUT Z,
DAC S OFF, DAC G OFF, no DAC S modulation, no running edge capture or ADC
log, and PA8/PA4/PA5 in analog mode. PA4 DAC S and PA4 SENSE ADC are never
used together. `ACQ START` rejects an active source; it does not switch a
source off implicitly. From start through emission of the final `E` record,
only `ID?`, `ST?`, `CAPS?`, `HEALTH?`, and ACQ commands are accepted. Source
commands receive `ERR acq_busy` in that interval. A completed `LOG CMP` run
must be followed by `LOG STOP` before acquisition because the V3 logger does
not expose an unambiguous active flag for that mode.

Acquisition uses the V6.1 core and the same `ACQ CONFIG`, `ACQ CHANNEL`,
`ACQ CHANNEL?`, `ACQ START finite|stream`, `ACQ STOP`, and `ACQ STATUS?`
grammar as `monitor_v61`. It emits the same CRC32-protected `R` and terminal
`E` fields. The 64-record CPU-only ring is in CCM RAM. The target linker marks
CCM `NOLOAD`, and startup clears it before `main`; the flash image does not
carry a zero-filled copy. TIM2 runs at a nominal
1 MHz only during capture; V3 edge and meter operations that use TIM2 are
excluded while capture is active. The ADC samples LINE on PA7/ADC2_IN4, OUT
on PA1/ADC1_IN2, and SENSE on PA4/ADC2_IN17, sequentially. There is no
simultaneous sampling or hardware edge timestamp in this mode.

The V3 edge-capture hot loop is compiled at `-O2` and copied to CCM RAM at
startup; this restored X05 and X15 capture throughput. The IWDG update-flag
wait uses a 50 ms cycle-counted deadline so the LSI clock can complete
initialization before acquisition readiness is advertised.

## Optional generator lease

`SOURCE_LEASE ms` accepts 100–30000 ms and starts a finite, nonrenewing
deadline. `SOURCE_LEASE 0` turns GPU and both DAC outputs off immediately.
Once this command has been used, source-on commands require a fresh live
lease; the rule remains until reset. Expiry disables HRTIM TA1, changes PA8
to analog/Hi-Z, disables DAC S/G, changes PA4/PA5 to analog, and stops DAC
modulation and TIM3 latency output. `SWEEP` checks the lease on every step;
blocking source commands and direct DAC writes check again after a possible
expiry race. Raw `WR` is denied while the lease rule is enabled because it
could bypass the output gate. A typed Pico controller should always issue a
finite source lease before any source-on command and observe the expiry via
`ST?`.
`DAC_S_STOP` also configures a zero lease and enables this rule, including
when a host sends it during cleanup before a playlist starts. An unchanged
V2 source sequence should run before these commands or after a Board B reset.
Startup forces GPU, DAC S/G and PA8/PA4/PA5 off after peripheral setup.
The B fault hook gates the same pins before the fault handler resets; `BOOT`
and `RESET` also turn sources off before their replies.

Before a lease is first configured, V3 source command semantics remain the
same: an active GPU or DAC source has no UART-loss lease. The always-on IWDG
addresses firmware hangs; a healthy loop still feeds it after USB or Pico
power loss. Its nominal timeout is roughly 33 seconds from LSI assumptions,
not a measured bound. Source expiry, watchdog reset and mode exclusion are
firmware controls, not independent electrical isolation.

## DAC S playlist on the existing SENSE wire

The V6.1 portable playback core now drives the second WeAct's DAC1 channel 1
on PA4, which is already connected to Board A SENSE. This is a separate
analog source on SENSE. It is not Board A PA4 and does not change LINE's
binary amplitude. DAC S playback and B passive acquisition are mutually
exclusive because both use PA4. Configuration and start require B to be
passive, with GPU OUT Z and DAC S/G OFF.

| Command | Behavior |
|---|---|
| `DAC_S_WAVE_TABLE_BEGIN bank points` | Start bank 0–3, 2–64 points. |
| `DAC_S_WAVE_TABLE_SET bank index code` | Write normalized point 0–4095. |
| `DAC_S_WAVE_TABLE_COMMIT bank crc` | Verify full unsigned CRC32. |
| `DAC_S_PROGRAM_BEGIN count` | Start 1–8 segments. |
| `DAC_S_PROGRAM_SEG index bank period_ms low high phase interpolation repetitions duration_ms` | Segment endpoints 128–3967 DAC codes, total duration at most 30 s. |
| `DAC_S_PROGRAM_COMMIT`, `DAC_S_PROGRAM?` | Full CRC, readiness, segment count, duration and progress readback. |
| `DAC_S_RUN_PROGRAM lease_ms` | Atomically establishes a 100–30000 ms source lease and starts the committed program; duration must fit in the lease. |
| `DAC_S_STOP` | Cancels playback, disables DAC S and makes PA4 analog before replying. |

The CRC byte layout is the same as standalone V6.1: little-endian 32-bit
table length, then little-endian 16-bit points; program CRC covers count,
each segment's eight little-endian 32-bit values and its table CRC. Program
readback contains `profile=connected_b_dac_s output_unit=dac_code_12bit`,
`ready`, `crc`, `segments`, `duration_ms`, `running`, `complete`, `cancelled`,
`dac_code`, `dac_s_mv`, `out` and source-lease status. `dac_s_mv` is computed
from the latest MCU supply estimate, not measured output voltage. The SENSE
load and Board A comparator trip threshold constrain useful waveforms; this
code does not establish a calibrated voltage or safe target rail envelope.

## LINE-to-SENSE target-response emulator

The development source can make Board B act as a deterministic target for a
Board A search. Its existing PA7 LINE comparator feeds TIM2/DMA edge capture.
Board B checks each complete PWM period and high time against a configured
window. It counts one attempt after a required number of consecutive matching
periods, then waits for a required number of nonmatching periods before it can
count another. On a selected attempt it latches DAC S from a baseline SENSE
level to a response level. Board A can observe that level at its existing
SENSE input. This is a simulated target outcome, not a measured rail glitch.

| UART command | Effect |
| --- | --- |
| `TARGET_SIM_CONFIG period_min period_max high_min high_max match_periods release_periods success_attempt baseline_mv response_mv` | Set a finite detector and the simulated SENSE response. Period and high bounds are 170 MHz timer ticks. No output starts. |
| `TARGET_SIM_RUN lease_ms` | Start LINE capture and drive baseline DAC S for 100–30000 ms. The response latches only after the selected matched window. |
| `TARGET_SIM?` | Read matched-window count, processed periods, result, capture loss, DAC S request and lease time. |
| `TARGET_SIM_ATTEMPT? index` | Read the completed matched window's 170 MHz TIM2 period/high-time count, minimum, maximum and sum. Index is 0–63; nonexistent entries are rejected. |
| `TARGET_SIM_STOP` | Stop capture, clear the lease and disable DAC S. |

The admitted period range is 8–4095 ticks. High-time limits must be 1–2046
ticks, ordered, and below the smallest allowed period. `match_periods` and
`release_periods` are each 1–1024. `success_attempt` is 1–64. Both requested
DAC levels are 0–3300 mV and must be no greater than the measured VDDA at
start. The lease is never renewed automatically. `SOURCE_LEASE 0` also cuts
the output, and a lease expiry cuts DAC S in the 1 ms interrupt before the
main loop stops edge capture. Any missing, extra or overrun capture, or an
invalid period/high-time pair, terminates the emulator with DAC S off. Valid
periods outside the configured window count as nonmatches. While it runs, other
source commands are rejected.

A bounded two-candidate simulation fixture uses
`TARGET_SIM_CONFIG 248 256 150 162 16 8 2 1000 1300` and
`TARGET_SIM_RUN 5000`. With Board A HRTIM `PER 8059`, baseline duty code 2048
produces about 126 Board B TIM2 high ticks. Pulse codes 2528 and 2560 produce
about 155 and 157 ticks. Both pulses enter the configured window. The
baseline at the next candidate supplies the eight nonmatching release
periods; the second pulse raises simulated SENSE to 1300 mV. A Board A
predicate of 1200–1400 mV then selects the second candidate in the portable
integration test. These are expected digital timing values, not measured
analog levels or causal latency guarantees.

`TARGET_SIM?` result codes are 0 idle, 1 running, 2 response latched, 3 lease
expired, 4 capture loss and 5 cancelled. `dac_s_mv` is the commanded output
level. The actual PA4 voltage and response latency remain unmeasured. LINE
timing was independently captured in a separate finite campaign, but that
capture does not establish emulator response latency. The emulator counts
matched LINE windows. A Board A campaign using more than one matching window
per candidate may count windows differently from candidates.

TIM2 records edge positions at 170 MHz, or about 5.88 ns per tick. The
firmware processes an edge only after a 1024-tick margin, about 6.0 µs, and
then writes the DAC register in the control loop. There is no measured or
guaranteed maximum response latency. The DAC request cannot change LINE's
binary amplitude or a target supply rail.

Each completed matching window is also retained as an independent TIM2
measurement until the next emulator configuration or run. Its min/max/sum
fields cover exactly `match_periods` input periods. The four-candidate
physical search recorded 16 periods per candidate; measured mean high times
were 155.81, 158.88,
157.88 and 160.75 ticks for the four requested PWM codes 2528, 2576, 2560
and 2608. Both sweep axes changed the captured LINE duty in the expected
direction. See the [physical evidence](../../../qualification/development-20261212/physical-two-axis-full-grid-attempt-capture.json)
and [regression report](../../../qualification/development-20261212/regression-attempt-capture.json).

## Native Pico update route

Build with `make all check`, then run
`../../../../unattended-2026-12-10/venv/bin/python ../tools/tester_update.py --port /dev/cu.usbmodem12401`
from this directory after the Pico development profile is installed. This
bench's Pico 2 has USB serial `B182FB16D12053F4`; the separate
`/dev/cu.usbmodem12301` is an unrelated ESP32-S3. The updater
requires the Pico's exact USB VID/PID and serial before opening any port,
and checks the wrapped image and reviewed SHA-256
`1ca0cbda4cfdc456d4830a7f0813a5f99a06449b050749ab9163f231437443ab`
before updating. It opens Board A and verifies
its safe `ST?`, opens Board B under a loader-restricted session, verifies
Board B passive `ST?`, enters the resident loader, switches the Pico Board B
UART to 115200 baud, erases, writes aligned 48-byte chunks, checks the full
readback CRC, starts the app, switches back to 921600 baud and requires the
exact new `ID?` identity twice. The native Pico accepts the old
`connected_b_v61` identity for this update path only. `--info` reads the
current Board B identity without updating. On an update error, the script
stops and leaves the loader or current application state for diagnosis.

On 12 December 2026 the earlier 77,512-byte image was installed through the
identified Pico 2. The
[update log](../../../qualification/development-20261212/board-b-target-sim-update.log)
records full-image CRC verification and two exact new-identity checks. The
[post-update A/B status](../../../qualification/development-20261212/board-b-after-update-status.json)
shows both boards off/passive. There is no independent Board B full-flash
readback, and interrupted-update recovery has not been physically forced.
The 78,664-byte attempt-capture image was subsequently installed by the same
loader path; its [update log](../../../qualification/development-20261212/board-b-attempt-capture-update.log)
records full-image CRC verification and the running identity. The current
78,680-byte image also clears old attempt measurements when a new simulator
configuration is accepted. Its [update log](../../../qualification/development-20261212/board-b-attempt-capture-final-update.log)
records full-image CRC verification and the running identity; the
[final A/B readback](../../../qualification/development-20261212/board-b-attempt-capture-final-safe-readback.json)
shows both boards off/passive and Board A's journal unchanged by the update.

After Board B reports the development identity, the bounded physical
regression is
`../../../../unattended-2026-12-10/venv/bin/python ../tools/run_target_sim_campaign.py --port /dev/cu.usbmodem12401 --out ../../../qualification/target-sim-campaign.json`.
It requires the exact Pico, Board A and Board B development identities;
programs two LINE duty candidates; starts a 5000 ms Board B SENSE emulator
lease; and checks the second candidate, RAM campaign log and 26 new flash
journal records. It records any previous RAM campaign log before clearing it.
It sends explicit stop commands and records final safe
readbacks in an evidence JSON file even when the run fails. The
[connected run](../../../qualification/development-20261212/physical-target-sim-campaign.json)
passed: Board B counted two matching LINE windows with zero capture loss,
requested SENSE 1000 then 1300 mV, and Board A's internal SENSE result
records read 1001 then 1305 mV. Board A stopped after candidate two; its six
RAM run records matched flash records following 20 configuration records.
[Five repeat cycles](../../../qualification/development-20261212/physical-target-sim-repeat-summary.json)
also passed with final A/B outputs off each time. This is a targetless
response simulation, not an actual MCU or supply-rail outcome. A separate
[LINE waveform capture](../../../qualification/development-20261212/physical-line-waveform-capture.json)
recorded 202,505 periods over 300 ms with zero capture loss; its ADC codes do
not calibrate voltage amplitude or response latency.
The [combined PWM-IN trigger to LINE action run](../../../qualification/development-20261212/physical-pattern-action-capture.json)
also passed: Board A recognized three 70–95 high/240–260 period TIM2-tick
steps at 83/252 ticks, then completed one finite LINE duty attempt. Board B
independently captured 202,505 LINE periods over 300 ms with zero missing,
extra, overflow or gap counts; the last 16 raw periods were 251–252 ticks
with high times 155–156 ticks. Both boards returned off/passive. The capture
does not establish electrical trigger-to-output latency or calibrated LINE
amplitude.

## Build and verification

From this directory, `make all check` builds the raw ARM application at
`0x08002000`, wraps
`build/weact_stm32g474ceu6_target_sim_dev-app.bin` with the original
`mkimage.app_image`, validates it with `tester_update.validate_image`, and
runs the native ASan/UBSan policy, acquisition, DAC playlist and target emulator
tests, including a two-candidate integration fixture linked to Board A's
portable campaign, sweep, plan and PWM pulse cores. The new emulator core
also passes Clang Format, Clang Tidy, and Cppcheck with its MISRA addon under
strict C89. The addon suppresses rule 8.7 because the single-file scan does
not include the module's actual use in `main.c`. This is a focused source
gate, not a MISRA compliance claim. The build reuses
the V3 common device code and the V6.1 acquisition core. The new target
emulator core compiles as strict C89; the surrounding firmware is C11;
the copied V3 code and CMSIS definitions are not C89 or MISRA C compliant.
The current offline ELF places `_enoinit=0x20014bf8` and
`_estack=0x20018000`, leaving 13,320 bytes in ordinary SRAM for stack.
Call-depth and interrupt stack high-water are not physically measured.
The connected update and targetless bench runs exercise part of the GPIO,
UART, capture and DAC request path. They do not measure analog output
accuracy, ADC aperture, guaranteed response latency, watchdog expiry,
interrupted-loader recovery, stack high-water or target-level behavior.
