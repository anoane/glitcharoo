"""Deterministic, resumable numerical exploration of fixed offline objectives.

No transport, subprocess, device callback, URL or dynamic code execution exists
in this engine. Adaptive choices evaluate stored data and mathematical models.
"""

from __future__ import annotations

import copy
import itertools
import math
import operator
import statistics
import threading
import time
from collections.abc import Iterator
from typing import Any

from .comparison import compare
from .recognition import recognize
from .reconstruction import reconstruct
from .waveform import digest, fields, integer, number, render

SCHEMA = "demotest.exploration/1"
CHECKPOINT_SCHEMA = "demotest.numerical-checkpoint/1"
MAX_RESULTS = 4096


def _axis(axis):
    fields(
        axis, ("name", "path"), ("values", "start", "stop", "step", "count", "scale")
    )
    for key in ("name", "path"):
        value = axis[key]
        if (
            type(value) is not str
            or not value
            or len(value) > 128
            or any(
                c
                not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_."
                for c in value
            )
        ):
            raise ValueError(
                "axis names and paths use letters, digits, underscores and dots"
            )
    if "values" in axis:
        if set(axis) - {"name", "path", "values"}:
            raise ValueError("explicit values cannot mix with range parameters")
        values = axis["values"]
        if type(values) is not list or not 1 <= len(values) <= 256:
            raise ValueError("axis requires 1..256 explicit values")
        for value in values:
            if (
                type(value) not in (int, float, str, bool)
                or (type(value) in (int, float) and not math.isfinite(value))
                or (type(value) is str and len(value) > 128)
            ):
                raise ValueError("axis values must be finite scalar values")
        if len({digest(v) for v in values}) != len(values):
            raise ValueError("duplicate axis value")
        return copy.deepcopy(axis), list(values)
    start = number(axis.get("start"), -1e9, 1e9, "range start")
    stop = number(axis.get("stop"), start, 1e9, "range stop")
    scale = axis.get("scale", "linear")
    if scale not in ("linear", "log"):
        raise ValueError("axis scale must be linear or log")
    if "step" in axis:
        if "count" in axis or scale != "linear":
            raise ValueError("step only supports a linear range without count")
        step = number(axis["step"], 1e-12, 1e9, "range increment")
        count = math.floor((stop - start) / step + 1e-9) + 1
        integer(count, 1, 256, "axis sample count")
        values = [start + i * step for i in range(count)]
    else:
        count = integer(
            axis.get("count", 5), 1 if start == stop else 2, 256, "axis sample count"
        )
        if scale == "log":
            if start <= 0 or stop <= 0:
                raise ValueError("logarithmic ranges require positive endpoints")
            values = [
                math.exp(
                    math.log(start)
                    + (math.log(stop) - math.log(start)) * i / max(1, count - 1)
                )
                for i in range(count)
            ]
        else:
            values = [
                start + (stop - start) * i / max(1, count - 1) for i in range(count)
            ]
        values[0] = start
        values[-1] = stop
    return copy.deepcopy(axis), values


def _set_path(target, path, value):
    parts = path.split(".")
    node = target
    for part in parts[:-1]:
        if type(node) is dict and part in node:
            node = node[part]
        elif type(node) is list and part.isdigit() and int(part) < len(node):
            node = node[int(part)]
        else:
            raise ValueError(
                "axis path does not identify an existing objective parameter: " + path
            )
    last = parts[-1]
    if type(node) is dict and last in node:
        node[last] = value
    elif type(node) is list and last.isdigit() and int(last) < len(node):
        node[int(last)] = value
    else:
        raise ValueError(
            "axis path does not identify an existing objective parameter: " + path
        )


def _constraints(parameters, rules):
    for rule in rules:
        fields(rule, ("left", "operator", "right"))
        if rule["left"] not in parameters:
            raise ValueError("constraint refers to unknown axis")
        left = parameters[rule["left"]]
        right = rule["right"]
        if type(right) is dict:
            fields(right, ("parameter",))
            if right["parameter"] not in parameters:
                raise ValueError("constraint right axis unknown")
            right = parameters[right["parameter"]]
        operation = rule["operator"]
        if operation not in ("lt", "le", "eq", "ne", "ge", "gt"):
            raise ValueError("unknown dependency operator")
        if operation in ("lt", "le", "ge", "gt") and (
            type(left) not in (int, float) or type(right) not in (int, float)
        ):
            raise ValueError("ordered dependency rules require numerical values")
        if not {
            "lt": operator.lt,
            "le": operator.le,
            "eq": operator.eq,
            "ne": operator.ne,
            "ge": operator.ge,
            "gt": operator.gt,
        }[operation](left, right):
            return False
    return True


