"""Independent-record comparison with explicit resolution and uncertainty limits."""

from __future__ import annotations

import bisect
import math
import statistics

from .recognition import edge_events
from .reconstruction import alignment, correlation
from .waveform import digest, fields, number, validate_trace


def _stats(values):
    return {
        "count": len(values),
        "min": min(values),
        "max": max(values),
        "mean": statistics.fmean(values),
        "median": statistics.median(values),
        "std": statistics.pstdev(values),
        "rms": math.sqrt(math.fsum(v * v for v in values) / len(values)),
    }


def _timing(ch, low, high, calibration_s):
    try:
        edges = edge_events(ch, low, high, "rising")
    except ValueError as exc:
        return {"status": "unresolved", "reason": str(exc)}
    if len(edges) < 3:
        return {
            "status": "unresolved",
            "reason": "at least three resolved rising edges required",
            "edge_count": len(edges),
        }
    periods = [b["timestamp_s"] - a["timestamp_s"] for a, b in zip(edges, edges[1:])]
    mean_period = (edges[-1]["timestamp_s"] - edges[0]["timestamp_s"]) / (
        len(edges) - 1
    )
    u = (
        (edges[0]["timing_interval_s"] + edges[-1]["timing_interval_s"]) / 2
        + 2 * ch["time_tolerance_s"]
    ) / (len(edges) - 1) + calibration_s
    return {
        "status": "resolved_from_samples",
        "edge_count": len(edges),
        "period_s": mean_period,
        "period_uncertainty_bound_s": u,
        "frequency_hz": 1 / mean_period,
        "frequency_uncertainty_bound_hz": None
        if u >= mean_period
        else u / (mean_period * (mean_period - u)),
        "period_statistics": _stats(periods),
        "first_edge": edges[0],
        "sample_interval_s": ch["sample_interval_s"],
        "edge_interval_max_s": max(e["timing_interval_s"] for e in edges),
    }


def _interpolate(ch, stamp, timestamps=None):
    rows = ch["samples"]
    ts = timestamps if timestamps is not None else [r[1] for r in rows]
    j = bisect.bisect_left(ts, stamp)
    if j == 0:
        return rows[0][2]
    if j == len(rows):
        return rows[-1][2]
    if rows[j][1] == stamp:
        return rows[j][2]
    return rows[j - 1][2] + (rows[j][2] - rows[j - 1][2]) * (stamp - rows[j - 1][1]) / (
        rows[j][1] - rows[j - 1][1]
    )


