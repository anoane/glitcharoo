"""Immutable, bounded transformations of recorded or numerical traces."""

from __future__ import annotations

import bisect
import copy
import math
import statistics

from .waveform import MAX_SAMPLES, digest, fields, integer, number, validate_trace


def correlation(a, b):
    if len(a) != len(b) or len(a) < 2:
        raise ValueError("correlation requires equal series with at least two samples")
    ma, mb = statistics.fmean(a), statistics.fmean(b)
    x, y = [v - ma for v in a], [v - mb for v in b]
    denominator = math.sqrt(math.fsum(v * v for v in x) * math.fsum(v * v for v in y))
    return (
        max(-1.0, min(1.0, math.fsum(v * w for v, w in zip(x, y)) / denominator))
        if denominator
        else None
    )


def alignment(
    reference, observed, channel=None, max_shift_samples=64, min_correlation=0.8
):
    """Integer-grid alignment of recorded arrays; never schedules physical actions."""
    validate_trace(reference)
    validate_trace(observed)
    channel = channel or reference["channels"][0]["name"]
    a = next((c for c in reference["channels"] if c["name"] == channel), None)
    b = next((c for c in observed["channels"] if c["name"] == channel), None)
    if a is None or b is None:
        raise ValueError("alignment channel unavailable")
    if not math.isclose(a["sample_interval_s"], b["sample_interval_s"], rel_tol=1e-10):
        raise ValueError(
            "alignment requires equal sample grids; resample explicitly first"
        )
    limit = integer(
        max_shift_samples,
        0,
        min(512, min(len(a["samples"]), len(b["samples"])) // 3),
        "alignment lag",
    )
    number(min_correlation, -1, 1, "minimum correlation")
    av, bv = [r[2] for r in a["samples"]], [r[2] for r in b["samples"]]
    if (2 * limit + 1) * min(len(av), len(bv)) > 2_000_000:
        raise ValueError("alignment work budget exceeded; segment the trace")
    scores = []
    for lag in range(-limit, limit + 1):
        start = max(0, -lag)
        stop = min(len(av), len(bv) - lag)
        score = correlation(av[start:stop], bv[start + lag : stop + lag])
        if score is not None:
            scores.append(
                {
                    "lag_samples": lag,
                    "correlation": score,
                    "paired_samples": stop - start,
                }
            )
    if not scores:
        raise ValueError("constant signals do not determine alignment")
    scores.sort(
        key=lambda s: (-s["correlation"], abs(s["lag_samples"]), s["lag_samples"])
    )
    best = scores[0]
    if best["correlation"] < min_correlation:
        raise ValueError("no alignment meets the configured correlation threshold")
    shift = (
        a["samples"][0][1]
        - b["samples"][0][1]
        - best["lag_samples"] * a["sample_interval_s"]
    )
    return {
        "classification": "calculated",
        "source_sha256": digest(observed),
        "reference_sha256": digest(reference),
        "channel": channel,
        **best,
        "apply_timestamp_shift_s": shift,
        "lag_resolution_s": a["sample_interval_s"],
        "second_best_correlation": scores[1]["correlation"]
        if len(scores) > 1
        else None,
        "unique_best_within_1e_9": len(scores) == 1
        or best["correlation"] - scores[1]["correlation"] > 1e-9,
        "limitations": [
            "Integer sample alignment is a numerical fit, not a physical latency measurement."
        ],
    }


def _rows(ch, values, timestamps=None, interval=None):
    stamps = timestamps if timestamps is not None else [r[1] for r in ch["samples"]]
    dt = interval if interval is not None else ch["sample_interval_s"]
    return dict(
        ch,
        sample_interval_s=dt,
        time_tolerance_s=min(ch["time_tolerance_s"], dt / 2),
        samples=[
            [i, float(t), float(v)] for i, (t, v) in enumerate(zip(stamps, values))
        ],
    )


def _resample(ch, step, method):
    old = ch["sample_interval_s"]
    if step > old * (1 + 1e-9):
        if method != "boxcar":
            raise ValueError(
                "decimation requires explicit boxcar integer-ratio filtering"
            )
        ratio = round(step / old)
        if ratio < 2 or not math.isclose(ratio * old, step, rel_tol=1e-10):
            raise ValueError("boxcar decimation requires an integer sample ratio")
        blocks = len(ch["samples"]) // ratio
        if blocks < 2:
            raise ValueError("fewer than two complete decimation blocks")
        chunks = [ch["samples"][i * ratio : (i + 1) * ratio] for i in range(blocks)]
        return _rows(
            ch,
            [statistics.fmean(r[2] for r in block) for block in chunks],
            [statistics.fmean(r[1] for r in block) for block in chunks],
            step,
        )
    if method not in ("linear", "nearest", "hold"):
        raise ValueError("interpolation method must be linear, nearest or hold")
    if step < old / 16:
        raise ValueError("upsampling budget is 16 times the original rate")
    ts, ys = [r[1] for r in ch["samples"]], [r[2] for r in ch["samples"]]
    count = math.floor((ts[-1] - ts[0]) / step + 1e-9) + 1
    integer(count, 2, MAX_SAMPLES, "resampled count")
    stamps, values = [], []
    for i in range(count):
        stamp = min(ts[-1], ts[0] + i * step)
        j = bisect.bisect_left(ts, stamp)
        if j == 0:
            value = ys[0]
        elif j == len(ts):
            value = ys[-1]
        elif ts[j] == stamp:
            value = ys[j]
        elif method == "hold":
            value = ys[j - 1]
        elif method == "nearest":
            value = ys[j - 1] if stamp - ts[j - 1] <= ts[j] - stamp else ys[j]
        else:
            value = ys[j - 1] + (ys[j] - ys[j - 1]) * (stamp - ts[j - 1]) / (
                ts[j] - ts[j - 1]
            )
        stamps.append(stamp)
        values.append(value)
    result = _rows(ch, values, stamps, step)
    result["time_tolerance_s"] = min(step / 2, max(ch["time_tolerance_s"], step * 1e-8))
    return result


def reconstruct(trace, config):
    validate_trace(trace)
    fields(config, ("operations",))
    if (
        type(config["operations"]) is not list
        or not 1 <= len(config["operations"]) <= 32
    ):
        raise ValueError("reconstruction needs 1..32 ordered operations")
    result = copy.deepcopy(trace)
    for op in config["operations"]:
        if type(op) is not dict or "operation" not in op:
            raise ValueError("missing operation")
        kind = op["operation"]
        if kind == "segment":
            fields(op, ("operation", "start_s", "end_s"), ("channels", "zero_origin"))
            start = number(op["start_s"], 0, 1e9, "segment start")
            end = number(op["end_s"], start, 1e9, "segment end")
            names = op.get("channels", [c["name"] for c in result["channels"]])
            if (
                type(names) is not list
                or not names
                or len(set(names)) != len(names)
                or not set(names) <= {c["name"] for c in result["channels"]}
            ):
                raise ValueError("invalid channel selection")
            if type(op.get("zero_origin", False)) is not bool:
                raise ValueError("zero_origin must be Boolean")
            channels = []
            for ch in result["channels"]:
                if ch["name"] not in names:
                    continue
                selected = [r for r in ch["samples"] if start <= r[1] <= end]
                if len(selected) < 2:
                    raise ValueError("segment has fewer than two samples")
                offset = start if op.get("zero_origin") else 0
                channels.append(
                    _rows(
                        ch, [r[2] for r in selected], [r[1] - offset for r in selected]
                    )
                )
            result["channels"] = channels
        elif kind == "resample":
            fields(op, ("operation", "sample_interval_s"), ("method",))
            step = number(op["sample_interval_s"], 1e-6, 3600, "resample interval")
            result["channels"] = [
                _resample(ch, step, op.get("method", "linear"))
                for ch in result["channels"]
            ]
        elif kind in ("scale", "invert", "baseline", "normalize"):
            if kind == "scale":
                fields(op, ("operation", "gain"), ("offset_v",))
            elif kind == "invert":
                fields(op, ("operation", "baseline_v"))
            elif kind == "baseline":
                fields(op, ("operation", "method", "target_v"), ("value_v",))
            else:
                fields(op, ("operation", "low_v", "high_v"))
            channels = []
            for ch in result["channels"]:
                values = [r[2] for r in ch["samples"]]
                if kind == "scale":
                    gain = number(op["gain"], -100, 100, "gain")
                    offset = number(op.get("offset_v", 0), -330, 330, "offset")
                elif kind == "invert":
                    gain = -1
                    offset = 2 * number(op["baseline_v"], 0, 3.3, "inversion baseline")
                elif kind == "baseline":
                    method = op["method"]
                    if method == "mean":
                        baseline = statistics.fmean(values)
                    elif method == "median":
                        baseline = statistics.median(values)
                    elif method == "first":
                        baseline = values[0]
                    elif method == "value":
                        baseline = number(
                            op.get("value_v"), 0, 3.3, "supplied baseline"
                        )
                    else:
                        raise ValueError("unsupported baseline method")
                    gain = 1
                    offset = (
                        number(op["target_v"], 0, 3.3, "baseline target") - baseline
                    )
                else:
                    low = number(op["low_v"], 0, 3.3, "normalization low")
                    high = number(op["high_v"], low, 3.3, "normalization high")
                    span = max(values) - min(values)
                    if not span:
                        raise ValueError("constant signal cannot be range-normalized")
                    gain = (high - low) / span
                    offset = low - gain * min(values)
                transformed = [
                    number(
                        gain * v + offset, -1e-12, 3.3 + 1e-12, "transformed voltage"
                    )
                    for v in values
                ]
                updated = _rows(ch, [max(0.0, min(3.3, v)) for v in transformed])
                updated["voltage_u_v"] = number(
                    abs(gain) * ch["voltage_u_v"],
                    0,
                    3.3,
                    "propagated supplied uncertainty",
                )
                channels.append(updated)
            result["channels"] = channels
        elif kind == "time_shift":
            fields(op, ("operation", "shift_s"))
            shift = number(op["shift_s"], -1e6, 1e6, "numerical time shift")
            if any(ch["samples"][0][1] + shift < 0 for ch in result["channels"]):
                raise ValueError(
                    "time shift creates negative timestamps; segment first"
                )
            for ch in result["channels"]:
                ch["samples"] = [[i, t + shift, v] for i, t, v in ch["samples"]]
        elif kind == "align":
            fields(
                op,
                ("operation", "reference"),
                ("channel", "max_shift_samples", "min_correlation"),
            )
            report = alignment(
                op["reference"],
                result,
                op.get("channel"),
                op.get("max_shift_samples", 64),
                op.get("min_correlation", 0.8),
            )
            shift = report["apply_timestamp_shift_s"]
            channels = []
            for ch in result["channels"]:
                rows = [r for r in ch["samples"] if r[1] + shift >= 0]
                if len(rows) < 2:
                    raise ValueError("alignment leaves fewer than two samples")
                channels.append(
                    _rows(ch, [r[2] for r in rows], [r[1] + shift for r in rows])
                )
            result["channels"] = channels
            result["timebase_id"] = "numerically-aligned"
        else:
            raise ValueError("unsupported reconstruction operation")
        result["classification"] = "calculated"
        result["description"] = (
            "Offline reconstruction; source preserved separately; supplied uncertainty only"
        )
        validate_trace(result)
    return result
