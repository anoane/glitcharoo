"""Bounded numerical waveform editor and conventional standalone profile compiler.

This module has no device I/O. Voltage predictions use a declared reference, not
an independently measured transfer function. Expressions are interpreted from a
small AST; Python code, attributes, subscripts and imports are never evaluated.
"""

from __future__ import annotations

import ast
import copy
import hashlib
import json
import math
from typing import Any, Callable

MAX_SAMPLES = 16384
MAX_TABLE = 4096
MAX_CHANNELS = 8
CLASSES = (
    "simulated",
    "calculated",
    "firmware-measured",
    "instrument-recorded-unverified",
)
SCHEMA = "demotest.waveform/1"


def number(value, lower, upper, name):
    if (
        type(value) not in (int, float)
        or not math.isfinite(value)
        or not lower <= value <= upper
    ):
        raise ValueError(f"{name} must be finite in [{lower}, {upper}]")
    return float(value)


def integer(value, lower, upper, name):
    if type(value) is not int or not lower <= value <= upper:
        raise ValueError(f"{name} must be an integer in [{lower}, {upper}]")
    return value


def fields(obj, required=(), optional=()):
    if (
        type(obj) is not dict
        or set(required) - obj.keys()
        or obj.keys() - set(required) - set(optional)
    ):
        raise ValueError(
            f"invalid fields; required={list(required)}, optional={list(optional)}"
        )


def digest(value):
    return hashlib.sha256(
        json.dumps(
            value, sort_keys=True, separators=(",", ":"), allow_nan=False
        ).encode()
    ).hexdigest()


def text(value, maximum=128):
    if (
        type(value) is not str
        or not value.strip()
        or len(value) > maximum
        or any(ord(c) < 32 for c in value)
    ):
        raise ValueError("invalid text label")
    return value


def validate_trace(doc):
    fields(
        doc,
        ("classification", "instrument_id", "channels"),
        ("description", "timebase_id"),
    )
    if doc["classification"] not in CLASSES:
        raise ValueError("unsupported evidence classification")
    text(doc["instrument_id"])
    if "timebase_id" in doc:
        text(doc["timebase_id"])
    if "description" in doc:
        text(doc["description"])
    if (
        type(doc["channels"]) is not list
        or not 1 <= len(doc["channels"]) <= MAX_CHANNELS
    ):
        raise ValueError("channel count")
    seen = set()
    for ch in doc["channels"]:
        fields(
            ch,
            (
                "name",
                "unit",
                "sample_interval_s",
                "time_tolerance_s",
                "voltage_u_v",
                "samples",
            ),
        )
        name = text(ch["name"])
        if name in seen or ch["unit"] != "V":
            raise ValueError("duplicate channel or unsupported unit")
        seen.add(name)
        dt = number(ch["sample_interval_s"], 1e-6, 3600, "sample interval")
        tol = number(ch["time_tolerance_s"], 0, dt / 2, "time tolerance")
        number(ch["voltage_u_v"], 0, 3.3, "voltage uncertainty")
        rows = ch["samples"]
        if type(rows) is not list or not 2 <= len(rows) <= MAX_SAMPLES:
            raise ValueError("sample count")
        previous = None
        for i, row in enumerate(rows):
            if (
                type(row) is not list
                or len(row) != 3
                or integer(row[0], 0, MAX_SAMPLES - 1, "sample index") != i
            ):
                raise ValueError("missing or duplicate sample index")
            stamp = number(row[1], 0, 1e9, "timestamp")
            number(row[2], 0, 3.3, "voltage")
            if previous is not None and (
                stamp <= previous
                or abs(stamp - previous - dt)
                > tol + 4 * max(math.ulp(stamp), math.ulp(previous))
            ):
                raise ValueError(
                    "nonuniform or incomplete trace; segment raw observations before reconstruction"
                )
            previous = stamp
    return doc


_FUNCTIONS: dict[str, Callable[..., float]] = {
    "sin": math.sin,
    "cos": math.cos,
    "abs": abs,
    "sqrt": math.sqrt,
    "tanh": math.tanh,
    "min": min,
    "max": max,
}


