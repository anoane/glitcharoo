# Glitcharoo

Glitcharoo is a Board A fault-injection and signal-analysis project built around the **WeAct Studio STM32G474 Core Board (Long), STM32G474CEU6**, on the **HRTIM PWM-VID V4.3** full-size Adafruit Perma-Proto carrier. A Raspberry Pi Pico 2 W and a second identical WeAct board are development instruments; Board A is the intended standalone controller.

The [Board A firmware capability reference](board-a/firmware/README.md) lists every current mode, control range, probe, timing bound, simulation and physical qualification. [Feature status](FEATURE_STATUS.md) and [review](REVIEW.md) distinguish installed behavior from source-only code.

**Checkpoint, 12 December 2026:** the connected development image passed no-output configuration, maximum HRTIM period-plan COMMIT, synthetic PMBus dry run, four-candidate shape-grid COMMIT and full-buffer input-only Pico captures. Earlier images passed targetless output tests with Board B captures. There is no target regulator or MCU connected, no loaded rail measurement for the current image and no MP2888B qualification. The original V4.3 pages below were written before assembly; their proposed full-rig wiring and original test results are historical design content.

## Hardware and instruments

| Bench name | Model | Role |
| --- | --- | --- |
| [Board A](board-a/) | WeAct Studio STM32G474 Core Board (Long), STM32G474CEU6 | HRTIM PWM-VID V4.3 carrier and main controller |
| [Pico 2 W](other-dev-boards/pico2/) | Raspberry Pi Pico 2 W, RP2350 | PC USB bridge and development capture |
| [Board B](other-dev-boards/board-b/) | WeAct Studio STM32G474 Core Board (Long), STM32G474CEU6 | Separate signal source and measurement instrument |
| ST-LINK V2 | SWD programmer/debugger | Programs and reads Board A |

