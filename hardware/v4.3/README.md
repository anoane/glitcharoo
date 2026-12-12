# HRTIM PWM-VID V4.3 hardware archive

This directory preserves the complete V4.3 design page, its separate wiring page,
all **13 illustrations**, the 65-row component/terminal inventory, all 38 board
wires, and the hole-derived netlist. The controller is a **WeAct Studio STM32G474
Core Board (Long), STM32G474CEU6**, on a full-size Adafruit Perma-Proto board.
The development instruments are a Raspberry Pi Pico 2 W and a second WeAct
STM32G474 Core Board (Long), called Board B. ST-LINK/V2 supplies SWD access.

## Design document and current bench status

- [Full V4.3 hardware page](index.html) covers construction, every hole, adapters,
  circuit, switches, rig, simulated tests, fault catalogue and limits.
- [Full V4.3 wiring page](wiring.html) covers five external cables, 26 proposed
  Board A test leads, both instrument breadboards and their jumper positions.
- Both pages are **historical design documents**. Their statements that no board
  had been built and that 50 tests ran only on a simulated rig describe the
  original V4.3 release. They are not the current firmware qualification report.
  See the [installed Board A firmware status](../../board-a/firmware/README.md),
  [feature status](../../FEATURE_STATUS.md), and
  [physical qualification](../../qualification/development-20261212/README.md).
- The last explicit physical cable inventory in the historical
  `hrtim-demotest-v2/CLAUDE.md` bench note and
  [actual V2 wiring CSV](../bench-history/wiring_v2.csv)
  documented only the **step-9 external signal leads** soldered on Board A:
  LINE G47, PWM-IN A56, SENSE A36, SCL I6, SDA I9 and OUT G32, with their five
  returns. It explicitly reported no PC10/PC11, NRST, heartbeat, PA10, PA9,
  CTRL, DUMMY or 1.8 V test leads. Later documentation still uses I6/I9 as
  Board A's serial/control path. The full 26-lead tables below reproduce the
  design plan; they must not be read as a fresh continuity check of this bench.
- The current Board A application is controlled over **USART3 at 921600 baud**.
  The existing SCL I6 lead reaches PB10 TX, and SDA I9 reaches PB11 RX via
  RI2. Board A's USB-C socket powers the board and supports ROM boot, but the
  installed application has no USB CDC control interface. A PC can communicate
  through the Pico 2 W bridge. On the last qualified run Board A had its own
  USB charger and the ST-LINK/V2 remained connected; Pico USB supplied data.
  Board B's present USB power source has not been independently rechecked.
- ST-LINK/V2 connects **GND → WeAct GND**, **SWDIO → WeAct DIO** and
  **SWCLK → WeAct CLK**. Its 3V3 pin stays disconnected; Board A has separate
  USB power. This three-wire mapping was documented in the historical
  `hrtim-demotest-v2/demotest-v2.html` bench page.
- Current physical switch position is SW1/SW2/SW3/SW4 all right. The design
  names these ACTIVE/ACTIVE/ARM/GPU-LINE, but prior continuity readings with
  cables attached did not certify the SW3/SW4 contact routing. See the
  [hardware acceptance note](../../board_a_host/docs/HARDWARE_ACCEPTANCE.md).
  Board B currently gives no UART replies, so independent current-image LINE
  waveform qualification is pending.

## Archived source and provenance

The two HTML pages are exact byte copies of the original
`hrtim-pwmvid-v4.3/` design folder. Each page is self-contained
for its figures: the 10 main-page and 3 wiring-page SVGs are inline. The only
external presentation dependency is optional Google Fonts; the main page also
contains normal outbound references to component and vendor material. No
external image or script is needed to view either page.