def compile_expression(expression):
    if type(expression) is not str or not 1 <= len(expression) <= 512:
        raise ValueError("expression length")
    try:
        tree = ast.parse(expression, mode="eval")
    except (SyntaxError, RecursionError) as exc:
        raise ValueError("invalid mathematical expression") from exc
    if sum(1 for _ in ast.walk(tree)) > 128:
        raise ValueError("expression node budget exceeded")

    def check(node, depth=0):
        if depth > 16:
            raise ValueError("expression depth exceeded")
        if isinstance(node, ast.Expression):
            check(node.body, depth + 1)
        elif isinstance(node, ast.Constant):
            number(node.value, -1e6, 1e6, "constant")
        elif isinstance(node, ast.Name):
            if node.id not in ("x", "u", "t", "pi"):
                raise ValueError("only x, u, t and pi variables are supported")
        elif isinstance(node, ast.BinOp) and isinstance(
            node.op, (ast.Add, ast.Sub, ast.Mult, ast.Div, ast.Pow)
        ):
            check(node.left, depth + 1)
            check(node.right, depth + 1)
        elif isinstance(node, ast.UnaryOp) and isinstance(
            node.op, (ast.UAdd, ast.USub)
        ):
            check(node.operand, depth + 1)
        elif (
            isinstance(node, ast.Call)
            and isinstance(node.func, ast.Name)
            and node.func.id in _FUNCTIONS
        ):
            if node.keywords or not 1 <= len(node.args) <= 8:
                raise ValueError("invalid function arguments")
            if node.func.id not in ("min", "max") and len(node.args) != 1:
                raise ValueError("unary function requires one argument")
            if node.func.id in ("min", "max") and len(node.args) < 2:
                raise ValueError("min/max require two or more arguments")
            for item in node.args:
                check(item, depth + 1)
        else:
            raise ValueError("unsupported expression syntax")

    check(tree)

    def run(node, env):
        if isinstance(node, ast.Expression):
            return run(node.body, env)
        if isinstance(node, ast.Constant):
            value = number(node.value, -1e6, 1e6, "constant")
        elif isinstance(node, ast.Name):
            value = env[node.id]
        elif isinstance(node, ast.UnaryOp):
            a = run(node.operand, env)
            value = -a if isinstance(node.op, ast.USub) else a
        elif isinstance(node, ast.BinOp):
            a, b = run(node.left, env), run(node.right, env)
            if isinstance(node.op, ast.Add):
                value = a + b
            elif isinstance(node.op, ast.Sub):
                value = a - b
            elif isinstance(node.op, ast.Mult):
                value = a * b
            elif isinstance(node.op, ast.Div):
                value = a / b
            else:
                if abs(b) > 16 or (a < 0 and b != int(b)):
                    raise ValueError("unsupported power domain")
                value = a**b
        else:
            value = _FUNCTIONS[node.func.id](*(run(item, env) for item in node.args))
        return number(value, -1e12, 1e12, "expression intermediate")

    def evaluate(x, u, t):
        try:
            return run(tree, {"x": x, "u": u, "t": t, "pi": math.pi})
        except (OverflowError, ZeroDivisionError, TypeError) as exc:
            raise ValueError("mathematical expression domain error") from exc

    return evaluate


