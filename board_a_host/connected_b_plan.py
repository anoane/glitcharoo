"""Pure, bounded typed source plan for the connected dual-mode Board B.

The plan uses the optional native Pico dual profile. It does not open a port,
qualify a fixture, or claim that a waveform reached Board A or LINE.
"""

from __future__ import annotations

from typing import Any

from .common import integer

SHAPES = {"step", "tri", "sine", "saw", "rsaw", "sqr", "trap", "dc"}


def _record(value: Any, keys: set[str]) -> dict[str, Any]:
    if type(value) is not dict or set(value) != keys:
        raise ValueError("connected Board B source action fields")
    return value


def _checked_action(value: Any) -> dict[str, Any]:
    if type(value) is not dict or type(value.get("op")) is not str:
        raise ValueError("connected Board B typed source action required")
    action = value.copy()
    op = action["op"]
    if op == "gpu_out":
        _record(action, {"op", "mode"})
        if action["mode"] not in ("z", "low", "on"):
            raise ValueError("GPU output mode")
    elif op == "gpu_period":
        _record(action, {"op", "period_counts"})
        integer(action["period_counts"], 256, 65503, "GPU period")
    elif op == "gpu_duty":
        _record(action, {"op", "compare_counts"})
        integer(action["compare_counts"], 96, 65407, "GPU compare")
    elif op == "gpu_level":
        _record(action, {"op", "mode"})
        if action["mode"] not in ("low", "high", "pwm"):
            raise ValueError("GPU level")
    elif op == "gpu_mod":
        shape = action.get("shape")
        if type(shape) is not str:
            raise ValueError("GPU modulation shape")
        if shape == "off":
            _record(action, {"op", "shape"})
        elif shape == "ramp":
            _record(action, {"op", "shape", "low_counts", "high_counts", "period_ms"})
            integer(action["low_counts"], 96, 65407, "GPU modulation low")
            integer(
                action["high_counts"],
                action["low_counts"],
                65407,
                "GPU modulation high",
            )
            integer(action["period_ms"], 1, 30000, "GPU ramp period")
        elif shape in SHAPES:
            _record(
                action,
                {"op", "shape", "low_counts", "high_counts", "period_ms", "cycles"},
            )
            integer(action["low_counts"], 96, 65407, "GPU modulation low")
            integer(
                action["high_counts"],
                action["low_counts"],
                65407,
                "GPU modulation high",
            )
            integer(action["period_ms"], 1, 30000, "GPU modulation period")
            integer(action["cycles"], 1, 30000, "GPU modulation cycles")
            if action["period_ms"] * action["cycles"] > 30000:
                raise ValueError("GPU modulation exceeds finite source window")
        else:
            raise ValueError("GPU modulation shape")
    elif op == "gpu_gap":
        _record(action, {"op", "duration_us", "level"})
        integer(action["duration_us"], 1, 5000000, "GPU gap duration")
        integer(action["level"], 0, 1, "GPU gap level")
    elif op == "gpu_blip":
        if action.get("mode") == "compare":
            _record(action, {"op", "mode", "compare_counts", "periods"})
            integer(action["compare_counts"], 96, 65407, "GPU blip compare")
        else:
            _record(action, {"op", "mode", "periods"})
            if action["mode"] not in ("low", "high"):
                raise ValueError("GPU blip mode")
        integer(action["periods"], 1, 10000, "GPU blip periods")
    elif op in ("dac_s", "dac_g"):
        if action.get("mode") == "off":
            _record(action, {"op", "mode"})
        else:
            _record(action, {"op", "millivolts"})
            integer(action["millivolts"], 0, 3300, "DAC millivolts")
    elif op == "dac_s_mod":
        shape = action.get("shape")
        if type(shape) is not str:
            raise ValueError("SENSE DAC modulation shape")
        if shape == "off":
            _record(action, {"op", "shape"})
        elif shape in SHAPES:
            _record(
                action,
                {"op", "shape", "low_mv", "high_mv", "period_ms", "cycles"},
            )
            integer(action["low_mv"], 0, 3300, "SENSE DAC low")
            integer(action["high_mv"], action["low_mv"], 3300, "SENSE DAC high")
            integer(action["period_ms"], 1, 30000, "SENSE DAC modulation period")
            integer(action["cycles"], 1, 30000, "SENSE DAC modulation cycles")
            if action["period_ms"] * action["cycles"] > 30000:
                raise ValueError("SENSE DAC modulation exceeds finite source window")
        else:
            raise ValueError("SENSE DAC modulation shape")
    else:
        raise ValueError("unsupported connected Board B source operation")
    return action


def plan(profile: dict[str, Any]) -> dict[str, Any]:
    """Validate source actions and surround them with a finite firmware lease."""
    doc = _record(profile, {"lease_ms", "duration_ms", "actions"})
    lease_ms = integer(doc["lease_ms"], 200, 30000, "Board B source lease")
    duration_ms = integer(
        doc["duration_ms"], 1, lease_ms - 100, "Board B source duration"
    )
    actions = doc["actions"]
    if type(actions) is not list or not 1 <= len(actions) <= 32:
        raise ValueError("connected Board B source action count")
    checked = [_checked_action(action) for action in actions]
    for action in checked:
        op = action["op"]
        if op == "gpu_gap" and action["duration_us"] + 100000 > lease_ms * 1000:
            raise ValueError("GPU gap exceeds finite source lease")
        if op == "gpu_blip" and lease_ms < 250:
            raise ValueError("GPU blip requires source lease margin")
        if op in ("gpu_mod", "dac_s_mod") and action["shape"] != "off":
            cycles = action.get("cycles", 1)
            if action["period_ms"] * cycles + 100 > lease_ms:
                raise ValueError("modulation exceeds finite source lease")
            if (cycles != 1 or action["shape"] != "ramp") and (
                action["period_ms"] * cycles > duration_ms
            ):
                raise ValueError("modulation exceeds planned source duration")
    return {
        "schema": "demotest.connected-b-source-plan/1",
        "classification": "calculated",
        "physical_qualification": False,
        "lease_ms": lease_ms,
        "duration_ms": duration_ms,
        "requests": [
            {"op": "source_lease", "lease_ms": lease_ms},
            *checked,
            {"op": "source_lease", "lease_ms": 0},
        ],
        "waveform_verified": False,
    }
