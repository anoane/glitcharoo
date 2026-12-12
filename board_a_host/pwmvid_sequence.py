"""Compile bounded PWM-VID duty sequences without opening hardware.

The cumulative, absolute-carrier-period timing method is adapted from
kate-land/ga100vfi (local checkout b71e3990cc652a07cdbb5c6d1192e3e8116692d2,
MIT license in third_party_licenses/kate-land-ga100vfi-MIT.txt). This module
uses Board A's 12-bit duty-code units instead of
that project's STM32G431 TIM1 CCR and wire protocol. Its CRC and SHA-256 bind
an offline plan; they are not a Board A firmware upload or an electrical
qualification.
"""

from __future__ import annotations

import hashlib
import json
import re
import zlib
from dataclasses import dataclass
from decimal import ROUND_HALF_UP, Decimal, InvalidOperation
from typing import Any

NS_PER_SECOND = 1_000_000_000
DUTY_FULL_SCALE = 4095
MAX_SEGMENTS = 32
MAX_PERIODS = 0xFFFFFFFF
MAX_SEQUENCE_NS = 29_999_000_000
FORMAT = "glitcharoo-pwmvid-sequence/1"
MIN_BOARD_A_CARRIER_HZ = 83_050
MAX_BOARD_A_CARRIER_HZ = 21_250_000
EXECUTION_STATUS = "offline_requires_HRTIM_period_binding"
_EVIDENCE_PATTERN = re.compile(r"^[A-Za-z0-9._:/-]{1,128}$")


def _integer(value: object, name: str) -> int:
    if type(value) is not int:
        raise ValueError(name + " must be an integer")
    return value


def _canonical(value: dict[str, object]) -> bytes:
    return json.dumps(
        value, sort_keys=True, separators=(",", ":"), ensure_ascii=True
    ).encode("ascii")


