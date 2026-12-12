# Board A feature and qualification status

12 December 2026. Board A is the **WeAct Studio STM32G474 Core Board (Long),
STM32G474CEU6**, on the HRTIM PWM-VID V4.3 fixture. The connected Pico 2 W and
second WeAct board are development instruments. The four switches are right.
No target MCU or target regulator rail is connected.

For numerical bounds, probe routing, historical latency and simulation scope,
see the [Board A firmware capability reference](board-a/firmware/README.md).

## Available in the installed Board A image

The installed optional development image is the
[132,100-byte combined low-latency C89 build](qualification/timing-20261212/board-a-low-latency-gated.bin),
SHA-256 `36b8c40be48e93c8395d9084972b00fe854f4e24c201e134e515505735c38e28`.
Its [independent final full ST-LINK readback](qualification/timing-20261212/board-a-final-validation.json)
matches the immediate postflash image byte for byte and preserves all 2,028
existing journal records. The Pico 2 W runs the
[319,488-byte shape-enabled observer bridge](qualification/timing-20261212/pico2-shape-on-observer.uf2),
SHA-256 `705d7ecb7ae84e5f2e88acc895cc1fba0bf23d6d91ad56418d878e0c1ada4bd4`,
programmed and `picotool` verified on the exact RP2350 A2 chip.

| Function | Current status and bound |
| --- | --- |
| Passive diagnostics | The standalone P1 internal-temperature PAD1 reader has configurable raw-code thresholds, event crossings, waveform statistics, recording filters and regression reports. Its isolated offline verification passes. The active image also has a disarmed SENSE recorder (`FI_DIAG`) with 2–32 raw samples at 10–100 ms intervals, code thresholds, CRC-paged readback, and offline filtered/regression analysis. These are stored-sample analyses, not a high-speed target-rail oscilloscope. |
| Trigger recognition | Board A evaluates up to 32 Boolean nodes in eight ordered stages from sampled PWM-IN high/period/duty, SENSE, PA10/COMP2/TIM4 event bits and elapsed time. Range, rise/fall, run, AND/OR/NOT and a separate 16-cycle PWM pattern matcher are available. RULE observations occur at roughly 1 ms cadence; protocol-byte decoding and arbitrary high-rate analog templates are not present. The PWM duty ratio range/run nodes are installed but have not had positive physical trigger tests on this image. |
| PWM fault action | LINE HRTIM duty-code output has rectangle, ramp, triangle and piecewise TIM3 plans with signed duty change/offset, delay, pulse width/count/gap, bursts and finite anchors. The first event is at least 100 µs after guarded handoff, the last at most 59 ms, with a 100–1000 ms lease. Duty code is not rail millivolts. A four-candidate RAM shape-grid COMMIT passed with output off on this image; its LINE output has not been measured. |
| Search and stop | All 16 shape fields can be varied across at most eight finite axes per grid. Required RULE/response settings and the 128-record RAM journal cap an admitted grid at 49 candidates, often fewer. An external SENSE response rule can stop a campaign when fresh post-action evidence matches. Board A owns trigger, action, logging and stopping; the host sends the plan and reads evidence. The preceding image had COMMIT checks across all 16 fields; the current image passed a four-candidate RAM COMMIT. No current-image RUN occurred. |
| Host control | The [strict JSON CLI](board_a_host/docs/us_campaign.md) validates all candidates, pins local reviewed files, requires the identified Pico and a powered, passive Board B on this rig, and reserves a report plus JSONL intent/reply journal before live use. Its [example](board_a_host/examples/us_campaign_331.json) contains the requested `−331`, `3 × 198 µs`, `150 µs`, `351 µs`, `−60 µs` values. It has not been run live. |
| Carrier-period preview | `FI_PERIOD_BEGIN`, indexed `STEP`, `COMMIT` and status stage a finite C89 HRTIM Timer A/DMA1 Channel 4 sequence with output off. COMMIT now scans the complete plan before arming, keeping the interrupt-masked arm checks constant-size. Current-image physical DWT readings were **4,834 cycles / 28.4 µs** for two steps and **38,242 cycles / 225.0 µs** for the 32-step, 1,024-period maximum. The image reports `run_available=0` and refuses `FI_PERIOD_RUN_UNWIRED` until the first/last DMA period and LINE handback are independently measured. |
| PMBus preview | The microsecond planner, 170 MHz DWT/SysTick clock, target port guard and I²C1 source are linked into Board A. Approved command frames are prepared before scheduled writes; the short clock path avoids 64-bit arithmetic. `FI_PMBUS?` and `FI_PMBUS_DRYRUN` report a synthetic no-bus plan; `FI_PMBUS_RUN` refuses without a target profile. No PA15/PB7 target cable or verified MP2888B mode is present. |
| Pico passive observer | The input-only GP10/GP11 PIO/DMA observer completed maximum 150 MHz (1,048,512 samples) and 75 MHz (1,048,576 samples) idle snapshots without DMA/FIFO errors. It keeps the first 16,384 transitions indexed, exposes the raw buffer, and analyzes in bounded steps. Board A reports PA9 high while Pico GP10 reads low, so gate-triggered capture and current-image gate-to-LINE latency remain unverified. Pico is a development instrument, not an actuation dependency. |

