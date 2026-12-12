"""Offline checks for already recorded P1 sensor readbacks. No device I/O."""

import hashlib
import struct
from typing import cast

from observation_report import InvalidRecording, decode

_MAILBOX = struct.Struct("<III")
_MAX_ID = 0xFFFFFFFF


def check_flash(
    *, image: bytes, application: bytes, previous: bytes, journal: bytes, journal_before: str
) -> None:
    """Compare the verified image, untouched application pages and retained journal."""
    if len(previous) != 52872 or len(application) != len(previous):
        raise ValueError("incomplete Board A application readback")
    if not 64 < len(image) <= 2048 or not application.startswith(image):
        raise ValueError("image mismatch")
    if application[2048:] != previous[2048:]:
        raise ValueError("application pages outside the diagnostic changed")
    if len(journal) != 65536 or hashlib.sha256(journal).hexdigest() != journal_before:
        raise ValueError("journal missing or changed")


def _validated_pair(pair: tuple[bytes, bytes]) -> tuple[int, bytes]:
    first, second = pair
    if len(first) != _MAILBOX.size + 528 or first != second:
        raise InvalidRecording("unstable or incomplete SRAM readback")
    size, boot, inverse = _MAILBOX.unpack_from(first)
    if size != 144 or not boot or boot ^ inverse != _MAX_ID:
        raise InvalidRecording("invalid publication length or retained counter")
    end = _MAILBOX.size + size
    if any(first[end:]):
        raise InvalidRecording("stale bytes after recording")
    payload = first[_MAILBOX.size : end]
    result = decode(payload)
    if result["recording_id"] != boot or result["status"] != "complete" or result["count"] != 16:
        raise InvalidRecording("record does not match the boot or acquisition contract")
    for row in cast(list[dict[str, int]], result["samples"]):
        if row["tick_ms"] != 10 * row["index"] or not 0 < row["code"] < 4095:
            raise InvalidRecording("unexpected sample schedule or saturated sensor")
    return boot, payload


def check_restart(before: tuple[bytes, bytes], after: tuple[bytes, bytes]) -> tuple[bytes, bytes]:
    """Return two unmodified P1 payloads only when all four snapshots agree per boot."""
    first, old = _validated_pair(before)
    second, new = _validated_pair(after)
    if second != (1 if first == _MAX_ID else first + 1):
        raise InvalidRecording("no evidence of consecutive warm boots")
    return old, new
