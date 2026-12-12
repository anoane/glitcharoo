# Historical Board A V7.8 project status — 2026-12-11

> This historical report describes the V7.8 run and its then-current deployment.
> On December 12 the passive diagnostic was installed and recorded in the
> [passive bench log](passive/BENCH.md). Later December 12 development runs
> installed a later 54,800-byte `weact_stm32g474ceu6_fi_dev` image on
> Board A (SHA-256
> `0bd6663f5ef3246d1ea59a4c5001042934a824a23804c01cffdc6c209a7a9bee`),
> a new Pico 2 bridge, and the Board B target-response emulator. A bounded
> Board A search stopped on the second simulated SENSE response, five repeat
> cycles passed, PWM period match/reject cases passed, and Board B captured
> both a finite LINE campaign and combined PWM-IN trigger to LINE action.
> The final Board A readback retained 1,415 CRC-valid
> journal records. Both boards returned
> off/passive after the connected tests. These newer runs do not change the
> V7.8 percentages below.
> This image was subsequently replaced. See the [current review](REVIEW.md) and
> [development evidence](qualification/development-20261212/) for the installed state.

## Reading the percentages

**Overall: about 42% complete against the requested Board A-only fault-injection
platform.** This is an engineering estimate of delivered and qualified
capability, not a test pass rate or a safety certification. A physical target
rail and outcome reader are still absent, so successful target fault injection
is **0% qualified**. The implementation goal later resumed; this table is
retained as the historical V7.8 estimate. Moving V7.8 into this standalone
project was complete at that snapshot.

The weighted estimate is explicit so it can be revised as the target design
becomes known:

| Phase | Weight | Completion | Status in one sentence |
| --- | ---: | ---: | --- |
| V4.3 hardware and signal mapping | 5% | **65%** | Board and endpoints are identified; the historical SW3/SW4 contact ambiguity is unresolved. |
| Board A safety and bounded output | 10% | **75%** | Leases, STOP, comparator trips, validation and passive cleanup work on this bench; target rail recovery is untested. |
| PWM-IN → LINE control | 15% | **65%** | Stable-source edge following, signed high-time shift, finite trains and sweeps work; live changing-duty copy and arbitrary timing remain. |
| SENSE → DAC and PA4 analog control | 15% | **40%** | Sampled/internal PA4 output, pulse and point shapes work; no target lead, load or analog waveform qualification exists. |
| PMBus/I²C and other regulator interfaces | 10% | **20%** | C89 codec and host-tested I²C1 register driver exist; V7.8 has no linked live PMBus mode or regulator profile. |
| Triggers, search and logging | 10% | **55%** | SENSE/PWM crossings, finite Board A sweeps and CRC journal work; arbitrary patterns and external outcome stops do not. |
| Target rail and outcome qualification | 20% | **0%** | No target regulator, target rail probe or target-MCU result signal was connected. |
| Direct Board A configuration/log transport | 5% | **10%** | Board A executes autonomously after setup, but this runtime is configured through the Pico bridge over USART3. |
| Code quality and portability | 10% | **70%** | Strict gates pass for the C89 core and Python 3.9/3.15 host; connected runtime is GNU C11 and MISRA is unassessed. |
| **Weighted total** | **100%** | **41.5%, rounded to 42%** | A substantial bench controller, with target-facing integration still open. |

## What was deployed at the V7.8 snapshot

Board A ran the V7.8 STM32G474 image. Its 52,872-byte binary SHA-256
`79b1adaf996323972bace94b32a9b832e8508b4b62263682e997b272ae6fad31`
matched an independent ST-LINK code readback. The identified Pico 2 ran the
V7.8 development bridge; Board B was a source and independent LINE recorder.
The last [live readback](qualification/results/v78-final-safe-readback.json)
showed Board A disarmed with LINE and PA4 off, no fault, PA9/PA10 high; Board B
was high impedance with its source lease inactive. The flash journal had 834
valid records and 1,214 free slots. See the [full V7.8 physical report](qualification/V78_QUALIFICATION.md).
The copied Board B development source builds and its host checks pass, but
its rebuilt app hash differs from the earlier reported installed Board B
hash. Board B was not reprogrammed during the project move.

### Historical progression

