"""Validate and analyze Board A's bounded, disarmed FI_DIAG SENSE capture.

This wire format is separate from the PAD1 passive trial. Values are raw ADC
codes and millisecond sample ticks; no voltage calibration is implied.
"""

from __future__ import annotations

import hashlib
import json
import struct
import zlib
from collections.abc import Sequence
from typing import Any

MAGIC = b"FAD1"
MAX_SAMPLES = 32
PAGE_SIZE = 8
MAX_REPLY = 512
MAX_TRANSCRIPT = 8192
UINT32 = 0xFFFFFFFF
STATES = {
    "empty": 0,
    "ready": 1,
    "running": 2,
    "complete": 3,
    "cancelled": 4,
    "stale": 5,
    "unavailable": 6,
}
TERMINAL = frozenset(("complete", "cancelled", "stale", "unavailable"))
STATUS_FIELDS = frozenset(
    (
        "diag",
        "configured",
        "id",
        "state",
        "count",
        "expected",
        "interval_ms",
        "low_code",
        "high_code",
        "below",
        "above",
        "crc",
        "armed",
        "out",
    )
)
PAGE_FIELDS = frozenset(
    ("diag", "id", "state", "page", "first", "n", "total", "crc", "d")
)


class InvalidDiagnostic(ValueError):
    """The active-image diagnostic replies cannot be used as evidence."""


def _decimal(value: str, name: str, maximum: int = UINT32) -> int:
    if (
        not value
        or (value != "0" and value[0] == "0")
        or not value.isascii()
        or not value.isdecimal()
    ):
        raise InvalidDiagnostic("invalid decimal " + name)
    result = int(value)
    if result > maximum:
        raise InvalidDiagnostic("out-of-range " + name)
    return result


def _fields(line: str, expected_kind: str, expected: frozenset[str]) -> dict[str, str]:
    if type(line) is not str or not 1 <= len(line) <= MAX_REPLY or not line.isascii():
        raise InvalidDiagnostic("UART reply length or encoding")
    if (
        line != line.strip()
        or "  " in line
        or any(ord(char) < 32 or ord(char) > 126 for char in line)
    ):
        raise InvalidDiagnostic("UART reply characters")
    words = line.split(" ")
    if words[0] != "OK":
        raise InvalidDiagnostic("Board A rejected diagnostic command")
    fields: dict[str, str] = {}
    for word in words[1:]:
        if word.count("=") != 1:
            raise InvalidDiagnostic("invalid UART field")
        name, value = word.split("=", 1)
        if not name or not value or name in fields:
            raise InvalidDiagnostic("duplicate or empty UART field")
        fields[name] = value
    if fields.keys() != expected or fields.get("diag") != expected_kind:
        raise InvalidDiagnostic("unexpected diagnostic reply fields")
    return fields


def canonical_bytes(capture: dict[str, Any]) -> bytes:
    """Return the exact bytes covered by the firmware's zlib-compatible CRC32."""
    header = struct.pack(
        "<4s7I",
        MAGIC,
        capture["id"],
        capture["interval_ms"],
        capture["expected"],
        capture["low_code"],
        capture["high_code"],
        capture["count"],
        STATES[capture["state"]],
    )
    return header + b"".join(
        struct.pack("<HHI", row["index"], row["code"], row["tick_ms"])
        for row in capture["samples"]
    )