| Archive file | Source | SHA-256 |
| --- | --- | --- |
| [index.html](index.html) | `hrtim-pwmvid-v4.3/index.html` | `c2fc3b605a45872590d339a5dcdcdce7bc36c4e7dc9b756c45d985af64a5a130` |
| [wiring.html](wiring.html) | `hrtim-pwmvid-v4.3/wiring.html` | `1f604adb31f5c32d5e66a23887d2ad042582e6fc2accae5e47ddb4ee18a8a847` |
| [parts.csv](parts.csv) | `hrtim-pwmvid-v4.3/src/out/parts.csv` | `e26eab21c3dc106451b4ba0fb25ba482ff51dfb06120aaaec33d8ba481ff115c` |
| [wires.csv](wires.csv) | `hrtim-pwmvid-v4.3/src/out/wires.csv` | `ac05fd6081023b5d20e86ea702b3801d3d17fa619ee4f3af489d6e5d9efbe1c0` |
| [netlist.txt](netlist.txt) | `hrtim-pwmvid-v4.3/src/out/netlist.txt` | `cef650cf11c4d6394e62a10002535eb0b3d0e4613ddd68c47f58708a4b768fb8` |

The nine original standalone SVG exports and their nine
[PNG renderings](figures/png/) are byte copies. The other four
standalone SVGs were extracted from the two HTML pages and include their source
CSS so they can be viewed separately. The pages themselves remain unmodified.
These are generated technical drawings, not photographs of the assembled bench.

## All illustrations

| Figure | What it shows |
| --- | --- |
| [01_whole_board.svg](figures/01_whole_board.svg) | Full Board A, component side |
| [02_rows_21_41.svg](figures/02_rows_21_41.svg) | V1 output and 1.8 V monitor area |
| [03_rows_38_60.svg](figures/03_rows_38_60.svg) | Switches, dummy load, sense, pass-through and cables |
| [04_rows_1_30.svg](figures/04_rows_1_30.svg) | WeAct module and long-wire landings |
| [05_circuit.svg](figures/05_circuit.svg) | Full V4.3 circuit drawing |
| [06_adapter_U1.svg](figures/06_adapter_U1.svg) | U1 adapter and pin holes |
| [06_adapter_U2.svg](figures/06_adapter_U2.svg) | U2 adapter and pin holes |
| [06_adapter_U3.svg](figures/06_adapter_U3.svg) | U3 adapter and pin holes |
| [06_adapter_U4.svg](figures/06_adapter_U4.svg) | U4 adapter and pin holes |
| [10_rig.svg](figures/10_rig.svg) | Proposed PC, Pico, Board A and Board B test rig |
| [11_board_a_wiring.svg](figures/11_board_a_wiring.svg) | Board A lead and cable map |
| [12_pico2_wiring.svg](figures/12_pico2_wiring.svg) | Pico 2 W breadboard and instrument leads |
| [13_board_b_wiring.svg](figures/13_board_b_wiring.svg) | Board B breadboard and instrument leads |

## Components and on-board connections

The 65 entries below are copied from the original
[component and terminal CSV](parts.csv). They comprise **21 component-side
resistors plus R5B solder-side**, **7 capacitors**, **4 slide switches**,
**4 SOT-23 adapter assemblies**, **two 24-pin female headers**, **6 cable signal
terminals**, **5 cable ground terminals**, and **15 test-point terminals**.
The 14 kit resistors include ten flat and four upright; R5 is another upright
resistor from the first order. U1, U3 and U4 use
`SN74AUC1G125DBVR`; U2 is `MCP1700T-1802E/TT`. The slide switches are
`EG1218`. The two headers seat the WeAct module on rows 1–24. The 38 board
wires and their exact end holes are in [wires.csv](wires.csv); the computed
signal nets are in [netlist.txt](netlist.txt).