def _objective(spec):
    if type(spec) is not dict or "kind" not in spec:
        raise ValueError("objective kind missing")
    kind = spec["kind"]
    if kind == "waveform_rmse":
        fields(spec, ("kind", "waveform", "reference"), ("comparison",))
        generated = render(spec["waveform"])
        report = compare(spec["reference"], generated, spec.get("comparison", {}))
        score = statistics.fmean(
            ch["amplitude_error_v"]["rms"] for ch in report["channels"]
        )
        return score, {
            "channel_rmse_v": {
                ch["name"]: ch["amplitude_error_v"]["rms"] for ch in report["channels"]
            }
        }
    if kind == "recognition_error":
        fields(spec, ("kind", "trace", "recognition", "expected_events", "tolerance_s"))
        result = recognize(spec["trace"], spec["recognition"])
        expected = spec["expected_events"]
        tolerance = number(spec["tolerance_s"], 0, 1e6, "event matching tolerance")
        if type(expected) is not list or len(expected) > 4096:
            raise ValueError("reference event count")
        for event in expected:
            fields(event, ("channel", "kind", "timestamp_s"))
            number(event["timestamp_s"], 0, 1e9, "reference event time")
        candidates = result["annotations"]
        used = set()
        matched = 0
        for event in expected:
            matches = [
                (abs(other["timestamp_s"] - event["timestamp_s"]), i)
                for i, other in enumerate(candidates)
                if i not in used
                and event["channel"] == other["channel"]
                and event["kind"] == other["kind"]
                and abs(other["timestamp_s"] - event["timestamp_s"]) <= tolerance
            ]
            if matches:
                used.add(min(matches)[1])
                matched += 1
        false_positive = len(candidates) - matched
        false_negative = len(expected) - matched
        denominator = 2 * matched + false_positive + false_negative
        f1 = 2 * matched / denominator if denominator else 1.0
        return 1 - f1, {
            "f1": f1,
            "true_positive": matched,
            "false_positive": false_positive,
            "false_negative": false_negative,
        }
    if kind == "calibration_rmse":
        fields(spec, ("kind", "points", "gain", "offset_v"))
        gain = number(spec["gain"], -100, 100, "calibration gain")
        offset = number(spec["offset_v"], -330, 330, "calibration offset")
        points = spec["points"]
        if type(points) is not list or not 2 <= len(points) <= 16384:
            raise ValueError("calibration point count")
        errors, weights = [], []
        for point in points:
            fields(point, ("measured_v", "reference_v"), ("weight",))
            measured = number(point["measured_v"], 0, 3.3, "measured voltage")
            reference = number(point["reference_v"], 0, 3.3, "reference voltage")
            weights.append(
                number(point.get("weight", 1), 1e-12, 1e12, "calibration weight")
            )
            errors.append(gain * measured + offset - reference)
        rmse = math.sqrt(
            math.fsum(w * e * e for w, e in zip(weights, errors)) / math.fsum(weights)
        )
        return rmse, {
            "weighted_rmse_v": rmse,
            "mean_error_v": statistics.fmean(errors),
            "maximum_abs_error_v": max(map(abs, errors)),
            "point_count": len(points),
        }
    if kind == "comparison_rmse":
        fields(
            spec, ("kind", "reference", "observed", "reconstruction"), ("comparison",)
        )
        modified = reconstruct(spec["observed"], spec["reconstruction"])
        report = compare(spec["reference"], modified, spec.get("comparison", {}))
        score = statistics.fmean(
            ch["amplitude_error_v"]["rms"] for ch in report["channels"]
        )
        return score, {
            "channel_rmse_v": {
                ch["name"]: ch["amplitude_error_v"]["rms"] for ch in report["channels"]
            }
        }
    raise ValueError(
        "only waveform_rmse, recognition_error, calibration_rmse and comparison_rmse offline objectives are supported"
    )


