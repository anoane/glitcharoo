"""Synthetic comparisons only. No certificate or physical test is implied."""

import hashlib
import zlib
from dataclasses import replace
from pathlib import Path

import pytest

from review_reference import Reference, ReferencePoint, compare

FIXTURE = (Path(__file__).parent / "data" / "simulated_adc.pad").read_bytes()
REFERENCE = Reference(
    hashlib.sha256(FIXTURE).hexdigest(),
    hashlib.sha256(b"synthetic exercise only").hexdigest(),
    "simulator",
    1000,
    tuple(ReferencePoint(i, i, 1365000 * i, 1000) for i in range(4)),
)


@pytest.mark.parametrize(
    ("value", "uncertainty", "resolution", "expected"),
    [
        (1000, 1000, 1000, True),
        (1001, 1000, 1000, False),
        (0, 1001, 1000, False),
        (0, 1000, 1001, False),
    ],
)
def test_limits(value: int, uncertainty: int, resolution: int, expected: bool) -> None:
    first = ReferencePoint(0, 0, value, uncertainty)
    reference = replace(REFERENCE, points=(first, *REFERENCE.points[1:]), resolution=resolution)
    comparison = compare(FIXTURE, reference)
    assert comparison["within_provisional_limits"] is expected
    assert comparison["maximum_error_plus_uncertainty_millicodes"] == value + uncertainty


@pytest.mark.parametrize(
    "reference",
    [
        replace(REFERENCE, recording_sha256="0" * 64),
        replace(REFERENCE, certificate_sha256=""),
        replace(REFERENCE, instrument=""),
        replace(REFERENCE, resolution=0),
        replace(REFERENCE, points=REFERENCE.points[:-1]),
        replace(REFERENCE, points=tuple(reversed(REFERENCE.points))),
    ],
)
def test_bad_provenance(reference: Reference) -> None:
    with pytest.raises(ValueError):
        compare(FIXTURE, reference)


@pytest.mark.parametrize(
    "point",
    [
        ReferencePoint(0, 1, 1, 1),
        ReferencePoint(0, 0, -1, 1),
        ReferencePoint(0, 0, 1, 0),
        ReferencePoint(0, 0, True, 1),
        ReferencePoint(0, 0, 4095001, 1),
    ],
)
def test_bad_point(point: ReferencePoint) -> None:
    with pytest.raises(ValueError):
        compare(FIXTURE, replace(REFERENCE, points=(point, *REFERENCE.points[1:])))


def test_partial() -> None:
    body = FIXTURE[:10] + b"\x02\x00" + FIXTURE[12:-4]
    data = body + zlib.crc32(body).to_bytes(4, "little")
    with pytest.raises(ValueError, match="complete"):
        compare(data, REFERENCE)