| Reference | New in V2 | Value or part | Package | Hole 1 | Hole 2 | Hole 3 | Function |
| --- | --- | --- | --- | --- | --- | --- | --- |
| R1 | no | 220 Ω MFP-25BRD52-220R | through-hole flat | C28 | C32 |  | divider top (bench output) |
| R2 | no | 270 Ω MFR-25FBF52-270R | through-hole flat | D31 | D35 |  | divider bottom (bench output) |
| R3 | no | 10 kΩ RNF14FTD10K0 | through-hole flat | C33 | C37 |  | pull-down on PA8 with SW1 at ACTIVE |
| R4 | no | 33 Ω CF14JT33R0 | through-hole flat | H29 | H33 |  | gate output series |
| R5 | yes | 10 kΩ RNF14FTD10K0 | through-hole upright, body on C27 | C27 | C25 |  | control line pull-up, stands upright |
| R6 | yes | 33 Ω CF14JT33R0 | through-hole flat | H43 | H47 |  | series toward the LINE terminal |
| R8 | yes | 270 Ω MFR-25FBF52-270R | through-hole flat | C41 | C45 |  | dummy load resistor |
| RT1 | yes | 2.2 kΩ from the kit | through-hole flat | bottom + rail row 5 | B5 |  | 1.8 V rail monitor, from the bottom + rail straight to the PB12 strip |
| RI1 | yes | 2.2 kΩ from the kit | through-hole flat | H6 | H10 |  | SCL sense, series to PB0; lies along the edge of the WeAct board |
| RI2 | yes | 2.2 kΩ from the kit | through-hole flat | J9 | J5 |  | SDA sense, series to PB11 |
| RS3 | yes | 2.2 kΩ from the kit | through-hole flat | B36 | B40 |  | rail sense divider, top; matched with RS6 |
| RS6 | yes | 2.2 kΩ from the kit | through-hole flat | D40 | D44 |  | rail sense divider, bottom; matched with RS3 |
| RS4 | yes | 1 kΩ from the kit | through-hole flat | B55 | B51 |  | pull-down that keeps the pass-through on |
| RS5 | yes | 2.2 kΩ from the kit | through-hole flat | I59 | top − rail row 59 |  | PWM IN pull-down, so U3 never sees a floating input |
| RS2 | yes | 2.2 kΩ from the kit | through-hole flat | C56 | C60 |  | GPU PWM capture, series to PA7 |
| RD1 | yes | 2.2 kΩ from the kit | through-hole flat | G44 | E44 |  | dummy load bleed, across the centre channel |
| RB1 | yes | 1 kΩ from the kit | through-hole flat, slanted | bottom + rail row 30 | bottom − rail row 34 |  | 1.8 V bleeder, slanted across the two bottom rails |
| RS1A | yes | 22 Ω from the kit | through-hole upright, body on H57 | H57 | H58 |  | pass-through series, at U3 |
| RS1B | yes | 47 Ω from the kit | through-hole upright, body on I48 | I48 | I47 |  | pass-through series, at the LINE terminal |
| RS7 | yes | 2.2 kΩ from the kit | through-hole upright, body on F47 | F47 | F46 |  | read-back taken at the LINE terminal, series to PA1 |
| RBP | yes | 2.2 kΩ from the kit | through-hole upright, body on G59 | G59 | G58 |  | keep-alive bypass from PWM IN toward the LINE terminal |
| R5B | yes | 2.2 kΩ | through-hole, on the solder side between two joints | E49 | A50 |  | second control line pull-up, a through-hole resistor on the SOLDER SIDE from the joint of U4 pin 1 to the joint of wire W28 |
| C6 | yes | 1 µF FG28X7R1E105KRT06 | through-hole | A45 | bottom − rail row 45 |  | dummy load filter: the spare radial 1 µF of the first order |
| C7 | yes | 100 nF from the kit, code 104 | through-hole | bottom + rail row 47 | bottom − rail row 47 |  | 1.8 V rail near U4: a ceramic marked 104 from the kit |
| C1 | no | 1 µF FG28X7R1E105KRT06 | through-hole | top + rail row 40 | top − rail row 40 |  | 3.3 V into U2 |
| C2 | no | 1 µF FG28X7R1E105KRT06 | through-hole | bottom + rail row 41 | bottom − rail row 41 |  | 1.8 V out of U2 |
| C3 | no | 100 nF K104K15X7RF5TL2 | through-hole | H27 | H26 |  | 1.8 V at U1 |
| C4 | yes | 100 nF K104K15X7RF5TL2 | through-hole | H55 | H54 |  | 1.8 V at U3 |
| C5 | yes | 1 µF FG28X7R1E105KRT06 | through-hole | bottom + rail row 60 | bottom − rail row 60 |  | 1.8 V rail, far end |
| SW1 | no | EG1218 SPDT slide | through-hole | A31 | A32 | A33 | left = PASSIVE, right = ACTIVE |
| SW2 | no | EG1218 SPDT slide | through-hole | J31 | J32 | J33 | left = PASSIVE, right = ACTIVE |
| SW3 | yes | EG1218 SPDT slide | through-hole | C47 | C48 | C49 | left = SAFE, right = ARM |
| SW4 | yes | EG1218 SPDT slide | through-hole | J41 | J42 | J43 | left = DUMMY, right = GPU |
| U1 | changed | SN74AUC1G125DBVR | SOT-23 on SparkFun adapter | pin1=E27 pin2=E28 pin3=E29 pin4=F29 pin5=F27 |  |  | more leads toward row E |
| U2 | no | MCP1700T-1802E/TT | SOT-23 on SparkFun adapter | pin1=E37 pin2=E39 pin3=F38 |  |  | more leads toward row E |
| U3 | yes | SN74AUC1G125DBVR | SOT-23 on SparkFun adapter | pin1=E55 pin2=E56 pin3=E57 pin4=F57 pin5=F55 |  |  | more leads toward row E |
| U4 | yes | SN74AUC1G125DBVR | SOT-23 on SparkFun adapter | pin1=E49 pin2=E50 pin3=E51 pin4=F51 pin5=F49 |  |  | more leads toward row E |
| OUT | no | cable terminal | wire in hole | G32 |  |  | OUT |
| OUT_GND | no | cable terminal | wire in hole | G35 |  |  | GND |
| LINE_GPU | yes | cable terminal | wire in hole | G47 |  |  | LINE |
| LINE_GND | yes | cable terminal | wire in hole | top − rail row 47 |  |  | GND |
| PWM_T | yes | cable terminal | wire in hole | A56 |  |  | PWM IN |
| PWM_GND | yes | cable terminal | wire in hole | bottom − rail row 56 |  |  | GND |
| SENSE_T | yes | cable terminal | wire in hole | A36 |  |  | SENSE |
| SENSE_GND | yes | cable terminal | wire in hole | bottom − rail row 36 |  |  | GND |
| SCL_T | yes | cable terminal | wire in hole | I6 |  |  | SCL |
| SDA_T | yes | cable terminal | wire in hole | I9 |  |  | SDA |
| I2C_GND | yes | cable terminal | wire in hole | top − rail row 7 |  |  | GND |
| T_GND | yes | cable terminal | wire in hole | top − rail row 2 |  |  | T |
| T_GND2 | yes | cable terminal | wire in hole | bottom − rail row 2 |  |  | T |
| T_TX | yes | cable terminal | wire in hole | A16 |  |  | T |
| T_RX | yes | cable terminal | wire in hole | A17 |  |  | T |
| T_NRST | yes | cable terminal | wire in hole | J20 |  |  | T |
| T_HB | yes | cable terminal | wire in hole | A8 |  |  | T |
| T_STATE | yes | cable terminal | wire in hole | A12 |  |  | T |
| T_PA9 | yes | cable terminal | wire in hole | A11 |  |  | T |
| T_LINE2 | yes | cable terminal | wire in hole | J47 |  |  | T |
| T_DUMMY | yes | cable terminal | wire in hole | D45 |  |  | T |
| T_DUMMY2 | yes | cable terminal | wire in hole | H19 |  |  | T |
| T_JUMP | yes | cable terminal | wire in hole | G45 |  |  | T |
| T_CTRL | yes | cable terminal | wire in hole | A27 |  |  | T |
| T_PWM2 | yes | cable terminal | wire in hole | H59 |  |  | T |
| T_V18 | yes | cable terminal | wire in hole | bottom + rail row 2 |  |  | T |
| HDR1 | no | 24-pin female header | through-hole | C1..C24 |  |  | WeAct bottom row |
| HDR2 | no | 24-pin female header | through-hole | G1..G24 |  |  | WeAct top row |