def validate_config(config):
    fields(
        config,
        ("axes", "objective"),
        ("schema", "name", "mode", "constraints", "stopping"),
    )
    if config.get("schema", SCHEMA) != SCHEMA:
        raise ValueError("exploration schema")
    if config.get("mode", "grid") not in ("grid", "adaptive"):
        raise ValueError("exploration mode")
    if type(config["axes"]) is not list or not 1 <= len(config["axes"]) <= 6:
        raise ValueError("exploration requires 1..6 axes")
    axes = [_axis(axis) for axis in config["axes"]]
    if len({a["name"] for a, _ in axes}) != len(axes) or len(
        {a["path"] for a, _ in axes}
    ) != len(axes):
        raise ValueError("duplicate exploration axis name/path")
    product = math.prod(len(values) for _, values in axes)
    if product > 100000:
        raise ValueError("Cartesian candidate budget exceeds 100000")
    stopping = config.get("stopping", {})
    fields(
        stopping,
        (),
        (
            "max_evaluations",
            "batch_size",
            "target_score",
            "stall_evaluations",
            "improvement_tolerance",
            "convergence_window",
            "score_std_tolerance",
        ),
    )
    integer(stopping.get("max_evaluations", 256), 1, MAX_RESULTS, "evaluation limit")
    integer(stopping.get("batch_size", 32), 1, MAX_RESULTS, "batch limit")
    integer(
        stopping.get("stall_evaluations", MAX_RESULTS), 1, MAX_RESULTS, "stall count"
    )
    number(stopping.get("improvement_tolerance", 0), 0, 1e9, "improvement tolerance")
    if "target_score" in stopping:
        number(stopping["target_score"], 0, 1e9, "target score")
    if "convergence_window" in stopping or "score_std_tolerance" in stopping:
        integer(stopping.get("convergence_window"), 3, 256, "convergence window")
        number(
            stopping.get("score_std_tolerance"),
            0,
            1e9,
            "score standard deviation tolerance",
        )
    constraints = config.get("constraints", [])
    if type(constraints) is not list or len(constraints) > 64:
        raise ValueError("dependency rule budget")
    base = copy.deepcopy(config["objective"])
    parameters = {}
    for axis, values in axes:
        _set_path(base, axis["path"], values[0])
        parameters[axis["name"]] = values[0]
    # Validate rule structures independently from whether the first candidate passes.
    for rule in constraints:
        _constraints(parameters, [rule])
    # Reject unrecognized objective shape before generating any candidates.
    allowed = {
        "waveform_rmse": ({"kind", "waveform", "reference"}, {"comparison"}),
        "recognition_error": (
            {"kind", "trace", "recognition", "expected_events", "tolerance_s"},
            set(),
        ),
        "calibration_rmse": ({"kind", "points", "gain", "offset_v"}, set()),
        "comparison_rmse": (
            {"kind", "reference", "observed", "reconstruction"},
            {"comparison"},
        ),
    }
    if type(base) is not dict or base.get("kind") not in allowed:
        raise ValueError("unsupported fixed offline objective")
    required, optional = allowed[base["kind"]]
    fields(base, required, optional)
    return axes