| Stage | What was delivered and checked | Current interpretation |
| --- | --- | --- |
| Original V2 and V4.3 board | The existing PWM-VID path was functional with the user's unchanged wiring. An all-right V2 G/H rerun passed **26/26**; the first run was 25/26 because X32 had one intermittent pre-trigger period outlier. | Useful electrical baseline, not proof of the switch contacts or a target rail. All-right report (historical sibling: `unattended-2026-12-10/ARMG_RUN_REPORT.md`) |
| Fixed-SAFE V6.1 test selection | With an earlier right/right/left/right declaration, **38/41** selected tests passed and three failed. Later resistance readings with signal cables attached left SW3 isolation and SW4 routing unresolved. | Those failures and the earlier 3.15 V LINE observation are retained; they are not erased by later firmware passes. Run report (historical sibling: `unattended-2026-12-10/RUN_REPORT.md`) |
| Two-hour all-right endurance run | The replacement run completed 100 cycles and 5,958.815 seconds: **82.8%** of the planned 7,200 seconds. It included 100 Board A HRTIM windows, 20 playlists, ten Board B source windows and ten DAC programs. Every completed cycle had safe before/after readback. | Paused at the operator's request; it is not a completed two-hour acceptance. The first attempt stopped after 11 cycles on the Pico session budget, which the replacement controller mitigated with periodic verified Pico refreshes. Soak report (historical sibling: `unattended-2026-12-10/ARMG_RUN_REPORT.md`) |
| V6.1–V6.6 | Connected command path, stable PWM capture, sampled SENSE→PA4 behavior, finite PA4 actions and append-only flash journal were added. | Core controls exist, but PA4 has no target wire. |
| V6.7–V7.0 | LINE duty campaigns, multi-point PA4/LINE shapes, indexed point/time axes and STOP during cooldown were exercised. | Board A owns bounded campaign execution. V6.8 (historical sibling: `unattended-2026-12-10/V68_QUALIFICATION.md`), V6.9 (historical sibling: `unattended-2026-12-10/V69_QUALIFICATION.md`), V7.0 (historical sibling: `unattended-2026-12-10/V70_QUALIFICATION.md`) |
| V7.1–V7.4 | SENSE crossing per attempt and PWM-IN high-time crossing were physically exercised with safe timeout behavior; Board B added high-resolution edge capture. | Useful trigger primitives; general multi-signal pattern recognition remains unconnected. V7.1 (historical sibling: `unattended-2026-12-10/V71_QUALIFICATION.md`), V7.2 (historical sibling: `unattended-2026-12-10/V72_QUALIFICATION.md`), V7.4 (historical sibling: `unattended-2026-12-10/V74_QUALIFICATION.md`) |
| V7.5 | HRTIM followed stable PWM-IN rising edges and applied signed high-time shifts. Board B paired about 67,500 edges per run, with zero missing/extra pairs in the final seven measurements. | A stable-source edge follower, not arbitrary 1:1 changing-duty reproduction. Qualification (historical sibling: `unattended-2026-12-10/V75_QUALIFICATION.md`) |
| V7.6–V7.7 | Finite shift trains with delay, width, interval, count and lease were measured; V7.7 added five flash records per train and STOP abort logging. | Timing windows are selected by a 1 ms scheduler; edges inside a window use HRTIM. V7.6 (historical sibling: `unattended-2026-12-10/V76_QUALIFICATION.md`), V7.7 (historical sibling: `unattended-2026-12-10/V77_QUALIFICATION.md`) |
| V7.8 | Board A ran a bounded six-axis/64-candidate train sweep and stopped on its own SENSE range check. One condition was found after one attempt; another exhausted two. ±400-count trains measured +73.580/−73.884 ns averaged changes against ±73.529 ns requested. | Fully exercised for these targetless bench cases, not a target voltage glitch or external-condition search. [Qualification](qualification/V78_QUALIFICATION.md) |

## Requested capability, item by item

Percentages below are estimates toward the **requested end-state of Board A
driving and observing an actual target**, so a passing narrow bench case can
still have a low percentage.