## External cables in the original step-9 plan

The five cable pairs below are the original wiring-page table. Their signal
holes also appear in the last explicit physical cable inventory. The SCL/SDA
pair is used by current firmware for serial communication; it is **not** a
ready PMBus/I²C connection. An analog target rail is not connected to SENSE.
The OUT lead is a bench signal only.

| Cable | Signal lead | Ground lead | What it is | Later, on the card |
| --- | --- | --- | --- | --- |
| LINE | LINE · blue · G47 | G-LINE · black · top − rail, row 47 | Board A sends its signal out here. | the regulator side of the cut PWMVID line |
| PWM IN | PWM-IN · violet · A56 | G-PWM · black · bottom − rail, row 56 | Board A listens to the GPU here. | the GPU side of the cut PWMVID line |
| SENSE | SENSE · green · A36 | G-SENSE · black · bottom − rail, row 36 | Board A watches the core voltage here. Nothing above 4 V, ever. | the GPU core rail |
| SCL and SDA | SCL · brown · I6SDA · grey · I9 | G-BUS · black · top − rail, row 7 | Board A can listen to the bus here. | an I²C bus on the card (optional) |
| OUT | OUT · orange · G32 | G-OUT · black · G35 | The bench output from V1. | a scope only, never a card |

## Proposed Board A lead map

