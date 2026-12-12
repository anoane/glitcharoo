"""Translate a compiled V6.1 DAC playlist to typed dual-mode Board B requests.

Board B PA4 already reaches Board A SENSE on rig W. This plan never claims a
voltage on LINE or an output from Board A PA4, and never opens a device.
"""

from __future__ import annotations

from typing import Any

from . import standalone


def _typed(command: str) -> dict[str, Any]:
    words = command.split()
    name = words[0]
    values = [int(value) for value in words[1:]]
    if name == "WAVE_TABLE_BEGIN" and len(values) == 2:
        return {"op": "dac_s_table_begin", "bank": values[0], "length": values[1]}
    if name == "WAVE_TABLE_SET" and len(values) == 3:
        return {
            "op": "dac_s_table_set",
            "bank": values[0],
            "index": values[1],
            "value": values[2],
        }
    if name == "WAVE_TABLE_COMMIT" and len(values) == 2:
        return {"op": "dac_s_table_commit", "bank": values[0], "crc": values[1]}
    if name == "PROGRAM_BEGIN" and len(values) == 1:
        return {"op": "dac_s_program_begin", "segments": values[0]}
    if name == "PROGRAM_SEG" and len(values) == 9:
        return {
            "op": "dac_s_program_segment",
            "index": values[0],
            "bank": values[1],
            "period_ms": values[2],
            "low_code": values[3],
            "high_code": values[4],
            "phase": values[5],
            "interpolation": values[6],
            "repetitions": values[7],
            "duration_ms": values[8],
        }
    if name == "PROGRAM_COMMIT" and not values:
        return {"op": "dac_s_program_commit"}
    if name == "PROGRAM?" and not values:
        return {"op": "dac_s_program_status"}
    raise ValueError("unsupported standalone DAC command in connected B plan")


def plan(profile: dict[str, Any]) -> dict[str, Any]:
    """Use the standalone CRC model with the connected Board B signal route."""
    if type(profile) is not dict:
        raise ValueError("compiled DAC profile object required")
    try:
        checked = standalone.commands(profile)
    except (AttributeError, IndexError, KeyError, OverflowError, TypeError) as exc:
        raise ValueError("invalid compiled DAC profile") from exc
    requests = [_typed(command) for command in checked["commands"]]
    return {
        "schema": "demotest.connected-b-dac-plan/1",
        "classification": "calculated",
        "physical_qualification": False,
        "waveform_verified": False,
        "starts_output": False,
        "output_unit": "dac_code_12bit",
        "output_pin": "Board_B_PA4",
        "output_route": "Board_A_SENSE",
        "requests": requests,
        "expected_program_crc": checked["expected_program_crc"],
        "segments": checked["segments"],
        "duration_ms": checked["duration_ms"],
    }