def validate_config(config, _depth=0):
    if _depth > 4:
        raise ValueError("concatenation nesting budget")
    allowed = (
        "schema",
        "name",
        "shape",
        "baseline_v",
        "amplitude_v",
        "offset_v",
        "frequency_hz",
        "period_s",
        "phase_turns",
        "duty_cycle",
        "duration_s",
        "repetitions",
        "sample_interval_s",
        "interpolation",
        "table",
        "pieces",
        "segments",
    )
    fields(config, ("shape",), tuple(k for k in allowed if k != "shape"))
    c = copy.deepcopy(config)
    if c.get("schema", SCHEMA) != SCHEMA:
        raise ValueError("waveform schema version")
    c["schema"] = SCHEMA
    c["name"] = text(c.get("name", "waveform"), 64)
    if c["shape"] not in (
        "sine",
        "triangle",
        "saw",
        "reverse_saw",
        "square",
        "constant",
        "table",
        "piecewise",
        "concatenate",
    ):
        raise ValueError("unsupported waveform shape")
    c["baseline_v"] = number(c.get("baseline_v", 1.65), 0, 3.3, "baseline")
    c["amplitude_v"] = number(c.get("amplitude_v", 1.0), -3.3, 3.3, "amplitude")
    c["offset_v"] = number(c.get("offset_v", 0), -3.3, 3.3, "offset")
    c["phase_turns"] = number(c.get("phase_turns", 0), -1000, 1000, "phase")
    c["duty_cycle"] = number(c.get("duty_cycle", 0.5), 1e-6, 1 - 1e-6, "duty cycle")
    c["sample_interval_s"] = number(
        c.get("sample_interval_s", 0.001), 1e-6, 3600, "sample interval"
    )
    c["interpolation"] = c.get("interpolation", "linear")
    if c["interpolation"] not in ("linear", "nearest", "hold"):
        raise ValueError("interpolation must be linear, nearest or hold")
    if "frequency_hz" in c:
        f = number(c["frequency_hz"], 1e-6, 500000, "frequency")
        period = 1 / f
        if "period_s" in c and not math.isclose(
            number(c["period_s"], 2e-6, 1e6, "period"), period, rel_tol=1e-12
        ):
            raise ValueError("frequency and period disagree")
    else:
        period = number(c.get("period_s", 0.2), 2e-6, 1e6, "period")
    if c["shape"] == "concatenate":
        if type(c.get("segments")) is not list or not 1 <= len(c["segments"]) <= 32:
            raise ValueError("concatenation requires 1..32 waveform segments")
        c["segments"] = [validate_config(s, _depth + 1) for s in c["segments"]]
        period = math.fsum(s["duration_s"] for s in c["segments"])
        if "frequency_hz" in config or "period_s" in config:
            explicit = (
                1 / config["frequency_hz"]
                if "frequency_hz" in config
                else config["period_s"]
            )
            if not math.isclose(explicit, period, rel_tol=1e-12):
                raise ValueError(
                    "concatenation period must equal sum of segment durations"
                )
        if any(
            config.get(k, default) != default
            for k, default in [
                ("baseline_v", 1.65),
                ("amplitude_v", 1.0),
                ("offset_v", 0),
                ("phase_turns", 0),
            ]
        ):
            raise ValueError("set concatenated segment transforms on each segment")
    elif "segments" in c:
        raise ValueError("segments require concatenate shape")
    c["period_s"] = period
    c["frequency_hz"] = 1 / period
    c["repetitions"] = integer(
        c.get("repetitions", math.ceil(c.get("duration_s", period) / period)),
        1,
        1000000,
        "repetitions",
    )
    c["duration_s"] = number(
        c.get("duration_s", period * c["repetitions"]),
        c["sample_interval_s"],
        1e6,
        "duration",
    )
    if c["duration_s"] > period * c["repetitions"] * (1 + 1e-12):
        raise ValueError("duration exceeds repetition count")
    count = math.floor(c["duration_s"] / c["sample_interval_s"] + 1e-9) + 1
    integer(count, 2, MAX_SAMPLES, "render sample count")
    if c["shape"] == "table":
        if type(c.get("table")) is not list or not 2 <= len(c["table"]) <= MAX_TABLE:
            raise ValueError("table requires 2..4096 normalized samples")
        c["table"] = [number(v, -1, 1, "normalized table sample") for v in c["table"]]
    elif "table" in c:
        raise ValueError("table requires table shape")
    if c["shape"] == "piecewise":
        if type(c.get("pieces")) is not list or not 1 <= len(c["pieces"]) <= 64:
            raise ValueError("piecewise requires 1..64 intervals")
        previous = 0.0
        for p in c["pieces"]:
            fields(p, ("start", "end", "expression"))
            start = number(p["start"], 0, 1, "piece start")
            end = number(p["end"], 0, 1, "piece end")
            if start != previous or end <= start:
                raise ValueError(
                    "piece intervals must form a gapless ordered partition of [0,1]"
                )
            previous = end
            compile_expression(p["expression"])
        if previous != 1:
            raise ValueError("last piece must end at one")
    elif "pieces" in c:
        raise ValueError("pieces require piecewise shape")
    return c


