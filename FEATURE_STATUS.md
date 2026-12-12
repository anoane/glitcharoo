# Board A feature and qualification status

12 December 2026. Board A is the **WeAct Studio STM32G474 Core Board (Long),
STM32G474CEU6**, on the HRTIM PWM-VID V4.3 fixture. The connected Pico 2 W and
second WeAct board are development instruments. The four switches are right.
No target MCU or target regulator rail is connected.

For numerical bounds, probe routing, historical latency and simulation scope,
see the [Board A firmware capability reference](board-a/firmware/README.md).

## Available in the installed Board A image

The installed optional development image is the
[100,680-byte connected shape-grid C89 build](qualification/development-20261212/board-a-connected-shape-grid-c89-source-only.bin),
SHA-256 `3cc327a2ef62e964bd0477721fc3c5caabd102572b262ee59033cde61a484aa6`.
Its [final full ST-LINK readback](qualification/development-20261212/board-a-shape-grid-final-validation.json)
matches the image and preserves all 2,028 existing journal records byte for
byte. The Pico 2 W runs the
[303,616-byte typed shape bridge](qualification/development-20261212/pico2-shape-grid-source-candidate.uf2),
SHA-256 `0a1c23f3e71304ab34b78b0ad20fcedbbbb32d463d3141dac58dd995fd52c5f1`,
programmed and verified on the exact RP2350 A2 chip.

| Function | Current status and bound |
| --- | --- |
| Passive diagnostics | The standalone P1 internal-temperature PAD1 reader has configurable raw-code thresholds, event crossings, waveform statistics, recording filters and regression reports. Its isolated offline verification passes. The active image also has a disarmed SENSE recorder (`FI_DIAG`) with 2–32 raw samples at 10–100 ms intervals, code thresholds, CRC-paged readback, and offline filtered/regression analysis. These are stored-sample analyses, not a high-speed target-rail oscilloscope. |
| Trigger recognition | Board A evaluates up to 32 Boolean nodes in eight ordered stages from sampled PWM-IN high/period/duty, SENSE, PA10/COMP2/TIM4 event bits and elapsed time. Range, rise/fall, run, AND/OR/NOT and a separate 16-cycle PWM pattern matcher are available. RULE observations occur at roughly 1 ms cadence; protocol-byte decoding and arbitrary high-rate analog templates are not present. The PWM duty ratio range/run nodes are installed but have not had positive physical trigger tests on this image. |
| PWM fault action | LINE HRTIM duty-code output has rectangle, ramp, triangle and piecewise TIM3 plans with signed duty change/offset, delay, pulse width/count/gap, bursts and finite anchors. The first event is at least 100 µs after guarded handoff, the last at most 59 ms, with a 100–1000 ms lease. Duty code is not rail millivolts. These plans have passed no-output COMMIT checks on this image; their LINE output has not been measured. |
| Search and stop | All 16 shape fields can be varied across at most eight finite axes per grid. Required RULE/response settings and the 128-record RAM journal cap an admitted grid at 49 candidates, often fewer. An external SENSE response rule can stop a campaign when fresh post-action evidence matches. Board A owns trigger, action, logging and stopping; the host sends the plan and reads evidence. Physical COMMIT checks covered all 16 varying fields, but no current-image RUN occurred. |
| Host control | The [strict JSON CLI](board_a_host/docs/us_campaign.md) validates all candidates, pins local reviewed files, requires the identified Pico and a powered, passive Board B on this rig, and reserves a report plus JSONL intent/reply journal before live use. Its [example](board_a_host/examples/us_campaign_331.json) contains the requested `−331`, `3 × 198 µs`, `150 µs`, `351 µs`, `−60 µs` values. It has not been run live. |

