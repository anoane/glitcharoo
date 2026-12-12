"""Offline metrology on independently acquired CSV observations; no device access."""

from __future__ import annotations

import csv
import math
import statistics as st
from collections import defaultdict
from pathlib import Path

MAX_ROWS = 1_000_000
PROVENANCE = frozenset(
    {
        "physical_report",
        "firmware_measured",
        "counter_derived",
        "calculated",
        "simulated",
        "theoretical",
        "unsupported",
        "not_measurable",
    }
)
OBSERVED = frozenset(
    {"physical_report", "firmware_measured", "counter_derived", "simulated"}
)


def number(value, name):
    try:
        v = float(value)
    except (TypeError, ValueError) as exc:
        raise ValueError(f"{name}: expected a number") from exc
    if not math.isfinite(v):
        raise ValueError(f"{name}: nonfinite number")
    return v


def nonnegative(value, name):
    v = number(value, name)
    if v < 0:
        raise ValueError(f"{name}: expected nonnegative number")
    return v


def required(value, name):
    if not isinstance(value, str) or not value.strip():
        raise ValueError(f"{name}: missing value")
    return value.strip()


def rows(path, fields):
    path = Path(path)
    with path.open(newline="", encoding="utf-8-sig") as f:
        reader = csv.DictReader(f)
        names = reader.fieldnames or []
        if len(set(names)) != len(names) or set(fields) - set(names):
            raise ValueError(
                f"{path.name}: missing/duplicate column; required {fields}"
            )
        for i, row in enumerate(reader, 2):
            if i > MAX_ROWS + 1:
                raise ValueError(f"{path.name}: too many rows")
            if None in row or any(v is None for v in row.values()):
                raise ValueError(f"{path.name}:{i}: inconsistent column count")
            yield i, row


def percentile(values, p):
    if not values or not 0 <= p <= 100:
        raise ValueError("invalid percentile")
    a = sorted(values)
    index = (len(a) - 1) * p / 100
    left = int(index)
    return a[left] + (a[min(left + 1, len(a) - 1)] - a[left]) * (index - left)


def describe(values):
    a = [number(v, "observation") for v in values]
    if not a:
        raise ValueError("empty sample")
    return {
        "n": len(a),
        "min": min(a),
        "max": max(a),
        "mean": st.fmean(a),
        "median": st.median(a),
        "sample_sd": st.stdev(a) if len(a) > 1 else None,
        "p01": percentile(a, 1),
        "p05": percentile(a, 5),
        "p95": percentile(a, 95),
        "p99": percentile(a, 99),
        "peak_to_peak": max(a) - min(a),
    }


def uncertainty(
    values, resolution, reference_u, other_u, k=2, independent_samples=False
):
    """Standard uncertainties, independent sources assumption; resolution is a quantizer step.
    No 1/sqrt(N) improvement unless independent samples are explicitly asserted.
    Not a traceable calibration certificate or proof of normality.
    """
    summary = describe(values)
    resolution = nonnegative(resolution, "resolution")
    reference_u = nonnegative(reference_u, "reference standard uncertainty")
    other_u = nonnegative(other_u, "other standard uncertainty")
    k = number(k, "coverage factor")
    if k <= 0 or resolution <= 0:
        raise ValueError("coverage factor and instrument resolution must be positive")
    if summary["sample_sd"] is None:
        return {"status": "INSUFFICIENT_REPEATS", "expanded_u": None}
    ua = (
        summary["sample_sd"] / math.sqrt(summary["n"])
        if independent_samples
        else summary["sample_sd"]
    )
    uq = resolution / math.sqrt(12)
    uc = math.hypot(ua, uq, reference_u, other_u)
    return {
        "status": "ESTIMATED",
        "repeatability_u": ua,
        "quantization_u": uq,
        "reference_u": reference_u,
        "other_u": other_u,
        "combined_u": uc,
        "expanded_u": k * uc,
        "coverage_factor": k,
        "independent_samples_asserted": independent_samples,
        "assumptions": "Uncorrelated components; rectangular quantization; no guaranteed confidence level.",
    }


def identity(row):
    p = required(row["provenance"], "provenance")
    if p not in OBSERVED:
        raise ValueError("input must be observations with explicit provenance")
    return tuple(
        required(row[k], k) for k in ("session", "instrument", "channel", "unit")
    ) + (p,)