The module is the [manufacturer's Long QFN48 variant](https://github.com/WeActStudio/WeActStudio.STM32G474CoreBoard/tree/master/Hardware/QFN48/WeAct-STM32G474CoreBoard_Long). Board A uses its own USB charger for power in the current setup. Its installed command interface is **USART3 via the Pico**, not runtime USB CDC.

## Complete V4.3 hardware pages and figures

The **entire original hardware website** is copied into this repository: [build, circuit and 50-test page](hardware/v4.3/index.html) and [full development-rig wiring page](hardware/v4.3/wiring.html). Download the repository and open those HTML files in a browser for the original pages. The [hardware archive README](hardware/v4.3/README.md) reproduces the full component inventory, every design test lead and every Pico/Board B breadboard connection in Markdown. The exact [parts list](hardware/v4.3/parts.csv), [wire list](hardware/v4.3/wires.csv) and [netlist](hardware/v4.3/netlist.txt) retain package, function and board-hole data.

All **13 original or extracted V4.3 diagrams** are embedded here. The nine original [PNG renderings](hardware/v4.3/figures/png/) are archived too. The design diagrams show more test leads than the later physically used harness.

### Carrier and circuit

![Whole V4.3 carrier](hardware/v4.3/figures/01_whole_board.svg)

![V4.3 circuit](hardware/v4.3/figures/05_circuit.svg)

![Carrier rows 1 to 30](hardware/v4.3/figures/04_rows_1_30.svg)

![Carrier rows 21 to 41](hardware/v4.3/figures/02_rows_21_41.svg)

![Carrier rows 38 to 60](hardware/v4.3/figures/03_rows_38_60.svg)

### Four SOT-23 adapter layouts

![U1 adapter layout](hardware/v4.3/figures/06_adapter_U1.svg)

![U2 adapter layout](hardware/v4.3/figures/06_adapter_U2.svg)

![U3 adapter layout](hardware/v4.3/figures/06_adapter_U3.svg)

![U4 adapter layout](hardware/v4.3/figures/06_adapter_U4.svg)

### Development rig and breadboards

![Original V4.3 development rig](hardware/v4.3/figures/10_rig.svg)

![Board A wiring](hardware/v4.3/figures/11_board_a_wiring.svg)

![Pico 2 W breadboard wiring](hardware/v4.3/figures/12_pico2_wiring.svg)

![Board B breadboard wiring](hardware/v4.3/figures/13_board_b_wiring.svg)

## Components and switch functions

This table covers every populated component reference in the V4.3 design. [The full 65-row inventory](hardware/v4.3/README.md#components-and-on-board-connections) includes all terminals, adapter pin positions and exact hole placements.

| References | Count | Parts and role |
| --- | ---: | --- |
| R1; R2, R8 | 3 | 220 Ω and 270 Ω bench divider/dummy resistors |
| R3, R5; R4, R6 | 4 | 10 kΩ control pulls and 33 Ω output series resistors |
| RT1, RI1, RI2, RS3, RS6, RS5, RS2, RD1, RS7, RBP, R5B | 11 | 2.2 kΩ monitor, divider, bypass and bleed resistors; R5B is solder-side |
| RS4, RB1; RS1A; RS1B | 4 | 1 kΩ pulls/bleed, 22 Ω and 47 Ω pass-through series resistors |
| C1, C2, C5, C6; C3, C4, C7 | 7 | Four 1 µF and three 100 nF capacitors |
| SW1–SW4 | 4 | EG1218 SPDT slide switches |
| U1, U3, U4 | 3 | SN74AUC1G125DBVR buffers on SOT-23 adapters |
| U2 | 1 | MCP1700T-1802E/TT 1.8 V regulator on a SOT-23 adapter |
| HDR1, HDR2 | 2 | 24-pin female WeAct module headers |

| Switch | Original V4.3 layout label |
| --- | --- |
| SW1, SW2 | Left PASSIVE, right ACTIVE: bench OUT selection |
| SW3 | Left SAFE, right ARM: intended PA9 arm selector |
| SW4 | Left DUMMY, right GPU/LINE: intended U1 destination selector |

The bench was last reported with all four switches right. Earlier in-circuit continuity readings conflict with some original SW3/SW4 contact expectations, so the switch labels alone do not certify the physical route. See [hardware acceptance](board_a_host/docs/HARDWARE_ACCEPTANCE.md).

## Connections to Board A, Pico 2 W, Board B and ST-LINK

The original V4.3 design has five external cable groups. The [full wiring archive](hardware/v4.3/README.md#external-cables-in-the-original-step-9-plan) records the optional 26 Board A test leads plus the Pico and Board B breadboard maps. The later **physically used V2 harness** had only the step-9 Board A leads soldered, as recorded in the [historical bench wiring CSV](hardware/bench-history/wiring_v2.csv), with the following cable routing:

| Board A terminal | Hole and return | Physically used bench connection |
| --- | --- | --- |
| PWM-IN | A56, bottom negative rail row 56 | Board B A8 and ground; Board B A5→A8 local jumper supplies PWM |
| LINE | G47, top negative rail row 47 | Board B A7 and ground observe the regulator-side PWM |
| SENSE | A36, bottom negative rail row 36 | Board B A4 DAC and ground supply analog stimulus |
| SCL / SDA | I6 / I9, top negative rail row 7 | Pico GP1 RX / GP0 TX and common ground; repurposed for Board A USART3 PB10 TX / PB11 RX via RI2 |
| OUT | G32, G35 ground | Board B A1 observes pre-SW4 bench output |

| Development connection | Exact mapping |
| --- | --- |
| Board A ↔ Pico | I9 SDA → Pico GP0/J1; I6 SCL → Pico GP1/J2; top negative rail row 7 → Pico GND/J3 |
| Pico ↔ Board B serial | GP4/J6 → Board B C11/J17; GP5/J7 → Board B C10/J16; Pico GND/J8 → Board B G/J24 |
| Board A ↔ Board B signal | A56 → A8/J10; A36 → A4/A15; G47 → A7/A12; G32 → A1/A18, with the ground returns above |
| ST-LINK V2 ↔ Board A debug | GND → GND, SWDIO → DIO, SWCLK → CLK; ST-LINK 3V3 left open |
| Power | Board A separate USB charger; Pico USB to PC; historical Board B separate USB charger; ST-LINK USB to PC |

The original [wiring page](hardware/v4.3/wiring.html) draws optional NRST, heartbeat, state, PA9, dummy, 1.8 V and control probes. They were **not soldered** on the later step-9 Board A harness. The actual current Board B power source has not been reverified. Board A's existing SCL/SDA leads currently carry UART and are **not a ready PMBus pair**.

## Software paths and qualification

| Path | Current state |
| --- | --- |
| PWM-IN → LINE pass-through | Hardware U3 pass-through with a separate resistive bypass |
| HRTIM LINE PWM, follower, shots, finite sweeps | Installed; current image has no positive LINE-driving capture |
| SENSE monitoring, trigger rules, fault logging and diagnostics | Installed, with finite buffers and command ranges |
| PA4 DAC, SENSE → DAC | Direct DAC commands exist; PA4 has no target wire, and a separate sampled replay core remains source-only |
| PMBus/I²C regulator control | GA100-reference microsecond planner, 170 MHz tick clock, guarded I²C1 port and synthetic dry run are linked into Board A; physical RUN refuses without a qualified target profile or cable |
| Kate GA100VFI-style PWM-VID sequence | Offline compiler and C89 Board A HRTIM/DMA binding stage up to 1,024 carrier periods; full plan scan occurs before arming, and physical RUN remains gated pending first/last-period capture |
| CMP/dalzyu-style MP2888B PMBus sequence | Offline timeline, C89 VOUT_COMMAND codec, finite executor and Board A fine-phase clock/I²C1 port are linked for an unwired dry run; no target wiring or regulator qualification |
| Pico development observer | Input-only PIO/DMA captures GP10 and GP11 at configured 150 or 75 MHz; maximum buffers completed physically, but a GP10/PA9 level mismatch blocks gate-to-LINE latency measurement |
| One-use attempt receipts | Source-tested offline SQLite ledger binds plan and source identities, records issue before release and holds ambiguous attempts for receipt reconciliation; no device issuer is connected |

The [capability reference](board-a/firmware/README.md) gives electrical and timing limits, probe-by-probe uses, the 35 synthetic rig scenarios and measured older targetless captures. Its command limits are **not calibrated target-rail voltage limits**. The [current quality record](qualification/timing-20261212/QUALITY.md) states the specific Python, C89/C11, sanitizer and static checks performed; it is not a guideline-by-guideline MISRA C certification.

### MP2888B

**MP2888B has a linked GA100-reference Board A dry-run path, without physical regulator qualification.** The [offline timeline](board_a_host/docs/DUAL_METHOD_PREVIEW.md), [C89 codec](board-a/firmware/fault/fi_mp2888b_vid.c) and [microsecond executor core](board-a/firmware/fault/PMBUS_US_PORT.md) model finite VOUT_COMMAND register 0x21 writes at 6.25 mV per code for the cited GA100 setup, with a configurable seven-bit address and target-provided voltage and timing bounds. The installed [170 MHz tick wrapper and guarded I²C1 port](board-a/firmware/fault/PMBUS_BOARD_A_PORT.md) prepare exact command frames before their scheduled writes; picosecond-valued phase is rounded onto a 5.88 ns CPU tick, while widths and gaps remain whole microseconds. `FI_PMBUS_DRYRUN` executes a synthetic three-event plan with the bus closed; `FI_PMBUS_RUN` refuses without a qualified target profile. The [register profile guard](board-a/firmware/fault/PMBUS_PROFILE_GUARD.md) can snapshot and restore a reviewed allowlist; it contains no MP2888B mode or unlock table. There is no target cable, verified regulator mode or loaded rail capture. The V4.3 LINE output is a separate digital PWM-VID path requiring its own measured duty-to-rail profile. [pico-ga100vfi](https://github.com/dalzyu/pico-ga100vfi) and the [CMP toolkit](https://github.com/darkmaniac7/cmp170hx-8gb-vfi-tools) are PMBus references. The available [MP2888A datasheet](https://www.monolithicpower.com/en/products/mp2888a.html) describes a different part and cannot establish MP2888B register compatibility. See the [two-method port map](docs/UPSTREAM_PORT.md) and [PMBus timing note](docs/PMBUS_TIMING.md).

## Repository map

| Directory | Contents |
| --- | --- |
| [hardware/v4.3/](hardware/v4.3/) | Exact original HTML pages, all figures, parts, wires and netlist |
| [hardware/bench-history/](hardware/bench-history/) | Earlier targetless Board A capability and actual V2 bench wiring records |
| [board-a/firmware/](board-a/firmware/) | Board A application, hardware access, waveform, fault and diagnostics code |
| [board_a_host/](board_a_host/) | Desktop Python protocol, campaign planning, reports and tests |
| [other-dev-boards/pico2/](other-dev-boards/pico2/) | Pico 2 W bridge and development measurement code |
| [other-dev-boards/board-b/](other-dev-boards/board-b/) | Board B test instrument code |
| [passive/](passive/) | Separate passive internal-sensor diagnostic firmware and offline reader |
| [qualification/](qualification/) | Physical readbacks, older captures, simulations and quality logs |
| [releases/](releases/) | Archived release images and checksums |

The installed Board A and Pico images are recorded in the [current timing qualification folder](qualification/timing-20261212/). Its no-output checks measured 4,834 and 38,242 CPU cycles for two-step and maximum 32-step period-plan preparation, completed full-buffer input snapshots at both configured Pico rates, and issued zero Board A output-start commands. The preceding image's no-output COMMIT regression admitted 88 settings across 16 sweep fields. Earlier V7.8 captures independently measured selected targetless LINE timing, but those captures do not qualify the current image or a target regulator. The [publication review](PUBLICATION_REVIEW.md) records the first public push and remaining evidence limits.

## License

Glitcharoo is released under the [MIT License](LICENSE). Credits and retained
license notices for the specific components informed by upstream projects are
listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
