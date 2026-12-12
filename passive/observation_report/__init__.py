"""Offline decoding of bounded P1 ADC records. Only raw integer units are accepted."""

import hashlib
import json
import os
import stat
import struct
import zlib
from pathlib import Path
from typing import Optional, cast

_HEADER = struct.Struct("<4sIHH")
_SAMPLE = struct.Struct("<HHI")
_TRAILER = struct.Struct("<I")
_OVERHEAD = _HEADER.size + _TRAILER.size
_CAPACITY = 64
_MAX_BYTES = _OVERHEAD + _CAPACITY * _SAMPLE.size
_STATES = {1: "complete", 2: "disconnected", 3: "unavailable", 4: "stale", 5: "full"}


class InvalidRecording(ValueError):
    """The recording cannot be used as evidence."""


def _samples(data: bytes, count: int) -> list[dict[str, int]]:
    rows: list[dict[str, int]] = []
    elapsed = 0
    previous = 0
    for expected in range(count):
        index, code, tick = _SAMPLE.unpack_from(data, _HEADER.size + _SAMPLE.size * expected)
        if index != expected or code > 4095:
            raise InvalidRecording("invalid sample sequence or ADC code")
        if expected:
            delta = (tick - previous) & 0xFFFFFFFF
            if not 1 <= delta <= 1000:
                raise InvalidRecording("duplicate, stale or reversed clock")
            elapsed += delta
        rows.append({"index": index, "code": code, "tick_ms": tick, "elapsed_ms": elapsed})
        previous = tick
    return rows


def decode(data: bytes) -> dict[str, object]:
    """Validate the entire recording before exposing any samples."""
    if not _OVERHEAD <= len(data) <= _MAX_BYTES:
        raise InvalidRecording("record length outside bounds")
    magic, identifier, count, state = _HEADER.unpack_from(data)
    if magic != b"PAD1" or not identifier or state not in _STATES:
        raise InvalidRecording("invalid P1 header")
    if len(data) != _OVERHEAD + _SAMPLE.size * count:
        raise InvalidRecording("sample count disagrees with length")
    if (count == _CAPACITY) != (state == 5) or (state == 1 and not count):
        raise InvalidRecording("inconsistent terminal state")
    end = len(data) - _TRAILER.size
    if _TRAILER.unpack_from(data, end)[0] != zlib.crc32(data[:end]):
        raise InvalidRecording("CRC mismatch")
    return {
        "format": "PAD1",
        "recording_id": identifier,
        "sha256": hashlib.sha256(data).hexdigest(),
        "status": _STATES[state],
        "historical_only": True,
        "unit": "adc_code",
        "count": count,
        "samples": _samples(data, count),
    }


def read_recording(path: Path) -> bytes:
    """Refuse devices, links, pipes and excess bytes. Never edit the original."""
    before = path.lstat()
    if not stat.S_ISREG(before.st_mode) or before.st_size > _MAX_BYTES:
        raise InvalidRecording("expected a bounded regular recording")
    flags = os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW
    descriptor = os.open(path, flags)
    try:
        active = os.fstat(descriptor)
        if not stat.S_ISREG(active.st_mode) or not os.path.samestat(before, active):
            raise InvalidRecording("recording replaced before read")
        data = os.read(descriptor, _MAX_BYTES + 1)
        after = os.fstat(descriptor)
        if (
            len(data) != before.st_size
            or after.st_size != before.st_size
            or before.st_mtime_ns != after.st_mtime_ns
            or before.st_ctime_ns != after.st_ctime_ns
        ):
            raise InvalidRecording("recording changed during read")
        return data
    finally:
        os.close(descriptor)


def report(data: bytes) -> str:
    """Generate a deterministic, historical JSON document."""
    return json.dumps(decode(data), sort_keys=True, separators=(",", ":"), allow_nan=False)


def _bounded_option(name: str, value: Optional[int], maximum: int, minimum: int = 0) -> None:
    if value is not None and (type(value) is not int or not minimum <= value <= maximum):
        raise ValueError(f"{name} must be an integer from {minimum} to {maximum}")