def series_report(path, resolution, reference_u, other_u, independent_samples=False):
    """Stats for recorded telemetry, grouped by session, instrument, channel, unit and provenance."""
    fields = (
        "session",
        "instrument",
        "channel",
        "unit",
        "provenance",
        "time_s",
        "value",
    )
    groups: defaultdict[tuple[str, ...], list[tuple[float, float]]] = defaultdict(list)
    for i, r in rows(path, fields):
        key = identity(r)
        t = nonnegative(r["time_s"], f"line {i} time_s")
        x = number(r["value"], f"line {i} value")
        if groups[key] and t <= groups[key][-1][0]:
            raise ValueError(f"line {i}: duplicate or nonmonotonic time within series")
        groups[key].append((t, x))
    if not groups:
        raise ValueError("no observations")
    if len({key[3] for key in groups}) != 1:
        raise ValueError(
            "use separate inputs for each unit: uncertainty parameters are in that unit"
        )
    out = []
    for key, pairs in sorted(groups.items()):
        t, x = zip(*pairs)
        duration = t[-1] - t[0]
        middle = len(x) // 2
        delta = st.fmean(x[middle:]) - st.fmean(x[:middle]) if middle else None
        out.append(
            {
                "session": key[0],
                "instrument": key[1],
                "channel": key[2],
                "unit": key[3],
                "provenance": key[4],
                "duration_s": duration,
                "statistics": describe(x),
                "first_to_last_delta": x[-1] - x[0],
                "half_window_mean_delta": delta,
                "uncertainty": uncertainty(
                    x,
                    resolution,
                    reference_u,
                    other_u,
                    independent_samples=independent_samples,
                ),
            }
        )
    return out


def fit_linear(pairs):
    if len(pairs) < 3 or len({x for x, y in pairs}) < 3:
        raise ValueError("calibration requires at least three distinct input levels")
    x, y = zip(*pairs)
    mx, my = st.fmean(x), st.fmean(y)
    ss = math.fsum((v - mx) ** 2 for v in x)
    if not ss:
        raise ValueError("degenerate calibration")
    slope = math.fsum((a - mx) * (b - my) for a, b in pairs) / ss
    intercept = my - slope * mx
    if not math.isfinite(slope) or not math.isfinite(intercept) or slope <= 0:
        raise ValueError("invalid gain or offset")
    residuals = [y - (slope * x + intercept) for x, y in pairs]
    return {
        "gain": slope,
        "offset": intercept,
        "input_min": min(x),
        "input_max": max(x),
        "fit_residual": describe(residuals),
    }


def calibration_report(path, resolution, reference_u, other_u, tolerance):
    """Independent reference vs device readings; fit and validation sessions must be distinct."""
    fields = (
        "session",
        "instrument",
        "reference_id",
        "channel",
        "unit",
        "provenance",
        "role",
        "reading",
        "reference",
    )
    groups = defaultdict(list)
    tolerance = nonnegative(tolerance, "tolerance")
    for i, r in rows(path, fields):
        session, inst, channel, unit, provenance = identity(r)
        reference_id = required(r["reference_id"], "reference_id")
        if inst == reference_id:
            raise ValueError(f"line {i}: self-reference is not independent calibration")
        role = required(r["role"], "role")
        if role not in ("fit", "validate"):
            raise ValueError(f"line {i}: role must be fit or validate")
        groups[(inst, reference_id, channel, unit, provenance)].append(
            (
                session,
                role,
                number(r["reading"], "reading"),
                number(r["reference"], "reference"),
            )
        )
    if not groups:
        raise ValueError("no calibration rows")
    if len({key[3] for key in groups}) != 1:
        raise ValueError("use separate inputs for each unit")
    result = []
    for key, observations in sorted(groups.items()):
        fit = [(x, y) for _, role, x, y in observations if role == "fit"]
        val = [(x, y) for _, role, x, y in observations if role == "validate"]
        fit_sessions = {s for s, r, _, _ in observations if r == "fit"}
        val_sessions = {s for s, r, _, _ in observations if r == "validate"}
        if fit_sessions & val_sessions or len(val) < 3:
            raise ValueError(
                "need distinct fit/validation sessions and at least three validation readings"
            )
        model = fit_linear(fit)
        errors = [model["gain"] * x + model["offset"] - y for x, y in val]
        extrapolated = sum(
            not model["input_min"] <= x <= model["input_max"] for x, y in val
        )
        u = uncertainty(errors, abs(model["gain"]) * resolution, reference_u, other_u)
        max_abs = max(map(abs, errors))
        if extrapolated or u["expanded_u"] is None:
            verdict = "INCOMPLETE"
        elif max_abs + u["expanded_u"] <= tolerance:
            verdict = "WITHIN_DECLARED_TOLERANCE"
        elif max_abs - u["expanded_u"] > tolerance:
            verdict = "OUTSIDE_DECLARED_TOLERANCE"
        else:
            verdict = "INDETERMINATE"
        result.append(
            {
                "instrument": key[0],
                "reference_id": key[1],
                "channel": key[2],
                "unit": key[3],
                "provenance": key[4],
                "model": model,
                "fit_sessions": sorted(fit_sessions),
                "validation_sessions": sorted(val_sessions),
                "validation_error": describe(errors),
                "validation_outside_fit_range": extrapolated,
                "uncertainty": u,
                "tolerance": tolerance,
                "decision": verdict,
                "note": "Reference identity and calibration traceability supplied by operator; not independently verified.",
            }
        )
    return result


