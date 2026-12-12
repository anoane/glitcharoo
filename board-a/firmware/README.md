# Board A firmware capability reference

**Checkpoint: 12 December 2026.** Board A is the **WeAct Studio STM32G474 Core Board (Long), STM32G474CEU6**, installed in the **HRTIM PWM-VID V4.3** assembly. All four switches are right. Pico 2 W and a second WeAct board (Board B) are development instruments; there is no target MCU, regulator or target rail connected.

The installed Board A application is the [132,100-byte combined low-latency C89 image](../../qualification/timing-20261212/board-a-low-latency-gated.bin), SHA-256 **36b8c40be48e93c8395d9084972b00fe854f4e24c201e134e515505735c38e28**. An [independent final full ST-LINK readback](../../qualification/timing-20261212/board-a-final-validation.json) through the identified ST-LINK/V2 (V2J37S7, serial **000000000000000000000001**) matched the application, matched the immediate postflash image byte for byte, and preserved all 2,028 previous flash-journal records. The installed [319,488-byte shape-enabled Pico 2 W bridge with a passive PIO observer](../../qualification/timing-20261212/pico2-shape-on-observer.uf2), SHA-256 **705d7ecb7ae84e5f2e88acc895cc1fba0bf23d6d91ad56418d878e0c1ada4bd4**, was `picotool` verified on RP2350 A2 chip ID **0xb182fb16d12053f4**. Board B is another WeAct Studio STM32G474 Core Board (Long) with a verified C89 simulator image, but is presently silent on the Pico UART. See [feature status](../../FEATURE_STATUS.md), [timing evidence](../../qualification/timing-20261212/README.md), and [quality results](../../qualification/timing-20261212/QUALITY.md).

## Evidence key

| Label | Meaning |
| --- | --- |
| **Installed and preview checked** | The combined Board A and shape-enabled Pico images passed finite period-plan COMMITs, a synthetic PMBus dry run, a RAM shape grid, and full-buffer input-only snapshots with output off. |
| **Older physical capture** | The real targetless V4.3 rig produced independent evidence with an earlier binary; it does not qualify the current binary or a target rail. |
| **Source tested** | C/Python source passed its stated unit, sanitizer, differential or property tests; no installed actuation is implied. |
| **Synthetic** | A software Pico/Board B/target model exercised decisions. Its timestamps and voltages are not electrical measurements. |
| **Unqualified** | The loaded output, target interface, switch route, latency or rail behavior lacks a supporting measurement. |

The current image passed [Python 3.9](../../qualification/timing-20261212/physical-timing-py39.json) and [Python 3.15](../../qualification/timing-20261212/physical-timing-py315.json) physical **no-output** tests. The two-step period plan prepared in **4,834 CPU cycles (28.4 µs)**; the 32-step, 1,024-period maximum prepared in **38,242 cycles (225.0 µs)**. PMBus dry run reported three synthetic events with the bus closed. The Pico completed [maximum-length input-only snapshots](../../qualification/timing-20261212/physical-observer-snapshot-py39.json) at 150 and 75 MHz without DMA errors, and a [four-candidate RAM shape-grid COMMIT](../../qualification/timing-20261212/physical-shape-grid-final.json) passed with output off. Board A stayed safe, and the **2,028-used/20-free** journal did not change. The current link map places **28,616 bytes in CCM** and leaves **17,564 bytes of ordinary SRAM between `_enoinit` and `_estack`**, or **11,420 bytes beyond the 6,144-byte linker reserve**. DMA buffers remain in ordinary SRAM. These preparation and sample-grid figures do not establish active trigger-to-LINE latency, loaded rail behavior, or active-RUN stack use. The preceding shape-grid image passed [six COMMIT-only cases](../../qualification/development-20261212/shape-grid-commit-regression-py39.json) covering 88 candidate settings and all 16 shape fields.

In this document **Board A output off** means its U1 takeover drive and PA4 DAC are disabled. The V4.3 circuit then hands LINE back to PWM-IN through U3, with a resistive bypass still present; LINE may continue toggling and is not necessarily held low.

## Current feature map

| Function | What exists | Qualification boundary |
| --- | --- | --- |
| Passive PWM-IN→LINE | V4.3 U3 hardware passes incoming logic PWM to LINE while Board A is not driving; a separate 2.2 kΩ + 47 Ω resistive bypass also remains connected from PWM-IN to LINE. | Older V2 bench measured this path; the current switch-contact interpretation is unresolved. |
| Constant HRTIM LINE PWM | Carrier period, compare limit, duty, level, modulation and finite program commands. | Earlier images produced captured targetless PWM. The current image has no positive LINE capture. Duty controls logic pulse width, not amplitude. |
| PWM-IN replay | Stable-carrier snapshot, synchronous edge replay/shift, changing-duty identity follow and positive falling-edge extension. | Older follower comparisons passed at one extension setting. Admission and lease constraints below apply. |
| Finite 1 ms campaign | LINE duty or PA4 DAC baseline, points, delay, count, interval, trigger, SENSE response and bounded search. | Installed paths; older images passed targetless actions. Flash-backed COMMIT is presently blocked by only 20 free journal records; RAM campaigns remain subject to admission. |
| TIM3 shot | Bounded PWM duty-code apply/restore train on a 1 µs event grid. | Earlier three-pulse targetless capture; no current-image positive RUN capture. |
| TIM3 shape grid | Rectangle, staircase ramp, staircase triangle and piecewise anchors, signed duty and time offset, all 16 fields sweepable. | Installed and COMMIT checked; output shape not electrically measured on this image. |
| On-board stop | Fresh external SENSE response rule stops a finite search; missing evidence faults or exhausts. | Earlier Board B stimulus verified decisions; no target outcome reader is connected. |
| Active diagnostics | Disarmed SENSE recording, raw-code thresholds, CRC-paged samples, offline events, filters, waveform statistics and regression. | Installed; earlier connected 32-sample step captures passed. 10–100 ms sampling cannot resolve a short glitch. |
| PA4 analog output | Direct finite DAC set, sampled raw SENSE→DAC gain/offset/delay, finite PA4 campaigns. | PA4 has no target wire; prior internal ADC checks are not a loaded PA4 measurement. |
| Separate analog replay core | Bounded SENSE-to-DAC sample-shape core. | Source tested only; not linked into installed firmware. |
| PMBus/I²C | Finite PMBus actuator and foreground I²C1 runtime source. | Source tested only; no target profile, PMBus cable or connected RUN command. |
| Upstream-style PWM-VID sequence | A finite C89 period planner and STM32G474 HRTIM Timer A/DMA1 Channel 4 adapter are linked. `FI_PERIOD_BEGIN`, indexed `STEP`, `COMMIT` and status stage at most 32 steps and 1,024 carrier periods with output off. | The installed build reports `run_available=0`; `FI_PERIOD_RUN_UNWIRED` returns `FI_PERIOD_NOT_QUALIFIED`. No per-carrier LINE capture or target rail measurement qualifies the DMA preload phase. |
| Upstream-style MP2888B PMBus sequence | The microsecond planner, 170 MHz DWT/SysTick clock, target port guard and I²C1 source are linked. `FI_PMBUS?` and `FI_PMBUS_DRYRUN` expose a synthetic, no-bus preview. | `FI_PMBUS_RUN` refuses without a target profile. PA15/PB7 remain unopened on this wiring; there is no verified MP2888B mode/unlock table, PMBus wire timing or independent rail measurement. |
| Logs | Append-only 64 KiB flash journal and 128-record volatile campaign journal. | Flash holds **2,028/2,048** records, so 20 remain free. This is insufficient for a new flash-backed campaign; RAM is lost on reset. |
| PC link | Board A USART3 at 921600 baud via Pico or an appropriate UART adapter. | Runtime USB CDC is absent; the Board A USB socket supplies power and can reach ROM boot. |

