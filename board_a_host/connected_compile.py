"""Compile numerical waveforms into explicit connected HRTIM duty programs.

Source values are numerical volts. A caller must declare the linear mapping
from those values to 12-bit HRTIM duty codes. The result predicts duty and
compare register values; it makes no claim about voltage on LINE.
"""

from __future__ import annotations

import math
from typing import Any

from . import waveform
from .common import integer
from .connected_profile import connected_commands, duty_code_to_compare


def _exact_ms(seconds: float, lower: int, name: str) -> int:
    value = seconds * 1000.0
    rounded = round(value)
    if not lower <= rounded <= 30000 or not math.isclose(
        value, rounded, rel_tol=0.0, abs_tol=1e-8
    ):
        raise ValueError(f"{name} must be an exact integer {lower}..30000 ms")
    return rounded


def _table_value(volts: float, input_low: float, input_high: float) -> int:
    if not input_low <= volts <= input_high:
        raise ValueError("numerical waveform exceeds declared duty transfer input")
    value = math.floor((volts - input_low) * 4095.0 / (input_high - input_low) + 0.5)
    return max(0, min(4095, value))


def _interpolated(table: list[int], mode: str, phase: int) -> int:
    position = phase * len(table)
    point = position >> 16
    fraction = position & 65535
    first = table[point]
    second = table[(point + 1) % len(table)]
    if mode == "nearest":
        return second if fraction >= 32768 else first
    if mode == "hold":
        return first
    difference = second - first
    part = abs(difference) * fraction // 65536
    return first + (part if difference >= 0 else -part)


