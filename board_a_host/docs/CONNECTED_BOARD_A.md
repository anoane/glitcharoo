# Connected V4.3 Board A diagnostic profile

`board_a_host.connected_board_a.ConnectedBoardA` is a separate, read-only host profile
for the V4.3 Board A used by demotest-v2. It communicates through the existing
MicroPython Pico `D` bridge. It verifies `fw=pico ver=2`, changes only the Pico
Board A UART to 921600 baud, reads that baud back, then requires Board A
`fw=dutbus ver=3 baud=921600`. The installed V3 firmware is supported; no
firmware downgrade is required. The caller must select the identified Pico 2
USB port before constructing the link; this module does not enumerate ports.

The profile sends only exact diagnostic lines to Board A: `ID?`, `ST?`, `INFO?`,
`CRC?`, `TEMP?`, `CNT?`, `EVT?`, `PINS?`, and `SELFTEST`. Its `capabilities()` method
uses `INFO?`, and `health()` uses `SELFTEST`; V3 does not implement `CAPS?` or
`HEALTH?`. All other commands, including output control and standalone DAC
program commands, are rejected before reaching the link. Construction requires
an explicit `qualified=True` assertion; software cannot establish physical
switch isolation.

If the proposed connected V6.1 firmware extension is present,
`verify_v61_extension()` additionally reads back exact `ID?` tokens
`ext=connected_a_v61 profile=connected_hrtim` and `CAPS?`
`output_unit=duty_code_12bit`. The method rejects plain V3 firmware before
sending `CAPS?`. It remains read-only and does not authorize an output start.

This module does **not** qualify the current fixture for output. The reported
sub-ohm A11–E27 path with SW3 left remains unexplained. No adapter method arms
Board A or validates SW4's physical GPU route.

The V6.1 standalone `lab_v61` firmware and `standalone.py` remain separate. The
connected Board A drives HRTIM digital PWM through its PA9 arm circuit. Board
A's PA4 pin is available at spare hole J15, but the current cables do not route
it to LINE or SENSE, and this connected firmware does not drive it as a DAC.
A Board A PA4 DAC plan is rejected by this connected profile. The separate
dual-mode Board B DAC S plan uses Board B PA4, already wired to Board A SENSE,
without adding a cable. DAC G is a second output, not ground.

## Numerical editor to connected duty profile

`compile-connected-hrtim` is registered in the same CLI and GUI operation
schema as `compile-waveform`. It takes a numerical waveform definition and
requires four explicit transfer values: `input_low_v`, `input_high_v`,
`duty_low_code`, and `duty_high_code`. The numerical voltage interval maps
linearly to a 12-bit **HRTIM duty** interval. Values outside the declared input
interval are rejected; there is no clipping or implicit volts-to-DAC conversion.
Carrier period, compare limits, and table length are separately configurable.

The output is a `demotest.connected-hrtim-profile/1` document accepted directly
by `connected-commands`. It contains up to four table banks and eight playlist
segments. A concatenated editor definition is flattened within those firmware
limits. The model summarizes 1 ms duty-code predictions, HRTIM compare values, and
RMS/max numerical approximation errors. It reports no predicted LINE voltage.
The profile keeps the declared transfer and an explicit
`line_voltage_claim=false` marker. The standalone compiler instead produces
DAC voltage codes for a separately wired PA4 fixture.

## Pure connected duty plan

`board_a_host.connected_profile.connected_commands()` builds an **offline plan** for
the proposed V6.1 connected firmware extension. It requires the explicit
profile fields `firmware="dutbus"`, `firmware_version=3`,
`extension="connected_a_v61"`, `hardware_profile="connected_hrtim"`,
`output_unit="duty_code_12bit"`, `classification="calculated"`, a carrier period
in HRTIM counts, compare limits, up to four table banks, and up to eight
segments. It rejects the standalone `lab_v61` DAC profile and any endpoint
whose rounded compare value is outside the chosen limits.

The compare mapping is exactly `(code * carrier_period_counts + 2047) // 4095`;
code 2048 at period 8059 produces compare 4030. Table and program CRC wire
formats match the V6.1 standalone playlist core. The plan first sends `MOD OFF`,
`SLEW 0`, `LEVEL P`, and `OUT 0` while disarmed, then includes `PER`, `LIM`,
table, and program configuration lines; it excludes `ARM`, `RUN_PROGRAM`,
`RUN_HRPWM`, `PLAY_PROGRAM`, and `STOP`. Its metadata says
`transmission="none"` and `starts_output=False`. The plan operation sends no
line to the bench. The optional native `connected-run-program` host operation
uploads the structured plan through typed Pico commands after exact A/B identity,
readback, and current Board B observation checks. `connected-run-hrpwm` uses an
explicit constant duty code and carrier/compare settings instead of a playlist.
An example is `board_a_host/examples/connected-hrpwm-settings.json`.
Both operations retain raw Board B evidence and return
`physical_qualification=false` and `waveform_verified=false`. Electrical
isolation and actual LINE behavior still require physical acceptance.
`stream_overlap_observed=true` means at least one CRC-valid Board B record
reached Pico after the A start reply and before a later A status reply still
said output was running. The result labels this basis
`Pico UART arrival overlap`. Arrival order does not prove that Board B's ADC
sampling overlapped A output. A short program can complete before even this
stream overlap is established; its bounded command and recording may complete
with `stream_overlap_observed=false`.
The unchanged demotest-v2 harness has no PA10 state wire. Its explicit
`RUN_PROGRAM_UNWIRED` and `RUN_HRPWM_UNWIRED` variants bypass that state input
only during a managed finite output lease and clear the mode on STOP, fault,
or lease expiry. The host requires `ack_reduced_protection=true` and verifies
`prot_state=1`, `unwired=0`, and inactive PA9 before output. The bypass is a
reduction in protection, not proof that the cable routing is safe.

## Dual-mode Board B and separate DAC S playlist

The offline dual-mode Board B candidate retains the V2 tester generator and
adds the V6.1 passive acquisition protocol. Those roles are mutually
exclusive. `connected-b-plan` describes a finite source lease and typed GPU
or DAC S/G operations. `connected-b-run` checks Board A disarmed and Board B
passive/off, executes that finite source window, and checks output off in its
cleanup. The native Pico dual profile leaves GP2 high impedance because Board
B already drives the PWM IN wire on this fixture.

`connected-b-dac-plan` translates a compiled V6.1 DAC playlist into the dual
Board B `DAC_S_*` grammar, preserving table and program CRC values.
`connected-b-dac-run` requires the exact Pico/A/B identities, fresh idle
readbacks, a bounded lease and program CRC. It records progress and forces
DAC S off at the end. Its 12-bit values address Board B PA4 to Board A SENSE;
they do not set LINE voltage. Both connected Board B live operations require
an explicit qualified-fixture assertion and retain raw USB evidence.

The V2 ASCII suite runs through the original MicroPython Pico bridge, before
the native binary Pico profile is installed. Once Board B has received a
`SOURCE_LEASE`, `DAC_S_STOP`, or DAC playlist command, it enforces finite
source leases until reset; the unchanged V2 runner assumes the earlier
default. The offline connected firmware and command tests do not validate
the physical A11–E27/SW3 isolation or SW4 contact route.

For native dual sessions, `connected-b-v2-read` supplies bounded typed Board B
ADC, meter, scope, capture, delay and health diagnostics. It retrieves scope
and capture dumps before closing the Pico session, retains raw replies, and
requires A disarmed/B source-off readbacks. It does not expose Board A's V2
diagnostic command set or recreate the V2 ASCII runner.