def compare(reference, observed, config=None):
    validate_trace(reference)
    validate_trace(observed)
    config = config or {}
    fields(
        config,
        (),
        (
            "channels",
            "low_v",
            "high_v",
            "alignment",
            "max_shift_samples",
            "minimum_correlation",
            "allow_interpolation",
            "calibration",
            "expected_samples",
            "repeat_traces",
        ),
    )
    names = config.get("channels", [c["name"] for c in reference["channels"]])
    amap = {c["name"]: c for c in reference["channels"]}
    bmap = {c["name"]: c for c in observed["channels"]}
    if (
        type(names) is not list
        or not names
        or len(set(names)) != len(names)
        or not set(names) <= amap.keys() & bmap.keys()
    ):
        raise ValueError("comparison channels must exist in both traces")
    low = number(config.get("low_v", 0.8), 0, 3.3, "low threshold")
    high = number(config.get("high_v", 2.0), low, 3.3, "high threshold")
    mode = config.get("alignment", "none")
    if mode not in ("none", "integer"):
        raise ValueError("alignment must be none or integer")
    allow = config.get("allow_interpolation", False)
    if type(allow) is not bool:
        raise ValueError("allow_interpolation must be Boolean")
    calibration = config.get("calibration", {})
    if type(calibration) is not dict or set(calibration) - set(names):
        raise ValueError("unknown calibration channel")
    expected = config.get("expected_samples", {})
    if type(expected) is not dict or set(expected) - {"reference", "observed"}:
        raise ValueError("expected_samples keys")
    if any(
        type(mapping) is not dict or set(mapping) - set(names)
        for mapping in expected.values()
    ):
        raise ValueError(
            "expected_samples must contain only selected channel count maps"
        )
    out = []
    for name in names:
        a, b = amap[name], bmap[name]
        cal = calibration.get(name, {})
        fields(
            cal,
            (),
            (
                "reference_voltage_u_v",
                "observed_voltage_u_v",
                "reference_time_u_s",
                "observed_time_u_s",
                "reference_resolution_v",
                "observed_resolution_v",
            ),
        )
        avu = number(
            cal.get("reference_voltage_u_v", 0),
            0,
            3.3,
            "reference calibration uncertainty",
        )
        bvu = number(
            cal.get("observed_voltage_u_v", 0),
            0,
            3.3,
            "observed calibration uncertainty",
        )
        atu = number(
            cal.get("reference_time_u_s", 0), 0, 1e6, "reference timing uncertainty"
        )
        btu = number(
            cal.get("observed_time_u_s", 0), 0, 1e6, "observed timing uncertainty"
        )
        arez = number(
            cal.get("reference_resolution_v", 0), 0, 3.3, "reference resolution"
        )
        brez = number(
            cal.get("observed_resolution_v", 0), 0, 3.3, "observed resolution"
        )
        shift = 0
        fit = None
        if mode == "integer":
            fit = alignment(
                reference,
                observed,
                name,
                config.get(
                    "max_shift_samples",
                    min(64, min(len(a["samples"]), len(b["samples"])) // 3),
                ),
                config.get("minimum_correlation", 0.8),
            )
            shift = fit["apply_timestamp_shift_s"]
        b_shifted = dict(b, samples=[[i, t + shift, v] for i, t, v in b["samples"]])
        btimes = {r[1]: r[2] for r in b_shifted["samples"]}
        ordered_btimes = [r[1] for r in b_shifted["samples"]]
        overlap = [
            r
            for r in a["samples"]
            if b_shifted["samples"][0][1] <= r[1] <= b_shifted["samples"][-1][1]
        ]
        if len(overlap) < 2:
            raise ValueError(
                "comparison has fewer than two overlapping reference samples"
            )
        pairs = []
        # Near-identical floating timestamps are matched only within declared grid tolerance.
        for _, stamp, value in overlap:
            if stamp in btimes:
                observed_value = btimes[stamp]
            elif allow:
                observed_value = _interpolate(b_shifted, stamp, ordered_btimes)
            else:
                closest = round(
                    (stamp - b_shifted["samples"][0][1]) / b["sample_interval_s"]
                )
                if not 0 <= closest < len(b_shifted["samples"]):
                    raise ValueError("timestamp grids do not match")
                row = b_shifted["samples"][closest]
                if abs(row[1] - stamp) > a["time_tolerance_s"] + b[
                    "time_tolerance_s"
                ] + 4 * max(math.ulp(stamp), math.ulp(row[1])):
                    raise ValueError(
                        "different timestamp grids require explicit interpolation"
                    )
                observed_value = row[2]
            pairs.append([stamp, value, observed_value, observed_value - value])
        errors = [p[3] for p in pairs]
        aa = [p[1] for p in pairs]
        bb = [p[2] for p in pairs]
        voltage_u = a["voltage_u_v"] + b["voltage_u_v"] + avu + bvu + (arez + brez) / 2
        time_u = (
            (a["sample_interval_s"] + b["sample_interval_s"]) / 2
            + a["time_tolerance_s"]
            + b["time_tolerance_s"]
            + atu
            + btu
        )
        ta, tb = _timing(a, low, high, atu), _timing(b, low, high, btu)
        discrepancy = {
            "status": "unresolved",
            "reason": "frequency/period requires sufficient resolved edges in both traces",
        }
        if ta["status"] == tb["status"] == "resolved_from_samples":
            dp = tb["period_s"] - ta["period_s"]
            du = ta["period_uncertainty_bound_s"] + tb["period_uncertainty_bound_s"]
            df = tb["frequency_hz"] - ta["frequency_hz"]
            delta = tb["first_edge"]["timestamp_s"] - ta["first_edge"]["timestamp_s"]
            phase = ((delta / ta["period_s"] * 360 + 180) % 360) - 180
            phase_u = (
                360
                * (
                    (
                        ta["first_edge"]["timing_interval_s"]
                        + tb["first_edge"]["timing_interval_s"]
                    )
                    / 2
                    + atu
                    + btu
                )
                / ta["period_s"]
            )
            discrepancy = {
                "status": "calculated_from_sampled_edges",
                "period_difference_s": dp,
                "period_uncertainty_bound_s": du,
                "period_difference_resolvable": abs(dp) > du,
                "frequency_difference_hz": df,
                "phase_difference_degrees": phase,
                "phase_uncertainty_bound_degrees": phase_u,
                "phase_difference_resolvable": abs(phase) > phase_u,
                "phase_stationary_within_period_bound": abs(dp) <= du,
                "phase_definition": "First sampled rising-edge lag modulo reference period; may drift if periods differ.",
            }
        completeness = {}
        for key, channel in [("reference", a), ("observed", b)]:
            value = (
                expected.get(key, {}).get(name)
                if type(expected.get(key, {})) is dict
                else None
            )
            if key in expected and type(expected[key]) is not dict:
                raise ValueError("expected sample map required")
            if value is not None and (
                type(value) is not int or value < len(channel["samples"])
            ):
                raise ValueError("expected sample count smaller than available")
            completeness[key] = {
                "available": len(channel["samples"]),
                "expected": value,
                "fraction": len(channel["samples"]) / value if value else None,
                "complete": len(channel["samples"]) == value if value else None,
            }
        out.append(
            {
                "name": name,
                "paired_sample_count": len(pairs),
                "amplitude_error_v": _stats(errors),
                "max_abs_error_v": max(map(abs, errors)),
                "reference_peak_to_peak_v": max(aa) - min(aa),
                "observed_peak_to_peak_v": max(bb) - min(bb),
                "correlation": correlation(aa, bb),
                "voltage_uncertainty_bound_v": voltage_u,
                "timing_uncertainty_bound_s": time_u,
                "outside_voltage_uncertainty_count": sum(
                    abs(e) > voltage_u for e in errors
                ),
                "instrument_disagreement_resolved": any(
                    abs(e) > voltage_u for e in errors
                ),
                "resolution": {
                    "reference_sample_interval_s": a["sample_interval_s"],
                    "observed_sample_interval_s": b["sample_interval_s"],
                    "reference_voltage_resolution_v": arez or None,
                    "observed_voltage_resolution_v": brez or None,
                    "interpolated": allow,
                    "electrical_bandwidth_hz": None,
                },
                "completeness": completeness,
                "reference_timing": ta,
                "observed_timing": tb,
                "timing_discrepancy": discrepancy,
                "numerical_alignment": fit,
                "overlay": pairs,
            }
        )
    repeats = config.get("repeat_traces", [])
    if type(repeats) is not list or len(repeats) > 32:
        raise ValueError("repeat trace budget is 32")
    repeatability = []
    if repeats:
        repeat_config = {k: v for k, v in config.items() if k != "repeat_traces"}
        reports = [compare(reference, trace, repeat_config) for trace in repeats]
        for i, name in enumerate(names):
            means = [
                report["channels"][i]["amplitude_error_v"]["mean"] for report in reports
            ]
            repeatability.append(
                {
                    "name": name,
                    "replicate_count": len(means),
                    "mean_error_distribution_v": _stats(means),
                    "same_instrument_ids": len({t["instrument_id"] for t in repeats})
                    == 1,
                }
            )
    return {
        "schema": "demotest.comparison/1",
        "classification": "calculated",
        "physical_qualification": False,
        "reference_sha256": digest(reference),
        "observed_sha256": digest(observed),
        "declared_instruments_differ": reference["instrument_id"]
        != observed["instrument_id"],
        "common_declared_timebase": bool(reference.get("timebase_id"))
        and reference.get("timebase_id") == observed.get("timebase_id"),
        "channels": out,
        "repeatability": repeatability,
        "limitations": [
            "Instrument identities, clock relationships and uncertainties are supplied metadata, not authenticated calibration.",
            "Sampled edge intervals, finite sampling and analog bandwidth limit resolvable timing.",
            "A zero reported uncertainty means none was supplied, not a perfect measurement.",
            "Nominal timer resolution is never treated as measured electrical accuracy.",
        ],
    }
