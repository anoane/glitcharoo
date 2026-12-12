# Raspberry Pi Pico 2 W (RP2350) · Development bridge and data collector

The [bench inventory](../../README.md#hardware-and-instruments) places the
[Raspberry Pi Pico 2 W](https://www.raspberrypi.com/products/raspberry-pi-pico-2/)
on breadboard 1. This RP2350 C firmware targets SDK board `pico2` and uses Pico SDK
2.3.1 and TinyUSB. Earlier collector profiles remain documented below.

The current installed [319,488-byte shape-enabled observer UF2](../../qualification/timing-20261212/pico2-shape-on-observer.uf2)
has SHA-256 `705d7ecb7ae84e5f2e88acc895cc1fba0bf23d6d91ad56418d878e0c1ada4bd4`.
It was `picotool` verified on the identified RP2350 A2 chip. Paired with the
installed Board A image, it passed [maximum-length input-only snapshots](../../qualification/timing-20261212/physical-observer-snapshot-py39.json),
[two no-output period-plan COMMITs and a synthetic PMBus dry run](../../qualification/timing-20261212/physical-timing-py39.json)
under Python 3.9 and 3.15, and a [four-candidate RAM shape-grid COMMIT](../../qualification/timing-20261212/physical-shape-grid-final.json).
The preceding [303,616-byte shape-grid bridge](../../qualification/development-20261212/pico2-shape-grid-source-candidate.uf2)
passed six no-output COMMIT cases on the preceding Board A image. The earlier
[270,848-byte WATCH bridge](../../qualification/development-20261212/pico2-watch-line-candidate.uf2)
had SHA-256 `96e7a53780a9284b6ab91425a52dcf5d3c628ccb458838f25aaeee3ea3d1f2a0`.
With older bridge/application images, the 16-step high-only and post-action
response-rule targetless physical runs passed. The offset/predicate run
produced expected physical evidence, but its
raw JSON records a runner postcheck enum typo; the pinned offline regression
revalidated the run. The later [targetless WATCH capture](../../qualification/development-20261212/physical-ram-mixed-rule-match-watch.json)
passed with 1,153 raw LINE periods around a bounded action and final safe
readback. See the [development record](../../qualification/development-20261212/).

On 2026-12-12, the `weact-fi-dev-dual` UF2 was flashed to the Pico with USB serial
`B182FB16D12053F4`. It re-enumerated and returned the development HELLO profile,
the expected Board A identity, and a safe Board A status. Its loader-restricted B
session identified the installed historical `connected_b_v61` image and confirmed
Board B passive/off. [Staged physical readback](../../qualification/development-20261212/pico-staged-update-readback.json)
records those observations. The Board B target simulator and loader update
were physically tested later that day. See the [current review](../../REVIEW.md)
for the complete development status.

## Implemented behavior

- Native USB CDC with a binary CRC32 envelope; no MicroPython dependency.
- Two independent diagnostic/measurement sessions, selected explicitly as A or B.
- A identity/status/capability reads, optional connected V6.1 structured HRTIM duty control, and B observation configuration/start/stop/readback.
- Exact firmware role checks before acquisition commands. The A identity and baud depend on the selected build profile; the dual profile requires its distinct connected Board B identity.
- B asynchronous raw records and terminal summaries can arrive while a command reply is pending.
- Every UART record retains its bytes, channel/capture fields and embedded B timestamp. Pico adds its own timestamp at software line processing, **not an electrical edge timestamp**.
- UART R/E record CRC validation, USB CRC validation, monotonic request/data sequences and data-gap visibility.
- Two 4096-byte interrupt-fed UART receive rings, 32 USB frame slots, two slots reserved from ordinary measurement traffic for control replies. No unbounded allocations.
- USB disconnect, session expiry, UART timeout and UART error invalidate the session. A running B capture receives a cancellation request; connected V6.1 A output receives `STOP`. Both firmwares retain their own finite time bounds. No operation replays on reconnect.
- Byte counters, queue occupancy, dropped packet counts, UART/CRC/framing diagnostics and elapsed-time totals for throughput analysis.
- A 2-second local watchdog. B stream mode remains bounded by its configured duration, at most 120 seconds.

The collector does not provide generic UART forwarding. The optional `connected-v61` and `connected-v61-dual` profiles accept bounded HRTIM duty table/program uploads, explicit finite output commands and `stop`. The `standalone` and `connected-legacy` profiles keep A query-only. Pico drives only its specified UART TX pins; GP2 is held high impedance in rig W.

## Build profiles and fixed connections

| A profile (`PICO_V61_A_PROFILE`) | A baud on UART0 GP0/GP1 | Required A `ID?` tokens | A policy / artifact basename |
|---|---:|---|---|
| `standalone` (default) | 115200 | `fw=lab_v61 ver=61` | Queries only / `pico_v61` |
| `connected-legacy` | 921600 | `fw=dutbus ver=3` | Queries only / `pico_v61_connected_legacy_a` |
| `connected-v61` | 921600 | `fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim` | Structured HRTIM duty control / `pico_v61_connected_a` |
| `connected-v61-dual` | 921600 | `fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim` | A control, dual-mode B fixture and typed Pico diagnostics / `pico_v61_connected_dual` |
| `weact-fi-dev-dual` | 921600 | `fw=dutbus ver=3 ext=weact_stm32g474ceu6_fi_dev profile=connected_hrtim` | Board A development identity, V7.8 measurement command set and dual-mode Board B / `pico_weact_stm32g474ceu6_fi_dev_dual` |

The WeAct development profile advertises `a_profile=weact_stm32g474ceu6_fi_dev` in `hello`. It rejects the historical V7.8 Board A identity and keeps the V7.8 build selector unchanged. Build it with `PICO_SDK_PATH` and `PICO_TOOLCHAIN_PATH` set, then run `sh build.sh /tmp/pico-weact-fi-dev-build weact-fi-dev-dual`. `test_native_fi_dev.sh` exercises the identity gate and inherited bridge command set under address and undefined-behavior sanitizers. The current Board B target simulator was installed and checked by its resident loader; see the [development evidence](../../qualification/development-20261212/). The earlier Pico rule bridge was [pico-node-kind-reviewed.uf2](../../qualification/development-20261212/pico-node-kind-reviewed.uf2); the current reviewed UF2 is linked above.

The development profile also has typed, no-output `a_period_status`, `a_period_begin`, `a_period_step`, `a_period_commit`, `a_pmbus_status`, and `a_pmbus_dry_run` operations. They stage a finite HRTIM DMA comparison sequence and check a synthetic PMBus plan and fail-closed port. `a_timing_status` reads Board A's loop, command, and SysTick maximum durations without starting output. The installed UF2 supports these commands and Pico exposes no period DMA RUN or PMBus transaction operation; the installed Board A build advertises `run_available=0`. See [the exact request bounds](PROTOCOL.md#period-dma-and-pmbus-preview-bridge).

This profile adds typed A requests. `clone_sweep_predicate_mode` takes `mode` (`inside`, `outside`, `at_least`, `at_most`), `sense_min_mv` and `sense_max_mv` from 0 to 6600 with minimum at most maximum, and `cooldown_ms` from 10 to 5000. `a_campaign_axis` also accepts `lease_ms` as a sweep field; Pico admits 0–4000 ms inputs and Board A validates each candidate against its 100–4000 ms lease limit. `a_campaign_trigger_pwm_pattern` takes `steps` from 1 to 16 in the current source and `timeout_ms` from 1 to 5000. The current bridge passed a 16-step high-only physical match with independent Board B LINE capture; varied period bounds at 16 steps remain untested. Pico verifies Board A’s returned `trig_steps` count before accepting step edits. After its accepted reply, `a_campaign_trigger_pwm_step` takes an `index` smaller than the selected step count and a `minimum_ticks`/`maximum_ticks` range from 1 to 2046 with minimum at most maximum. `a_campaign_trigger_pwm_period_step` takes an accepted high-time step's `index`, `minimum_period_ticks` and `maximum_period_ticks` from 8 to 2046 with minimum at most maximum and high-time minimum below period maximum. The period-step reply must confirm the new `trig_period_steps` count. `a_campaign_trigger_pwm_step_readback` queries one configured step and verifies Board A's index and all four high-time/period bounds against Pico's saved values. A high-time-only step must report period bounds `0`/`0`. Before `a_campaign_run_unwired`, every configured step must pass this readback; a successful step overwrite clears its earlier verification. A fresh campaign plan or pattern resets all step verification. These requests retain the existing disarmed status and exact Board A reply checks. A rejected A readback in this development profile includes the full offending UART line as hex and the pending command kind in the error packet.

The rule bridge adds `a_campaign_rule_begin` (`nodes` 1–32, `stages` 1–8, `timeout_ms` 1–5000), indexed `a_campaign_rule_node` and `a_campaign_rule_stage`, matching indexed readbacks, and `a_campaign_rule_readback`. It keeps exact expected values for every node and stage. The node query uses `node_kind` so the response's `kind=OK` remains unique. The final summary must match counts, masks, timeout and a canonical full 32-bit FNV-1a hash before RUN; an accepted overwrite clears the affected verification and summary. The connected rule mode uses 1 ms observations and admits PWM, SENSE, elapsed, Boolean, SENSE rise/fall, and `EVENT_MASK` node kinds. Connected event bits represent PA10 interlock high, COMP2 high on PWM-IN, and TIM4 counter change; the TIM4 bit physically matched on the archived rule/ADC image. Native tests and physical positive/reject mixed-rule cases passed on the installed bridge.

The source now also has typed post-attempt response rules: `a_campaign_response_begin`, indexed `a_campaign_response_node`, exact `a_campaign_response_node_readback`, and `a_campaign_response_readback`. Before RUN, Pico requires every configured node and the complete 32-bit summary hash to match Board A. Board A observes PB13 SENSE after output off and compares it with a pre-attempt baseline; its connected parser rejects PA10 response nodes because PA10 is the safety interlock. A measured baseline and final SENSE value accompany each attempt result in the Board A journal. The targetless response-rule physical run passed with Board A SENSE 999→1,301 mV, Board B simulator 1,000→1,300 mV, independent LINE capture, and safe cleanup; see [response rules](../../board-a/firmware/fault/RESPONSE_RULES.md).

For targetless development runs that must leave the flash journal unchanged, the bridge exposes `a_campaign_commit_ram_unwired` and `a_campaign_run_ram_unwired`. Each takes exact numeric `ack_reduced_protection=1`; Pico requires the existing plan/readback checks, a fresh safe Board A status, and PA10 high before RUN. It verifies Board A's trailing `storage`, `volatile`, and `log_volatile` markers and constant `flash_used` across the RAM campaign. `a_campaign_log` reads the volatile configuration records beginning at sequence 0 after RUN; PLAN retains this log and CLEAR erases it. The established `a_campaign_commit` and `a_campaign_run_unwired` remain the flash-backed path. Native sanitizer tests and targetless physical found, exhausted, mixed-match and mixed-reject runs cover the RAM path. See [PROTOCOL.md](PROTOCOL.md) for the exact UART commands and guards.

The development profile adds `clone_follow_unwired`, `clone_follow_extend_unwired`, and `clone_follow_status` for finite PWM-IN to LINE followers with variable high time and a bounded period. Identity mode copies rising and falling edges; extension mode delays each falling edge by a positive HRTIM count while preserving each rising edge. Pico requires fresh safe Board A status, a live Board B GPU source lease longer than the requested Board A lease, PA10 high, and explicit reduced-protection acknowledgement. Extension must leave at least half the admitted minimum low interval, plus a 96 HRTIM-count margin. Pico requires `configured=1` and checks Board A's exact mode and `extend_counts`, requested envelope, captured input and passive LINE extrema and period means, HRTIM timeout period, and active/off status. The period means must differ by at most four TIM2 ticks. The existing `stop` operation ends either follower. While active, guarded Board B `v2_delay` may measure both rising and falling GPU-to-LINE edges. A pending read-only Board B status query preserves the source guard, and a reply showing source loss still stops Board A. The preflight capture and finite lease do not prove every later input cycle stays within the requested envelope. The [targetless identity run](../../qualification/development-20261212/physical-variable-duty-follower-status-fix.json) and [400-count extension comparison](../../qualification/development-20261212/physical-variable-duty-extend-400-refresh.json) measured both edge polarities with zero reported loss.

The development profile also exposes typed `a_diag_config`, `a_diag_start`, `a_diag_status`, `a_diag_page`, and `a_diag_cancel` commands for Board A's finite, disarmed SENSE recorder. Pico validates the capture configuration and readback, requires pages in order, and checks the final sample stream against Board A's CRC32. Output operations are refused while the recorder is active. The bounds and binary CRC layout are in [PROTOCOL.md](PROTOCOL.md). The matching Board A image and bridge passed two connected 32-sample SENSE-step captures, including a full-width CRC above the signed 32-bit maximum; see the [development evidence](../../qualification/development-20261212/README.md#active-image-sense-recorder-and-combined-image-regression).

B uses UART1 TX GP4/RX GP5 at 921600 baud in its application and 115200 baud in its resident loader. The first three profiles require `fw=monitor_v61 ver=61`; `connected-v61-dual` requires `fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1`. The `weact-fi-dev-dual` profile requires `fw=tester ver=3 ext=weact_stm32g474ceu6_target_sim_dev profile=dual_mode acq=1` for normal B commands. It accepts the exact historical `connected_b_v61` identity only in a loader-restricted B session so the old application can enter BOOT. The default A profile is the standalone isolated fixture. In the two connected V6.1 profiles, output starts require a fresh disarmed A status (`armed=0 out=0 flt=0 pa9=1 prot_state=1 unwired=0`), a locally verified table/program CRC when applicable, and a live, loss-free Board B acquisition. Normal wired RUN also requires `pa10=0`. On this exact V2 bench PA10 has no wire and reads high; the separate, explicitly acknowledged `_unwired` RUN commands bypass that input only for their finite output lease and report `unwired=1` while active. This is reduced protection and is not equivalent to a wired interlock. Pico never drives GP9 or sends `PROT STATE 0`. A and B have independent USB sessions. GPIO modes, switch positions, electrical isolation, firmware installation and recovery still require physical qualification. UART TX is an electrical drive path; query commands do not eliminate partial-power backfeeding.

The optional dual profile also allows typed Board B GPU/DAC source commands and V6.1 DAC S table/program playback on the existing Board B PA4→Board A SENSE wire. Pico requires a confirmed `SOURCE_LEASE 100..30000` response before legacy source changes; `DAC_S_RUN_PROGRAM` atomically installs its own finite lease after CRC/readback and fresh B source-off checks. Lease-on, active source changes, and DAC S RUN also require a verified, disarmed Board A `ST?` no older than 500 ms; an A abort invalidates that readback. Source commands are refused while B acquisition is active or measurement packets remain queued. `SOURCE_LEASE 0` forces B sources off; session close or USB disconnect sends it when an active lease is known. The new B firmware gates PA8 and both DACs on lease expiry, including during GAP/BLIP. Pico does not renew the lease automatically. Host code must read B `ST?` after every source run and verify `out=Z dacs=-1 dacg=-1 drive=0 passive=1 acq_busy=0`. The dual profile exposes read-only ADC/GPIO snapshots on control session 0. In documented rig W, GP2 is wired to PWM IN and must remain high impedance; only Board B is allowed to drive that input. Every GP2 drive request is rejected.

The dual Pico allowlist includes bounded, typed Board B `ADC`, `SCOPE`/`SDUMP`, `MET`, `CAP`, `DLY`/`DUMP`, and health queries. The development profile also admits `v2_watch_line_start`, `v2_watch_line_finish` and `v2_watch_line_stop` while Board B sources PWM-IN, after either a fresh safe Board A status or a verified RAM campaign in state 2. WATCH is bounded by the Pico deadline and Board B source lease; a valid finish yields a trigger-centered 2,048-pair snapshot for typed `DUMP` reads. The [passing physical run](../../qualification/development-20261212/physical-ram-mixed-rule-match-watch.json) captured 1,153 raw LINE pairs with zero reported loss and retained one 273-tick handoff period; it did not measure a target rail or common electrical trigger-to-output latency. Full request bounds and error cleanup are in [PROTOCOL.md](PROTOCOL.md). Board B's other `WATCH` sources, `GL`, `LAT`, `SWEEP`, `LOG`, register writes, and reset commands remain outside the typed allowlist. Connected Board A retains V2 diagnostics in firmware, but the dual Pico does not expose them. The V2 ASCII host suite therefore does not run unchanged through this profile.

The current source also has a typed bridge for the optional Board A TIM3 microsecond development image: `a_us_status`, `a_us_run_unwired`, and `a_us_cancel`. A finite run requires a live Board B LINE WATCH and source lease, fresh safe Board A status, explicit unwired acknowledgment, and a 100–1,000 ms Board A output lease. The [targetless three-pulse runner](../../qualification/development-20261212/physical-us-three-pulse.py) captures the full 2,048-pair WATCH snapshot after Board B is returned to passive. WATCH first sees Board A take over LINE at its baseline duty; the later three duty pulses are analyzed separately. The bridge sends paired A/B stop requests on active-shot transport failures, with each board's independent lease as the fallback. See [the exact command schema and limits](PROTOCOL.md#optional-targetless-tim3-microsecond-bridge). The earlier [277,504-byte UF2](../../qualification/development-20261212/pico2-us-watch-candidate.uf2), SHA-256 `e44256e9758635c6140021a1a07b5c7ce0d64a85dedbd9f040a721d447356494`, belongs to the historical WATCH checkpoint; the current installed image is identified at the top of this README.

The development profile adds `target_sim_config` with period bounds 8–4095 TIM2 ticks, high-time bounds 1–2046 ticks, match/release periods 1–1024, success attempt 1–64 and baseline/response 0–3300 mV. `target_sim_run` has a 100–30000 ms nonrenewing lease; `target_sim_status`, `target_sim_attempt` and `target_sim_stop` read its state, completed matched-window TIM2 measurements, and stop it. Target simulation requires the new B identity and a passive B status, and RUN also requires a fresh safe A status.

The development profile has a bounded Board B loader route. `b_loader_enter` requires fresh safe A/B status, validates `SOURCE_LEASE 0` and `BOOT`, switches B UART to 115200 and verifies `fw=tboot ver=1`. `b_loader_erase`, ordered `b_loader_write` chunks of at most 48 bytes, `b_loader_crc`, and `b_loader_go` enforce the resident loader's 0x3C000-byte application area, image vectors and marker, embedded CRC, full-image CRC, loader replies, and exact new B identity after GO. Write, CRC and GO each require A status no older than 500 ms. A safe, idle session has a bounded 20-second lease grace while B is in tboot to cover erase; the host must renew A's session with `keepalive` and refresh `ST?` between chunks. The route exposes no generic UART forwarding or arbitrary loader reads. The historical V7.8 Pico build retains its original B identity and command allowlist.

### Microsecond campaign bridge

The development profile source now includes typed Board A `a_campaign_pwm_plan_us`,
`a_campaign_offset_us`, and `a_campaign_us_plan_readback` requests. Its
`a_campaign_axis` request accepts eight explicitly named microsecond campaign
fields; `a_campaign_us_axis_readback` confirms each configured axis by index.
The bridge requires exact Board A plan and axis replies, a configured RULE
trigger, a SENSE based response rule, and complete readbacks before RAM commit
or run. A plan or offset change invalidates the previous commit. The
[earlier candidate UF2](../../qualification/development-20261212/pico2-us-campaign-bridge-candidate.uf2)
was installed during the earlier microsecond-campaign checkpoint. See
[the command schema](PROTOCOL.md#microsecond-campaign-development-bridge).

### Optional shaped campaign bridge

The `PICO_WEACT_FI_SHAPE_DEV=ON` build adds typed staging, compilation,
readback, and all 16 sweep fields for Board A's rectangle, ramp, triangle,
and piecewise microsecond duty shapes, including dormant anchor slots and
exact committed-grid readback. It requires a matching Board A image built with
`BOARD_A_FI_SHAPE_DEV=1`; the current combined Board A image has this option.
The option is enabled in the installed Pico image and passed the four-candidate
no-output RAM grid COMMIT linked above.
Only the selected development A profile accepts the option. The bridge keeps
the existing exact identity, safe-status, RULE, SENSE-response, RAM campaign,
and readback guards. The [protocol section](PROTOCOL.md#optional-shaped-microsecond-campaign-bridge)
defines every request and bound. Native sanitizer tests are in
`test_native_shape_dev.sh`; the [archived earlier shape-grid UF2 and build evidence](../../qualification/development-20261212/pico2-shape-grid-source-candidate.md)
belong to the preceding checkpoint.

To reproduce the installed shape-enabled profile without flashing, configure a distinct build
directory with `-DPICO_V61_A_PROFILE=weact-fi-dev-dual`
and `-DPICO_WEACT_FI_SHAPE_DEV=ON`, then build target
`pico_weact_stm32g474ceu6_fi_dev_dual` and run `verify_artifacts.py`.
The convenience `build.sh` uses the shape-disabled default unless this option
is set in its build directory; its default artifact is not the installed profile.

### Passive high-resolution observer

The development profile also has an input-only PIO/DMA observer for GP10
(documented Board A PA9 gate lead) and GP11 (LINE). It can wait for GP10 to fall
or take an immediate input snapshot, then records up
to 256 KiB of paired digital samples at a configured 150 MHz (6.667 ns grid,
up to 6.99 ms) or 75 MHz (13.333 ns grid, up to 13.981 ms). The fixed 5 s arm
deadline and bounded capture deadline release PIO/DMA resources if no gate or
complete sample arrives. `pico_observer_status`, `pico_observer_raw`, and
`pico_observer_edges` expose results without changing either signal. Analysis
runs in bounded chunks; the first 16,384 transitions are indexed and all raw
words remain readable if the index fills. A configured
sample grid is not a measured trigger-to-LINE latency or analog rail waveform.
The full-buffer snapshots passed at both rates with input levels low. Board A
reports PA9 high while Pico GP10 reads low on the current wiring, so an active
gate-to-LINE delay is not established.
See the [observer contract](PIO_OBSERVER.md) and [typed protocol](PROTOCOL.md#passive-pio-observer).

## Build and verification

Dependencies:

- Arm GNU toolchain 14.3.Rel1 (`arm-none-eabi-gcc` 14.3.1 was used).
- CMake, standard host build tools and Python 3.
- Pico SDK 2.3.1 at `079c6f39023649b154152db30f1d781e884879bc`.
- TinyUSB at `86ad6e56c1700e85f1c5678607a762cfe3aa2f47`.
- Picotool 2.3.1 (CMake can locate an installed package or fetch the official build dependency).

```sh
python3 setup_sdk.py /absolute/new/path/pico-sdk
export PICO_SDK_PATH=/absolute/new/path/pico-sdk
export PICO_TOOLCHAIN_PATH=/absolute/path/arm-gnu-toolchain/bin
sh build.sh /absolute/path/build-pico-v61
sh test_native.sh
sh test_native_connected.sh
sh build.sh /absolute/path/build-pico-v61-connected-legacy connected-legacy
sh build.sh /absolute/path/build-pico-v61-connected-v61 connected-v61
sh build.sh /absolute/path/build-pico-v61-connected-dual connected-v61-dual
python3 verify_artifacts.py /absolute/path/build-pico-v61 --name pico_v61
```

Each profile needs a separate build directory because CMake selects one target per configuration. The build script never installs firmware. If picotool is installed in a private directory, pass `-Dpicotool_DIR=/absolute/path/to/picotool-package` to the initial CMake configuration. The default release's `reports/configure.txt` and `reports/build.txt` record its successful build. `reports/artifact-validation.json` verifies that release UF2 against its binary and ELF machine type. Picotool inspection confirms the RP2350 ARM Secure image metadata; “ARM Secure” is the normal SDK execution domain, not a claim that the image is signed or security-qualified.

`tests/generate_fixture.c` sends the Board B C serializer's synthetic UART stream through the real compiled Pico protocol core. Its output, `examples/simulated-usb.bin`, is explicitly simulated evidence. The corresponding metadata file records its hash and provenance. Native tests use AddressSanitizer and UndefinedBehaviorSanitizer. LeakSanitizer is disabled because the execution host disallows its ptrace operation; this core uses no dynamic allocation.

## Limits

The UART rates, finite buffering and software scheduling constrain sustainable throughput. Raw oversampling lists substantially increase bytes per observation; a requested acquisition rate is not proof of sustainable transfer. Queue loss is exposed in data sequence gaps and `queue_dropped`, with cumulative diagnostics. A missing terminal frame or a nonzero loss counter prevents a complete-capture claim. There is no guarantee of loss-free USB transfer under arbitrary host backpressure.

The 5-second session lease requires a host keepalive at an interval below 5 seconds (1 second is recommended). Request processing is bounded to 1,000,000 requests per device session and 128 unique session IDs per boot. After cancellation/reconnect, create a fresh session; no replay occurs. IDs verify advertised firmware roles, not cryptographic authenticity. Pico boot IDs combine board identity, reset epoch, hardware-backed random data and startup time for run separation.

In `connected-v61`, only an accepted A `keepalive` renews the A transport lease. A wired or explicitly acknowledged unwired RUN request grants a separate, nonrenewable Board A firmware lease of 100–30000 ms. A close, transport lease expiry, USB disconnect, Board B loss, or UART fault sends `STOP` when Pico can still reach A; A's own finite lease is the fallback if Pico or its UART fails. A `STOP` reply counts as confirmed only when it reports `armed=0 out=0 pa9=1 unwired=0`. The transport is a supervisory channel and does not prove physical isolation or switch position.

The finite line parser accepts at most 768 bytes including the line ending. The USB payload bound is 2048 bytes. Physical UART pin level, USB signal integrity, bus loading, transfer timing, watchdog reset and recovery remain pending hardware tests.

## Primary dependency references

- https://www.raspberrypi.com/documentation/microcontrollers/c_sdk.html
- https://github.com/raspberrypi/pico-sdk/tree/079c6f39023649b154152db30f1d781e884879bc
- https://github.com/hathach/tinyusb/tree/86ad6e56c1700e85f1c5678607a762cfe3aa2f47
- https://github.com/raspberrypi/pico-sdk-tools/releases/tag/v2.3.1-0
- https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads

Pinned dependency metadata and third-party license copies accompany the source. The SDK/toolchain binaries themselves are ordinary external build dependencies, not added to the project archive as padding.