def decode(status_line: str, page_lines: Sequence[str]) -> dict[str, Any]:
    """Reject incomplete, reordered, altered or unsafe terminal captures."""
    status = _fields(status_line, "status", STATUS_FIELDS)
    if status["state"] not in TERMINAL:
        raise InvalidDiagnostic("capture is not terminal")
    capture: dict[str, Any] = {
        "format": "FAD1",
        "channel": "SENSE",
        "id": _decimal(status["id"], "id"),
        "state": status["state"],
        "count": _decimal(status["count"], "count", MAX_SAMPLES),
        "expected": _decimal(status["expected"], "expected", MAX_SAMPLES),
        "interval_ms": _decimal(status["interval_ms"], "interval_ms", 100),
        "low_code": _decimal(status["low_code"], "low_code", 4095),
        "high_code": _decimal(status["high_code"], "high_code", 4095),
        "below": _decimal(status["below"], "below", MAX_SAMPLES),
        "above": _decimal(status["above"], "above", MAX_SAMPLES),
        "crc": _decimal(status["crc"], "crc"),
        "samples": [],
    }
    if (
        _decimal(status["configured"], "configured", 1) != 1
        or _decimal(status["armed"], "armed", 1) != 0
        or _decimal(status["out"], "out", 1) != 0
        or not capture["id"]
        or not 2 <= capture["expected"] <= MAX_SAMPLES
        or not 10 <= capture["interval_ms"] <= 100
        or capture["low_code"] > capture["high_code"]
        or capture["count"] > capture["expected"]
        or (capture["state"] == "complete" and capture["count"] != capture["expected"])
    ):
        raise InvalidDiagnostic("inconsistent diagnostic status")
    if (
        type(page_lines) not in (list, tuple)
        or len(page_lines) != (capture["count"] + 7) // 8
    ):
        raise InvalidDiagnostic("missing or excess diagnostic pages")
    samples: list[dict[str, int]] = []
    previous_tick: int | None = None
    elapsed = 0
    for page_index, line in enumerate(page_lines):
        page = _fields(line, "page", PAGE_FIELDS)
        first = page_index * PAGE_SIZE
        n = min(PAGE_SIZE, capture["count"] - first)
        if (
            _decimal(page["id"], "id") != capture["id"]
            or page["state"] != capture["state"]
            or _decimal(page["page"], "page", 3) != page_index
            or _decimal(page["first"], "first", MAX_SAMPLES) != first
            or _decimal(page["n"], "n", PAGE_SIZE) != n
            or _decimal(page["total"], "total", MAX_SAMPLES) != capture["count"]
            or _decimal(page["crc"], "crc") != capture["crc"]
        ):
            raise InvalidDiagnostic("inconsistent diagnostic page")
        items = page["d"].split(",")
        if len(items) != n:
            raise InvalidDiagnostic("diagnostic page sample count")
        for item in items:
            parts = item.split(":")
            if len(parts) != 2:
                raise InvalidDiagnostic("diagnostic sample encoding")
            code = _decimal(parts[0], "code", 4095)
            tick = _decimal(parts[1], "tick_ms")
            if previous_tick is not None:
                delta = (tick - previous_tick) & UINT32
                if (
                    not capture["interval_ms"] - 1
                    <= delta
                    <= capture["interval_ms"] + 1
                ):
                    raise InvalidDiagnostic(
                        "sample clock differs from configured interval"
                    )
                elapsed += delta
            samples.append(
                {
                    "index": len(samples),
                    "code": code,
                    "tick_ms": tick,
                    "elapsed_ms": elapsed,
                }
            )
            previous_tick = tick
    capture["samples"] = samples
    if capture["below"] != sum(
        row["code"] < capture["low_code"] for row in samples
    ) or capture["above"] != sum(row["code"] > capture["high_code"] for row in samples):
        raise InvalidDiagnostic("threshold event totals disagree with samples")
    body = canonical_bytes(capture)
    if zlib.crc32(body) != capture["crc"]:
        raise InvalidDiagnostic("diagnostic CRC mismatch")
    capture["sha256"] = hashlib.sha256(
        body + struct.pack("<I", capture["crc"])
    ).hexdigest()
    capture["historical_only"] = True
    capture["unit"] = "adc_code"
    return capture


def parse_transcript(text: str) -> dict[str, Any]:
    """Parse one STATUS line followed by every page in ascending order."""
    if type(text) is not str or len(text) > MAX_TRANSCRIPT or not text.isascii():
        raise InvalidDiagnostic("transcript length or encoding")
    if any(ord(char) < 32 and char != "\n" for char in text):
        raise InvalidDiagnostic("transcript control character")
    lines = text.removesuffix("\n").split("\n")
    if not lines or any(not line for line in lines):
        raise InvalidDiagnostic("empty or malformed transcript")
    return decode(lines[0], lines[1:])


def _option(name: str, value: int | None, minimum: int, maximum: int) -> None:
    if value is not None and (
        type(value) is not int or not minimum <= value <= maximum
    ):
        raise ValueError(f"{name} must be an integer from {minimum} to {maximum}")


