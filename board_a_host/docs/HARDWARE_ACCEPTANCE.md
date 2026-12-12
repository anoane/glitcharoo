# Physical acceptance still required

All new firmware is a compiled review candidate. The original installation, recovery, isolation and electrical protection requirements are retained. The synthetic example database and native fixtures are not measurements from a board.

## Before connecting a new target

Identify the exact board/image/address, confirm the standalone A fixture pin map or passive B map, review bootloader handoff and recovery, and verify that power-off clamp/backfeed paths and external protection meet the existing requirements. No code change repairs a physical partial-power path. Configure existing physical switches only by the approved hardware procedure; automation does not change them.

## First supervised device tests

1. Record instrument identity, calibration status, voltage/current limits, probe/loading configuration and the independently established safe operating envelope.
2. Verify reset/startup pins and output disable on the standalone fixture before enabling a waveform. Exercise stop, lease expiration, ADC monitor failure and serial errors with isolated loads.
3. Verify Board B identity/capabilities, passive signal-pin configuration, each ADC channel mapping, raw codes/reference batches, settling after multiplexer changes and clock source.
4. Exercise finite capture, three-channel sequential capture, cancellation and bounded streaming. Independently count records and compare native batch times, aperture, missed frames, queue occupancy and terminal completeness.
5. Verify native Pico enumeration and A/B serial roles, unsupported identity rejection, CRC/sequence errors, USB disconnection, host loss, session expiration and restart. Reconnect starts a new session; never automatically resume a prior experiment.
6. Compare standalone requested/table-predicted values with independent oscilloscope/DMM records. Establish analog accuracy, settling, loading, jitter and actual timing limits separately.
7. Collect independently generated calibration points, held-out validation and repeated captures across operating conditions. Supply traceable uncertainty values instead of using nominal peripheral increments as accuracy.

Do not promote compile success, native mock tests, source-dataset reconstruction, or factory VREFINT scaling to physical qualification. Unattended operation remains unqualified until the hardware requirements and full supervised physical acceptance are satisfied.

## Connected V4.3 candidate on the existing V2 wiring

The separate connected A, dual-mode B, and native Pico dual images have offline
build and simulated protocol checks. The present Board A still has an unresolved
power-off A11–E27 reading of about 0.5–0.7 Ω in both SW3 positions with signal
cables attached, and the reported SW4 contact readings oppose the documented
GPU-side direction. A historical V2 functional pass cannot establish the SW3
isolation path. The current powered bench is limited to disarmed, output-off
health queries; no connected V6.1 image has been flashed.

Once the contact paths are physically qualified, use the staged plan in
`unattended-2026-12-10/c-quality/CONNECTED_V61_STAGED_RELEASE.md`: verify the
V2 fixed-switch baseline with the V3 Pico bridge first; then verify the
connected A flash and V2 commands, B loader handoff/recovery, and native Pico
dual identity one stage at a time. Board A's connected playlist maps 12-bit
codes to HRTIM duty on PA8/PA9. Board B's DAC S playlist uses its existing PA4
wire to Board A SENSE. Measure each route with independent instruments before
claiming a waveform, LINE voltage, or electrical isolation. Also measure
reset output states, lease expiry, UART loss, watchdog resets, Board B source
versus acquisition exclusion, and Pico GP2 high impedance on the actual rig.

The native Pico dual profile does not expose the original V2 ASCII bridge.
It therefore cannot run `demotest_v2.py` unchanged after the Pico upgrade.
Board B's optional finite `SOURCE_LEASE` rule remains enabled after its first
`SOURCE_LEASE`, `DAC_S_STOP`, or DAC playlist run until reset;
the unchanged V2 runner assumes the legacy default and must run before any
leased V6.1 source operation or after a controlled Board B reset.
