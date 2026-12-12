"""Bounded JSON and integrity helpers shared by the V6.1 host application."""

import hashlib
import json
import math
from pathlib import Path

MAX_BYTES = 64 * 1024 * 1024
CLASSES = (
    "simulated",
    "calculated",
    "firmware-measured",
    "instrument-recorded-unverified",
)
ROOT = Path(__file__).resolve().parents[1]


def pairs(items):
    out = {}
    for key, value in items:
        if key in out:
            raise ValueError("duplicate JSON key: " + key)
        out[key] = value
    return out


def decode(raw):
    if not isinstance(raw, (bytes, str)) or not 1 <= len(raw) <= MAX_BYTES:
        raise ValueError("JSON input size")

    def invalid(value):
        raise ValueError("nonfinite JSON: " + value)

    return json.loads(raw, object_pairs_hook=pairs, parse_constant=invalid)


def encode(value):
    return json.dumps(
        value, sort_keys=True, separators=(",", ":"), allow_nan=False
    ).encode("utf-8")


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def read(path):
    with Path(path).open("rb") as f:
        value = f.read(MAX_BYTES + 1)
    if len(value) > MAX_BYTES:
        raise ValueError("input exceeds 64 MiB")
    return value


def integer(value, low, high, name):
    if type(value) is not int or not low <= value <= high:
        raise ValueError(name + " outside integer bounds")
    return value


def number(value, low, high, name):
    if (
        type(value) not in (int, float)
        or not math.isfinite(value)
        or not low <= value <= high
    ):
        raise ValueError(name + " outside finite bounds")
    return value


def label(value):
    if (
        not isinstance(value, str)
        or not value.strip()
        or len(value) > 256
        or any(ord(x) < 32 for x in value)
    ):
        raise ValueError("invalid label")
    return value


def utc():
    from datetime import datetime, timezone

    return datetime.now(timezone.utc).isoformat()