| Item | Completion | Delivered now / remaining boundary |
| --- | ---: | --- |
| Exact device identity and firmware provenance | **100%** | ST-LINK, Pico 2 and Board A image are identified; readback and release hashes match. The unrelated ESP32-S3 was ignored. |
| V4.3 switch/contact map | **55%** | Functional all-right runs exist. A11–E27 continuity and SW4 terminal interpretation were not isolated from connected signal cables; direct contact verification remains open. |
| HRTIM LINE arm, passive return and lease | **85%** | Bench output, STOP and timeout return to passive state passed; target wiring and power-loss behavior remain. |
| Comparator/SENSE protections and fail-closed paths | **75%** | Fault and capture errors end Board A attempts; target rail protection and nominal restore are unqualified. |
| Stable PWM-IN snapshot to LINE carrier | **85%** | Approximately 675 kHz connected output was measured; capture and replay assume a stable source. |
| PWM-IN edge-following sync and signed high-time offset | **80%** | Stable-source one-to-one pairing and ±count tuning were measured at 5.88 ns per-edge timer resolution. The fixed sync bias remains and a deliberately missing falling edge has not been isolated physically. |
| Arbitrarily changing-duty 1:1 PWM-IN copy | **0%** | No cycle-by-cycle duty tracking is implemented in the connected V7.8 image. |
| Delay, width, interval, count and lease for PWM trains | **80%** | Finite validated trains run and log. Window boundaries use a 1 ms scheduler; arbitrary sub-ms placement is absent. |
| Voltage-up/down shapes on LINE PWM | **50%** | Signed high-time shifts and older 32-point duty-code shapes exist as separate modes. They are not yet one arbitrary per-edge shape engine. |
| PA4 DAC voltage output | **70%** | Internal ADC readback of finite pulse and point shapes passed; no external load/target calibration. |
| SENSE → DAC replay | **40%** | Bounded sampled conversion exists. Continuous phase-aligned analog 1:1 copy, adjustable offset/shape under target load and external readback remain. |
| PMBus codec (LINEAR16/PEC) | **85%** | Portable C89 codec is host-tested; regulator-specific commands are absent. |
| PA15/PB7 I²C1 electrical driver | **50%** | Host register-model tests and ARM compile pass. It is not linked into V7.8 or measured on a physical bus. |
| Live target PMBus mode | **0%** | Requires rerouted PA15/PB7 leads, target bus levels/pull-ups, a regulator profile and live readback/restore test. |
| Target with no controllable regulator input | **0%** | Board A's LINE and PA4 cannot directly sink or inject an arbitrary supply rail; a separately rated and measured rail stage would be needed. |
| SENSE threshold/crossing trigger | **80%** | Board A physically detected crossings and timed out safely when absent. |
| PWM-IN high-time trigger | **80%** | Board A processed hundreds of thousands of input periods with zero capture loss in the measured case. |
| General pattern recognition across available probes | **15%** | A bounded portable pattern matcher is host-tested; it is not wired into the live trigger engine. |
| Fully custom hardware-timed trigger to output | **20%** | Some input capture and HRTIM edge following exist; general event-to-glitch timing with calibrated sub-ms delay is not implemented. |
| Board A-resident sweep/search | **65%** | V7.8 prevalidates up to six unique train axes and 64 candidates, cooldown, SENSE range stop and exhaustion. It does not sweep every actuator mode or use an external target condition. |
| Attempt logging and power-failure audit | **80%** | 834 sequential CRC-valid 32-byte records preserve earlier attempts; interrupted runs are visible but not resumed. A target-level power-loss recovery test is still open. |
| Pico 2/Board B independent debug measurement | **85%** | Stable LINE edges and timing were independently recorded, including 67k-pair V7.8 probes with no capture loss. Pico/Board B are development instruments only. |
| Actual target rail waveform and MCU outcome | **0%** | Neither was wired or observed in the V7.8 campaign. |
| Direct PC ↔ Board A runtime control | **10%** | Existing USART3 supports the current Pico bridge; the earlier direct-UART adapter is unqualified and its client identity gate is not updated for V7.8. USB data pins exist, but this image has no USB CDC interface. |
| Portable C89 and strict C warnings | **85%** | Seventeen host sanitizer binaries, ARM C89 compile, clang-format, selected clang-tidy and Cppcheck pass for the portable core. |
| Connected runtime C89/MISRA-C | **15%** | It builds with warnings as errors and selected static gates; the runtime uses GNU C11 and has no whole-program MISRA review. |
| Python 3.9/3.15 host compatibility | **85%** | The packaged 178 host tests pass under both actual interpreters, plus 97 reported 3.15 subtests. This is measured compatibility for the exercised source, not a proof over all inputs. |
| Clean V7.8 project/release organization | **100%** | Source, dependencies, release images and evidence now live under this folder; the old demotest path is a symlink. A standalone rebuild hashes identically to the deployed image. |

## The next technical boundaries when work resumes

1. Define the actual target regulator's PWM-VID, analog or PMBus input,
   electrical limits, return path, rail probe and outcome signal. A future
   target run cannot be called successful until those are observed.
2. Resolve the historical SW3/SW4 contact ambiguity with an isolated
   measurement before making claims about switch isolation. The earlier
   fixed-SAFE 38/41 result and 3.15 V LINE observation remain recorded.
3. Implement a Board A-resident trigger-to-output engine for changing-duty
   PWM replay, arbitrary shapes and calibrated timing, then verify every edge
   and waveform with Pico 2/Board B before moving to the target.
4. Bring PA4 and PMBus modes through target-specific wiring, profiles,
   readback and nominal restore. PMBus needs PA15/PB7 leads and a shared
   return; PA4 needs a voltage-control input and ground lead.
5. Add a direct Board A control/log path, an external outcome reader and
   target-level fail-safe recovery. These are needed for a truly independent
   Board A-only campaign.