def analyze(
    data: bytes,
    *,
    lower_code: Optional[int] = None,
    upper_code: Optional[int] = None,
    gap_ms: Optional[int] = None,
    start_ms: Optional[int] = None,
    end_ms: Optional[int] = None,
    min_code: Optional[int] = None,
    max_code: Optional[int] = None,
) -> dict[str, object]:
    """Summarize selected historical samples and log observed threshold events.

    All values are raw ADC codes or relative integer milliseconds. Filtering
    never changes the source record. A transition is inferred only between
    selected observations, with no interpolation between sample instants.
    """
    for name, value in (
        ("lower_code", lower_code),
        ("upper_code", upper_code),
        ("min_code", min_code),
        ("max_code", max_code),
    ):
        _bounded_option(name, value, 4095)
    _bounded_option("gap_ms", gap_ms, 1000, 1)
    _bounded_option("start_ms", start_ms, 63000)
    _bounded_option("end_ms", end_ms, 63000)
    if lower_code is not None and upper_code is not None and lower_code > upper_code:
        raise ValueError("lower_code exceeds upper_code")
    if min_code is not None and max_code is not None and min_code > max_code:
        raise ValueError("min_code exceeds max_code")
    if start_ms is not None and end_ms is not None and start_ms > end_ms:
        raise ValueError("start_ms exceeds end_ms")

    source = decode(data)
    samples = cast(list[dict[str, int]], source["samples"])
    selected: list[dict[str, int]] = []
    for row in samples:
        elapsed = row["elapsed_ms"]
        code = row["code"]
        if (
            (start_ms is None or elapsed >= start_ms)
            and (end_ms is None or elapsed <= end_ms)
            and (min_code is None or code >= min_code)
            and (max_code is None or code <= max_code)
        ):
            selected.append(row)

    events: list[dict[str, object]] = []
    previous_zone: Optional[str] = None
    previous: Optional[dict[str, int]] = None
    rising = 0
    falling = 0
    flat = 0
    max_step = 0
    intervals: list[int] = []
    for row in selected:
        code = row["code"]
        adjacent = False
        if previous is not None:
            adjacent = row["index"] == previous["index"] + 1
            if adjacent:
                step = code - previous["code"]
                rising += step > 0
                falling += step < 0
                flat += step == 0
                max_step = max(max_step, abs(step))
                interval = row["elapsed_ms"] - previous["elapsed_ms"]
                intervals.append(interval)
                if gap_ms is not None and interval > gap_ms:
                    events.append(
                        {
                            "kind": "sample_gap",
                            "index": row["index"],
                            "elapsed_ms": row["elapsed_ms"],
                            "interval_ms": interval,
                        }
                    )
        if not adjacent:
            previous_zone = None
        if lower_code is not None or upper_code is not None:
            if lower_code is not None and code < lower_code:
                zone = "below"
            elif upper_code is not None and code > upper_code:
                zone = "above"
            else:
                zone = "within"
            if zone != previous_zone:
                events.append(
                    {
                        "kind": "threshold_" + zone,
                        "index": row["index"],
                        "elapsed_ms": row["elapsed_ms"],
                        "code": code,
                    }
                )
            previous_zone = zone
        previous = row
    if source["status"] != "complete" and source["status"] != "full":
        events.append(
            {
                "kind": "terminal_" + str(source["status"]),
                "index": len(samples) - 1 if samples else None,
                "elapsed_ms": samples[-1]["elapsed_ms"] if samples else None,
            }
        )

    waveform: dict[str, object]
    if selected:
        codes = [row["code"] for row in selected]
        sorted_codes = sorted(codes)
        sample_count = len(codes)
        middle = sample_count // 2
        if sample_count % 2:
            median_numerator = sorted_codes[middle]
            median_denominator = 1
        else:
            median_numerator = sorted_codes[middle - 1] + sorted_codes[middle]
            median_denominator = 2
        code_sum = sum(codes)
        variance_numerator = sample_count * sum(code * code for code in codes) - code_sum**2
        waveform = {
            "minimum_code": min(codes),
            "maximum_code": max(codes),
            "peak_to_peak_code": max(codes) - min(codes),
            "mean_code_numerator": code_sum,
            "mean_code_denominator": sample_count,
            "median_code_numerator": median_numerator,
            "median_code_denominator": median_denominator,
            "variance_code_squared_numerator": variance_numerator,
            "variance_code_squared_denominator": sample_count * sample_count,
            "first_code": codes[0],
            "last_code": codes[-1],
            "span_ms": selected[-1]["elapsed_ms"] - selected[0]["elapsed_ms"],
            "rising_steps": rising,
            "falling_steps": falling,
            "flat_steps": flat,
            "maximum_step_code": max_step if intervals else None,
            "adjacent_pairs": len(intervals),
            "minimum_interval_ms": min(intervals) if intervals else None,
            "maximum_interval_ms": max(intervals) if intervals else None,
        }
    else:
        waveform = {}
    return {
        "type": "passive_analysis",
        "historical_only": True,
        "unit": "adc_code",
        "recording_id": source["recording_id"],
        "source_sha256": source["sha256"],
        "terminal_status": source["status"],
        "source_count": source["count"],
        "selected_count": len(selected),
        "selected_samples": selected,
        "settings": {
            "lower_code": lower_code,
            "upper_code": upper_code,
            "gap_ms": gap_ms,
            "start_ms": start_ms,
            "end_ms": end_ms,
            "min_code": min_code,
            "max_code": max_code,
        },
        "waveform": waveform,
        "events": events,
        "resolution_note": (
            "Transitions are known only at recorded sample instants. "
            "No intermediate waveform is inferred."
        ),
    }


