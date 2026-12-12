"""Both actuator methods retain distinct units and offline status."""

import copy
from pathlib import Path

import pytest

from board_a_host.common import decode
from board_a_host.method_preview import MAX_INPUT_BYTES, main, preview

EXAMPLES = Path(__file__).resolve().parents[1] / "examples"


def _example(name):
    return decode((EXAMPLES / name).read_bytes())


def test_pwm_vid_preview_uses_period_and_duty_units() -> None:
    result = preview(_example("method_pwm_vid.json"))
    assert result["method"] == "pwm_vid"
    assert result["classification"] == "calculated"
    assert result["execution_status"] == "offline_requires_HRTIM_period_binding"
    assert result["plan"]["total_periods"] == 2700
    assert [step["duty_code"] for step in result["plan"]["steps"]] == [1800, 2000]
    assert "events" not in result


def test_pmbus_preview_uses_microseconds_and_regulator_codes() -> None:
    result = preview(_example("method_pmbus_synthetic.json"))
    assert result["method"] == "pmbus"
    assert result["classification"] == "calculated"
    assert result["execution_status"] == "offline_no_Board_A_microsecond_backend"
    assert result["command_register"] == 0x21
    assert [event["at_us"] for event in result["events"]] == [
        -177,
        21,
        171,
        369,
        519,
        717,
        767,
    ]
    assert "duty_code" not in result["events"][0]


def test_cross_method_fields_and_uncalibrated_voltage_are_rejected() -> None:
    pwm = _example("method_pwm_vid.json")
    mixed = copy.deepcopy(pwm)
    mixed["plan"]["steps"][0]["target"] = {"mv": 331}
    with pytest.raises(ValueError, match="measured calibration"):
        preview(mixed)
    mixed = copy.deepcopy(pwm)
    mixed["plan"]["v_dip_mv"] = 331
    with pytest.raises(ValueError, match="each step|plan"):
        preview(mixed)
    pmbus = _example("method_pmbus_synthetic.json")
    pmbus["plan"]["duty_code"] = 1800
    with pytest.raises(ValueError, match="PMBus train fields"):
        preview(pmbus)


def test_fingerprint_changes_with_source_calibration() -> None:
    spec = _example("method_pmbus_synthetic.json")
    first = preview(spec)["fingerprint_sha256"]
    spec["profile"]["calibration_sha256"] = "b" * 64
    second = preview(spec)["fingerprint_sha256"]
    assert first != second


def test_duplicate_json_keys_are_rejected_before_preview() -> None:
    with pytest.raises(ValueError, match="duplicate JSON key"):
        decode('{"method":"pmbus","method":"pwm_vid"}')


def test_cli_rejects_input_over_limit(tmp_path: Path) -> None:
    oversized = tmp_path / "oversized.json"
    oversized.write_bytes(b" " * (MAX_INPUT_BYTES + 1))
    with pytest.raises(SystemExit) as exc:
        main([str(oversized)])
    assert exc.value.code == 2
