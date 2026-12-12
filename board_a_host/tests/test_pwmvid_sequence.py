"""Independent arithmetic and rejection checks for the offline PWM-VID plan."""

from dataclasses import FrozenInstanceError
from decimal import ROUND_HALF_UP, Decimal
from fractions import Fraction

import pytest

from board_a_host.pwmvid_sequence import (
    PwmVidCalibration,
    compile_sequence,
    load_sequence_json,
)


def _target(code):
    return {"duty_code": code}


def _spec(durations, codes, *, background=900, post=900):
    return {
        "background": _target(background),
        "steps": [
            {"target": _target(code), "duration_ns": duration}
            for code, duration in zip(codes, durations)
        ],
        "post": _target(post),
    }


def _fraction_boundary(elapsed_ns, hz):
    exact_periods = Fraction(elapsed_ns * hz, 1_000_000_000)
    rounded = exact_periods + Fraction(1, 2)
    return rounded.numerator // rounded.denominator


def test_absolute_period_rounding_uses_one_origin():
    hz = 675_000
    spec = _spec([2000, 2000, 2000], [800, 700, 600])
    plan = compile_sequence(spec, carrier_hz=hz)
    expected = [_fraction_boundary(ns, hz) for ns in (2000, 4000, 6000)]
    assert expected == [1, 3, 4]
    assert [step.end_period for step in plan.steps] == expected
    assert [step.start_period for step in plan.steps] == [0, 1, 3]
    assert plan.total_periods == 4
    assert [step.end_error_ns_numerator for step in plan.steps] == [
        period * 1_000_000_000 - requested_ns * hz
        for period, requested_ns in zip(expected, (2000, 4000, 6000))
    ]