def analysis_report(data: bytes, **settings: Optional[int]) -> str:
    """Return a deterministic JSON analysis without changing the source."""
    return json.dumps(
        analyze(data, **settings), sort_keys=True, separators=(",", ":"), allow_nan=False
    )


def regression(
    baseline: bytes, candidate: bytes, *, max_abs_delta_code: int = 0
) -> dict[str, object]:
    """Compare raw codes at matching relative ticks in two complete records."""
    _bounded_option("max_abs_delta_code", max_abs_delta_code, 4095)
    reference = decode(baseline)
    observed = decode(candidate)
    reference_samples = cast(list[dict[str, int]], reference["samples"])
    observed_samples = cast(list[dict[str, int]], observed["samples"])
    same_status = reference["status"] == observed["status"]
    complete = reference["status"] in ("complete", "full") and observed["status"] in (
        "complete",
        "full",
    )
    same_count = len(reference_samples) == len(observed_samples)
    same_grid = same_count and all(
        left["elapsed_ms"] == right["elapsed_ms"]
        for left, right in zip(reference_samples, observed_samples)
    )
    deltas: list[dict[str, int]] = []
    if same_grid:
        deltas = [
            {
                "index": left["index"],
                "elapsed_ms": left["elapsed_ms"],
                "delta_code": right["code"] - left["code"],
            }
            for left, right in zip(reference_samples, observed_samples)
        ]
    largest = max((abs(row["delta_code"]) for row in deltas), default=None)
    failure_reasons: list[str] = []
    if not same_status:
        failure_reasons.append("terminal_status_mismatch")
    if not complete:
        failure_reasons.append("incomplete_recording")
    if not same_count:
        failure_reasons.append("sample_count_mismatch")
    elif not same_grid:
        failure_reasons.append("relative_tick_grid_mismatch")
    if largest is not None and largest > max_abs_delta_code:
        failure_reasons.append("code_delta_exceeds_limit")
    return {
        "type": "passive_regression",
        "historical_only": True,
        "unit": "adc_code",
        "baseline_sha256": reference["sha256"],
        "candidate_sha256": observed["sha256"],
        "baseline_status": reference["status"],
        "candidate_status": observed["status"],
        "baseline_count": reference["count"],
        "candidate_count": observed["count"],
        "same_status": same_status,
        "both_complete": complete,
        "same_count": same_count,
        "same_relative_tick_grid": same_grid,
        "max_abs_delta_code_limit": max_abs_delta_code,
        "observed_max_abs_delta_code": largest,
        "deltas": deltas,
        "failure_reasons": failure_reasons,
        "passed": not failure_reasons and largest is not None,
    }


def regression_report(baseline: bytes, candidate: bytes, *, max_abs_delta_code: int = 0) -> str:
    """Return a deterministic JSON comparison of two bounded recordings."""
    return json.dumps(
        regression(baseline, candidate, max_abs_delta_code=max_abs_delta_code),
        sort_keys=True,
        separators=(",", ":"),
        allow_nan=False,
    )
