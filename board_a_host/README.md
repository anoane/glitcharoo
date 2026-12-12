# HRTIM PWM-VID V4.3 · Desktop Python software for Board A

The [main controller](../board-a/) is a WeAct Studio STM32G474 Core Board
(Long) with an **STM32G474CEU6** microcontroller.

This directory contains the desktop Python code, [tests](tests/),
[requirements](requirements.txt) and [examples](examples/).
Run the host tests from the project root with `make host-tests` after installing
the test dependencies. Use `python3 -m board_a_host.run_v61` for the CLI.
The legacy V6.1 protocol names still identify their original wire formats.
The host-side finite fault campaign and its bounded external outcome rules are
described in [Host campaign outcome predicates](docs/HOST_OUTCOME_PREDICATES.md).
The separate active-image SENSE capture parser and offline regression tool are
described in [Active-image Board A SENSE diagnostics](docs/ACTIVE_FI_DIAG.md).
The strict, finite microsecond RAM campaign JSON/CLI for the connected
development rig is described in [Board A microsecond RAM campaigns](docs/us_campaign.md).
The source-only [shape campaign planner](docs/shape_campaign.md) validates
rectangular, ramp, triangle, and piecewise PWM duty schedules and sweeps
without opening hardware.

The [two-method offline preview](docs/DUAL_METHOD_PREVIEW.md) has strict JSON
examples for carrier-period PWM-VID sequence planning and microsecond MP2888B
GA100-reference PMBus command planning. Run either example with
`python -m board_a_host.method_preview <spec.json>`. Its fingerprints describe
calculated plans, not installed Board A output or measured target voltage.
The [one-use attempt ledger](docs/ATTEMPT_RECEIPTS.md) durably binds a reviewed
plan to source identities and requires read-only reconciliation of an ambiguous
issue. It does not send commands to a device. The [upstream port map](../docs/UPSTREAM_PORT.md)
records licenses, hardware differences and the remaining firmware bindings.

See the [folder review](../REVIEW.md) and the historical package documentation (historical sibling: `hrtim-demotest-v6.1-laboratory/hrtim-demotest-v2-copy/rd_v61/README.md`).