def _sampler(c):
    pieces = [(p, compile_expression(p["expression"])) for p in c.get("pieces", [])]
    children = [_sampler(s) for s in c.get("segments", [])]

    def sample(t):
        phase = (t / c["period_s"] + c["phase_turns"]) % 1
        shape = c["shape"]
        if shape == "concatenate":
            pos = phase * c["period_s"]
            start = 0
            for child, sub in zip(children, c["segments"]):
                if pos < start + sub["duration_s"] or sub is c["segments"][-1]:
                    return child(pos - start)
                start += sub["duration_s"]
        elif shape == "sine":
            y = math.sin(2 * math.pi * phase)
        elif shape == "triangle":
            y = 1 - 4 * abs(phase - 0.5)
        elif shape == "saw":
            y = 2 * phase - 1
        elif shape == "reverse_saw":
            y = 1 - 2 * phase
        elif shape == "square":
            y = 1 if phase < c["duty_cycle"] else -1
        elif shape == "constant":
            y = 0
        elif shape == "table":
            pos = phase * len(c["table"])
            i = math.floor(pos)
            fraction = pos - i
            a, b = (
                c["table"][i % len(c["table"])],
                c["table"][(i + 1) % len(c["table"])],
            )
            y = (
                a + (b - a) * fraction
                if c["interpolation"] == "linear"
                else (a if c["interpolation"] == "hold" or fraction < 0.5 else b)
            )
        else:
            for p, evaluate in pieces:
                if p["start"] <= phase < p["end"]:
                    y = evaluate(
                        phase,
                        (phase - p["start"]) / (p["end"] - p["start"]),
                        phase * c["period_s"],
                    )
                    break
            else:
                raise ValueError("piecewise phase outside partition")
        return number(
            c["baseline_v"] + c["offset_v"] + c["amplitude_v"] * y,
            0,
            3.3,
            "rendered voltage",
        )

    return sample


def render(config):
    c = validate_config(config)
    sample = _sampler(c)
    dt = c["sample_interval_s"]
    n = math.floor(c["duration_s"] / dt + 1e-9) + 1
    doc = {
        "classification": "simulated",
        "instrument_id": "numerical:" + c["name"],
        "timebase_id": "numerical-grid",
        "description": "Numerical waveform; no physical measurement or output",
        "channels": [
            {
                "name": c["name"],
                "unit": "V",
                "sample_interval_s": dt,
                "time_tolerance_s": dt * 1e-8,
                "voltage_u_v": 0.0,
                "samples": [[i, i * dt, sample(i * dt)] for i in range(n)],
            }
        ],
    }
    return validate_trace(doc)


