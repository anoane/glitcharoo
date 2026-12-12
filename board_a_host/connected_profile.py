"""Pure command planning for a connected V4.3 Board A HRTIM duty playlist.

This profile uses 12-bit *duty* codes. The standalone V6.1 profile uses DAC
voltage codes and is rejected here. No function in this module opens a device.
"""

from __future__ import annotations

import binascii
import math
import struct
from typing import Any

from .common import integer


def duty_code_to_compare(code: int, period_counts: int) -> int:
    """Apply the connected firmware's exact half-up 12-bit compare mapping."""
    integer(code, 0, 4095, "duty code")
    integer(period_counts, 256, 0xFFDF, "HRTIM period")
    return (code * period_counts + 2047) // 4095


def _record(value: Any, required: set[str]) -> dict[str, Any]:
    if type(value) is not dict or set(value) != required:
        raise ValueError("connected duty profile fields")
    return value


def connected_commands(profile: dict[str, Any]) -> dict[str, Any]:
    """Build bounded connected-A configuration commands without sending them.

    ``RUN_PROGRAM`` and ``RUN_HRPWM`` are deliberately absent. A separate
    supervised control path must check physical isolation and current status.
    """
    required = {
        "firmware",
        "firmware_version",
        "extension",
        "hardware_profile",
        "classification",
        "output_unit",
        "carrier_period_counts",
        "compare_min_counts",
        "compare_max_counts",
        "tables",
        "segments",
    }
    metadata = {
        "schema",
        "source_config_sha256",
        "transfer",
        "physical_qualification",
        "model",
        "limitations",
    }
    if type(profile) is not dict or set(profile) not in (required, required | metadata):
        raise ValueError("connected duty profile fields")
    doc = profile
    if (
        doc["firmware"] != "dutbus"
        or type(doc["firmware_version"]) is not int
        or doc["firmware_version"] != 3
        or doc["extension"] != "connected_a_v61"
        or doc["hardware_profile"] != "connected_hrtim"
        or doc["classification"] != "calculated"
        or doc["output_unit"] != "duty_code_12bit"
    ):
        raise ValueError("connected HRTIM duty profile required")
    transfer: dict[str, Any] = {}
    if metadata <= doc.keys():
        transfer = _record(
            doc["transfer"],
            {
                "source_unit",
                "target_unit",
                "input_low_v",
                "input_high_v",
                "duty_low_code",
                "duty_high_code",
                "line_voltage_claim",
            },
        )
        model = doc["model"]
        low_v, high_v = transfer["input_low_v"], transfer["input_high_v"]
        if (
            doc["schema"] != "demotest.connected-hrtim-profile/1"
            or type(doc["source_config_sha256"]) is not str
            or len(doc["source_config_sha256"]) != 64
            or any(c not in "0123456789abcdef" for c in doc["source_config_sha256"])
            or doc["physical_qualification"] is not False
            or transfer["source_unit"] != "numerical_volt"
            or transfer["target_unit"] != "HRTIM_duty_code_12bit"
            or transfer["line_voltage_claim"] is not False
            or type(low_v) not in (int, float)
            or type(high_v) not in (int, float)
            or not math.isfinite(low_v)
            or not math.isfinite(high_v)
            or not 0 <= low_v < high_v <= 3.3
            or type(model) is not dict
            or set(model)
            != {
                "total_samples",
                "segments",
                "carrier_period_counts",
                "carrier_hz_nominal",
            }
            or type(model["segments"]) is not list
            or type(model["carrier_hz_nominal"]) not in (int, float)
            or not math.isfinite(model["carrier_hz_nominal"])
            or model["carrier_hz_nominal"] <= 0
            or type(doc["limitations"]) is not list
            or not doc["limitations"]
            or not all(type(item) is str and item for item in doc["limitations"])
        ):
            raise ValueError("invalid connected compiler metadata")
        integer(transfer["duty_low_code"], 128, 3967, "transfer low duty code")
        integer(
            transfer["duty_high_code"],
            transfer["duty_low_code"],
            3967,
            "transfer high duty code",
        )

    period = integer(doc["carrier_period_counts"], 256, 0xFFDF, "HRTIM period")
    if metadata <= doc.keys() and model["carrier_period_counts"] != period:
        raise ValueError("compiler model carrier disagrees with profile")
    minimum = integer(doc["compare_min_counts"], 96, period - 96, "compare minimum")
    maximum = integer(
        doc["compare_max_counts"], minimum, period - 96, "compare maximum"
    )
    tables = doc["tables"]
    segments = doc["segments"]
    if type(tables) is not list or not 1 <= len(tables) <= 4:
        raise ValueError("connected table count")
    if type(segments) is not list or not 1 <= len(segments) <= 8:
        raise ValueError("connected segment count")
    if metadata <= doc.keys() and (
        len(model["segments"]) != len(segments)
        or model["total_samples"]
        != sum(
            segment.get("duration_ms", 0)
            for segment in segments
            if type(segment) is dict
        )
    ):
        raise ValueError("compiler model duration disagrees with profile")
    if metadata <= doc.keys():
        model_fields = {
            "samples",
            "rms_error_duty_code",
            "maximum_abs_error_duty_code",
            "rms_error_compare_counts",
            "maximum_abs_error_compare_counts",
            "predicted_duty_code_min",
            "predicted_duty_code_max",
            "predicted_compare_min",
            "predicted_compare_max",
            "segment",
        }
        for index, row in enumerate(model["segments"]):
            if (
                type(row) is not dict
                or set(row) != model_fields
                or row["segment"] != index
            ):
                raise ValueError("compiler segment model fields")

    # Leave the legacy HRTIM modulator idle before the connected playlist owns
    # compare updates. OUT 0 keeps TA1 disabled throughout configuration.
    commands = [
        "MOD OFF",
        "SLEW 0",
        "LEVEL P",
        "OUT 0",
        f"PER {period}",
        f"LIM {minimum} {maximum}",
    ]
    table_crcs: dict[int, int] = {}
    for raw_table in tables:
        table = _record(raw_table, {"bank", "values"})
        bank = integer(table["bank"], 0, 3, "table bank")
        values = table["values"]
        if bank in table_crcs or type(values) is not list or not 2 <= len(values) <= 64:
            raise ValueError("duplicate bank or invalid table size")
        checked = [integer(value, 0, 4095, "table value") for value in values]
        raw = struct.pack("<I", len(checked)) + b"".join(
            struct.pack("<H", value) for value in checked
        )
        crc = binascii.crc32(raw) & 0xFFFFFFFF
        table_crcs[bank] = crc
        commands.append(f"WAVE_TABLE_BEGIN {bank} {len(checked)}")
        commands.extend(
            f"WAVE_TABLE_SET {bank} {index} {value}"
            for index, value in enumerate(checked)
        )
        commands.append(f"WAVE_TABLE_COMMIT {bank} {crc}")

    program_raw = struct.pack("<I", len(segments))
    commands.append(f"PROGRAM_BEGIN {len(segments)}")
    endpoints = []
    total_ms = 0
    modes = {"hold": 0, "linear": 1, "nearest": 2}
    for index, raw_segment in enumerate(segments):
        segment = _record(
            raw_segment,
            {
                "bank",
                "period_ms",
                "low_code",
                "high_code",
                "phase",
                "interpolation",
                "repetitions",
                "duration_ms",
            },
        )
        bank = integer(segment["bank"], 0, 3, "segment bank")
        if bank not in table_crcs:
            raise ValueError("segment references an uncommitted bank")
        period_ms = integer(segment["period_ms"], 20, 10000, "segment period")
        # The shared playlist core currently keeps the V6.1 endpoint envelope.
        low = integer(segment["low_code"], 128, 3967, "low duty code")
        high = integer(segment["high_code"], low, 3967, "high duty code")
        if metadata <= doc.keys() and (
            low != transfer["duty_low_code"] or high != transfer["duty_high_code"]
        ):
            raise ValueError("segment endpoints disagree with declared transfer")
        phase = integer(segment["phase"], 0, 65535, "segment phase")
        mode = segment["interpolation"]
        if type(mode) is not str or mode not in modes:
            raise ValueError("segment interpolation")
        repeats = integer(segment["repetitions"], 1, 1500, "segment repetitions")
        duration = integer(segment["duration_ms"], 1, 30000, "segment duration")
        if duration > period_ms * repeats or total_ms + duration > 30000:
            raise ValueError("segment exceeds the bounded lease")
        low_compare = duty_code_to_compare(low, period)
        high_compare = duty_code_to_compare(high, period)
        if low_compare < minimum or high_compare > maximum:
            raise ValueError("duty endpoint outside HRTIM compare limits")
        total_ms += duration
        fields = (
            index,
            bank,
            period_ms,
            low,
            high,
            phase,
            modes[mode],
            repeats,
            duration,
        )
        commands.append("PROGRAM_SEG " + " ".join(str(value) for value in fields))
        program_raw += struct.pack("<9I", *fields[1:], table_crcs[bank])
        endpoints.append(
            {"segment": index, "low_compare": low_compare, "high_compare": high_compare}
        )
    commands.extend(("PROGRAM_COMMIT", "PROGRAM?"))
    return {
        "commands": commands,
        "expected_program_crc": binascii.crc32(program_raw) & 0xFFFFFFFF,
        "table_crcs": {str(bank): crc for bank, crc in table_crcs.items()},
        "carrier_period_counts": period,
        "compare_min_counts": minimum,
        "compare_max_counts": maximum,
        "endpoint_compare_counts": endpoints,
        "duration_ms": total_ms,
        "segments": len(segments),
        "starts_output": False,
        "transmission": "none",
        "target": "connected V4.3 Board A HRTIM duty path",
    }
