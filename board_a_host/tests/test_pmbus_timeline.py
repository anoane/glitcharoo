"""Independent schedule checks for the offline PMBus timeline planner."""

from dataclasses import replace

import pytest

from board_a_host.pmbus_timeline import DipTrain, TargetProfile, compile_timeline


def profile() -> TargetProfile:
    return TargetProfile(
        identity="synthetic-regulator-fixture",
        calibration_sha256="a" * 64,
        controller="MP2888B_GA100",
        address_7bit=0x25,
        nominal_mv=750,
        minimum_mv=300,
        maximum_mv=900,
        maximum_step_mv=500,
        vout_lsb_uv=6250,
        maximum_quantization_error_uv=3000,
        write_worst_us=47,
        trigger_worst_us=2,
        rail_lag_min_us=0,
        rail_lag_max_us=300,
        trigger_guard_us=4,
        maximum_window_us=5000,
    )


def train() -> DipTrain:
    return DipTrain(
        v_dip_mv=331,
        v_restore_mv=650,
        t_dip_us=-60,
        pulse_width_us=198,
        gap_us=150,
        pulse_count=3,
        burst_count=1,
        interval_us=0,
        delay_us=117,
        final_nominal_gap_us=50,
        owns_trigger=True,
    )


def test_three_pulse_schedule_uses_absolute_microsecond_times() -> None:
    result = compile_timeline(profile(), train())
    assert [(event.at_us, event.code) for event in result.events] == [
        (-177, 53),
        (21, 104),
        (171, 53),
        (369, 104),
        (519, 53),
        (717, 104),
        (767, 120),
    ]
    assert [event.planned_rail_at_us for event in result.events[:2]] == [-60, 138]
    assert result.command_window_us == 991
    assert len(result.fingerprint_sha256) == 64
    assert compile_timeline(profile(), train()).fingerprint_sha256 == (
        result.fingerprint_sha256
    )
    assert (
        compile_timeline(
            replace(profile(), calibration_sha256="b" * 64), train()
        ).fingerprint_sha256
        != result.fingerprint_sha256
    )


def test_observed_trigger_cannot_predict_a_negative_offset() -> None:
    with pytest.raises(ValueError, match="observed trigger"):
        compile_timeline(profile(), replace(train(), owns_trigger=False))


def test_write_spanning_reset_release_is_refused() -> None:
    unsafe = replace(
        train(),
        t_dip_us=-20,
        delay_us=0,
        pulse_count=1,
        gap_us=0,
    )
    with pytest.raises(ValueError, match="overlaps controlled trigger"):
        compile_timeline(profile(), unsafe)
    unsafe_after_release = replace(
        train(), t_dip_us=5, delay_us=0, pulse_count=1, gap_us=0
    )
    with pytest.raises(ValueError, match="overlaps controlled trigger"):
        compile_timeline(profile(), unsafe_after_release)
    assert compile_timeline(profile(), replace(unsafe_after_release, t_dip_us=6))


def test_write_time_and_voltage_bounds_are_target_profile_bound() -> None:
    with pytest.raises(ValueError, match="pulse width"):
        compile_timeline(profile(), replace(train(), pulse_width_us=46))
    with pytest.raises(ValueError, match="pulse gap"):
        compile_timeline(profile(), replace(train(), gap_us=46))
    with pytest.raises(ValueError, match="voltage step"):
        compile_timeline(replace(profile(), maximum_step_mv=300), train())
    with pytest.raises(ValueError, match="rail-delay compensation"):
        compile_timeline(replace(profile(), rail_lag_max_us=100), train())
    with pytest.raises(ValueError, match="target lease"):
        compile_timeline(replace(profile(), maximum_window_us=900), train())
    with pytest.raises(ValueError, match="target lease"):
        compile_timeline(profile(), replace(train(), t_dip_us=10_000))
    with pytest.raises(ValueError, match="target lease"):
        compile_timeline(profile(), replace(train(), t_dip_us=-10_000))


def test_controller_mapping_requires_explicit_ga100_quantum_and_valid_address() -> None:
    with pytest.raises(ValueError, match="referenced code quantum"):
        compile_timeline(
            replace(profile(), vout_lsb_uv=5000, maximum_quantization_error_uv=2000),
            train(),
        )
    assert compile_timeline(replace(profile(), address_7bit=0x26), train())
    with pytest.raises(ValueError, match="seven-bit PMBus address"):
        compile_timeline(replace(profile(), address_7bit=0x7F), train())
    with pytest.raises(ValueError, match="calibration digest"):
        compile_timeline(replace(profile(), calibration_sha256=""), train())


def test_burst_interval_is_after_the_previous_burst() -> None:
    short = replace(
        train(),
        t_dip_us=100,
        delay_us=0,
        pulse_count=2,
        pulse_width_us=100,
        gap_us=60,
        burst_count=2,
        interval_us=80,
    )
    result = compile_timeline(profile(), short)
    starts = [event.at_us for event in result.events if event.kind == "dip"]
    assert starts == [100, 260, 440, 600]
    assert len(result.events) == 9


def test_boolean_cannot_be_used_as_an_integer_parameter() -> None:
    with pytest.raises(ValueError):
        compile_timeline(profile(), replace(train(), pulse_count=True))