def _piece(
    config: dict[str, Any],
    duration_ms: int,
    table_length: int,
    input_low: float,
    input_high: float,
    duty_low: int,
    duty_high: int,
    carrier_period: int,
) -> tuple[dict[str, Any], dict[str, Any]]:
    if config["shape"] == "concatenate":
        raise ValueError("nested connected concatenation is unsupported")
    period_ms = _exact_ms(config["period_s"], 20, "connected segment period")
    if period_ms > 10000:
        raise ValueError("connected segment period exceeds 10000 ms")
    repeats = integer(config["repetitions"], 1, 1500, "connected repetitions")
    if duration_ms > period_ms * repeats:
        raise ValueError("connected segment exceeds repetitions")

    sample = waveform._sampler(config)  # validated editor sampler
    period_s = config["period_s"]
    values = [
        _table_value(sample(index * period_s / table_length), input_low, input_high)
        for index in range(table_length)
    ]
    if duty_low == duty_high:
        values = [0 for _ in values]

    code_errors = []
    compare_errors = []
    predicted_codes = []
    predicted_compares = []
    duty_span = duty_high - duty_low
    for elapsed in range(duration_ms):
        volts = sample(elapsed / 1000.0)
        if not input_low <= volts <= input_high:
            raise ValueError("numerical waveform exceeds declared duty transfer input")
        desired_code = duty_low + duty_span * (volts - input_low) / (
            input_high - input_low
        )
        phase = ((elapsed % period_ms) * 65536 // period_ms) & 65535
        table_code = _interpolated(values, config["interpolation"], phase)
        code = duty_low + (duty_span * table_code + 2047) // 4095
        compare = duty_code_to_compare(code, carrier_period)
        code_errors.append(code - desired_code)
        compare_errors.append(compare - desired_code * carrier_period / 4095.0)
        predicted_codes.append(code)
        predicted_compares.append(compare)

    piece = {
        "bank": 0,
        "period_ms": period_ms,
        "low_code": duty_low,
        "high_code": duty_high,
        "phase": 0,
        "interpolation": config["interpolation"],
        "repetitions": repeats,
        "duration_ms": duration_ms,
    }
    model = {
        "samples": duration_ms,
        "rms_error_duty_code": math.sqrt(
            math.fsum(error * error for error in code_errors) / duration_ms
        ),
        "maximum_abs_error_duty_code": max(map(abs, code_errors)),
        "rms_error_compare_counts": math.sqrt(
            math.fsum(error * error for error in compare_errors) / duration_ms
        ),
        "maximum_abs_error_compare_counts": max(map(abs, compare_errors)),
        "predicted_duty_code_min": min(predicted_codes),
        "predicted_duty_code_max": max(predicted_codes),
        "predicted_compare_min": min(predicted_compares),
        "predicted_compare_max": max(predicted_compares),
        "table_values": values,
    }
    return piece, model


def compile_connected_hrtim(
    definition: dict[str, Any],
    *,
    input_low_v: float,
    input_high_v: float,
    duty_low_code: int,
    duty_high_code: int,
    carrier_period_counts: int = 8059,
    compare_min_counts: int = 96,
    compare_max_counts: int | None = None,
    table_length: int = 64,
) -> dict[str, Any]:
    """Return a bounded connected profile for the declared numerical transfer."""
    config = waveform.validate_config(definition)
    input_low = waveform.number(input_low_v, 0.0, 3.3, "transfer input low")
    input_high = waveform.number(input_high_v, 0.0, 3.3, "transfer input high")
    if input_high <= input_low:
        raise ValueError("transfer input high must exceed low")
    duty_low = integer(duty_low_code, 128, 3967, "duty low code")
    duty_high = integer(duty_high_code, duty_low, 3967, "duty high code")
    carrier_period = integer(carrier_period_counts, 256, 0xFFDF, "HRTIM carrier period")
    compare_min = integer(
        compare_min_counts, 96, carrier_period - 96, "HRTIM compare minimum"
    )
    compare_max = integer(
        carrier_period - 96 if compare_max_counts is None else compare_max_counts,
        compare_min,
        carrier_period - 96,
        "HRTIM compare maximum",
    )
    length = integer(table_length, 2, 64, "connected table length")

    total_ms = _exact_ms(config["duration_s"], 100, "connected duration")
    tables: list[dict[str, Any]] = []
    segments: list[dict[str, Any]] = []
    models: list[dict[str, Any]] = []

    def add_piece(source: dict[str, Any], duration: int) -> None:
        piece, model = _piece(
            source,
            duration,
            length,
            input_low,
            input_high,
            duty_low,
            duty_high,
            carrier_period,
        )
        table_values = model.pop("table_values")
        bank = next(
            (row["bank"] for row in tables if row["values"] == table_values), None
        )
        if bank is None:
            if len(tables) >= 4:
                raise ValueError("connected playlist requires more than four banks")
            bank = len(tables)
            tables.append({"bank": bank, "values": table_values})
        if len(segments) >= 8:
            raise ValueError("connected playlist requires more than eight segments")
        piece["bank"] = bank
        segments.append(piece)
        model["segment"] = len(segments) - 1
        models.append(model)

    if config["shape"] == "concatenate":
        remaining = total_ms
        for _ in range(config["repetitions"]):
            for child in config["segments"]:
                if remaining == 0:
                    break
                child_ms = _exact_ms(child["duration_s"], 1, "connected child duration")
                used = min(child_ms, remaining)
                add_piece(child, used)
                remaining -= used
            if remaining == 0:
                break
        if remaining != 0:
            raise ValueError("concatenation did not cover connected duration")
    else:
        add_piece(config, total_ms)

    profile = {
        "firmware": "dutbus",
        "firmware_version": 3,
        "extension": "connected_a_v61",
        "hardware_profile": "connected_hrtim",
        "classification": "calculated",
        "output_unit": "duty_code_12bit",
        "carrier_period_counts": carrier_period,
        "compare_min_counts": compare_min,
        "compare_max_counts": compare_max,
        "tables": tables,
        "segments": segments,
        "schema": "demotest.connected-hrtim-profile/1",
        "source_config_sha256": waveform.digest(definition),
        "transfer": {
            "source_unit": "numerical_volt",
            "target_unit": "HRTIM_duty_code_12bit",
            "input_low_v": input_low,
            "input_high_v": input_high,
            "duty_low_code": duty_low,
            "duty_high_code": duty_high,
            "line_voltage_claim": False,
        },
        "physical_qualification": False,
        "model": {
            "total_samples": sum(row["samples"] for row in models),
            "segments": models,
            "carrier_period_counts": carrier_period,
            "carrier_hz_nominal": 170000000 * 32 / carrier_period,
        },
        "limitations": [
            "Numerical volts are mapped to HRTIM duty codes by the declared transfer.",
            "The predicted compare is a digital register value, not LINE voltage.",
            "Table resynthesis and one millisecond updates approximate the definition.",
            "No connected board has been electrically qualified by this compilation.",
        ],
    }
    # Reuse the wire-plan validator before allowing a compiled result to leave.
    connected_commands(profile)
    return profile