The preceding shape-grid image passed six [no-output shape-grid COMMIT cases](qualification/development-20261212/shape-grid-commit-regression-py39.json):
88 prevalidated candidate settings, all 16 field types varied, 738 decoded Pico
USB requests with no output-start command, safe final status and an unchanged
full-flash readback. The installed image passed [Python 3.9](qualification/timing-20261212/physical-timing-py39.json)
and [Python 3.15](qualification/timing-20261212/physical-timing-py315.json)
no-output checks: two-step and maximum 32-step/1,024-period plans committed,
PMBus dry run reported three synthetic events with bus closed, and Board A
stayed safe with the 2,028-record journal unchanged. The Pico completed
[full-buffer input snapshots](qualification/timing-20261212/physical-observer-snapshot-py39.json)
at both supported rates without DMA/FIFO errors. There were zero Board A
output-start requests.
Earlier reviewed images passed positive targetless PWM
actions and response sweeps, but those results do not prove the installed
image's electrical trigger-to-LINE latency or a target rail voltage. See the
[software and physical evidence](qualification/timing-20261212/README.md).
The [current four-candidate RAM shape-grid COMMIT](qualification/timing-20261212/physical-shape-grid-final.json)
also passed with no output start, safe final status and unchanged journal
counts. The [final full ST-LINK readback](qualification/timing-20261212/board-a-final-validation.json)
after both checks was byte-identical to the immediate postflash image.
Independent review also produced [three source safety corrections](qualification/development-20261212/BOARD_A_SOURCE_SAFETY_FIXES.md)
to rule reconfiguration, committed carrier limits and `LIM` input validation.
The installed shape-grid image includes those corrections.
The 64 KiB flash journal has only 20 free records, so new flash-backed campaign
COMMIT/RUN is blocked until an independently archived rotation; RAM campaigns
retain their own admission path. The SENSE/DUMMY comparator trip selectors
initialize disabled and must be configured before they provide a hardware
trip. STOP ends Board A takeover and hands LINE back to PWM-IN pass-through;
it does not force the LINE terminal low.

## Source work awaiting physical qualification