@dataclass(frozen=True)
class PwmVidCalibration:
    """Two measured rail-voltage/duty-code endpoints for one target profile.

    The evidence ID identifies the measurement record. A supplied object
    asserts that the endpoints were measured; this offline module cannot
    establish their electrical accuracy or safety.
    """

    profile_id: str
    evidence_id: str
    mv1: int
    code1: int
    mv2: int
    code2: int

    def __post_init__(self) -> None:
        for name, value in (
            ("profile_id", self.profile_id),
            ("evidence_id", self.evidence_id),
        ):
            if type(value) is not str or _EVIDENCE_PATTERN.fullmatch(value) is None:
                raise ValueError(name + " must be a nonempty ASCII evidence label")
        for name, number in (
            ("mv1", self.mv1),
            ("mv2", self.mv2),
            ("code1", self.code1),
            ("code2", self.code2),
        ):
            _integer(number, name)
        if not (0 <= self.mv1 < self.mv2 <= 65535):
            raise ValueError("measured millivolt endpoints must increase")
        if not (
            1 <= self.code1 < DUTY_FULL_SCALE
            and 1 <= self.code2 < DUTY_FULL_SCALE
            and self.code1 != self.code2
        ):
            raise ValueError("measured duty-code endpoints must differ")

    def fingerprint(self) -> str:
        record: dict[str, object] = {
            "profile_id": self.profile_id,
            "evidence_id": self.evidence_id,
            "mv1": self.mv1,
            "code1": self.code1,
            "mv2": self.mv2,
            "code2": self.code2,
        }
        return hashlib.sha256(_canonical(record)).hexdigest()

    def code_for_mv(self, value: object) -> int:
        mv = _integer(value, "mv")
        if not self.mv1 <= mv <= self.mv2:
            raise ValueError("mv is outside measured profile endpoints")
        numerator = (mv - self.mv1) * (self.code2 - self.code1)
        denominator = self.mv2 - self.mv1
        rounded = (abs(numerator) + denominator // 2) // denominator
        return self.code1 + (rounded if numerator >= 0 else -rounded)


@dataclass(frozen=True)
class PwmVidStep:
    index: int
    start_period: int
    end_period: int
    duty_code: int
    requested_end_ns: int
    end_error_ns_numerator: int


@dataclass(frozen=True)
class PwmVidPlan:
    """Immutable offline plan; each step ends at an exclusive period index."""

    carrier_hz: int
    min_code: int
    max_code: int
    background_code: int
    post_code: int
    steps: tuple[PwmVidStep, ...]
    total_periods: int
    calibration_sha256: str | None
    canonical_bytes: bytes
    crc32: int
    sha256: str
    execution_status: str

    def as_dict(self) -> dict[str, Any]:
        """Return a detached JSON-compatible copy of the canonical plan."""
        value: dict[str, Any] = json.loads(self.canonical_bytes)
        return value


def _duty_percent_code(value: object) -> int:
    if type(value) not in (str, int):
        raise ValueError("duty_pct must be a decimal string or integer")
    try:
        percent = Decimal(str(value))
    except (InvalidOperation, ValueError) as exc:
        raise ValueError("duty_pct is not a decimal number") from exc
    if not percent.is_finite() or not 0 <= percent <= 100:
        raise ValueError("duty_pct must be within 0..100")
    result = percent * DUTY_FULL_SCALE / 100
    return int(result.quantize(Decimal(1), rounding=ROUND_HALF_UP))


def _target_code(
    target: object,
    min_code: int,
    max_code: int,
    calibration: PwmVidCalibration | None,
) -> int:
    if target == "lowest":
        code = min_code
    elif type(target) is dict and len(target) == 1:
        key, value = next(iter(target.items()))
        if key == "duty_code":
            code = _integer(value, "duty_code")
        elif key == "duty_pct":
            code = _duty_percent_code(value)
        elif key == "mv":
            if calibration is None:
                raise ValueError("millivolt targets require a measured calibration")
            code = calibration.code_for_mv(value)
        else:
            raise ValueError("unknown PWM-VID target kind")
    else:
        raise ValueError("target must contain exactly one duty_code, duty_pct or mv")
    if not min_code <= code <= max_code:
        raise ValueError("duty code is outside the configured envelope")
    if calibration is not None:
        low, high = sorted((calibration.code1, calibration.code2))
        if not low <= code <= high:
            raise ValueError("duty code is outside measured profile endpoints")
    return code


def _period_boundary(cumulative_ns: int, carrier_hz: int) -> int:
    return (cumulative_ns * carrier_hz + NS_PER_SECOND // 2) // NS_PER_SECOND


def compile_sequence(
    spec: object,
    *,
    carrier_hz: int,
    min_code: int = 128,
    max_code: int = 3967,
    calibration: PwmVidCalibration | None = None,
) -> PwmVidPlan:
    """Compile requested durations to one common PWM-period time origin.

    The output is a preview and fingerprint, not a command to Board A. Adjacent
    repeated step codes are rejected as duplicate segments. The first step may
    match background to express a deliberate pre-action delay.
    """
    carrier_hz = _integer(carrier_hz, "carrier_hz")
    min_code = _integer(min_code, "min_code")
    max_code = _integer(max_code, "max_code")
    if not MIN_BOARD_A_CARRIER_HZ <= carrier_hz <= MAX_BOARD_A_CARRIER_HZ:
        raise ValueError("carrier_hz leaves Board A's arithmetic HRTIM range")
    if not 1 <= min_code <= max_code < DUTY_FULL_SCALE:
        raise ValueError("invalid 12-bit duty-code envelope")
    if calibration is not None and type(calibration) is not PwmVidCalibration:
        raise ValueError("calibration must be a PwmVidCalibration")
    if type(spec) is not dict or set(spec) != {"background", "steps", "post"}:
        raise ValueError("plan requires exactly background, steps and post")
    items = spec["steps"]
    if type(items) is not list or not 1 <= len(items) <= MAX_SEGMENTS:
        raise ValueError("steps must contain 1..32 segments")

    background = _target_code(spec["background"], min_code, max_code, calibration)
    post = _target_code(spec["post"], min_code, max_code, calibration)
    steps: list[PwmVidStep] = []
    cumulative_ns = 0
    previous_period = 0
    previous_code: int | None = None
    for index, item in enumerate(items):
        if type(item) is not dict or set(item) != {"target", "duration_ns"}:
            raise ValueError("each step requires exactly target and duration_ns")
        code = _target_code(item["target"], min_code, max_code, calibration)
        if code == previous_code:
            raise ValueError("adjacent duplicate duty-code segments")
        duration_ns = _integer(item["duration_ns"], "duration_ns")
        if duration_ns <= 0:
            raise ValueError("duration_ns must be positive")
        cumulative_ns += duration_ns
        if cumulative_ns > MAX_SEQUENCE_NS:
            raise ValueError("sequence exceeds Board A's 30-second lease margin")
        end_period = _period_boundary(cumulative_ns, carrier_hz)
        if end_period <= previous_period:
            raise ValueError("step is shorter than one representable carrier period")
        if end_period > MAX_PERIODS:
            raise ValueError("sequence exceeds 32-bit carrier-period index")
        steps.append(
            PwmVidStep(
                index=index,
                start_period=previous_period,
                end_period=end_period,
                duty_code=code,
                requested_end_ns=cumulative_ns,
                end_error_ns_numerator=(
                    end_period * NS_PER_SECOND - cumulative_ns * carrier_hz
                ),
            )
        )
        previous_period = end_period
        previous_code = code

    profile_hash = calibration.fingerprint() if calibration is not None else None
    record: dict[str, object] = {
        "format": FORMAT,
        "execution_status": EXECUTION_STATUS,
        "carrier_hz": carrier_hz,
        "min_code": min_code,
        "max_code": max_code,
        "background_code": background,
        "post_code": post,
        "calibration_sha256": profile_hash,
        "total_periods": previous_period,
        "end_error_ns_denominator": carrier_hz,
        "steps": [
            {
                "index": step.index,
                "start_period": step.start_period,
                "end_period": step.end_period,
                "duty_code": step.duty_code,
                "requested_end_ns": step.requested_end_ns,
                "end_error_ns_numerator": step.end_error_ns_numerator,
            }
            for step in steps
        ],
    }
    data = _canonical(record)
    return PwmVidPlan(
        carrier_hz=carrier_hz,
        min_code=min_code,
        max_code=max_code,
        background_code=background,
        post_code=post,
        steps=tuple(steps),
        total_periods=previous_period,
        calibration_sha256=profile_hash,
        canonical_bytes=data,
        crc32=zlib.crc32(data) & 0xFFFFFFFF,
        sha256=hashlib.sha256(data).hexdigest(),
        execution_status=EXECUTION_STATUS,
    )


def load_sequence_json(data: str) -> dict[str, object]:
    """Parse a JSON plan while rejecting duplicate keys at every depth."""

    def unique_pairs(pairs: list[tuple[str, object]]) -> dict[str, object]:
        result: dict[str, object] = {}
        for key, value in pairs:
            if key in result:
                raise ValueError("duplicate JSON field: " + key)
            result[key] = value
        return result

    parsed: object = json.loads(data, object_pairs_hook=unique_pairs)
    if type(parsed) is not dict:
        raise ValueError("plan JSON must be an object")
    return parsed
