# Synthetic Pico 2 and Board B signal roles

Run `make -C board-a/firmware/fault check` from the project root. The
`test_role_simulation` binary compiles as C89 with address and undefined
behavior sanitizers.

The synthetic Pico 2 role supplies PWM-IN high-time values in 170 MHz timer
ticks. The Board A model uses the production `fi_pwm_sequence`,
`fi_clone_train`, `fi_clone_sweep`, and `fi_sense_condition` modules. The
synthetic Board B role checks LINE shift windows on a one-millisecond grid
and supplies SENSE observations after completed attempts.

Each printed case is executed by the sanitizer binary. The catalogue IDs
refer to the corresponding rows in
[`FAULT_INJECTION_SCENARIOS.md`](../../../../board_a_host/docs/FAULT_INJECTION_SCENARIOS.md).

| Case | Catalogue | Assertions in this software fixture |
| --- | --- | --- |
| SIM01 | S07, S02 | An overlapping three-step prefix matches once, then two finite LINE shift windows occur at expected model ticks. |
| SIM02 | S08, S06 | A near match remains idle, and an invalid high-time value is rejected. |
| SIM03 | S12, S13 | The outside-range SENSE condition stops the second of two signed-shift candidates; at-least is also checked. |
| SIM04 | S17 | An oversized proposed sweep is rejected before the train starts. |
| SIM05 | S13 | Inside-range SENSE includes both configured bounds. |
| SIM06 | S11 | Two SENSE observations inside an outside-range exclusion exhaust the candidate list. |
| SIM07 | S03 | A negative shift plan produces one finite apply and completion schedule. |
| SIM08 | S16 | Cancelling an active train prevents later scheduled windows. |
| SIM09 | S07 | An eight-step pattern matches only after the eighth complete period. |
| SIM10 | S06, S17 | Zero, oversized, inverted and out-of-range pattern settings fail admission. |
| SIM11 | S15 | A two-axis grid has four candidates in reproducible mixed-radix order. |
| SIM12 | S05 | Missing PWM-IN periods do not complete a partially matched pattern or start a train. |
| SIM13 | S13 | At-most SENSE includes its configured upper bound. |
| SIM14 | S08 | A matching high-time with the wrong carrier period does not complete the two-step trigger; a later matching period does. |

These are deterministic software fixtures. They do not execute the STM32
register driver, Pico firmware, Board B firmware, UART parser, flash journal,
or actual switches. The LINE checks are logical shift-window checks. SIM04
does not establish preservation of an earlier committed configuration. SIM02
and SIM12 do not test a firmware timeout record. The fixtures do not measure
edge placement, voltage, a target rail, or trigger-to-output latency.
Physical results need separate captures and calibration.