The current image passed six [no-output shape-grid COMMIT cases](qualification/development-20261212/shape-grid-commit-regression-py39.json):
88 prevalidated candidate settings, all 16 field types varied, 738 decoded Pico
USB requests with no output-start command, safe final status and an unchanged
full-flash readback. Earlier reviewed images passed positive targetless PWM
actions and response sweeps, but those results do not prove the installed
image's electrical trigger-to-LINE latency or a target rail voltage. See the
[software and physical evidence](qualification/development-20261212/SOFTWARE_QUALITY.md).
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
| Multi-point LINE shapes and finite grid | The latest opt-in [Board A connected grid](board-a/firmware/fault/CONNECTED_SHAPE_GRID.md) is installed. It compiles rectangle, ramp, triangle and piecewise duty-code shapes and binds all 16 field types to a guarded RAM campaign with at most eight axes per grid. It prevalidates every Cartesian candidate, logs base/axes/RULE/response settings, caches the next candidate before trigger arm, and stops on a guarded external SENSE response or finite exhaustion. The [Pico typed bridge](qualification/development-20261212/pico2-shape-grid-source-candidate.md) stages and reads back all fields; the [Python planner](board_a_host/docs/shape_campaign.md) checks the exact saved journal. C89/C11 Arm builds, native sanitizers, host Python 3.9/3.15 tests, independent source review and six physical COMMIT-only cases pass. New physical timing, LINE capture and positive trigger/action tests are pending a working Board B observer. |
| PMBus/I²C regulator control | The portable [finite actuator](board-a/firmware/fault/PMBUS_ACTUATOR.md) and [foreground runtime](board-a/firmware/fault/PMBUS_RUNTIME.md) have bounded setpoint, logging, guard, polling, cancellation and verified nominal-restore tests. No regulator part, PMBus address/exponent, target rail envelope or physical cable is specified. There is no live Board A PMBus RUN command. |
| Upstream PWM-VID carrier sequence | A [host compiler](board_a_host/docs/DUAL_METHOD_PREVIEW.md) maps at most 32 requested steps and 29.999 s to absolute carrier-period boundaries. The [C89 HRTIM core](board-a/firmware/fault/HRTIM_PERIOD_SEQUENCE.md) validates and maps 12-bit codes to Board A compare values with bounded transitions and a lease. Both are source-only. There is no live HRTIM DMA sequence adapter, upload command, calibrated duty-to-rail profile or target measurement. |
| Upstream MP2888B GA100-reference PMBus sequence | An [offline microsecond timeline](board_a_host/docs/DUAL_METHOD_PREVIEW.md), [C89 VOUT_COMMAND codec](board-a/firmware/fault/fi_mp2888b_vid.h), [finite microsecond executor core](board-a/firmware/fault/PMBUS_US_PORT.md), [170 MHz tick-phase wrapper](board-a/firmware/fault/PMBUS_TICK_PORT.md) and [register profile guard](board-a/firmware/fault/PMBUS_PROFILE_GUARD.md) model separate regulator-command timing and restoration. A picosecond phase request is rounded later to about 5.88 ns ticks; command widths/gaps remain whole microseconds, and this is not on-wire or rail timing. These modules are source-only. There is no installed PMBus loop or RUN, live Board A timer/I²C binding, verified MP2888B mode, target wiring or independent rail probe. |
| Durable attempt records | The [offline receipt ledger](board_a_host/docs/ATTEMPT_RECEIPTS.md) binds one-use attempts to exact source and plan identities and holds uncertain issues for read-only reconciliation. It has no live device issuer or authenticated physical receipt source. |
| PA4 DAC control and SENSE→DAC replay | The installed Board A image contains finite PA4 DAC control campaigns; earlier internal ADC readbacks checked three commanded levels. A new [bounded replay core](board-a/firmware/fault/SENSE_DAC_REPLAY.md) captures SENSE, converts its external-voltage estimate, applies signed sample shapes and schedules finite PA4 DAC codes. It is source-only, has no target lead, and requires Board A peripheral integration and loaded-output qualification. |
| No controllable regulator input | Board A cannot create a controlled supply-rail dip or rise through firmware alone; a target regulator control input or additional characterized hardware is required. |

Board B's last installed image is a verified strict-C89 WeAct target simulator,
but it currently times out on the Pico UART. The
[two-hour bounded watcher](qualification/development-20261212/unattended-rule-tim3-20261212T100829Z-2315673f.json)
ended after 40 read-only Board B UART timeouts and ran no LINE-driving case.
The new Pico image and final Board A check still find Board B silent.

The firmware has strict C89/C11 builds, sanitizer tests, formatting and static
analysis evidence. The installed grid has a 6,372-byte linked stack reserve
and a 3,784-byte visible nested-frame estimate. Same-boot ST-LINK SRAM
painting after all COMMIT cases found at least 1,676 untouched bytes;
per-candidate timing under the 50 ms watchdog during RUN is still unmeasured.
It does **not** have a guideline-by-guideline MISRA C compliance assessment,
calibrated rail transfer function or target-connected safety qualification.