def analyze(
    capture: dict[str, Any],
    *,
    start_ms: int | None = None,
    end_ms: int | None = None,
    min_code: int | None = None,
    max_code: int | None = None,
    gap_ms: int | None = None,
) -> dict[str, Any]:
    """Report configured threshold events and raw-code waveform statistics."""
    for name, value, minimum, maximum in (
        ("start_ms", start_ms, 0, 100000),
        ("end_ms", end_ms, 0, 100000),
        ("min_code", min_code, 0, 4095),
        ("max_code", max_code, 0, 4095),
        ("gap_ms", gap_ms, 1, 1000),
    ):
        _option(name, value, minimum, maximum)
    if start_ms is not None and end_ms is not None and start_ms > end_ms:
        raise ValueError("start_ms exceeds end_ms")
    if min_code is not None and max_code is not None and min_code > max_code:
        raise ValueError("min_code exceeds max_code")
    rows = capture["samples"]
    selected = [
        row
        for row in rows
        if (start_ms is None or row["elapsed_ms"] >= start_ms)
        and (end_ms is None or row["elapsed_ms"] <= end_ms)
        and (min_code is None or row["code"] >= min_code)
        and (max_code is None or row["code"] <= max_code)
    ]
    events: list[dict[str, Any]] = []
    prior: dict[str, int] | None = None
    prior_zone: str | None = None
    rising = falling = flat = max_step = 0
    intervals: list[int] = []
    for row in selected:
        adjacent = False
        if prior is not None:
            adjacent = row["index"] == prior["index"] + 1
            if adjacent:
                step = row["code"] - prior["code"]
                rising += step > 0
                falling += step < 0
                flat += step == 0
                max_step = max(max_step, abs(step))
                interval = row["elapsed_ms"] - prior["elapsed_ms"]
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
            prior_zone = None
        zone = (
            "below"
            if row["code"] < capture["low_code"]
            else "above"
            if row["code"] > capture["high_code"]
            else "within"
        )
        if zone != prior_zone:
            events.append(
                {
                    "kind": "threshold_" + zone,
                    "index": row["index"],
                    "elapsed_ms": row["elapsed_ms"],
                    "code": row["code"],
                }
            )
        prior_zone = zone
        prior = row
    if capture["state"] != "complete":
        events.append(
            {
                "kind": "terminal_" + capture["state"],
                "index": rows[-1]["index"] if rows else None,
            }
        )
    waveform: dict[str, Any] = {}
    if selected:
        codes = [row["code"] for row in selected]
        ordered = sorted(codes)
        count = len(codes)
        median_numerator = (
            ordered[count // 2]
            if count % 2
            else ordered[count // 2 - 1] + ordered[count // 2]
        )
        median_denominator = 1 if count % 2 else 2
        total = sum(codes)
        waveform = {
            "minimum_code": min(codes),
            "maximum_code": max(codes),
            "peak_to_peak_code": max(codes) - min(codes),
            "mean_code_numerator": total,
            "mean_code_denominator": count,
            "median_code_numerator": median_numerator,
            "median_code_denominator": median_denominator,
            "variance_code_squared_numerator": count
            * sum(code * code for code in codes)
            - total * total,
            "variance_code_squared_denominator": count * count,
            "span_ms": selected[-1]["elapsed_ms"] - selected[0]["elapsed_ms"],
            "rising_steps": rising,
            "falling_steps": falling,
            "flat_steps": flat,
            "maximum_step_code": max_step if intervals else None,
            "adjacent_pairs": len(intervals),
            "minimum_interval_ms": min(intervals) if intervals else None,
            "maximum_interval_ms": max(intervals) if intervals else None,
        }
    return {
        "type": "fi_diag_analysis",
        "historical_only": True,
        "source_sha256": capture["sha256"],
        "recording_id": capture["id"],
        "state": capture["state"],
        "source_count": capture["count"],
        "selected_count": len(selected),
        "selected_samples": selected,
        "settings": {
            "start_ms": start_ms,
            "end_ms": end_ms,
            "min_code": min_code,
            "max_code": max_code,
            "gap_ms": gap_ms,
            "low_code": capture["low_code"],
            "high_code": capture["high_code"],
        },
        "events": events,
        "waveform": waveform,
        "resolution_note": "Transitions are known only at recorded sample instants; no intermediate waveform or voltage is inferred.",
    }


def regression(
    baseline: dict[str, Any],
    candidate: dict[str, Any],
    *,
    max_abs_delta_code: int = 0,
    max_tick_jitter_ms: int = 0,
) -> dict[str, Any]:
    """Compare complete recordings by sample index and relative millisecond tick."""
    _option("max_abs_delta_code", max_abs_delta_code, 0, 4095)
    _option("max_tick_jitter_ms", max_tick_jitter_ms, 0, 100)
    reference = baseline["samples"]
    observed = candidate["samples"]
    reasons: list[str] = []
    if baseline["state"] != "complete" or candidate["state"] != "complete":
        reasons.append("incomplete_recording")
    if any(
        baseline[key] != candidate[key]
        for key in ("expected", "interval_ms", "low_code", "high_code")
    ):
        reasons.append("configuration_mismatch")
    if len(reference) != len(observed):
        reasons.append("sample_count_mismatch")
    deltas: list[dict[str, int]] = []
    if len(reference) == len(observed):
        deltas = [
            {
                "index": left["index"],
                "elapsed_ms": left["elapsed_ms"],
                "delta_code": right["code"] - left["code"],
                "tick_jitter_ms": right["elapsed_ms"] - left["elapsed_ms"],
            }
            for left, right in zip(reference, observed)
        ]
    peak_code = max((abs(row["delta_code"]) for row in deltas), default=None)
    peak_jitter = max((abs(row["tick_jitter_ms"]) for row in deltas), default=None)
    if peak_code is not None and peak_code > max_abs_delta_code:
        reasons.append("code_delta_exceeds_limit")
    if peak_jitter is not None and peak_jitter > max_tick_jitter_ms:
        reasons.append("tick_jitter_exceeds_limit")
    return {
        "type": "fi_diag_regression",
        "historical_only": True,
        "baseline_sha256": baseline["sha256"],
        "candidate_sha256": candidate["sha256"],
        "baseline_count": baseline["count"],
        "candidate_count": candidate["count"],
        "max_abs_delta_code_limit": max_abs_delta_code,
        "max_tick_jitter_ms_limit": max_tick_jitter_ms,
        "observed_max_abs_delta_code": peak_code,
        "observed_max_tick_jitter_ms": peak_jitter,
        "deltas": deltas,
        "failure_reasons": reasons,
        "passed": not reasons and bool(deltas),
    }


def _single_threshold_transition(capture: dict[str, Any]) -> tuple[int, str] | None:
    """Find one well-sampled step between the configured extreme zones."""
    samples = capture["samples"]
    if len(samples) < 6:
        return None
    zones = [
        -1
        if row["code"] < capture["low_code"]
        else 1
        if row["code"] > capture["high_code"]
        else 0
        for row in samples
    ]
    if 0 in zones:
        return None
    changes = [
        index for index in range(1, len(zones)) if zones[index] != zones[index - 1]
    ]
    if len(changes) != 1 or changes[0] < 3 or len(zones) - changes[0] < 3:
        return None
    return changes[0], "rising" if zones[0] == -1 else "falling"


def _twice_median(samples: list[dict[str, int]]) -> int:
    values = sorted(row["code"] for row in samples)
    middle = len(values) // 2
    return (
        2 * values[middle] if len(values) % 2 else values[middle - 1] + values[middle]
    )


def transition_aligned_regression(
    baseline: dict[str, Any],
    candidate: dict[str, Any],
    *,
    max_transition_shift_samples: int = 0,
    max_plateau_delta_code: int = 0,
    max_tick_jitter_ms: int = 0,
) -> dict[str, Any]:
    """Compare one unambiguous threshold step with bounded sample alignment.

    The step index is allowed to move, but every plateau sample is compared:
    paired samples by position within their plateau and extra end samples
    against the other recording's plateau median. This is separate from the
    exact-index regression and does not infer a transition between samples.
    """
    _option(
        "max_transition_shift_samples", max_transition_shift_samples, 0, MAX_SAMPLES - 6
    )
    _option("max_plateau_delta_code", max_plateau_delta_code, 0, 4095)
    _option("max_tick_jitter_ms", max_tick_jitter_ms, 0, 100)
    reference = baseline["samples"]
    observed = candidate["samples"]
    reasons: list[str] = []
    if baseline["state"] != "complete" or candidate["state"] != "complete":
        reasons.append("incomplete_recording")
    if any(
        baseline[key] != candidate[key]
        for key in ("expected", "interval_ms", "low_code", "high_code")
    ):
        reasons.append("configuration_mismatch")
    if len(reference) != len(observed):
        reasons.append("sample_count_mismatch")
    baseline_step = _single_threshold_transition(baseline)
    candidate_step = _single_threshold_transition(candidate)
    if baseline_step is None or candidate_step is None:
        reasons.append("ambiguous_or_missing_transition")
    elif baseline_step[1] != candidate_step[1]:
        reasons.append("transition_direction_mismatch")

    shift: int | None = None
    deltas: list[dict[str, Any]] = []
    unmatched: list[dict[str, Any]] = []
    if baseline_step is not None and candidate_step is not None:
        shift = candidate_step[0] - baseline_step[0]
        if abs(shift) > max_transition_shift_samples:
            reasons.append("transition_shift_exceeds_limit")
        if (
            "configuration_mismatch" not in reasons
            and "sample_count_mismatch" not in reasons
        ):
            segments = (
                (
                    "before",
                    reference[: baseline_step[0]],
                    observed[: candidate_step[0]],
                    0,
                ),
                (
                    "after",
                    reference[baseline_step[0] :],
                    observed[candidate_step[0] :],
                    shift * baseline["interval_ms"],
                ),
            )
            for phase, left, right, expected_tick_shift in segments:
                paired = min(len(left), len(right))
                for index in range(paired):
                    old = left[index]
                    new = right[index]
                    deltas.append(
                        {
                            "phase": phase,
                            "baseline_index": old["index"],
                            "candidate_index": new["index"],
                            "delta_code": new["code"] - old["code"],
                            "tick_jitter_ms": (
                                new["elapsed_ms"]
                                - old["elapsed_ms"]
                                - expected_tick_shift
                            ),
                        }
                    )
                for source, extras, counterpart in (
                    ("baseline", left[paired:], right),
                    ("candidate", right[paired:], left),
                ):
                    center_twice = _twice_median(counterpart)
                    for row in extras:
                        unmatched.append(
                            {
                                "phase": phase,
                                "source": source,
                                "index": row["index"],
                                "code": row["code"],
                                "delta_code_ceiling": (
                                    abs(2 * row["code"] - center_twice) + 1
                                )
                                // 2,
                            }
                        )

    code_differences = [abs(row["delta_code"]) for row in deltas] + [
        row["delta_code_ceiling"] for row in unmatched
    ]
    peak_code = max(code_differences, default=None)
    peak_jitter = max((abs(row["tick_jitter_ms"]) for row in deltas), default=None)
    if peak_code is not None and peak_code > max_plateau_delta_code:
        reasons.append("plateau_code_delta_exceeds_limit")
    if peak_jitter is not None and peak_jitter > max_tick_jitter_ms:
        reasons.append("tick_jitter_exceeds_limit")
    return {
        "type": "fi_diag_transition_aligned_regression",
        "historical_only": True,
        "baseline_sha256": baseline["sha256"],
        "candidate_sha256": candidate["sha256"],
        "baseline_count": baseline["count"],
        "candidate_count": candidate["count"],
        "baseline_transition_index": baseline_step[0] if baseline_step else None,
        "candidate_transition_index": candidate_step[0] if candidate_step else None,
        "transition_direction": baseline_step[1] if baseline_step else None,
        "transition_shift_samples": shift,
        "max_transition_shift_samples_limit": max_transition_shift_samples,
        "max_plateau_delta_code_limit": max_plateau_delta_code,
        "max_tick_jitter_ms_limit": max_tick_jitter_ms,
        "observed_max_plateau_delta_code": peak_code,
        "observed_max_tick_jitter_ms": peak_jitter,
        "deltas": deltas,
        "unmatched_plateau_samples": unmatched,
        "failure_reasons": reasons,
        "passed": not reasons and bool(deltas),
        "resolution_note": (
            "Step positions are sample indices. Alignment does not locate the "
            "transition within a sample interval or infer voltage."
        ),
    }


def report_json(value: dict[str, Any]) -> str:
    """Serialize an evidence report deterministically across Python versions."""
    return json.dumps(value, sort_keys=True, separators=(",", ":"), allow_nan=False)