This table is the **original complete rig design**, not a claim that all 26
leads are present on the current board. The wiring page places DUMMY-T in
**I19**, whereas the earlier build page says **H19**; both are on the same
breadboard strip. `GND-P` and `GND-T` are separate return leads.

| Label | Colour | Hole on board A | What it carries |
| --- | --- | --- | --- |
| GND-P | black | top − rail, row 2 | ground |
| RXA | orange | A17 | serial into board A (PC11) |
| TXA | yellow | A16 | serial out of board A (PC10) |
| PWM-P | violet | H59 | fake GPU signal into PWM IN |
| RST | white | J20 | reset of board A |
| SDA | grey | I9 | bus probe SDA (step 9 cable) |
| SCL | brown | I6 | bus probe SCL (step 9 cable) |
| HB | green | A8 | heartbeat from PB15 |
| STATE | blue | A12 | interlock state into PA10 |
| PA9 | white | A11 | PA9, shared hole with wire W20 |
| LINE-P | yellow | J47 | LINE, second hole |
| DUMMY-P | grey | D45 | dummy load voltage |
| CTRL | brown | A27 | control line, shared hole with wire W19 |
| GND-T | black | bottom − rail, row 2 | ground |
| V18 | red | bottom + rail, row 2 | the 1.8 V rail, to be measured |
| PWM-IN | violet | A56 | PWM IN (step 9 cable) |
| SENSE | green | A36 | SENSE (step 9 cable) |
| LINE | blue | G47 | LINE (step 9 cable) |
| OUT | orange | G32 | bench output OUT (step 9 cable) |
| DUMMY-T | grey | I19 | dummy load voltage at PA0 |
| JUMP | grey | G45 | dummy load voltage, for the jumper |
| G-LINE | black | top − rail, row 47 | ground of the LINE cable |
| G-PWM | black | bottom − rail, row 56 | ground of the PWM IN cable |
| G-SENSE | black | bottom − rail, row 36 | ground of the SENSE cable |
| G-BUS | black | top − rail, row 7 | ground of the bus cable |
| G-OUT | black | G35 | ground of the OUT cable |

## Proposed Pico 2 W breadboard map

Original breadboard placement assumes GP0 is on the lower half at number 1
and VBUS is on the upper half at number 1. Follow the printed pin names if
physical placement differs. Current firmware uses Pico GP0/GP1 for the
Board A USART3 bridge and GP4/GP5 for Board B UART. The RXA/TXA names below
refer to the original PC11/PC10 drawing, not the current PB11/PB10 routing.
The Pico is a development instrument; Board A owns live actuation.