| Function | Status and next gate |
| --- | --- |
| Multi-point LINE shapes and finite grid | The [Board A connected grid](board-a/firmware/fault/CONNECTED_SHAPE_GRID.md) remains in the combined installed image. It compiles rectangle, ramp, triangle and piecewise duty-code shapes and binds all 16 field types to a guarded RAM campaign with at most eight axes per grid. It prevalidates every Cartesian candidate, logs base/axes/RULE/response settings, caches the next candidate before trigger arm, and stops on a guarded external SENSE response or finite exhaustion. The installed Pico retains the typed shape bridge; the [Python planner](board_a_host/docs/shape_campaign.md) checks the exact saved journal. C89/C11 Arm builds, native sanitizers, host Python 3.9/3.15 tests, six physical COMMIT-only cases on the previous image and one four-candidate current-image COMMIT pass. Current-image active timing, LINE capture and positive trigger/action tests remain pending; Board B is UART-silent and the Pico gate lead reads low while Board A reports PA9 high. |
| PMBus/I²C regulator control | The portable [finite actuator](board-a/firmware/fault/PMBUS_ACTUATOR.md) and [foreground runtime](board-a/firmware/fault/PMBUS_RUNTIME.md) have bounded setpoint, logging, guard, polling, cancellation and verified nominal-restore tests. No regulator part, PMBus address/exponent, target rail envelope or physical cable is specified. There is no live Board A PMBus RUN command. |
| Upstream PWM-VID carrier sequence | The offline [host compiler](board_a_host/docs/DUAL_METHOD_PREVIEW.md) still accepts at most 32 requested steps and 29.999 s, but the installed [C89 Board A preview](board-a/firmware/fault/HRTIM_PERIOD_SEQUENCE.md) admits only at most 1,024 carrier periods and 8 ms. It includes a real STM32G474 HRTIM/DMA adapter and no-output upload/compile commands. Physical RUN is gated off; there is no measured first/last period, calibrated duty-to-rail profile or target measurement. |
| Upstream MP2888B GA100-reference PMBus sequence | The [microsecond timeline](board_a_host/docs/DUAL_METHOD_PREVIEW.md), [C89 codec](board-a/firmware/fault/fi_mp2888b_vid.h), [finite executor](board-a/firmware/fault/PMBUS_US_PORT.md), [tick wrapper](board-a/firmware/fault/PMBUS_TICK_PORT.md), Board A 170 MHz clock/port and I²C1 source are linked for an unwired dry run. Requested picosecond phase rounds later to about 5.88 ns ticks; command widths/gaps remain whole microseconds, and this is not on-wire or rail timing. `FI_PMBUS_RUN` refuses. No target wiring, verified MP2888B mode or independent rail probe exists. |
| Durable attempt records | The [offline receipt ledger](board_a_host/docs/ATTEMPT_RECEIPTS.md) binds one-use attempts to exact source and plan identities and holds uncertain issues for read-only reconciliation. It has no live device issuer or authenticated physical receipt source. |
| PA4 DAC control and SENSE→DAC replay | The installed Board A image contains finite PA4 DAC control campaigns; earlier internal ADC readbacks checked three commanded levels. A new [bounded replay core](board-a/firmware/fault/SENSE_DAC_REPLAY.md) captures SENSE, converts its external-voltage estimate, applies signed sample shapes and schedules finite PA4 DAC codes. It is source-only, has no target lead, and requires Board A peripheral integration and loaded-output qualification. |
| No controllable regulator input | Board A cannot create a controlled supply-rail dip or rise through firmware alone; a target regulator control input or additional characterized hardware is required. |

Board B's last installed image is a verified strict-C89 WeAct target simulator,
but it currently times out on the Pico UART. The
[two-hour bounded watcher](qualification/development-20261212/unattended-rule-tim3-20261212T100829Z-2315673f.json)
ended after 40 read-only Board B UART timeouts and ran no LINE-driving case.
The latest Pico and Board A development checks still find Board B silent.

The firmware has strict C89/C11 builds, sanitizer tests, formatting and static
analysis evidence. The installed link map places 28,616 bytes in
CCM and leaves 17,564 bytes of ordinary SRAM between `_enoinit` and
`_estack`, 11,420 bytes beyond the 6,144-byte linker reserve. DMA-accessed
capture and period-sequence buffers remain in ordinary SRAM. The previous
shape-grid image's same-boot ST-LINK SRAM painting after COMMIT found at least
1,676 untouched bytes; current-image active-RUN stack and timing remain
unmeasured.
It does **not** have a guideline-by-guideline MISRA C compliance assessment,
calibrated rail transfer function or target-connected safety qualification.
