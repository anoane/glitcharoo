"""Offline worksheet for the numeric part of an independent P1 measurement review."""

import hashlib
import re
from dataclasses import dataclass
from typing import TypedDict, cast

from observation_report import decode


@dataclass(frozen=True)
class ReferencePoint:
    """Reference values use thousandths of a raw ADC code."""

    index: int
    elapsed_ms: int
    value: int
    expanded_uncertainty: int


@dataclass(frozen=True)
class Reference:
    """The reviewer retains the certificate, pairing log and original samples."""

    recording_sha256: str
    certificate_sha256: str
    instrument: str
    resolution: int
    points: tuple[ReferencePoint, ...]


class Comparison(TypedDict):
    """The numeric result alone carries no calibration or release decision."""

    recording_sha256: str
    certificate_sha256: str
    instrument: str
    resolution_millicodes: int
    points: int
    maximum_error_plus_uncertainty_millicodes: int
    within_provisional_limits: bool


def _integer(value: int, lower: int, upper: int) -> bool:
    return isinstance(value, int) and not isinstance(value, bool) and lower <= value <= upper


def compare(recording: bytes, reference: Reference) -> Comparison:
    """Reject incomplete and mismatched observations before comparing any codes."""
    observed = decode(recording)
    if observed["status"] != "complete":
        raise ValueError("review requires a complete recording")
    if reference.recording_sha256 != hashlib.sha256(recording).hexdigest():
        raise ValueError("reference identifies a different recording")
    if not re.fullmatch(r"[a-f0-9]{64}", reference.certificate_sha256):
        raise ValueError("missing certificate digest")
    if not re.fullmatch(r"[A-Za-z0-9._-]{1,80}", reference.instrument):
        raise ValueError("invalid reference instrument identifier")
    if not _integer(reference.resolution, 1, 4095000):
        raise ValueError("invalid reference resolution")
    samples = cast(list[dict[str, int]], observed["samples"])
    if len(samples) != len(reference.points):
        raise ValueError("reference count mismatch")

    worst = 0
    within = reference.resolution <= 1000
    for sample, point in zip(samples, reference.points):
        if (
            not _integer(point.index, 0, 63)
            or not _integer(point.elapsed_ms, 0, 63000)
            or point.index != sample["index"]
            or point.elapsed_ms != sample["elapsed_ms"]
        ):
            raise ValueError("reference order or timing mismatch")
        if not _integer(point.value, 0, 4095000) or not _integer(
            point.expanded_uncertainty, 1, 4095000
        ):
            raise ValueError("reference value or uncertainty outside bounds")
        error = abs(sample["code"] * 1000 - point.value)
        worst = max(worst, error + point.expanded_uncertainty)
        if point.expanded_uncertainty > 1000 or worst > 2000:
            within = False
    return {
        "recording_sha256": reference.recording_sha256,
        "certificate_sha256": reference.certificate_sha256,
        "instrument": reference.instrument,
        "resolution_millicodes": reference.resolution,
        "points": len(samples),
        "maximum_error_plus_uncertainty_millicodes": worst,
        "within_provisional_limits": within,
    }