| Lead | Colour | Comes from | Plug into hole | Pin in that column |  |
| --- | --- | --- | --- | --- | --- |
| G-BUS | black | board A, top − rail, row 7 | A3 | GND |  |
| CTRL | brown | board A hole A27 | A7 | GP28 | depends on the set-up |
| DUMMY-P | grey | board A hole D45 | A10 | GP26 |  |
| RXA | orange | board A hole A17 | J1 | GP0 |  |
| TXA | yellow | board A hole A16 | J2 | GP1 |  |
| GND-P | black | board A, top − rail, row 2 | J3 | GND |  |
| PWM-P | violet | board A hole H59 | J4 | GP2 |  |
| RST | white | board A hole J20 | J5 | GP3 |  |
| S1 | orange | second WeAct breadboard, hole J17 | J6 | GP4 | depends on the set-up |
| S2 | yellow | second WeAct breadboard, hole J16 | J7 | GP5 | depends on the set-up |
| S3 | black | second WeAct breadboard, hole J24 | J8 | GND | depends on the set-up |
| SDA | grey | board A hole I9 | J9 | GP6 |  |
| SCL | brown | board A hole I6 | J10 | GP7 |  |
| HB | green | board A hole A8 | J11 | GP8 |  |
| STATE | blue | board A hole A12 | J12 | GP9 |  |
| G-LINE | black | board A, top − rail, row 47 | J13 | GND | depends on the set-up |
| PA9 | white | board A hole A11 | J14 | GP10 |  |
| LINE-P | yellow | board A hole J47 | J15 | GP11 |  |
| G-PWM | black | board A, bottom − rail, row 56 | J18 | GND | depends on the set-up |
| LINK | white | a loose jumper, both ends on this breadboard | B9 and I15 | GP27 and GP11 |  |

## Proposed Board B breadboard map

Original placement assumes Board B B11 is on the upper half at number 5 and
A8 is on the lower half at number 10. Board B can provide targetless PWM-IN
and SENSE stimuli and independent LINE timing capture when its UART responds;
that UART is currently silent. The `LINK` jumper joins A5 and A8 to drive
the test PWM input in the historical rig.

| Lead | Colour | Comes from | Plug into hole | Pin in that column |  |
| --- | --- | --- | --- | --- | --- |
| G-LINE | black | board A, top − rail, row 47 | A1 | G |  |
| G-SENSE | black | board A, bottom − rail, row 36 | A2 | G |  |
| V18 | red | board A, bottom + rail, row 2 | A5 | B11 |  |
| CTRL | brown | board A hole A27 | A10 | B0 |  |
| LINE | blue | board A hole G47 | A12 | A7 |  |
| SENSE | green | board A hole A36 | A15 | A4 |  |
| OUT | orange | board A hole G32 | A18 | A1 |  |
| DUMMY-T | grey | board A hole I19 | A19 | A0 |  |
| GND-T | black | board A, bottom − rail, row 2 | J1 | G |  |
| G-PWM | black | board A, bottom − rail, row 56 | J2 | G |  |
| PWM-IN | violet | board A hole A56 | J10 | A8 |  |
| S2 | yellow | Pico breadboard, hole J7 | J16 | C10 |  |
| S1 | orange | Pico breadboard, hole J6 | J17 | C11 |  |
| S3 | black | Pico breadboard, hole J8 | J24 | G |  |
| LINK | white | a loose jumper, both ends on this breadboard | B14 and I10 | A5 and A8 |  |

## Electrical interpretation

- **LINE** is a PWM logic path to a regulator PWM-VID input; it is not an MCU
  supply output. SW4 selects the design dummy path or LINE path. There is an
  always-connected resistive PWM-IN-to-LINE bypass, so firmware output-off
  means pass-through rather than forced-low LINE.
- **SENSE** is an input to a nominal 2:1 divider into PB13. The original
  wiring page says never connect more than **4 V**; this is a design limit,
  not a new calibration or absolute maximum rating.
- **PA4 DAC** is a separate module pin without a soldered target cable in the
  documented current setup. Its firmware output cannot be treated as a
  voltage delivered to LINE or to a target rail.
- **SCL/SDA** labels identify the physical V4.3 leads. Current Board A↔Pico
  serial uses those leads. PMBus operation requires cable rerouting,
  appropriate pull-ups, target voltage compatibility, and a target profile.
- All external instruments need a common ground. The ST-LINK's 3V3 pin is
  intentionally open because Board A is USB powered separately.

For current numeric firmware limits, latency evidence, supported command
ranges and unverified modes, use the
[Board A capability report](../../board-a/firmware/README.md). Historical
page numbers and simulated test resolutions must not be interpreted as
measurements of the currently installed image.
