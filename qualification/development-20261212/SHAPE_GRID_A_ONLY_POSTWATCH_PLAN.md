# Post-watcher Board A shape-grid qualification without Board B UART

**Executed on 12 December 2026.** The [regression report](shape-grid-commit-regression-py39.json)
adjudicates six passing COMMIT-only cases, 88 prevalidated candidate settings,
all 16 varied shape fields, exact Board A/Pico images, unchanged flash journal,
and final Board A off state. Board B remained silent. No RUN or LINE waveform
capture occurred.

12 December 2026. **Preparation only:** no device was opened, halted, flashed,
or driven while the unattended two-hour watcher was active. This plan applies
only after that watcher exits. The unrelated ESP32-S3 (VID:PID 303a:1001)
must never be selected.

## Decision at the watcher deadline

Read the watcher's final JSON and preserve its last Board B error and any case
reports. If Board B has recovered, follow the normal three-board passive,
supply, watchdog, and independent LINE-observer preflight before any RUN. If
Board B still returns `uart_timeout`, use only the no-output procedure below.
Do **not** send `FI_CAMP_RUN_RAM_UNWIRED`, `FI_US_RUN_UNWIRED`, `run_hrpwm`,
`run_hrpwm_unwired`, or any other LINE/DAC start. Even a logically impossible
RULE is not a hardware guarantee against an unobserved output.

## Exact targets and source image

Board A is the WeAct Studio STM32G474 Core Board (Long), STM32G474CEU6 on
HRTIM PWM-VID V4.3. The only approved debug probe is ST-LINK V2J37S7,
VID:PID `0483:3748`, serial `000000000000000000000001`. Pico 2 W is RP2350 A2,
VID:PID `2e8a:000a`, USB serial `B182FB16D12053F4`, chip ID
`0xb182fb16d12053f4`. Recheck those identities before each flash. Pico's
device path may change after ROM reboot; never select a path by position.

The reviewed optional Board A C89 file is
`board-a-connected-shape-grid-c89-source-only.bin`, 100,680 bytes,
SHA-256 `3cc327a2ef62e964bd0477721fc3c5caabd102572b262ee59033cde61a484aa6`.
It uses the `shape-dev` build flag. The currently installed image before this
run is the 86,856-byte RULE-to-TIM3 image with SHA-256
`bc66e16f3fb58cb4643c36c5cdfc7dde6692e8b35d172fa9e12954387a8bd23e`.
Use the final optional Pico bridge UF2 only after its own source gate and
exact SHA-256 are archived; the older `pico2-shape-source-candidate.uf2` is a
historical build and should not be installed as the current candidate.

## Safe installation and rollback evidence

1. Run the [A-only preflash reader](physical-shape-grid-a-preflight.py) with a
   new JSON evidence path. It reopens Pico on its exact USB identity and queries Board A.
   Require
   `fw=dutbus ver=3 ext=weact_stm32g474ceu6_fi_dev
   profile=connected_hrtim`, `armed=0`, `out=0`, `dac_on=0`, `flt=0`, PA10
   high, PA9 high, idle `FI_US?`, and flash journal status 2,028 used with 20 free.
   Board A's internal COMMIT gate will separately reject unsafe VDDA/ADC.
   Record Board B's unavailable state explicitly. If A is not safe, stop
   before a flash.
2. With the serial client closed, halt the exact ST-LINK target and dump all
   512 KiB from `0x08000000`. Validate the old application bytes against the
   installed-image SHA-256 and preserve the entire `0x08070000..0x0807ffff`
   journal region plus its 2,028 record audit. Resume A. This is the rollback
   reference. The linker places the new image below `0x08070000`.
3. Program only the selected Pico 2 W through its exact RP2350 ROM identity,
   `picotool` verify the complete UF2, reboot, and confirm the same Pico serial
   and Board A identity/safe state. Retry a read-only Board B open once. If B
   recovers, return to the three-board preflight. If it stays silent, continue
   without a RUN.