def compile_standalone(config, reference_v=3.3, table_length=64, _segment=False):
    """Compile an approximate cyclic table for lab_v61, never send it to hardware.

    The modeled path is the unchanged 1 ms DAC update, 12-bit normalized table,
    16-bit phase and endpoint-code interpolation. Sampling approximation error
    is reported separately from DAC quantization. It is not electrical accuracy.
    """
    c = validate_config(config)
    reference_v = number(reference_v, 0.1, 3.6, "declared reference")
    length = integer(table_length, 2, 64, "standalone table length")
    if c["shape"] == "concatenate":
        total_ms = round(c["duration_s"] * 1000)
        if not 100 <= total_ms <= 30000 or not math.isclose(
            c["duration_s"] * 1000, total_ms, abs_tol=1e-8, rel_tol=0
        ):
            raise ValueError(
                "concatenated standalone duration must be an integer 100..30000 ms"
            )
        remaining = total_ms
        tables: list[dict[str, Any]] = []
        segments: list[dict[str, Any]] = []
        models = []
        for _ in range(c["repetitions"]):
            for sub in c["segments"]:
                if not remaining:
                    break
                original_ms = round(sub["duration_s"] * 1000)
                if original_ms < 1 or not math.isclose(
                    sub["duration_s"] * 1000, original_ms, abs_tol=1e-8, rel_tol=0
                ):
                    raise ValueError(
                        "segment durations must be exact integer milliseconds"
                    )
                child = dict(sub, duration_s=min(original_ms, remaining) / 1000)
                compiled = compile_standalone(child, reference_v, length, _segment=True)
                if compiled["mode"] != "dac_table":
                    raise ValueError(
                        "flatten nested concatenation before standalone compilation"
                    )
                found = next(
                    (
                        t["bank"]
                        for t in tables
                        if t["values"] == compiled["table_values"]
                    ),
                    None,
                )
                if found is None:
                    if len(tables) >= 4:
                        raise ValueError(
                            "standalone program requires more than four unique table banks"
                        )
                    found = len(tables)
                    tables.append({"bank": found, "values": compiled["table_values"]})
                if len(segments) >= 8:
                    raise ValueError(
                        "standalone program requires more than eight segments"
                    )
                segments.append(
                    {
                        key: compiled[key]
                        for key in (
                            "period_ms",
                            "duration_ms",
                            "repetitions",
                            "low_code",
                            "high_code",
                            "phase",
                            "interpolation",
                        )
                    }
                )
                segments[-1]["bank"] = found
                models.append(compiled["model"])
                remaining -= compiled["duration_ms"]
            if not remaining:
                break
        if remaining:
            raise ValueError("concatenation did not cover requested duration")
        return {
            "schema": "demotest.standalone-profile/1",
            "firmware": "lab_v61",
            "classification": "calculated",
            "source_config_sha256": digest(config),
            "physical_qualification": False,
            "mode": "dac_program",
            "tables": tables,
            "segments": segments,
            "total_duration_ms": total_ms,
            "models": models,
            "reference_v_declared": reference_v,
            "update_interval_ms": 1,
            "limitations": [
                "Compiled bank/segment program for the isolated standalone fixture only.",
                "Reference voltage and predicted samples are numerical, not electrical validation.",
            ],
        }
    integer(c["repetitions"], 1, 1500, "standalone repetitions")
    period_ms = round(c["period_s"] * 1000)
    if not 20 <= period_ms <= 10000 or not math.isclose(
        c["period_s"] * 1000, period_ms, abs_tol=1e-8, rel_tol=0
    ):
        raise ValueError("standalone period must be an exact integer 20..10000 ms")
    duration_ms = round(c["duration_s"] * 1000)
    minimum_duration = 1 if _segment else 100
    if not minimum_duration <= duration_ms <= 30000 or not math.isclose(
        c["duration_s"] * 1000, duration_ms, abs_tol=1e-8, rel_tol=0
    ):
        raise ValueError(
            f"standalone duration must be an exact integer {minimum_duration}..30000 ms"
        )
    sample = _sampler(c)
    volts = [sample(i * c["period_s"] / length) for i in range(length)]
    # Include every firmware update instant in validation, not just table knots.
    desired = [sample(i / 1000) for i in range(period_ms)]
    low_code = round(min(volts) * 4095 / reference_v)
    high_code = round(max(volts) * 4095 / reference_v)
    if (
        low_code < 128
        or high_code > 3967
        or min(desired) < 128 * reference_v / 4095
        or max(desired) > 3967 * reference_v / 4095
    ):
        raise ValueError(
            "waveform exceeds declared standalone DAC code envelope 128..3967"
        )
    span = high_code - low_code
    table = [
        0 if span == 0 else round((v * 4095 / reference_v - low_code) * 4095 / span)
        for v in volts
    ]
    # Quantized endpoints can move just outside the normalized range; endpoint
    # saturation is explicit in the report rather than silently hidden.
    clipped = sum(v < 0 or v > 4095 for v in table)
    table = [max(0, min(4095, v)) for v in table]

    def predict(ms):
        phase = (ms % period_ms) * 65536 // period_ms
        p = phase * length
        index = p >> 16
        a, b = table[index], table[(index + 1) % length]
        # C signed division truncates toward zero.
        fraction = p & 65535
        if c["interpolation"] == "linear":
            v = a + math.trunc((b - a) * fraction / 65536)
        elif c["interpolation"] == "nearest":
            v = a if fraction < 32768 else b
        else:
            v = a
        code = low_code + (span * v + 2047) // 4095
        return code, code * reference_v / 4095

    predictions = [predict(i) for i in range(period_ms)]
    errors = [p[1] - v for p, v in zip(predictions, desired)]
    return {
        "schema": "demotest.standalone-profile/1",
        "firmware": "lab_v61",
        "classification": "calculated",
        "source_config_sha256": digest(config),
        "physical_qualification": False,
        "mode": "dac_table",
        "period_ms": period_ms,
        "duration_ms": duration_ms,
        "repetitions": c["repetitions"],
        "low_code": low_code,
        "high_code": high_code,
        "phase": 0,
        "table_values": table,
        "interpolation": c["interpolation"],
        "reference_v_declared": reference_v,
        "update_interval_ms": 1,
        "model": {
            "sample_count": period_ms,
            "rms_error_v": math.sqrt(math.fsum(e * e for e in errors) / len(errors)),
            "maximum_abs_error_v": max(map(abs, errors)),
            "endpoint_saturation_count": clipped,
            "nominal_dac_lsb_v": reference_v / 4095,
            "sampled_prediction_v": [p[1] for p in predictions],
        },
        "limitations": [
            "Table resynthesis and 1 ms updates approximate the requested waveform.",
            "Voltage reference is declared, not independently calibrated.",
            "No installed-board compatibility, analog accuracy or output settling claim.",
        ],
    }
