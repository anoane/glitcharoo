"""Offline entry point for the two upstream-derived regulator control methods.

This command compiles typed plans and prints fingerprints. It never opens a
Board A transport, changes an output or claims a measured target-rail trace.
"""

# ruff: noqa: UP045 - Optional annotations also parse on Python 3.9.

from __future__ import annotations

import argparse
import sys
from dataclasses import asdict, fields
from pathlib import Path
from typing import Any, Optional

from .common import decode, encode
from .pmbus_timeline import DipTrain, TargetProfile, compile_timeline
from .pwmvid_sequence import PwmVidCalibration, compile_sequence

SCHEMA = "glitcharoo.method-preview/1"
MAX_INPUT_BYTES = 1024 * 1024


def _object(value: Any, keys: set[str], label: str) -> dict[str, Any]:
    if type(value) is not dict or set(value) != keys:
        raise ValueError(label + " fields")
    return value


def _fields(cls: Any) -> set[str]:
    return {entry.name for entry in fields(cls)}


def preview(spec: Any) -> dict[str, Any]:
    """Compile exactly one typed method while preserving its original units."""
    header = _object(spec, {"schema", "method", "profile", "plan"}, "method preview")
    if header["schema"] != SCHEMA:
        raise ValueError("method preview schema")
    method = header["method"]
    if method == "pwm_vid":
        profile_data = _object(
            header["profile"],
            {"carrier_hz", "min_code", "max_code", "calibration"},
            "PWM-VID profile",
        )
        calibration_data = profile_data["calibration"]
        calibration = None
        if calibration_data is not None:
            calibration = PwmVidCalibration(
                **_object(
                    calibration_data,
                    _fields(PwmVidCalibration),
                    "PWM-VID calibration",
                )
            )
        plan = compile_sequence(
            header["plan"],
            carrier_hz=profile_data["carrier_hz"],
            min_code=profile_data["min_code"],
            max_code=profile_data["max_code"],
            calibration=calibration,
        )
        return {
            "schema": SCHEMA,
            "method": method,
            "classification": "calculated",
            "execution_status": plan.execution_status,
            "fingerprint_sha256": plan.sha256,
            "crc32": plan.crc32,
            "plan": plan.as_dict(),
        }
    if method == "pmbus":
        target = TargetProfile(
            **_object(header["profile"], _fields(TargetProfile), "PMBus profile")
        )
        train = DipTrain(**_object(header["plan"], _fields(DipTrain), "PMBus train"))
        timeline = compile_timeline(target, train)
        return {
            "schema": SCHEMA,
            "method": method,
            "classification": "calculated",
            "execution_status": "offline_no_Board_A_microsecond_backend",
            "fingerprint_sha256": timeline.fingerprint_sha256,
            "profile": asdict(target),
            "train": asdict(train),
            "command_register": timeline.command_register,
            "events": [asdict(event) for event in timeline.events],
            "command_window_us": timeline.command_window_us,
        }
    raise ValueError("unsupported actuator method")


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("spec", type=Path, help="strict JSON method preview")
    args = parser.parse_args(argv)
    with args.spec.open("rb") as spec_file:
        raw = spec_file.read(MAX_INPUT_BYTES + 1)
    if not 1 <= len(raw) <= MAX_INPUT_BYTES:
        parser.error("method preview input must be 1..1048576 bytes")
    try:
        result = preview(decode(raw))
    except (TypeError, ValueError) as exc:
        parser.error(str(exc))
    sys.stdout.buffer.write(encode(result) + b"\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
