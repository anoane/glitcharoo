"""Configurable recognition of stored observations. Results are annotations only."""

from __future__ import annotations

import math
import statistics
from typing import Any

from .reconstruction import correlation
from .waveform import digest, fields, integer, number, validate_trace


def edge_events(channel, low_v=0.8, high_v=2.0, direction="both"):
    low = number(low_v, 0, 3.3, "low threshold")
    high = number(high_v, low, 3.3, "high threshold")
    uncertainty = channel["voltage_u_v"]
    if high - low <= 2 * uncertainty:
        raise ValueError(
            "hysteresis thresholds must exceed twice supplied voltage uncertainty"
        )
    if direction not in ("both", "rising", "falling"):
        raise ValueError("edge direction")
    stable = None
    previous_time = 0.0
    events = []
    for i, t, voltage in channel["samples"]:
        state = (
            "low"
            if voltage + uncertainty < low
            else "high"
            if voltage - uncertainty > high
            else "unknown"
        )
        if state == "unknown":
            continue
        if stable is not None and state != stable:
            kind = "rising" if state == "high" else "falling"
            if direction in ("both", kind):
                events.append(
                    {
                        "kind": "edge",
                        "direction": kind,
                        "start_s": previous_time,
                        "end_s": t,
                        "timestamp_s": (previous_time + t) / 2,
                        "index": i,
                        "timing_interval_s": t - previous_time,
                        "confidence": 1.0,
                    }
                )
        stable = state
        previous_time = t
    return events


def _runs(ch, classifier):
    runs: list[dict[str, Any]] = []
    for i, stamp, voltage in ch["samples"]:
        state = classifier(voltage)
        if not runs or runs[-1]["state"] != state:
            runs.append(
                {
                    "state": state,
                    "start_index": i,
                    "end_index": i,
                    "start_s": stamp,
                    "end_s": stamp,
                }
            )
        else:
            runs[-1]["end_index"] = i
            runs[-1]["end_s"] = stamp
    return runs


def _periodic(ch, rule):
    edges = edge_events(
        ch,
        rule.get("low_v", 0.8),
        rule.get("high_v", 2.0),
        rule.get("direction", "rising"),
    )
    intervals = [b["timestamp_s"] - a["timestamp_s"] for a, b in zip(edges, edges[1:])]
    if len(intervals) < 2:
        return [], {
            "status": "unresolved",
            "reason": "at least three matching edges required",
            "observed_edges": len(edges),
        }
    period = statistics.median(intervals)
    expected = number(rule.get("period_s", period), 1e-6, 1e6, "expected period")
    tolerance = number(
        rule.get("tolerance_s", ch["sample_interval_s"] * 2), 0, 1e6, "period tolerance"
    )
    events = []
    for a, b, delta in zip(edges, edges[1:], intervals):
        uncertainty = (a["timing_interval_s"] + b["timing_interval_s"]) / 2 + 2 * ch[
            "time_tolerance_s"
        ]
        discrepancy = abs(delta - expected)
        score = (
            1.0
            if discrepancy == 0
            else max(0.0, 1 - discrepancy / max(tolerance + uncertainty, 1e-15))
        )
        events.append(
            {
                "kind": "periodic",
                "start_s": a["timestamp_s"],
                "end_s": b["timestamp_s"],
                "timestamp_s": b["timestamp_s"],
                "period_s": delta,
                "expected_period_s": expected,
                "within_tolerance": discrepancy <= tolerance + uncertainty,
                "timing_uncertainty_bound_s": uncertainty,
                "confidence": score,
            }
        )
    return events, {
        "status": "resolved_from_samples",
        "observed_edges": len(edges),
        "median_period_s": period,
        "frequency_hz": 1 / period,
        "period_std_s": statistics.pstdev(intervals),
        "observed_period_count": len(intervals),
        "sample_interval_s": ch["sample_interval_s"],
    }