The [connected shape binding](fault/CONNECTED_SHAPE_GRID.md), [trigger rules](fault/TRIGGER_RULES.md), [response rules](fault/RESPONSE_RULES.md) and [follower](fault/VARIABLE_DUTY_FOLLOW.md) give command-level contracts.

## V4.3 wiring, switches and probes

The intended all-right routing is **SW1 ACTIVE, SW2 ACTIVE, SW3 ARM, SW4 GPU/LINE** per the archived [V4.3 circuit](../../hardware/v4.3/figures/05_circuit.svg) and [netlist](../../hardware/v4.3/netlist.txt). This is a design mapping, not a new continuity certificate. Earlier powered-off readings found approximately 0.5–0.7 Ω on A11–E27 in both SW3 positions with signal cables attached, and the reported SW4 contacts opposed the documented GPU-side direction. The [acceptance note](../../board_a_host/docs/HARDWARE_ACCEPTANCE.md#connected-v43-candidate-on-the-existing-v2-wiring) records this unresolved routing; some of its later firmware-status prose is historical.

| Terminal or probe | Connected path and useful observation | Limit |
| --- | --- | --- |
| **PWM-IN A56 / BN56 ground** | External PWM logic into U3 pass-through; PA7 via 2.2 kΩ for COMP2/ADC and TIM2/DMA high/period capture; TIM4 rising-edge counter. | No target-rail measurement. Sampled RULE can miss intervening cycles. |
| **LINE G47 / TN47 ground** | U3 pass-through or PA8 HRTIM→U1→33 Ω→SW4→33 Ω, plus an always-connected PWM-IN→2.2 kΩ→47 Ω resistive bypass; PA1 readback via 2.2 kΩ, COMP1/ADC. J47 is another LINE point. | U1/U3 command binary logic, but the bypass can bias actual LINE levels. It is not a programmable analog voltage or power-rail source. Own readback is not independent waveform qualification. |
| **SENSE A36 / BN36 ground** | External analog input via two 2.2 kΩ resistors as nominal 2:1 divider into PB13 ADC3/COMP5. | Slow response checks and over-voltage fault logic; not a high-speed waveform memory. No target rail connected. |
| **PA4 DAC at spare J15** | Finite analog output commands can set or sample-follow an unloaded DAC voltage. | No PA4-to-target/LINE lead. Cannot presently control LINE or supply an MCU rail. |
| **OUT G32 / G35 ground** | Bench-only pre-SW4 U1 output when SW1/SW2 select ACTIVE. | Not a second target output or independent rail probe. |
| **DUMMY D45/H19 and PA0** | Switch-left RC dummy load and PA0 readback path. | With SW4 right, it is not the selected driven load. |
| **1.8 V BP2 and PB12** | Buffer supply and internal ADC monitor via 2.2 kΩ. | Supply check is not loaded LINE or target-rail voltage. |
| **SCL I6 / SDA I9** | Present leads carry Board A↔Pico serial/control; PB0/PB11 comparators can observe them via 2.2 kΩ. | Not a ready I²C1 pair. PMBus needs rerouting to PA15/PB7, pull-ups, return and target profile. |
| **PA9 / PA10 / PB15** | PA9 arm/control through SW3; PA10 interlock/state; PB15 heartbeat. | PA10 is protection, not target-success evidence. GPIO counts do not prove a waveform. |

Board B historically drove PWM-IN from PA8/PA5 and SENSE from its PA4 DAC, and probed LINE with PA7 timer capture; it can also read OUT, DUMMY, CTRL and the 1.8 V monitor. Its timer tick is about 5.88 ns, but its present UART produces no replies. Pico 2 W GP0/GP1 carry Board A UART, GP4/GP5 Board B UART, GP2 is high impedance on PWM-IN, GP10 observes PA9, and GP11 counts LINE rising edges. Pico GP26/27/28 ADC and GP6/GP7 bus-level diagnostic code exist, but current wiring/calibration does not make them independent rail probes. Pico USB timestamps describe software processing, not a shared electrical edge time. See the [Pico protocol](../../other-dev-boards/pico2/PROTOCOL.md).
On the current wiring, Board A reports PA9 high while Pico GP10 reads low;
the [full-buffer snapshot evidence](../../qualification/timing-20261212/physical-observer-snapshot-py39.json)
records that discrepancy. Gate-triggered latency capture needs this lead
verified before use.

## Protection and shutdown paths

| Mechanism | Installed behavior and limit |
| --- | --- |
| PA9 arm gate and PA10 state | Output admission checks disarmed state, interlock, fault latch, current carrier and explicit reduced-protection acknowledgement on this unwired bench. STOP disables Board A's U1 takeover/PA4 DAC and hands LINE back to PWM-IN pass-through; it does **not** force LINE low. These checks cannot prove the unresolved physical SW3/SW4 contact paths. |
| SENSE/DUMMY comparator faults | PB13 COMP5 and PA0 COMP3 can trip the HRTIM takeover path in hardware **only after configured**; both trip selections initialize disabled after reset and require a TRIP S/D command. Historical V2 SENSE nominal trip levels at the external divider input were about **0.606, 1.212, 1.818 and 2.424 V**, depending on selection; filter setting changes response. They are not a calibrated new-target rail limit. DUMMY is not the selected load with SW4 right. |
| ADC health | Bounded calibration/ready/conversion waits latch a failed ADC as unhealthy; active output is disarmed and new LINE/PA4 starts fail. [ADC failure contract](platform/ADC_SAFETY.md). |
| Finite lease, cancel and logging | Campaigns, follower and direct DAC have mode-specific finite leases; STOP/cancel and fault end **Board A's active drive** and return LINE to pass-through. RAM logs retain completed attempts until reset. UART/host loss can make stop acknowledgement unavailable, so lease and on-board guards matter. |
| Watchdog | The shape-grid admission path refreshes a **50 ms** independent watchdog only at finite candidate boundaries. The period DMA adapter has a **10 ms** software timeout and a guarded RUN path that starts the 50 ms watchdog, but that RUN path is disabled in the installed build pending waveform qualification. Worst-case active-RUN timing remains unmeasured. The follower's 1 ms lease/watch loop does not start an independent watchdog at boot, so a stalled tick has no demonstrated lease-expiry shutdown. |

## Electrical values and limits

The [STM32G474xE datasheet](https://www.st.com/resource/en/datasheet/stm32g474rb.pdf) gives **1.71–3.6 V VDD/VDDA operating supply** and a 170 MHz maximum clock. This is the MCU supply range, not a permitted voltage at every V4.3 terminal. A component absolute maximum is a stress boundary, never a target operating instruction.

| Quantity | Command or representable range | Prior bench/design evidence and actual boundary |
| --- | --- | --- |
| **LINE instantaneous voltage** | U1/U3 command digital low/high, but the always-connected PWM-IN bypass alters actual terminal levels. | V2 targetless normal high **1.835–1.866 V**, low **0–4 mV** under specified source/switch conditions. With U1 held low and PWM-IN at 3.3 V high, historical LINE was **0.148 V**; the four source/output combinations gave approximate **0/0.148/1.72/1.87 V** levels. SW4-DUMMY bypass-only LINE high was **3.07–3.14 V**, showing why switch state matters. Historical buffer data give −0.5..2.3 V stress range **while a buffer drives**, and ±8 mA recommended output current; these are **not approved terminal load/target limits**. Never externally drive LINE. |
| **LINE average** | At PER=8059 and 96-count edge margins, idealized U1-only duty is roughly 1.2–98.8%; a nominal 1.805 V binary output would average about 0.02–1.78 V **before bypass mixing**. | Actual LINE average depends on PWM-IN and switch route. Regulator response is another transfer function. No calibrated duty→target-voltage map; a duty dip is not a known voltage dip. |
| **HRTIM carrier** | PER **256–65,503** counts at nominal 5.44 GHz internal resolution: arithmetic **about 83 kHz–21.25 MHz**. Compare must stay at least 96 counts from period ends and within LIM. Default PER=8059 is about **675 kHz**. | Older V2 reports only **0.1–2 MHz** tested through the buffer. Extreme software limits are not measured signal-integrity or target-regulator limits. |
| **PWM-IN** | Capture period **8–2046 TIM2 ticks** for pattern/follower use; legal high window depends on mode. | Bench source used 3.3 V logic; old hardware record cites U3 input −0.5..3.6 V absolute stress. Fixture practice is 0–3.3 V with one source; no 5 V-tolerant claim. |
| **SENSE external input** | ADC code **0–4095**; rules may accept **0–7200 mV as numbers**. | Nominal 2:1 divider and 3.3 V VDDA give about **0–6.6 V ADC span** externally; old operator rule capped SENSE at **4 V**. 7.2 V software range exceeds nominal span and is **not a verified safe or accurately measurable input**. Powered/unpowered clamps, divider tolerance and target limit need a fresh electrical check. |
| **PA4 DAC** | Direct set/campaign nominally **200 mV to measured VDDA−200 mV**, lease **100–30,000 ms** for direct set. | Older internal ADC checks approximately followed 1.3, 1.8 and 2.0 V commands without an external load. J15 is unwired; loaded swing, current, slew and accuracy are unqualified. |
| **SENSE→PA4 raw follower** | Gain Q16 **0–131072** (0–2×), offset **−3000..+3000 mV**, **0–64** sample delay, sample interval **1–100 ms**, lease **100–30,000 ms**. | Installed command path, no target lead or waveform validation. Separate shaped replay core is source-only. It is sampled analog transform, not zero-delay identity. |
| **DUMMY / OUT** | With SW4-left, DUMMY RC averages **U1 PWM routed to DUMMY** while LINE stays on its U3/resistive bypass paths; OUT is a pre-SW4 bench point. | Older V2 DUMMY **0.03–1.56 V** at 675 kHz and OUT about **1.71–1.80 V** under their setups. DUMMY figures do not apply to current SW4-right routing. |
| **PMBus setpoint** | Source-only actuator ceiling **5,000 mV**, maximum step **1,000 mV**, at most 16 candidates and 8 points/candidate. | Fake-regulator tests only. No target/cable/profile. This number does not authorize applying 5 V to V4.3 or a target MCU. |

The older [V2 Board A hardware capability record](../../hardware/bench-history/BOARD_A_CAPABILITIES_V2.md) contains the original setups, component-stress figures and raw historical tests. Neither its buffer stress ratings nor STM32 absolute maxima qualify a new target connection. **An assembled-terminal absolute operating limit has not been established for SENSE, PA4, OUT, DUMMY, the bus leads, PA9/PA10/PB15, or the Pico probes.** A generic MCU pin's 4.0 V absolute stress figure is not a 4.0 V operating input rating, and an ideal 2:1 divider calculation is not a verified SENSE terminal maximum. The values above are the usable firmware settings and prior measured conditions, with unknown loaded/current and power-off limits called out explicitly.


## Timing, resolution and latency

| Mechanism | Quantization or measurement | What it means |
| --- | --- | --- |
| STM32 TIM2 PWM-IN capture | **1/170 MHz ≈5.88 ns** counter tick. | High/period windows have digital quantization. Comparator/input delay adds unknown error; this is not event-to-output latency. |
| STM32 HRTIM compare | **1/5.44 GHz ≈184 ps** nominal placement increment; configured compare keeps **96 counts ≈17.65 ns** margin at each period end. | Placement of an already scheduled digital edge; not a 184 ps rail pulse, reaction time or voltage resolution. |
| HRTIM DMA sequence preparation | Current-image DWT COMMIT: **4,834 cycles / 28.4 µs** for two steps and **38,242 cycles / 225.0 µs** for the maximum 32-step, 1,024-period plan. | The full compare scan runs before arming. The arm path performs constant-size checks under interrupt masking. COMMIT time is not event-to-LINE latency. |
| Pico 2 PIO observer | Configured **150 MHz / 6.667 ns** or **75 MHz / 13.333 ns** digital sample grid. Full-buffer no-output captures completed at both rates. | Input-only capture, with up to 1,048,576 packed samples. The grid has no external calibration or shared trigger timestamp in immediate mode. The gate-triggered mode is currently blocked by a GP10/PA9 level mismatch. |
| Board B historical TIM2 capture | **≈5.88 ns** counter tick. | Independent old targetless captures showed requested ±400 HRTIM-count high-time shifts of about ±73.5 ns. Board B is presently unavailable. |
| Passive U3 bypass | Older V2 measured **13.39 ns rise / 15.61 ns fall** PWM-IN→LINE at a 0.9 V reference. | Includes the tester comparator path; not isolated U3 delay or current-image trigger latency. |
| SENSE comparator trip→LINE handback | Older V2 measured **70 ns unfiltered, 123 ns filter 3, 164–176 ns filter 5**. | Includes an unmeasured tester comparator contribution. This is a hardware fault path, not software RULE-to-action latency. |
| Variable-duty follower | Earlier 400-count extension request **73.529 ns**, measured mean falling-delay increase **73.610 ns**; rising mean changed by −0.019 ns. | One admitted targetless setting on a prior image; no rail response or universal follower error bound. |
| Ordinary campaign, RULE, response | Approximately **1 ms** Board A control/observation cadence. RULE takes the latest available completed PWM cycle per feed; response SENSE is attempted each millisecond after output off. | Can miss cycles or transients. First post-action SENSE sample more than 5 ms late faults. Current-image external-trigger latency is unknown. |
| TIM3 shot | **1 µs** event grid after the TIM3 handoff; first event **≥100 µs**, final restore **≤59 ms**; shape lateness budget **0–10 µs**. | Relative to software handoff. No measured current-image trigger→LINE time, jitter distribution or output capture. |
| PMBus preview clock | A signed picosecond phase is rounded **later** to a **170 MHz tick ≈5.88 ns**. | The clock and fine-phase executor are linked, but current commands run a synthetic no-bus plan only. Widths/gaps remain whole µs. No on-wire START, regulator command duration or rail edge has been measured. See the [port](fault/PMBUS_BOARD_A_PORT.md) and [wire-time limits](../../docs/PMBUS_TIMING.md). |
| FI_DIAG | **10–100 ms** sample interval, **2–32** readings. | Sampled steps/drift only; no microsecond glitch resolution. |
| External target rail | **No measurement on this rig.** | Actual voltage magnitude, shape, lag, recovery and target response latency are unknown. |

Older positive physical examples include a [three-pulse targetless response-guard capture](../../qualification/development-20261212/RESPONSE_GUARD_PHYSICAL_ADJUDICATION.md) and [V7.8 follower/shift report](../../qualification/V78_QUALIFICATION.md). They establish only the stated image, fixture, stimulus, probe and capture windows.

## Trigger and response inventory

There are timer, SENSE threshold, captured PWM threshold/sequence, and sampled RULE trigger paths. The dedicated PWM pattern matcher accepts **1–16 consecutive complete PWM-IN cycles**, each high time **1–2046 TIM2 ticks** and an optional same-cycle period **8–2046 ticks**. A missing cycle or capture loss prevents a match. Timeout is **1–5000 ms**. The current CAPS? reply incorrectly advertises 1–8 pattern steps; the installed command parser and matcher admit 16. The CAPS token is a known capability-advertisement defect.

The RULE program has **1–32 postfix nodes**, **1–8 ordered stages** and an overall **1–5000 ms** timeout. The 17 installed node kinds are:

| Kinds | Available observation | Key unit or restriction |
| --- | --- | --- |
| PWM_RANGE; PWM_HIGH_RISE/FALL; PWM_PERIOD_RISE/FALL | Same completed PWM-IN period/high capture or change between fresh samples. | TIM2 ticks; period 8–2046; high 1..period−1 where applicable. RULE sees sampled snapshots at about 1 ms, unlike the exact 16-cycle matcher. |
| PWM_HIGH_RUN; PWM_DUTY_RANGE; PWM_DUTY_RUN | Repeated fresh PWM samples or high/period duty ratio. | Run count **2–5000 observations**; duty **0–10,000 basis points**. A duty run is not every carrier cycle. |
| SENSE_RANGE; SENSE_RISE/FALL; SENSE_RUN | Fresh PB13 external SENSE sample/range/step. | Software comparison bound **0–7200 mV**; run count **2–5000 observations**, subject to analog span and freshness. |
| EVENT_MASK | PA10 high, COMP2 high and/or changed TIM4 input-edge count. | Bits **0x01**, **0x02**, **0x04** respectively. Sampled levels/counter changes, not decoded protocol bytes. |
| ELAPSED_RANGE | Time since arm or prior stage. | Millisecond observation clock; each ordered stage advances on at most one observation. |
| AND, OR, NOT | Postfix Boolean composition. | UNKNOWN stays unknown where three-valued logic requires it. |

For a RULE match, fresh SENSE is converted during the feed if a node uses it. PWM data are the latest completed captured cycle processed during that interval. Geometric rise/fall and duty kinds have source and simulation tests; current-image positive physical tests are pending. See [RULE details](fault/TRIGGER_RULES.md).

The separate post-attempt response has **1–32 nodes** and an inclusive observation window after output off, with timeout up to **5000 ms** and cooldown **0–10,000 ms**. Its eight portable kinds are SENSE range, signed SENSE delta, PA10 level, elapsed range, SENSE run, AND, OR and NOT. **Connected Board A rejects PA10 as target response** and requires every TRUE outcome to depend on a fresh external SENSE observation. A missing/unavailable observation or ADC fault cannot count as success. The pre-action SENSE baseline is sampled before output enable, so a long action delay can make it older than the pulse. Earlier targetless runs used Board B's DAC S as simulated response; no real target outcome is connected. See [response rules](fault/RESPONSE_RULES.md).

## Action, replay and search limits

### Installed period DMA preview

`FI_PERIOD_BEGIN`, indexed `FI_PERIOD_STEP`, `FI_PERIOD_COMMIT` and `FI_PERIOD?`
stage a finite HRTIM Timer A comparison sequence while Board A remains off.
The current image admits **1–32 contiguous steps**, duty codes **1–4094**
within the configured code envelope, carrier PER **at least 4096 counts**,
up to **1,024 active periods** and a total of at most **43,520,000 HRTIM
counts (8 ms nominal)**. The lease is **3–1,026 periods** and leaves at least
two tail periods after the last requested step. The post code must equal the
background code. DMA1 Channel 4 uses HRTIM Timer A request 96 and reads its
pre-expanded compare list from ordinary SRAM. COMMIT now validates and caches
the full list before the trigger-critical arm path; the current-image maximum
COMMIT measured 38,242 CPU cycles. These are source and staging
bounds; there is no physical first/last-period timing measurement. The
installed command reports `run_available=0`, and direct
`FI_PERIOD_RUN_UNWIRED` returns `FI_PERIOD_NOT_QUALIFIED`. The currently
installed [shape-enabled Pico bridge](../../qualification/timing-20261212/pico2-shape-on-observer.uf2)
exposes these commands as typed, no-output requests.

### HRTIM clone/follower family

- Stable-source capture uses **1–3 ms**. Edge-synchronous replay/shift is bounded by the captured carrier, configured compare limits, guard, and a **100–30,000 ms** lease. A signed shift is at least **96 HRTIM counts** in magnitude; there is no universal duty-to-voltage meaning.
- The changing-duty follower copies PWM-IN rising/falling edges (identity) or delays each falling edge by a positive extension **≥96 HRTIM counts**. Extension is also limited to half the admitted minimum low time minus a 96-count margin. It admits a PWM-IN envelope with period **8–2046 TIM2 ticks**, high at least **3 ticks** and low at least **3 ticks**, and **8–4096** complete preflight periods with tight spread/loss checks. The lease is **100–30,000 ms**. Its 1 ms live poll and >2 ms missing-rising-edge check are finite software guards; they do not prove shutdown after a stalled control tick. [Follower contract](fault/VARIABLE_DUTY_FOLLOW.md).
- A bounded clone shift train allows signed shift **−4096..−96 or +96..+4096** counts; delay **0–4000 ms**, width **1–4000 ms**, interval **0–4000 ms**, count **1–64**, lease **100–30,000 ms**. Its six-axis search has at most **64** candidates, subject to all guards. [V7.8 qualification](../../qualification/V78_QUALIFICATION.md).

### Finite campaign and microsecond shot

The ordinary installed LINE PWM or PA4 DAC campaign updates on the **1 ms** path. Its PWM baseline is a 12-bit duty code **1–4094**, with signed change up to **±4093** subject to resulting compare validity; DAC baseline is at least **200 mV** and at most **measured VDDA−200 mV**, with signed delta bounded by the admitted output profile. Delay, width and interval are up to **4000 ms**, count **1–64**, lease **100–4000 ms**. The direct FI_US TIM3 shot uses a TIMER origin; the connected FI_CAMP microsecond campaign instead requires a RULE trigger. The single-point shot accepts delay **0–58,000 µs**, signed offset **−58,000..+58,000 µs**, width **20–10,000 µs**, gap **0–10,000 µs**, count **1–64**, lease **100–1000 ms**; its first/last schedule guards still apply. Offset shifts an event relative to the post-trigger software origin. It cannot act before an unknown external trigger.

### Installed four-shape TIM3 grid

Every shape is a finite **PWM duty-code** plan. A negative delta makes a duty dip, not a known rail-voltage dip. Ramp and triangle are integer staircase changes, not smooth analog slopes. The [compiler](fault/SHAPE_COMPILER.md), [planner](fault/SHAPE_SWEEP.md) and [connected binding](fault/CONNECTED_SHAPE_GRID.md) reject an entire grid if any candidate violates geometry, comparator, timer, memory or log reserve.

| Field / sweep axis ID | Admitted scalar range or condition |
| --- | --- |
| 1 kind | 1 rectangle; 2 ramp; 3 triangle; 4 piecewise. |
| 2 baseline_code | **1–4094**; actual HRTIM compare must also meet carrier/LIM margins. |
| 3 delta_code | **−4095..+4095**; every resulting duty code must be valid. |
| 4 delay_us | **0–58,000**. |
| 5 offset_us | **−58,000..+58,000**; first compiled event must remain ≥100 µs after TIM3 start. |
| 6 width_us | **40–10,000**. |
| 7 gap_us | **0–10,000** between pulses; zero for a single pulse; otherwise enough for minimum dwell. |
| 8 pulse_count | **1–16** per burst. |
| 9 interval_us | **0–10,000** between bursts; zero for a single burst; otherwise enough for minimum dwell. |
| 10 burst_count | **1–8**. |
| 11 lease_ms | **100–1000**. |
| 12 max_lateness_us | **0–10** configured admission budget, not measured current-image jitter. |
| 13 steps | 0 for rectangle/piecewise; **2–8** for ramp/triangle with divisible width and ≥20 µs dwell. |
| 14 anchor_count | 0–8 in plan; piecewise uses **1–8** active anchors. |
| 15 anchor_at_us | Indexed 0–7; first piecewise anchor at 0, later anchors strictly increasing and ≥20 µs apart, within width. |
| 16 anchor_delta_code | Indexed 0–7, signed **−4095..+4095**; resulting duty must be valid. |

A shape has at most **32 compiled points per burst** and **128 total scheduled events**. First event is at least **100 µs** after TIM3 starts; last baseline restore is at most **59 ms**. At most **eight distinct axes** and **32 choices per axis** are accepted, with axis zero varying fastest. The typed Pico protocol caps a shape grid at 64 candidates, but the required trigger/response configuration and **128-record RAM journal make the actual connected ceiling 49 candidates**: one axis can reach 32; a two-axis 7×7 grid can reach 49; three or more axes have lower maxima. The portable core's 500 mathematical candidates are not an operational Board A limit. Exact connected reserve is:

~~~text
configuration records = 12 + staged anchor count + 2×axes + RULE records + response records
required RAM records   = configuration records + 1 campaign + 2×candidates + 1 terminal
required RAM records  ≤ 128
~~~

The planner adds its conservative floor; all candidates must compile. Consequently the practical candidate count is at most floor((128−configuration records−2)/2) in an empty RAM log, and can be much smaller. The connected example's 88 settings were split across six independent COMMIT cases, **not one 88-attempt campaign**. RAM attempts require a valid RULE, an external-SENSE response rule and an explicit reduced-protection acknowledgement. Output is rechecked at RUN, and the flash journal is not consumed by a RAM grid.

The requested parameter example maps to duty/time units: **delta_code −331, pulse_count 3, width_us 198, gap_us 150, delay_us 351, offset_us −60**. For one burst its TIM3-relative apply/restore times are **291/489, 639/837, 987/1185 µs**. A vdip value in millivolts requires a target-specific measured duty→rail transfer function; no such calibration exists. The [offline example](../../board_a_host/examples/shape_campaign_331.json) contains the plan.


### Programmed duty playlists and host editors

The installed connected firmware accepts four CRC-committed waveform table banks of **2–64 12-bit values** each and a CRC-committed program of **1–8 segments**. A segment selects a bank, period **20–10,000 ms**, low/high code within **128–3967**, phase **0–65,535**, hold/linear/nearest interpolation, **1–1500** repetitions and a finite duration; total program duration is at most **30,000 ms**. Board A maps each duty code into the current HRTIM carrier and compare limits, and its 1 ms playback loop updates the value. WAVE_TABLE_BEGIN/SET/COMMIT and PROGRAM_BEGIN/SEG/COMMIT stage a program while outputs are off; RUN_PROGRAM or RUN_PROGRAM_UNWIRED starts a bounded lease. RUN_HRPWM selects a constant duty-code output. These are slow duty profiles, not microsecond TIM3 shots or an analog DAC voltage on LINE. [Connected profile contract](../../board_a_host/docs/CONNECTED_BOARD_A.md#pure-connected-duty-plan), [playback source](waveform/playback.c).

The older V6.1 host suite also has a mathematical waveform editor (including sine, triangle, saw, square, DC, expressions, tables, transforms and playlists), reconstruction, ten recognizers, numerical/adaptive exploration, SQLite experiment storage and a Tk GUI. Its [implementation record](../../board_a_host/docs/IMPLEMENTATION_STATUS.md) describes offline/mock or isolated-fixture evidence. Those tools are useful for planning and analyzing datasets; they do **not** establish live current-image Board A actuation, real-time target recognition or a calibrated rail waveform.

### Analog replay source and linked PMBus preview

The separate [SENSE-to-DAC sample-shape core](fault/SENSE_DAC_REPLAY.md) accepts **2–32** fresh PB13 samples at **1–100 ms** spacing, a signed millivolt adjustment per sample, **1–16** repeats, an effective replay delay up to **5 s**, an inter-repeat interval up to **5 s** and a **100 ms–30 s** lease. It validates the whole capture before any DAC event, faults on stale/late samples and requires the caller to disable PA4 on every terminal state. It is not linked into the installed application, has no PA4 target lead and has no measured loaded voltage.

The [generic PMBus actuator](fault/PMBUS_ACTUATOR.md) and [legacy runtime adapter](fault/PMBUS_RUNTIME.md) remain source-only. This older LINEAR16 path supports PEC-protected VOUT_COMMAND writes and READ_VOUT checks. Its hard software maxima are **5,000 mV setpoint, 1,000 mV step, 50 mV codec/readback tolerance, 1,000 ms settle, 600,000 ms lease, 60,000 ms restore deadline, 16 candidates, 8 points per candidate, 256 repeated attempts and 3 nominal-restore writes**. The **1–50 ms** foreground poll gap belongs only to that unlinked legacy adapter; it is not a PMBus hardware limit. The legacy adapter cannot restore nominal if the CPU stops polling or the bus fails, and regulator readback is not an independent rail probe.

The separate [upstream-method preview](../../board_a_host/docs/DUAL_METHOD_PREVIEW.md) adds two **offline** plan formats. Its PWM-VID compiler uses Kate GA100VFI-style cumulative absolute carrier-period rounding for 1–32 segments, at most **29.999 s** of requested duration, over an arithmetic **83,050–21,250,000 Hz** carrier range. Those are host planner values, not the current Board A period-DMA command limits or a measured LINE bandwidth. It can interpolate requested millivolts only within supplied, measured duty-to-rail endpoints. The [C89 HRTIM period core and DMA adapter](fault/HRTIM_PERIOD_SEQUENCE.md) are linked to the installed image with the guarded staging commands above. Physical RUN remains unavailable.

The PMBus planner uses distinct microsecond and regulator-code units with an MP2888B **GA100-reference** 6.25 mV/code option. The [C89 codec](fault/fi_mp2888b_vid.c) validates target-supplied bounds and encodes VOUT_COMMAND 0x21 with optional PEC; the [finite microsecond core](fault/PMBUS_US_PORT.md) plans commands, bounds callback timing, captures and checks the nominal command, and attempts command restore; the [tick-phase wrapper](fault/PMBUS_TICK_PORT.md) adds a common sub-microsecond phase on a 170 MHz grid. These are linked with a [Board A clock and fail-closed port](fault/PMBUS_BOARD_A_PORT.md) plus the I²C1 source. `FI_PMBUS?` reports `target_profile=0 bus_open=0 run_available=0`; `FI_PMBUS_DRYRUN` uses only synthetic profile data and does not open PA15/PB7. `FI_PMBUS_RUN` returns `FI_PMBUS_NO_TARGET_PROFILE`. There is no verified MP2888B mode/unlock sequence, target wiring, measured bus START or physical rail trace. The [PMBus timing note](../../docs/PMBUS_TIMING.md) separates clock quantization, I²C wire time and unknown regulator rail response: at the MCU's maximum 1 Mbit/s, one VOUT_COMMAND write needs at least **36 µs without PEC or 45 µs with PEC**, before overhead. The 184 ps HRTIM increment applies to PWM edges, not PMBus. An [offline receipt ledger](../../board_a_host/docs/ATTEMPT_RECEIPTS.md) records one-use issuance and ambiguous-result reconciliation for either method; it cannot prove an electrical attempt.

## Logging, diagnostics and control

- **Flash journal:** 64 KiB at 0x08070000–0x0807ffff, **2,048 × 32-byte records**, append-only with CRC and sequence checks. It held **2,028 records / 20 free slots** at the final full readback. Even the smallest new flash-backed campaign needs at least 20 configuration records plus run reserve and is rejected with only 20 free; no flash-backed campaign can presently COMMIT. Flashing the application must preserve this region. Rotation requires an independent archive.
- **RAM campaign journal:** **128 × 32-byte records** for connected shape sweeps, including configuration, campaign, attempts and terminal; reset/power loss erases it. A host should read it before reset. Lost or missing response acquisition cannot be turned into a successful stop.
- **Active FI_DIAG:** disarmed-only raw ADC3 SENSE recording at **10–100 ms**, **2–32 samples**, configurable inclusive raw-code thresholds **0–4095**, at most eight samples per CRC-checked page, four pages. Late polls, ADC failure or invalid output state end the record rather than filling gaps. [Recorder specification](fault/FI_DIAG.md).
- **Host FI_DIAG analysis:** checks ID, page order, counts, time ticks, CRC and raw codes; produces threshold crossings, sample-step events, peak-to-peak, rational mean/variance, recording filters and exact or transition-aligned two-capture regressions. Filtering never alters the immutable source record. [Analysis guide](../../board_a_host/docs/ACTIVE_FI_DIAG.md).
- **Historical passive P1/PAD1:** internal-temperature diagnostic with configurable thresholds, events, waveform statistics, filters and regression is separately verified but **not installed** in the current Board A image. [Passive image record](../../passive/README.md).
- **Host outcome predicates:** external numeric ranges and contiguous sample patterns can be checked **after** an attempt, including 2–64 sample-pattern ranges over externally supplied 2–4096 samples. They are host decisions, not real-time Board A trigger inputs. [Predicate contract](../../board_a_host/docs/HOST_OUTCOME_PREDICATES.md).
- **Transport:** Board A owns live trigger, action, finite search, timeout and on-board log. Pico carries typed USB↔USART3 requests, validates identity/readbacks and provides development interlocks; Board B historically supplied stimulus and independent capture. The [shape planner](../../board_a_host/docs/shape_campaign.md) is offline and does not RUN a board. The [older live microsecond CLI](../../board_a_host/docs/us_campaign.md) hashes reviewed **local candidate files**, not installed bytes, and currently cannot pass its required Board B UART gate.

## Simulation and qualification catalogue

| Evidence set | Exercised | Does not prove |
| --- | --- | --- |
| [35 Python rig scenarios](../../qualification/simulations/README.md#scenarios) | Deterministic Pico/Board B/target-emulator traces for trigger, shape, sweep and outcome decisions. Python 3.9/3.15 seed-1701 reports are byte-identical. | Their 1 ns timestamp grid and synthetic rail millivolts are arithmetic, not hardware resolution or calibration. |
| [14 C89 role simulations](fault/simulation/README.md) | SIM01–SIM14 cover overlapping/missing PWM patterns, wrong period, signed shifts, SENSE stop/exhaustion, cancel and finite grid order under sanitizers. | They do not execute STM32 registers, UART parser, switches or physical LINE. |
| [Shape differential fuzz](../../qualification/development-20261212/SHAPE_DIFFERENTIAL_FUZZ.md) | **912** C-versus-independent-Python cases: 460 accepted and 452 rejected, with matching events/codes. | Does not measure an output pin. |
| [TIM3 schedule property cases](../../qualification/development-20261212/SOFTWARE_QUALITY.md) | **10,000** seeded native sanitizer cases compare event arithmetic with an oracle. | Does not measure timer IRQ delay or electrical jitter. |
| [Pico native bridge tests](../../qualification/development-20261212/SOFTWARE_QUALITY.md) | **54** scenario groups plus **5,000** malformed chunks under sanitizers for the optional bridge. | Does not make Pico GPIO/ADC an independent calibrated scope. |
| [Previous shape-image COMMIT regression](../../qualification/development-20261212/shape-grid-commit-regression-py39.json) | Six no-output cases, 88 candidate settings, all 16 field types, 738 requests, full Board A flash readback and same-boot stack painting on the preceding image. | It does not qualify the current live-port binary or a LINE/rail waveform. |
| [Installed full-flash readback](../../qualification/timing-20261212/board-a-final-validation.json) | Exact 132,100-byte application prefix, 2,028-record journal preserved, final 512 KiB image byte-identical to immediate postflash. | No period DMA output or PMBus wire transaction was executed. |
| [Installed no-output timing preview](../../qualification/timing-20261212/physical-timing-py39.json) | Two period COMMITs including the 1,024-period maximum, DWT preparation cycles, three-event synthetic PMBus dry run, safe status and unchanged flash counts; repeated under Python 3.15. | COMMIT time does not measure active trigger-to-LINE latency. |
| [Installed Pico input snapshots](../../qualification/timing-20261212/physical-observer-snapshot-py39.json) | Full-buffer 150 and 75 MHz digital captures without DMA/FIFO errors, no Board A output start, safe status and unchanged flash counts; repeated under Python 3.15. | GP10/PA9 level mismatch blocks gate-triggered capture; sample grid and target rail are uncalibrated. |
| [Installed RAM shape-grid COMMIT](../../qualification/timing-20261212/physical-shape-grid-final.json) | Four admitted candidate settings, no output start, safe final status and unchanged flash counts. | No shape RUN, LINE waveform or target response. |
| [Older targetless physical captures](../../qualification/development-20261212/) | Earlier Board A images exercised PWM patterns, follower/shift, finite actions, SENSE response and Board B digital capture. | Cannot transfer to the current binary, a different switch route or a connected target rail. |

The **35 named synthetic scenarios**, grouped for quick navigation, are:

| Group | Scenario names and decision exercised |
| --- | --- |
| Mixed and staged trigger | mixed_pattern_found, staged_mixed_found, later_event_alignment_found, overlapping_preamble_later_match, pwm_high_period_ramp_found, geometric_late_match_found, staged_geometric_duty_response_found — finite matches and later aligned evidence. |
| Trigger rejection and freshness | missing_cycle_timeout, near_period_timeout, missing_event_timeout, staged_noise_timeout, sixteen_cycle_gap_timeout, stale_sense_gap_timeout, pwm_duty_run_sample_gap_timeout, staged_geometric_wrong_period_exhausted, staged_geometric_stale_sense_exhausted — missing, near, noisy or stale observations must not fire. |
| Duty ratio | pwm_duty_exact_ratio_event_found, pwm_duty_run_event_found — exact ratio and consecutive synthetic-cycle model. The installed RULE duty run instead samples at about 1 ms. |
| Shape and axis search | sense_run_biphasic, signed_offset_target_response, staircase_sweep_external_stop, width_gap_window_found, interval_count_window_found, negative_offset_amplitude_window_found, eight_axis_biphasic_search_found — timing, signed amplitude, width, gap, count, interval and shape. The 256-candidate eight-axis model is host-only, beyond connected Board A's ≤49 admitted candidates. |
| Outcome and finite termination | malformed_response_then_found, bounded_exhaustion, sense_fall_reset, triangle_overstress_reset, external_reset_condition_stops_scan, rail_pattern_without_outcome_rejected, missing_external_field_aborts, board_b_capture_loss_aborts, cancel_after_one_attempt, time_budget_after_one_attempt — independent outcome class, evidence integrity, cancel, timeout and exhaustion. |

The [software quality record](../../qualification/development-20261212/SOFTWARE_QUALITY.md) logs Ruff, Pylint E/F, Bandit, Python-3.9-targeted mypy, Python 3.9/3.15 syntax and tests, native ASan/UBSan, ARM C89/C11 builds, Clang Format, Clang Tidy and Cppcheck **for the stated source sets**. At that checkpoint root pytest passed **372** cases on each interpreter, plus 100 reported Python 3.15 subtests; isolated passive checks passed **91** on each. A full clang-format check on the large Pico bridge test file timed out; edited production bridge ranges were formatted. These gates do not constitute a guideline-by-guideline MISRA C certification or physical qualification.

## What Board A cannot presently claim

1. **A voltage dip or rise in a new MCU rail.** LINE changes PWM duty only. PA4 has no target lead and is not a power output. PMBus has no target regulator/cable/profile. A target with no controllable regulator input needs a separately rated and characterized rail-injection stage.
2. **Known trigger-to-LINE or target-rail latency for the installed image.** A 184 ps HRTIM step, 5.88 ns capture tick and 1 µs TIM3 grid are distinct from end-to-end delay, jitter and regulator settling.
3. **Independent current-image active waveform verification.** Board B is UART-silent. Pico's new input-only PIO observer completed full-buffer idle captures, but GP10 reads low while Board A reports PA9 high, so no valid gate-to-LINE trace was taken. The Pico digital sampler does not measure a target rail.
4. **Continuous arbitrary analog or protocol recognition.** The installed RULE engine samples at about 1 ms; its dedicated PWM sequence matcher handles at most 16 captured cycles. It has no target protocol-byte decoder or arbitrary analog template classifier.
5. **Current-image active RUN stability, loaded PA4 accuracy, unattended target search or MISRA certification.** The installed image has exact full-flash readback, no-output COMMIT timing, PMBus dry run and passive capture evidence. RUN timing/stack use, switched-route electrical isolation and a real target's safe envelope need their own measurements.
6. **PC control through Board A runtime USB CDC.** The MCU supports USB and the board socket can power/boot it, but the installed command interface is USART3.

A target integration needs the regulator part and control mode, allowed rail voltage/current/timing envelope, accessible PWM/analog/PMBus lead, independent rail probe, event/reset input and an externally verifiable outcome. The [target-interface decision](../../board_a_host/docs/FAULT_INJECTION_INTERFACE.md) explains the wiring choices. Until those are characterized, the numbers above are **firmware admission limits and targetless observations**, not an allowed injection envelope for a new MCU.
