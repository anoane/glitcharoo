# Upstream fault-injection method port for Board A

Status: 12 December 2026. This is the implementation and integration map for the WeAct Studio
STM32G474 Core Board (Long), STM32G474CEU6 on the HRTIM PWM-VID V4.3 carrier.
It distinguishes two different regulator control methods and names the source
and physical evidence required to implement each one. Board A now has linked,
no-output previews of both methods; Pico 2 W and Board B remain development
instruments.

## Pinned sources and their methods

| Source | Pinned revision and license | Actuator used there | Portable material |
| --- | --- | --- | --- |
| [kate-land/ga100vfi](https://github.com/kate-land/ga100vfi/tree/b71e3990cc652a07cdbb5c6d1192e3e8116692d2) | b71e3990cc652a07cdbb5c6d1192e3e8116692d2; [MIT](https://github.com/kate-land/ga100vfi/blob/b71e3990cc652a07cdbb5c6d1192e3e8116692d2/LICENSE); a local checkout exists in the sibling ga100vfi folder | STM32G431CB on its own P8/P9 board intercepts PWM-VID and renders a TIM1 compare sequence by DMA | Absolute-period sequence planning, measured voltage-to-duty interpolation, complete upload/digest admission, one-use attempt and read-only reconciliation rules |
| [darkmaniac7/cmp170hx-8gb-vfi-tools](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools/tree/b0af266c849d65e129e933f3aedfa16c54a12316) | b0af266c849d65e129e933f3aedfa16c54a12316; [MIT](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools/blob/b0af266c849d65e129e933f3aedfa16c54a12316/LICENSE); its firmware/series has patches atop dalzyu/pico-ga100vfi base e1ebd97 | Pico 2 controls MP2888B over PMBus/I²C and relates writes to PEX_RST; its host tools search and classify attempts | Target profile capture/restore concepts, complete transaction/readback telemetry, reset-edge alarm design, bounded planner and attempt ledger |
| [dalzyu/pico-ga100vfi](https://github.com/dalzyu/pico-ga100vfi/tree/e1ebd972f28ebd621c483a6c8d9f0ab69b3ba73c) | The darkmaniac7 patch series names base e1ebd972f28ebd621c483a6c8d9f0ab69b3ba73c; [MIT license](../third_party/attribution/dalzyu-pico-ga100vfi.LICENSE). | Pico 2 PMBus commands to MP2888B, not PWM-VID LINE shaping | Reference behavior and protocol for the patched PMBus branch |

These are **two actuator families**, not interchangeable firmware images. Kate's
local ga100vfi folder is a PWM-VID sequencer for a different STM32 and carrier.
The darkmaniac7 project is a patch set and host toolkit around a Pico PMBus
method; it is not a standalone Board A image. Their GPU identities, fuse
operations, VBIOS conversion, and card-specific success conditions are outside
Glitcharoo's new-MCU regulator control path.

## Board A binding map

| Concern | Kate PWM-VID path | Darkmaniac7/dalzyu PMBus path | Board A state |
| --- | --- | --- | --- |
| Physical output | Replace/replay regulator PWM-VID input | Send regulator commands over PMBus | [LINE](../board-a/firmware/README.md#v43-wiring-switches-and-probes) uses HRTIM PA8 through U1 and can return to PWM-IN through U3. No target regulator is connected. |
| Native controller | STM32G431 TIM1 plus DMA, 240 compare counts at the example 675 kHz carrier | RP2350 I²C/PIO timing around target reset | Board A is STM32G474 HRTIM. Its nominal period is 8,059 high-resolution counts; the two count domains cannot be copied numerically. |
| Voltage command | Convert requested millivolts through a **measured** target-specific duty/rail profile | Convert requested millivolts through an MP2888B-specific mode, codec and register sequence | Offline PWM-VID interpolation requires supplied measured endpoints. An offline GA100-reference PMBus codec models 6.25 mV per VOUT_COMMAND code. No target profile or loaded rail measurement exists. A firmware duty code is not rail millivolts. |
| Timed waveform | Cumulative absolute PWM-period boundaries, TIM1 CCR DMA double buffer | PMBus transaction timing and reset-edge trigger | Board A now links a finite HRTIM Timer A/DMA1 Channel 4 sequence adapter and a separate 170 MHz PMBus clock/port. Both current paths are restricted to no-output staging or synthetic preview; installed playlist and TIM3 modes retain their separate timing models. |
| Input trigger | Incoming PWM-VID, target event and acquisition state | PEX_RST release/target event and bus state | PWM-IN PA7 is wired. The target reset/event lead is not soldered on the current V4.3 bench. Mixed RULE evaluation is sampled at about 1 ms. |
| Feedback | Separate rail telemetry and output capture on Kate's board | Regulator readback plus target outcome | Board A SENSE is an analog input with a nominal 2:1 divider. No target rail is connected. Regulator READ_VOUT is not independent rail evidence. |
| Stop and restore | Disable takeover and return LINE to pass-through | Restore nominal setpoint and regulator mode, then verify | Board A STOP disables its own output but LINE may still follow PWM-IN. The generic PMBus core verifies nominal READ_VOUT, but cannot restore if its CPU or bus fails. |
| Host link | Upstream native USB CDC | Pico USB CDC | Board A's installed runtime uses USART3 at 921600 baud through Pico. Its USB socket supplies power and ROM boot, not application USB CDC. |

The original V4.3 design pages, full wiring and parts list are in the
[hardware archive](../hardware/v4.3/README.md). The [physically used V2 cable
record](../hardware/bench-history/wiring_v2.csv) shows only the step-9 Board A
leads. PA15/PB7, target reset/event and a target rail probe are absent from
that harness. Existing SCL I6 and SDA I9 leads are Board A USART3 PB10/PB11,
not the proposed target I²C1 bus. Cable routing must preserve the UART link
or provide a replacement before PMBus testing.

## Ported source and execution status

| Piece | Current implementation | Execution boundary |
| --- | --- | --- |
| Kate-style PWM-VID sequence | [Python 3.9/3.15 offline compiler](../board_a_host/pwmvid_sequence.py) with cumulative absolute-period rounding; [C89 HRTIM core and DMA adapter](../board-a/firmware/fault/HRTIM_PERIOD_SEQUENCE.md) linked to installed Board A with indexed BEGIN/STEP/COMMIT and status; installed Pico exposes typed staging | `run_available=0` and `FI_PERIOD_NOT_QUALIFIED` on RUN. Two-step and 32-step plans passed no-output COMMIT, but there is no first/last-period waveform capture or measured duty-to-rail profile |
| CMP/dalzyu PMBus pulse train | [Offline microsecond timeline](../board_a_host/pmbus_timeline.py), [C89 GA100-reference codec](../board-a/firmware/fault/fi_mp2888b_vid.c), [microsecond executor](../board-a/firmware/fault/PMBUS_US_PORT.md), [170 MHz clock and guarded port](../board-a/firmware/fault/PMBUS_BOARD_A_PORT.md), and I²C1 source linked to installed Board A | `FI_PMBUS_DRYRUN` compiled three synthetic events on installed hardware with bus closed. `FI_PMBUS_RUN` refuses without a target profile; no target wiring, verified mode/unlock table, reset-edge input or measured wire/rail timing |
| Target register recovery | [C89 allowlist profile guard](../board-a/firmware/fault/PMBUS_PROFILE_GUARD.md) with snapshot, touched-only restore and readback | Source-tested fake bus only; software cannot restore if Board A or the bus stops |
| Attempt integrity | [Offline durable receipt ledger](../board_a_host/docs/ATTEMPT_RECEIPTS.md) with source-bound one-use issue and read-only reconciliation | No device issuer or authenticated physical receipt acquisition |

The [strict two-method preview](../board_a_host/docs/DUAL_METHOD_PREVIEW.md)
demonstrates the distinct units with synthetic JSON examples. Its long host
plans are distinct from the installed short period-DMA staging contract.
The [installed preview evidence](../qualification/development-20261212/physical-live-port-preview-only.json)
and [four-candidate shape-grid regression](../qualification/development-20261212/physical-shape-grid-after-live-port.json)
contain zero output-start requests. They do not qualify a target rail or a
switch route. The final [full ST-LINK readback](../qualification/development-20261212/board-a-live-port-final-validation.json)
matched the immediate postflash image and preserved all 2,028 journal records.

## Remaining bindings and evidence

### PWM-VID sequence family

- Kate's [offline sequence planner](https://github.com/kate-land/ga100vfi/blob/b71e3990cc652a07cdbb5c6d1192e3e8116692d2/firmware/host/sequence_plan.py) rounds each cumulative duration from one common start to an absolute carrier-period boundary. The [ported Python compiler](../board_a_host/pwmvid_sequence.py) implements this arithmetic and validates bounded Board A duty-code plans of at most 29.999 seconds. The installed [C89 Board A core](../board-a/firmware/fault/HRTIM_PERIOD_SEQUENCE.md) instead admits at most 1,024 carrier periods and 8 ms; its HRTIM/DMA adapter and no-output upload/COMMIT commands are linked. The first/last comparison preload phase remains unmeasured, so RUN is gated off. Do not copy the 240-count TIM1 CCR, fixed 675 kHz, experimental minimum duty or voltage endpoints.
- Kate's [sequence engine](https://github.com/kate-land/ga100vfi/tree/b71e3990cc652a07cdbb5c6d1192e3e8116692d2/firmware/lib/sequence) stages a finite plan, checks a digest, and starts no earlier than the first DMA period still writable. Glitcharoo's installed period adapter has an independent Board A BEGIN/STEP/COMMIT contract. Two-step and 32-step plans committed with `active=0 run_available=0`; no carrier-by-carrier equivalence is claimed. [Program playback](../board-a/firmware/waveform/playback.c), [TIM3 schedule](../board-a/firmware/fault/fi_us_schedule.c) and [clone follower](../board-a/firmware/fault/fi_follow.c) remain separate timing models.
- Kate's [measured-profile logic](https://github.com/kate-land/ga100vfi/blob/b71e3990cc652a07cdbb5c6d1192e3e8116692d2/firmware/host/pwmvid.py) informs the compiler's target-specific two-point interpolation. No profile has been independently measured on the intended target; report compare counts and duty, never a measured rail voltage.
- Kate's [source-bound loop](https://github.com/kate-land/ga100vfi/blob/b71e3990cc652a07cdbb5c6d1192e3e8116692d2/glitch-loop/ALGORITHM.md) informs the [durable one-use host ledger](../board_a_host/docs/ATTEMPT_RECEIPTS.md). It binds attempts to firmware, target, calibration and exact plan identities and holds uncertain issues for read-only receipt reconciliation. It has no Board A issuer yet. Board A's [flash journal](../board-a/firmware/README.md#logging-diagnostics-and-control) had only 20 free records at the last readback; RAM logs vanish on reset. A durable campaign cannot assume either has unlimited capacity.

### PMBus family

- Glitcharoo has a [portable generic PMBus actuator](../board-a/firmware/fault/PMBUS_ACTUATOR.md) and [foreground runtime](../board-a/firmware/fault/PMBUS_RUNTIME.md) that remain unlinked legacy source. Their LINEAR16 profile does not enter or leave an MP2888B-specific control mode. The STM32 I²C1 source is now linked with the separate GA100-reference preview, but the current commands do not open it.
- The older source-only PMBus runtime uses **millisecond** point holds and 1–50 ms foreground poll gaps. This does not limit the linked [C89 microsecond core](../board-a/firmware/fault/PMBUS_US_PORT.md), which plans bounded VOUT_COMMAND transitions and checked restoration through callbacks. The current Board A [clock/port](../board-a/firmware/fault/PMBUS_BOARD_A_PORT.md) refuses a missing target qualification; its synthetic dry run reported three events and `bus_open=0`. The [PMBus timing note](PMBUS_TIMING.md) separates clock tick, I²C wire transfer and target rail delay. PMBus transfer, trigger callback duration, regulator update and rail response delays remain unmeasured.
- The [tick-phase wrapper](../board-a/firmware/fault/PMBUS_TICK_PORT.md) rounds one requested phase later onto the 170 MHz grid. Width and gap fields remain in whole microseconds; the host timeline schema does not expose this phase. It is linked, but current preview never issues a wire START or exercises an actual microsecond rail transition. Its restoration deadline stays at microsecond granularity and needs an independent watchdog for a stalled fine clock.
- The [GA100-reference codec](../board-a/firmware/fault/fi_mp2888b_vid.c) models VOUT_COMMAND 0x21 at 6.25 mV/code with a configurable address, limits and optional PEC. Host and C89 microsecond plans use both the measured worst trigger callback duration and a separate guard to reject a write that can overlap controlled trigger release. A pending pre-trigger write must abort before trigger release if its deadline was missed. The [profile guard](../board-a/firmware/fault/PMBUS_PROFILE_GUARD.md) can capture a target-reviewed register allowlist, apply selected overrides and verify touched-register restoration. A target-specific MP2888B driver still needs a verified address, command allowlist, unlock, mode entry/exit, nominal restore semantics and bus timing. The related MP2888A datasheet is not proof of MP2888B register compatibility. Darkmaniac7's [firmware patch series](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools/tree/b0af266c849d65e129e933f3aedfa16c54a12316/firmware/series) supplies reference sequences, but those commands must be checked against the actual target before being enabled.
- The [I²C1 adapter](../board-a/firmware/fault/fi_stm32_i2c1.c) uses PA15 SCL and PB7 SDA, open drain, target-voltage pull-ups and common ground. The V4.3 external SCL/SDA leads currently reach the Pico UART, so target wiring is a separate cable route. A new edge input for PEX_RST or the new MCU's equivalent event needs an electrical level and timer/EXTI binding; the present 1 ms RULE path is not a microsecond release-edge timestamp.
- The MP2888B method needs a regulator-side fallback if Board A or the bus stops during an altered setpoint. Readback from the same regulator is useful telemetry, but it does not certify target-rail voltage. At least one independent rail measurement and a safe recovery path are required before physical target RUN.

### Shared campaign and evidence

Glitcharoo's [host campaign contract](../board_a_host/fault_campaign.py) already
defines finite axes, time/attempt budgets, external result predicates and
per-attempt restore. It currently has only a simulated backend; its physical
contract requires complete Pico and Board B raw traces and a separately
verified rail. The [connected microsecond CLI](../board_a_host/us_campaign.py)
targets duty-code TIM3 RAM attempts, not PMBus millivolts. The
[C89 adaptive coordinator](../board-a/firmware/fault/FI_ADAPTIVE.md) is
source-only. The new offline plans use distinct typed actuator profiles.
Live integration must retain the following distinctions:

1. PWM-VID parameters are carrier period, compare/duty, signed high-time or
   duty change, period-quantized shape, delay, count, gap, interval and lease.
   Voltage units require a measured transfer profile.
2. PMBus parameters are regulator code or calibrated millivolts, bus/mode
   transaction sequence, trigger-to-first-write timing, holds, count, gaps,
   interval, readback and restore deadline. No HRTIM compare unit appears in
   this plan.
3. Each candidate reserves an attempt ID, verifies the source/profile and
   output-off state, records the exact accepted bytes, runs at most once,
   captures independently observed signal/rail/outcome evidence, and records
   whether nominal restore was verified. An uncertain issue is held for
   read-only reconciliation, not silently replayed.
4. A target-success condition is an independently acquired external
   observation. A missing observer, bus NACK, incomplete log, stale sample,
   timing overrun or unverified restore ends the attempt without a success
   classification.

## Qualification sequence for either backend

| Gate | PWM-VID | PMBus |
| --- | --- | --- |
| Offline | Compare the absolute-period compiler with Kate golden vectors, validate all boundaries and rejected plans under Python 3.9/3.15 and C89/C11 | Compare legal transaction/PEC vectors and patch-series traces, fault-inject NACK, timeout, reset and failed restore in a fake regulator |
| Build | Done for the gated C89 STM32G474 HRTIM backend; DMA source stays in ordinary SRAM, and 17,608 bytes remain below the stack top. Output phase and active stack are unqualified. | Done for the linked clock, port, executor and I²C1 source; no physical bus deadline or recovery has been measured. |
| Targetless bench | Board B sources PWM-IN; Pico/Board B capture LINE and SENSE; compare complete edges and safe handback | Board B or another emulator answers PMBus on rerouted PA15/PB7; verify command, mode, readback, fault and restore traces without a live rail |
| Characterized target | Measure control-input and rail envelope, duty-to-rail transfer, latency, jitter, response and recovery | Identify actual regulator mode/registers, bus voltage, pull-ups, target reset/event, setpoint-to-rail behavior and regulator-side fallback |
| Physical RUN | Admit only a profile whose measured bounds and independent rail/outcome probes are wired and checked | Same, with measured microsecond edge-to-transaction and verified mode/nominal restore |

Neither upstream's GPIO values, regulator millivolt floor, 6.25 mV code step,
47 µs transaction estimate, 0–4 µs release offset nor Pico DEBUG voltage
setting is a Board A limit. A Pico RP2350 DVDD overvoltage option reported in
the CMP patch material is outside the Pico's specified operating range and is
excluded from this port. For current numeric Board A limits and evidence, see
the [capability reference](../board-a/firmware/README.md).

## Source verification at this checkpoint

`make check` with `PYTHON` set to a Python 3.9 test environment passed the Board A
C89 fault-core gate with ASan/UBSan, ARM Clang compilation, Clang Format, Clang
Tidy and Cppcheck; the Pico native bridge scenarios; 314 Python 3.9 host tests;
and the archived release verifier. The same 314 host tests and 100 subtests
passed on Python 3.15. Ruff lint/format, Pylint E/F, Bandit and Python 3.9 mypy
passed for the host package. The two preview examples produced byte-identical
outputs on Python 3.9 and 3.15. These are source and simulator results; no
new Board A output, PMBus transaction or target rail was measured. The later
[combined image](../qualification/development-20261212/board-a-live-port-gated.bin)
and [shape-preserving Pico bridge](../qualification/development-20261212/pico2-period-pmbus-preview-candidate.uf2)
were installed and verified on their exact devices. Python 3.9/3.15 physical
no-output previews committed two period plans, compiled three synthetic PMBus
events and left the 2,028-record journal unchanged. A four-candidate RAM
shape-grid COMMIT also passed on the combined image. The final full-flash
readback matched the postflash image byte for byte. The Board A map places
28,616 bytes in CCM and leaves 17,608 bytes of ordinary SRAM below the stack
top, 11,464 bytes beyond the 6,144-byte linker reserve. These results still
do not measure per-carrier DMA phase, PMBus wire timing or a target rail.

## Attribution and publication

Only the components identified in [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md)
carry method credits and retained byte-exact upstream MIT notices. This
document paraphrases implementation contracts and contains no copied upstream
source. The PWM-VID planner identifies its adapted method and pinned source;
the Board A C89 cores and PMBus/receipt modules are rewritten for this project.
Glitcharoo's own code is under the [MIT License](../LICENSE).