def recognize(trace, config):
    validate_trace(trace)
    fields(config, ("rules",), ("max_annotations",))
    rules = config["rules"]
    if type(rules) is not list or not 1 <= len(rules) <= 64:
        raise ValueError("recognition requires 1..64 rules")
    limit = integer(config.get("max_annotations", 32768), 1, 32768, "annotation budget")
    channels = {c["name"]: c for c in trace["channels"]}
    annotations: list[dict[str, Any]] = []
    metrics = []
    rule_ids = set()
    common = ("id", "kind", "channel", "min_confidence", "start_s", "end_s")
    for index, rule in enumerate(rules):
        if (
            type(rule) is not dict
            or "kind" not in rule
            or "channel" not in rule
            or rule["channel"] not in channels
        ):
            raise ValueError("recognition kind/channel missing or unsupported")
        ident = rule.get("id", f"rule-{index}")
        if type(ident) is not str or not 1 <= len(ident) <= 64 or ident in rule_ids:
            raise ValueError("rule IDs must be unique short text")
        rule_ids.add(ident)
        ch = channels[rule["channel"]]
        start = number(
            rule.get("start_s", ch["samples"][0][1]), 0, 1e9, "analysis start"
        )
        end = number(
            rule.get("end_s", ch["samples"][-1][1]), start, 1e9, "analysis end"
        )
        selected = [r for r in ch["samples"] if start <= r[1] <= end]
        if len(selected) < 2:
            raise ValueError("analysis window has fewer than two samples")
        ch = dict(ch, samples=selected)
        minimum = number(
            rule.get("min_confidence", 0), 0, 1, "minimum confidence score"
        )
        kind = rule["kind"]
        events = []
        metric = {"rule_id": ident, "kind": kind}
        allowed = set(common)
        if kind in ("edge", "periodic", "missing", "unexpected"):
            allowed.update(("low_v", "high_v", "direction"))
        if kind == "edge":
            events = edge_events(
                ch,
                rule.get("low_v", 0.8),
                rule.get("high_v", 2.0),
                rule.get("direction", "both"),
            )
        elif kind in ("threshold", "window", "sequence"):
            allowed.update(("low_v", "high_v"))
            low = number(rule.get("low_v", 0.8), 0, 3.3, "low threshold")
            high = number(rule.get("high_v", 2), low, 3.3, "high threshold")
            u = ch["voltage_u_v"]
            if high - low <= 2 * u:
                raise ValueError(
                    "voltage-window width must exceed twice supplied uncertainty"
                )

            def classify(v, kind=kind, low=low, high=high, u=u):
                if kind == "window":
                    return (
                        "inside"
                        if low + u <= v <= high - u
                        else "outside"
                        if v + u < low or v - u > high
                        else "unknown"
                    )
                return "low" if v + u < low else "high" if v - u > high else "unknown"

            runs = _runs(ch, classify)
            if kind == "sequence":
                allowed.update(("states", "max_duration_s", "ignore_unknown"))
                states = rule.get("states")
                if (
                    type(states) is not list
                    or not 2 <= len(states) <= 64
                    or any(s not in ("low", "high", "unknown") for s in states)
                ):
                    raise ValueError(
                        "sequence states must be 2..64 low/high/unknown labels"
                    )
                if type(rule.get("ignore_unknown", False)) is not bool:
                    raise ValueError("ignore_unknown must be Boolean")
                if rule.get("ignore_unknown"):
                    runs = [r for r in runs if r["state"] != "unknown"]
                maximum = number(
                    rule.get("max_duration_s", 1e6), 0, 1e6, "sequence duration"
                )
                for i in range(len(runs) - len(states) + 1):
                    match = runs[i : i + len(states)]
                    if [r["state"] for r in match] == states and match[-1][
                        "end_s"
                    ] - match[0]["start_s"] <= maximum:
                        events.append(
                            {
                                "kind": kind,
                                "start_s": match[0]["start_s"],
                                "end_s": match[-1]["end_s"],
                                "timestamp_s": match[0]["start_s"],
                                "states": states,
                                "confidence": 1.0,
                            }
                        )
            else:
                events = [
                    dict(
                        r,
                        kind=kind,
                        timestamp_s=r["start_s"],
                        confidence=0.0 if r["state"] == "unknown" else 1.0,
                    )
                    for r in runs
                ]
            metric["unknown_sample_count"] = sum(
                r["end_index"] - r["start_index"] + 1
                for r in runs
                if r["state"] == "unknown"
            )
        elif kind == "pattern":
            allowed.update(
                (
                    "reference_values_v",
                    "rmse_tolerance_v",
                    "stride_samples",
                    "remove_mean",
                )
            )
            pattern = rule.get("reference_values_v")
            if type(pattern) is not list or not 2 <= len(pattern) <= 512:
                raise ValueError("pattern needs 2..512 reference samples")
            pattern = [number(v, 0, 3.3, "reference sample") for v in pattern]
            tolerance = number(
                rule.get("rmse_tolerance_v", 0.05), 1e-12, 3.3, "RMSE tolerance"
            )
            stride = integer(
                rule.get("stride_samples", 1), 1, len(ch["samples"]), "pattern stride"
            )
            remove = rule.get("remove_mean", False)
            if type(remove) is not bool:
                raise ValueError("remove_mean must be Boolean")
            if len(pattern) * (1 + len(ch["samples"]) // stride) > 2_000_000:
                raise ValueError("pattern matching work budget exceeded")
            target = (
                [v - statistics.fmean(pattern) for v in pattern] if remove else pattern
            )
            for i in range(0, len(ch["samples"]) - len(pattern) + 1, stride):
                window = ch["samples"][i : i + len(pattern)]
                values = [r[2] for r in window]
                if remove:
                    mean = statistics.fmean(values)
                    values = [v - mean for v in values]
                rmse = math.sqrt(
                    math.fsum((a - b) ** 2 for a, b in zip(values, target))
                    / len(pattern)
                )
                if rmse <= tolerance:
                    events.append(
                        {
                            "kind": kind,
                            "start_s": window[0][1],
                            "end_s": window[-1][1],
                            "timestamp_s": window[0][1],
                            "rmse_v": rmse,
                            "confidence": 1 / (1 + rmse / tolerance),
                        }
                    )
        elif kind == "periodic":
            allowed.update(("period_s", "tolerance_s"))
            events, values = _periodic(ch, rule)
            metric.update(values)
        elif kind == "missing":
            allowed.update(
                (
                    "expected_times_s",
                    "period_s",
                    "first_event_s",
                    "event_count",
                    "tolerance_s",
                )
            )
            tolerance = number(
                rule.get("tolerance_s", ch["sample_interval_s"]),
                0,
                1e6,
                "missing event tolerance",
            )
            observed = edge_events(
                ch,
                rule.get("low_v", 0.8),
                rule.get("high_v", 2.0),
                rule.get("direction", "rising"),
            )
            if "expected_times_s" in rule:
                if any(k in rule for k in ("period_s", "first_event_s", "event_count")):
                    raise ValueError(
                        "choose explicit expected times or periodic expected events"
                    )
                expected = rule["expected_times_s"]
                if type(expected) is not list or not 1 <= len(expected) <= 4096:
                    raise ValueError("expected event count")
                expected = [
                    number(t, start, end, "expected event timestamp") for t in expected
                ]
                if any(b <= a for a, b in zip(expected, expected[1:])):
                    raise ValueError("expected events must be ordered")
            else:
                period = number(rule.get("period_s"), 1e-6, 1e6, "expected period")
                first = number(
                    rule.get("first_event_s", start), start, end, "first expected event"
                )
                count = integer(
                    rule.get("event_count", math.floor((end - first) / period) + 1),
                    1,
                    4096,
                    "event count",
                )
                expected = [first + i * period for i in range(count)]
                if expected[-1] > end:
                    raise ValueError("expected events exceed analysis interval")
            used = set()
            for stamp in expected:
                candidates = [
                    (abs(e["timestamp_s"] - stamp), j)
                    for j, e in enumerate(observed)
                    if j not in used
                    and e["start_s"] - tolerance <= stamp <= e["end_s"] + tolerance
                ]
                if candidates:
                    used.add(min(candidates)[1])
                else:
                    events.append(
                        {
                            "kind": kind,
                            "start_s": max(start, stamp - tolerance),
                            "end_s": min(end, stamp + tolerance),
                            "timestamp_s": stamp,
                            "confidence": 1.0,
                            "meaning": "not observed in sampled data",
                        }
                    )
            metric.update(
                expected_count=len(expected),
                observed_count=len(observed),
                matched_count=len(used),
            )
        elif kind == "unexpected":
            allowed.update(("expected_directions", "allowed_windows_s", "tolerance_s"))
            observed = edge_events(
                ch,
                rule.get("low_v", 0.8),
                rule.get("high_v", 2.0),
                rule.get("direction", "both"),
            )
            expected = rule.get("expected_directions", [])
            windows = rule.get("allowed_windows_s", [])
            if not expected and not windows:
                raise ValueError("unexpected rule needs directions or allowed windows")
            if (
                type(expected) is not list
                or len(expected) > 4096
                or any(v not in ("rising", "falling") for v in expected)
            ):
                raise ValueError("expected direction sequence")
            if type(windows) is not list or len(windows) > 4096:
                raise ValueError("allowed windows")
            parsed = []
            for window in windows:
                if type(window) is not list or len(window) != 2:
                    raise ValueError("each window needs [start,end]")
                a = number(window[0], start, end, "window start")
                b = number(window[1], a, end, "window end")
                parsed.append((a, b))
            tolerance = number(
                rule.get("tolerance_s", 0), 0, 1e6, "unexpected tolerance"
            )
            for i, event in enumerate(observed):
                reasons = []
                if expected and (
                    i >= len(expected) or event["direction"] != expected[i]
                ):
                    reasons.append("direction/order")
                if parsed and not any(
                    a - tolerance <= event["timestamp_s"] <= b + tolerance
                    for a, b in parsed
                ):
                    reasons.append("outside allowed windows")
                if reasons:
                    events.append(dict(event, kind=kind, reasons=reasons))
        elif kind == "correlation":
            allowed.update(
                (
                    "other_channel",
                    "window_samples",
                    "stride_samples",
                    "max_lag_samples",
                    "minimum_correlation",
                )
            )
            other = channels.get(rule.get("other_channel"))
            if other is None or other["name"] == ch["name"]:
                raise ValueError("a different channel is required")
            if not math.isclose(
                other["sample_interval_s"], ch["sample_interval_s"], rel_tol=1e-10
            ):
                raise ValueError("correlation channels require identical grids")
            other_map = {r[1]: r[2] for r in other["samples"]}
            if any(r[1] not in other_map for r in ch["samples"]):
                raise ValueError(
                    "correlation channels require matching sample timestamps"
                )
            window = integer(
                rule.get("window_samples", 32),
                4,
                min(2048, len(ch["samples"])),
                "correlation window",
            )
            stride = integer(
                rule.get("stride_samples", window),
                1,
                len(ch["samples"]),
                "correlation stride",
            )
            lag = integer(
                rule.get("max_lag_samples", 0), 0, window // 3, "correlation lag"
            )
            threshold = number(
                rule.get("minimum_correlation", 0.9), -1, 1, "correlation threshold"
            )
            if window * (2 * lag + 1) * (1 + len(ch["samples"]) // stride) > 2_000_000:
                raise ValueError("correlation work budget exceeded")
            for i in range(0, len(ch["samples"]) - window + 1, stride):
                rows = ch["samples"][i : i + window]
                a = [r[2] for r in rows]
                b = [other_map[r[1]] for r in rows]
                scores = []
                for offset in range(-lag, lag + 1):
                    lo = max(0, -offset)
                    hi = min(window, window - offset)
                    score = correlation(a[lo:hi], b[lo + offset : hi + offset])
                    if score is not None:
                        scores.append((score, -abs(offset), offset))
                if scores:
                    score, _, offset = max(scores)
                    if score >= threshold:
                        events.append(
                            {
                                "kind": kind,
                                "start_s": rows[0][1],
                                "end_s": rows[-1][1],
                                "timestamp_s": rows[0][1],
                                "other_channel": other["name"],
                                "correlation": score,
                                "lag_samples": offset,
                                "lag_s": offset * ch["sample_interval_s"],
                                "confidence": max(0, score),
                            }
                        )
        elif kind == "anomaly":
            allowed.update(("baseline_samples", "z_threshold", "minimum_sigma_v"))
            count = integer(
                rule.get("baseline_samples", min(32, len(ch["samples"]))),
                3,
                len(ch["samples"]),
                "baseline sample count",
            )
            baseline = [r[2] for r in ch["samples"][:count]]
            center = statistics.median(baseline)
            mad = statistics.median(abs(v - center) for v in baseline)
            sigma = max(
                1.4826 * mad,
                ch["voltage_u_v"],
                number(rule.get("minimum_sigma_v", 0.001), 1e-12, 3.3, "minimum sigma"),
            )
            threshold = number(rule.get("z_threshold", 4), 0.1, 1000, "z threshold")
            for i, stamp, value in ch["samples"][count:]:
                score = abs(value - center) / sigma
                if score >= threshold:
                    events.append(
                        {
                            "kind": kind,
                            "start_s": stamp,
                            "end_s": stamp,
                            "timestamp_s": stamp,
                            "index": i,
                            "robust_z": score,
                            "confidence": 1 - math.exp(-score / threshold),
                        }
                    )
            metric.update(
                baseline_median_v=center,
                robust_scale_v=sigma,
                scale_method="1.4826*MAD with explicit uncertainty/noise floor",
            )
        else:
            raise ValueError("unsupported recognition kind")
        if rule.keys() - allowed:
            raise ValueError(
                "unsupported recognition parameters: "
                + ", ".join(sorted(rule.keys() - allowed))
            )
        accepted = [
            dict(event, rule_id=ident, channel=ch["name"])
            for event in events
            if event["confidence"] >= minimum
        ]
        if len(annotations) + len(accepted) > limit:
            raise ValueError("annotation budget exceeded; narrow the analysis window")
        annotations.extend(accepted)
        metric["annotation_count"] = len(accepted)
        metrics.append(metric)
    annotations.sort(key=lambda e: (e["timestamp_s"], e["rule_id"]))
    return {
        "schema": "demotest.recognition/1",
        "classification": "calculated",
        "source_classification": trace["classification"],
        "source_sha256": digest(trace),
        "configuration_sha256": digest(config),
        "physical_qualification": False,
        "annotations": annotations,
        "metrics": metrics,
        "confidence_definition": "Rule-specific bounded agreement score, not a calibrated probability.",
        "limitations": [
            "Unknown or unsampled events are not reconstructed as measured electrical events.",
            "Thresholds and patterns produce offline annotations only.",
            "Timing intervals retain sample spacing; interpolation does not add instrument resolution.",
        ],
    }