def test_independent_fraction_oracle_for_varied_sequences():
    for hz in (83_050, 675_000, 2_000_000, 21_000_000):
        periods_ns = [1_000_000_000 // hz + 31, 2_000_000_000 // hz + 13, 47_000]
        plan = compile_sequence(_spec(periods_ns, [700, 800, 900]), carrier_hz=hz)
        elapsed = 0
        expected = []
        for duration in periods_ns:
            elapsed += duration
            expected.append(_fraction_boundary(elapsed, hz))
        assert [step.end_period for step in plan.steps] == expected


@pytest.mark.parametrize("descending", [False, True])
def test_measured_mv_interpolation_and_profile_binding(descending):
    code1, code2 = (1200, 1000) if descending else (1000, 1200)
    profile = PwmVidCalibration(
        "target-a", "measurement:fixture-17", 800, code1, 1000, code2
    )
    spec = {
        "background": {"mv": 900},
        "steps": [
            {"target": {"mv": 900}, "duration_ns": 10_000},
            {"target": {"mv": 850}, "duration_ns": 10_000},
        ],
        "post": {"mv": 950},
    }
    plan = compile_sequence(
        spec, carrier_hz=675_000, min_code=1000, max_code=1200, calibration=profile
    )
    oracle = lambda mv: (
        code1
        + (Decimal(mv - 800) * Decimal(code2 - code1) / Decimal(200)).quantize(
            Decimal(1), rounding=ROUND_HALF_UP
        )
    )
    assert plan.background_code == int(oracle(900))
    assert [step.duty_code for step in plan.steps] == [
        int(oracle(900)),
        int(oracle(850)),
    ]
    assert plan.post_code == int(oracle(950))
    assert plan.calibration_sha256 == profile.fingerprint()
    assert plan.as_dict()["calibration_sha256"] == profile.fingerprint()


def test_duty_percent_and_signed_half_ties():
    profile_up = PwmVidCalibration("p", "m1", 0, 100, 4, 102)
    profile_down = PwmVidCalibration("p", "m2", 0, 102, 4, 100)
    assert profile_up.code_for_mv(1) == 101
    assert profile_down.code_for_mv(1) == 101
    spec = {
        "background": {"duty_pct": "25"},
        "steps": [{"target": {"duty_pct": "50"}, "duration_ns": 2000}],
        "post": {"duty_pct": "75"},
    }
    plan = compile_sequence(spec, carrier_hz=675_000)
    assert (plan.background_code, plan.steps[0].duty_code, plan.post_code) == (
        1024,
        2048,
        3071,
    )


def test_canonical_fingerprint_is_stable_and_plan_is_immutable():
    spec = _spec([2000, 2000, 2000], [800, 700, 600])
    plan = compile_sequence(spec, carrier_hz=675_000)
    again = compile_sequence(
        _spec([2000, 2000, 2000], [800, 700, 600]), carrier_hz=675_000
    )
    assert plan.canonical_bytes == again.canonical_bytes
    assert plan.crc32 == again.crc32
    assert plan.sha256 == again.sha256
    assert (
        plan.sha256
        == "78db596683574c5843c020326c87615149511afed1b041760826909e218c74c8"
    )
    assert plan.crc32 == 2_958_907_183
    assert plan.execution_status == "offline_requires_HRTIM_period_binding"
    assert plan.as_dict()["execution_status"] == plan.execution_status
    spec["steps"][0]["target"]["duty_code"] = 200
    detached = plan.as_dict()
    detached["steps"][0]["duty_code"] = 200
    assert plan.steps[0].duty_code == 800
    assert plan.as_dict()["steps"][0]["duty_code"] == 800
    with pytest.raises(FrozenInstanceError):
        plan.total_periods = 0


@pytest.mark.parametrize(
    "spec",
    [
        _spec([0], [800]),
        _spec([-1], [800]),
        _spec([1], [800]),
        _spec([2000, 2000], [800, 800]),
        _spec([2000], [4095]),
        _spec([2000], [True]),
        _spec([2000], [800.0]),
        _spec([2000], [800], background=127),
        _spec([2000] * 33, list(range(800, 833))),
    ],
)
def test_invalid_or_duplicate_segments_are_rejected(spec):
    with pytest.raises(ValueError):
        compile_sequence(spec, carrier_hz=675_000)


def test_mv_requires_measured_profile_and_stays_inside_endpoints():
    spec = {
        "background": {"mv": 900},
        "steps": [{"target": {"mv": 850}, "duration_ns": 2000}],
        "post": {"mv": 900},
    }
    with pytest.raises(ValueError, match="measured calibration"):
        compile_sequence(spec, carrier_hz=675_000)
    profile = PwmVidCalibration("target", "measurement:1", 800, 1000, 1000, 1200)
    with pytest.raises(ValueError, match="measured profile endpoints"):
        compile_sequence(
            _spec([2000], [1300], background=1100, post=1100),
            carrier_hz=675_000,
            min_code=1000,
            max_code=1300,
            calibration=profile,
        )
    spec["steps"][0]["target"] = {"mv": 1001}
    with pytest.raises(ValueError, match="measured profile endpoints"):
        compile_sequence(
            spec, carrier_hz=675_000, min_code=1000, max_code=1200, calibration=profile
        )


def test_json_duplicate_keys_and_invalid_plan_shape_are_rejected():
    with pytest.raises(ValueError, match="duplicate JSON field"):
        load_sequence_json(
            '{"background":1,"steps":[{"target":{"mv":900,"mv":901}}],"post":1}'
        )
    with pytest.raises(ValueError, match="plan JSON must be an object"):
        load_sequence_json("[]")
    with pytest.raises(ValueError, match="exactly"):
        compile_sequence({"background": _target(900), "steps": []}, carrier_hz=675_000)
    with pytest.raises(ValueError, match="carrier_hz"):
        compile_sequence(_spec([2000], [800]), carrier_hz=0)
    with pytest.raises(ValueError, match="carrier_hz"):
        compile_sequence(_spec([2000], [800]), carrier_hz=22_000_000)
    with pytest.raises(ValueError, match="carrier_hz"):
        compile_sequence(_spec([2000], [800]), carrier_hz=83_049)
    with pytest.raises(ValueError, match="30-second"):
        compile_sequence(_spec([29_999_000_001], [800]), carrier_hz=675_000)


def test_profile_identity_changes_fingerprint():
    spec = _spec([2000], [1100], background=1100, post=1100)
    first = PwmVidCalibration("target", "measurement:1", 800, 1000, 1000, 1200)
    second = PwmVidCalibration("target", "measurement:2", 800, 1000, 1000, 1200)
    plan1 = compile_sequence(
        spec, carrier_hz=675_000, min_code=1000, max_code=1200, calibration=first
    )
    plan2 = compile_sequence(
        spec, carrier_hz=675_000, min_code=1000, max_code=1200, calibration=second
    )
    assert plan1.sha256 != plan2.sha256
    assert plan1.crc32 != plan2.crc32