def _initial(axes, mode):
    if mode == "grid":
        return []
    center = {a["name"]: values[len(values) // 2] for a, values in axes}
    points = [center]
    for axis, values in axes:
        for value in values:
            candidate = dict(center)
            candidate[axis["name"]] = value
            points.append(candidate)
    unique: dict[str, dict[str, Any]] = {}
    [unique.setdefault(digest(point), point) for point in points]
    return list(unique.values())


def _refine(axes, results, existing):
    ranked = sorted(
        (r for r in results if r["status"] == "ok"),
        key=lambda r: (r["score"], r["iteration"]),
    )[:3]
    points = []
    for result in ranked:
        center = result["parameters"]
        for axis, values in axes:
            name = axis["name"]
            value = center[name]
            if (
                "values" in axis
                or "step" in axis
                or type(value) not in (int, float)
                or any(type(v) not in (int, float) for v in values)
            ):
                candidates = values
            else:
                observed = sorted(
                    {float(r["parameters"][name]) for r in results}
                    | {float(v) for v in values}
                )
                smaller = [v for v in observed if v < value]
                larger = [v for v in observed if v > value]
                candidates = []
                for neighbor in ([smaller[-1]] if smaller else []) + (
                    [larger[0]] if larger else []
                ):
                    midpoint = (
                        math.sqrt(neighbor * value)
                        if axis.get("scale") == "log"
                        else (neighbor + value) / 2
                    )
                    if abs(midpoint - value) > 1e-12 * max(1, abs(value)):
                        candidates.append(midpoint)
            for choice in candidates:
                point = dict(center)
                point[name] = choice
                key = digest(point)
                if key not in existing:
                    existing.add(key)
                    points.append(point)
    return points


def _sensitivity(axes, results):
    successful = [r for r in results if r["status"] == "ok"]
    output = []
    for axis, _ in axes:
        name = axis["name"]
        pairs = []
        groups: dict[str, list[dict[str, Any]]] = {}
        for row in successful:
            if type(row["parameters"][name]) not in (int, float):
                continue
            fixed = {
                other["name"]: row["parameters"][other["name"]]
                for other, _ in axes
                if other["name"] != name
            }
            groups.setdefault(digest(fixed), []).append(row)
        for rows in groups.values():
            rows.sort(key=lambda r: r["parameters"][name])
            for a, b in zip(rows, rows[1:]):
                av, bv = a["parameters"][name], b["parameters"][name]
                if av != bv:
                    pairs.append((b["score"] - a["score"]) / (bv - av))
        output.append(
            {
                "parameter": name,
                "method": "finite differences with other coordinates held fixed",
                "pair_count": len(pairs),
                "mean_derivative": statistics.fmean(pairs) if pairs else None,
                "minimum_derivative": min(pairs) if pairs else None,
                "maximum_derivative": max(pairs) if pairs else None,
            }
        )
    return output


def run(config, checkpoint=None, cancel_requested=False):
    axes = validate_config(config)
    if type(cancel_requested) is not bool and not isinstance(
        cancel_requested, threading.Event
    ):
        raise ValueError("cancellation must be Boolean or threading.Event")

    def cancelled():
        return (
            cancel_requested
            if type(cancel_requested) is bool
            else cancel_requested.is_set()
        )

    mode = config.get("mode", "grid")
    stop = config.get("stopping", {})
    maximum = stop.get("max_evaluations", 256)
    batch = stop.get("batch_size", 32)
    cfg_hash = digest(config)
    if checkpoint is None:
        state = {
            "schema": CHECKPOINT_SCHEMA,
            "configuration_sha256": cfg_hash,
            "configuration": copy.deepcopy(config),
            "status": "running",
            "reason": None,
            "cursor": 0,
            "iterations": [],
            "pending": _initial(axes, mode),
            "best_score": None,
            "last_improvement_iteration": 0,
            "completed_evaluations": 0,
            "elapsed_s": 0.0,
            "cancel_count": 0,
        }
    else:
        state = copy.deepcopy(checkpoint)
        checksum = state.pop("checkpoint_sha256", None)
        if (
            checksum != digest(state)
            or state.get("schema") != CHECKPOINT_SCHEMA
            or state.get("configuration_sha256") != cfg_hash
            or state.get("configuration") != config
        ):
            raise ValueError("checkpoint integrity/configuration mismatch")
        if (
            type(state.get("iterations")) is not list
            or len(state["iterations"]) > MAX_RESULTS
            or any(r.get("iteration") != i for i, r in enumerate(state["iterations"]))
        ):
            raise ValueError("checkpoint iteration ledger invalid")
        if state["status"] in ("completed", "stopped", "failed"):
            state["checkpoint_sha256"] = checksum
            return state
        if state["status"] not in ("running", "paused", "cancelled"):
            raise ValueError("checkpoint state unsupported")
        state.pop("ranking", None)
        state.pop("sensitivity", None)
        state.pop("summary", None)
        state["status"] = "running"
        state["reason"] = None
    if cancelled():
        state["status"] = "cancelled"
        state["reason"] = "user cancellation"
        state["cancel_count"] += 1
    else:
        started = time.perf_counter()
        processed = 0
        candidates: Iterator[tuple[Any, ...]] = iter(())
        if mode == "grid":
            candidates = itertools.islice(
                itertools.product(*(values for _, values in axes)),
                state["cursor"],
                None,
            )
        known = {digest(r["parameters"]) for r in state["iterations"]} | {
            digest(p) for p in state["pending"]
        }
        while processed < batch and len(state["iterations"]) < maximum:
            if cancelled():
                state["status"] = "cancelled"
                state["reason"] = "user cancellation"
                state["cancel_count"] += 1
                break
            if mode == "grid":
                values = next(candidates, None)
                if values is None:
                    state["status"] = "completed"
                    state["reason"] = "candidate space exhausted"
                    break
                parameters = {
                    axis["name"]: value for (axis, _), value in zip(axes, values)
                }
                state["cursor"] += 1
            else:
                if not state["pending"]:
                    state["pending"] = _refine(axes, state["iterations"], known)
                    if not state["pending"]:
                        state["status"] = "completed"
                        state["reason"] = "no distinct adaptive candidate remains"
                        break
                parameters = state["pending"].pop(0)
                state["cursor"] += 1
            iteration = len(state["iterations"])
            tick = time.perf_counter()
            row = {
                "iteration": iteration,
                "parameters": parameters,
                "status": "filtered",
                "score": None,
                "error": None,
                "metrics": {},
            }
            if _constraints(parameters, config.get("constraints", [])):
                model = copy.deepcopy(config["objective"])
                for axis, _ in axes:
                    _set_path(model, axis["path"], parameters[axis["name"]])
                try:
                    score, metrics = _objective(model)
                    number(score, 0, 1e12, "objective score")
                    row.update(status="ok", score=score, metrics=metrics)
                    state["completed_evaluations"] += 1
                    if state["best_score"] is None or state[
                        "best_score"
                    ] - score > stop.get("improvement_tolerance", 0):
                        state["last_improvement_iteration"] = iteration
                    if state["best_score"] is None or score < state["best_score"]:
                        state["best_score"] = score
                except (ValueError, KeyError, TypeError, ArithmeticError) as exc:
                    row.update(status="error", error=str(exc)[:512])
                    state["completed_evaluations"] += 1
            else:
                row["error"] = "parameter dependency rule rejected candidate"
            row["elapsed_s"] = time.perf_counter() - tick
            state["iterations"].append(row)
            processed += 1
            if (
                row["status"] == "ok"
                and "target_score" in stop
                and row["score"] <= stop["target_score"]
            ):
                state["status"] = "stopped"
                state["reason"] = "target score reached"
                break
            if state["best_score"] is not None and iteration - state[
                "last_improvement_iteration"
            ] >= stop.get("stall_evaluations", MAX_RESULTS):
                state["status"] = "stopped"
                state["reason"] = "configured improvement stall"
                break
            window = stop.get("convergence_window")
            successful = [
                r["score"] for r in state["iterations"] if r["status"] == "ok"
            ]
            if (
                window
                and len(successful) >= window
                and statistics.pstdev(successful[-window:])
                <= stop["score_std_tolerance"]
            ):
                state["status"] = "stopped"
                state["reason"] = "recent objective-score standard deviation converged"
                break
        state["elapsed_s"] += time.perf_counter() - started
        if state["status"] == "running":
            if len(state["iterations"]) >= maximum:
                state["status"] = (
                    "stopped" if state["best_score"] is not None else "failed"
                )
                state["reason"] = "evaluation/attempt limit"
            else:
                state["status"] = "paused"
                state["reason"] = "batch complete; checkpoint can resume"
    ranked = sorted(
        (r for r in state["iterations"] if r["status"] == "ok"),
        key=lambda r: (r["score"], r["iteration"]),
    )
    state["ranking"] = [
        {
            "rank": i + 1,
            "iteration": r["iteration"],
            "score": r["score"],
            "parameters": r["parameters"],
        }
        for i, r in enumerate(ranked)
    ]
    state["sensitivity"] = _sensitivity(axes, state["iterations"])
    state["summary"] = {
        "classification": "calculated",
        "physical_qualification": False,
        "mode": mode,
        "objective": config["objective"]["kind"],
        "successful": sum(r["status"] == "ok" for r in state["iterations"]),
        "errors": sum(r["status"] == "error" for r in state["iterations"]),
        "filtered": sum(r["status"] == "filtered" for r in state["iterations"]),
        "convergence_meaning": "Numerical score stability across explored points; not physical repeatability or statistical confidence.",
    }
    state["checkpoint_sha256"] = digest(state)
    return state