def clock_report(path):
    """Analyze recorded, steady periodic clock frequency and duty observations only."""
    groups: defaultdict[
        tuple[str, str, str, str, float], list[tuple[float, float, float]]
    ] = defaultdict(list)
    fields = (
        "session",
        "instrument",
        "channel",
        "provenance",
        "time_s",
        "nominal_hz",
        "frequency_hz",
        "duty_fraction",
    )
    for i, r in rows(path, fields):
        provenance = required(r["provenance"], "provenance")
        if provenance not in OBSERVED:
            raise ValueError("not observation provenance")
        n = number(r["nominal_hz"], "nominal_hz")
        f = number(r["frequency_hz"], "frequency_hz")
        d = number(r["duty_fraction"], "duty_fraction")
        t = nonnegative(r["time_s"], "time_s")
        if not (n > 0 and f > 0 and 0 <= d <= 1):
            raise ValueError(f"line {i}: invalid clock observation")
        key = tuple(required(r[k], k) for k in ("session", "instrument", "channel")) + (
            provenance,
            n,
        )
        if groups[key] and t <= groups[key][-1][0]:
            raise ValueError("clock timestamps not strictly increasing")
        groups[key].append((t, f, d))
    if not groups:
        raise ValueError("no clock observations")
    return [
        {
            "session": k[0],
            "instrument": k[1],
            "channel": k[2],
            "provenance": k[3],
            "nominal_hz": k[4],
            "frequency_hz": describe([f for t, f, d in a]),
            "frequency_error_ppm": describe([(f / k[4] - 1) * 1e6 for t, f, d in a]),
            "duty_fraction": describe([d for t, f, d in a]),
            "duration_s": a[-1][0] - a[0][0],
            "note": "Statistics of recorded readings, not individual-edge jitter or a bandwidth measurement.",
        }
        for k, a in sorted(groups.items())
    ]


def comparison_report(path, tolerance, u_a, u_b):
    """Independent paired DC readings, matched by observation ID, without auto-aligning data."""
    fields = (
        "session",
        "channel",
        "unit",
        "provenance",
        "pair_id",
        "instrument",
        "value",
    )
    groups: defaultdict[tuple[str, str, str, str], dict[str, dict[str, float]]] = (
        defaultdict(dict)
    )
    tolerance = nonnegative(tolerance, "tolerance")
    u_a = nonnegative(u_a, "u_a")
    u_b = nonnegative(u_b, "u_b")
    for i, r in rows(path, fields):
        p = required(r["provenance"], "provenance")
        if p not in OBSERVED:
            raise ValueError("not observation provenance")
        key = tuple(required(r[k], k) for k in ("session", "channel", "unit")) + (p,)
        pair = required(r["pair_id"], "pair_id")
        inst = required(r["instrument"], "instrument")
        members = groups[key].setdefault(pair, {})
        if inst in members:
            raise ValueError(f"line {i}: duplicate instrument/pair")
        members[inst] = number(r["value"], "value")
    if not groups:
        raise ValueError("no comparison data")
    if len({key[2] for key in groups}) != 1:
        raise ValueError("use separate inputs for each unit")
    result = []
    for key, pairs in sorted(groups.items()):
        instruments = sorted({n for a in pairs.values() for n in a})
        if len(instruments) != 2:
            raise ValueError("comparison requires exactly two named instruments")
        diffs = []
        missing = []
        for pid, m in pairs.items():
            if set(m) != set(instruments):
                missing.append(pid)
                continue
            diffs.append(m[instruments[0]] - m[instruments[1]])
        # Conservative sum of supplied standard uncertainties; avoids claiming independence
        # where both boards may share calibration, power or common systematic errors.
        expanded = 2 * (u_a + u_b)
        maximum = max(map(abs, diffs)) if diffs else None
        decision = (
            "INCOMPLETE"
            if missing or len(diffs) < 3
            else (
                "WITHIN_DECLARED_TOLERANCE"
                if maximum + expanded <= tolerance
                else "OUTSIDE_DECLARED_TOLERANCE"
                if maximum - expanded > tolerance
                else "INDETERMINATE"
            )
        )
        result.append(
            {
                "session": key[0],
                "channel": key[1],
                "unit": key[2],
                "provenance": key[3],
                "instruments": instruments,
                "difference": describe(diffs) if diffs else None,
                "missing_pairs": missing,
                "expanded_u": expanded,
                "decision": decision,
                "tolerance": tolerance,
                "note": "Agreement is not proof of absolute accuracy; matching IDs and reference uncertainties are operator supplied.",
            }
        )
    return result