4. Halt only the exact ST-LINK target and program the pinned Board A C89 BIN
   at `0x08000000` with verify; do not mass erase or write the journal bank.
   Resume A. Full 512 KiB readback must match the new application bytes and
   retain the journal region byte for byte from step 2. Require the same A
   identity and safe-state fields after boot. If the image or safe readback
   fails, restore only the archived old application with ST-LINK, verify it,
   and compare the journal again. Do not retry an uncertain image blindly.

For byte-exact rollback from the longer new image, restore the archived entire
448 KiB application region below `0x08070000`. Restoring only the 86,856-byte
old prefix can leave programmed bytes from the new image in later app pages.

Use OpenOCD 0.12.0 with `interface/stlink.cfg`,
`adapter serial 000000000000000000000001`, and `target/stm32g4x.cfg` as in
the archived ST-LINK logs. A full read uses `dump_image <path> 0x08000000
0x80000`; the application write must use `program <pinned-bin> 0x08000000
verify`, followed by `reset run`. Save complete OpenOCD logs and the full
readback. `qualification/rotate_board_a_journal.py` shows the reviewed exact
serial selection and readback checks, but its rotation action is not part of
this procedure.

## A-only no-output source integration check

Use the [COMMIT-only script](physical-shape-grid-commit-only.py) after the
installation/readback gates. It uses the Pico's typed `Client` with only an A
session, sends a keepalive before each operation, and prohibits output-start
commands. Do not open B or use the
host `us_campaign` live runner, which requires a verified B observer. Query
`status`, `a_us_status`, `a_campaign_status`, and `a_flash_status`; all must
remain idle/off. If the Pico cache lacks carrier settings, issue only the
disarmed `set_period(period_counts=8059)` and
`set_limits(min_counts=96,max_counts=7963)`, then read status again. These
commands configure an off HRTIM; they are not a RUN.

Load and offline-preview `board_a_host/examples/shape_campaign_331.json`.
Send its typed shape plan, timing, lateness, compile and readback operations,
then its two typed shape axes and readbacks. Stage its complete three-node
PWM/SENSE RULE and one-node external SENSE response program, with indexed
readbacks, in the same order as `us_campaign.render` from its RULE-BEGIN
onward. Require every typed reply to match the reviewed preview. Finally
send **only** `a_campaign_commit_ram_unwired` with
`ack_reduced_protection=1`. Query `a_campaign_shape_grid_readback`: expect
`axes=2`, `total=4`, `ready=1`. Query A status, `a_us_status`, campaign
status and flash status again: `armed=0`, `out=0`, `dac_on=0`, TIM3 inactive,
no applied output events, and 2,028 flash records. COMMIT compiles and
admits plans in RAM; it does not append configuration to flash or call the
output-start callback.

A second **COMMIT-only** workload may use the host offline planner first:
base `ramp`, `steps=4`, `pulse_count=3`, `width_us=200`, `gap_us=150`,
`delay_us=351`, `offset_us=-60`, `delta_code=-331`, with axes
`width_us: 200+20×{0..3}`, `delta_code: -331+10×{0..3}` and
`delay_us: 351+20×{0..1}`. The offline preview accepts 32 fully valid
candidates with a 125-record connected RAM reserve; its older fixed-plan
conservative estimate is 143 and does not apply to the connected grid log.
Do not send it unless the Python preview, exact schema, and current carrier
compare validation all pass. A timeout, watchdog reset, or any unsafe status
is a failed source-integration test, not permission to issue RUN.

The startup code paints unused SRAM stack with `0x5a5a5a5a`; the current C89
map reserves 6,372 bytes between `_enoinit=0x2001671c` and
`_estack=0x20018000`. After the COMMIT test, an exact ST-LINK RAM dump over
that span can count untouched leading words to estimate stack high-water.
It must be associated with the same boot, before another reset. The static
`-fstack-usage` sum of 3,784 bytes excludes interrupt frames. Record the
actual untouched bytes and any reset cause; do not infer physical trigger
latency or rail voltage from a successful COMMIT.

After all A-only checks, take another full Board A flash readback and compare
the application to the post-install image and the 64 KiB journal to step 2.
End with A off and the Pico session closed. Without an independently working
Board B LINE capture, the optional image remains **installed but not
physically actuation-qualified**; no target MCU or target rail is present.
