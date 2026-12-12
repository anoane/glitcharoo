"""Bounded Board A RULE-to-TIM3 RAM campaign configuration.

The default CLI path only validates a JSON document and renders typed Pico
requests. A live path is explicit, identifies the exact Pico and Board A,
checks the output gate, and retains a complete transport record. Duty codes
are never interpreted as regulator or rail millivolts.
"""

# ruff: noqa: UP045 - Optional annotations also parse on Python 3.9.

from __future__ import annotations

import argparse
import hashlib
import itertools
import json
import os
import re
import tempfile
import time
from pathlib import Path
from typing import Any, Callable, Optional

from .live import Client
from .protocol import uart_line, unwrap_uart

PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
A_ID = {"fw": "dutbus", "ver": 3, "ext": A_PROFILE, "profile": "connected_hrtim"}
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
B_ID = {"fw": "tester", "ver": 3, "ext": B_PROFILE, "profile": "dual_mode"}
SAFE_A = {
    "armed": 0,
    "out": 0,
    "dac_on": 0,
    "flt": 0,
    "pa9": 1,
    "pa10": 1,
    "prot_state": 1,
    "unwired": 0,
}
SAFE_B = {
    "out": "Z",
    "dacs": "-1",
    "dacg": "-1",
    "drive": 0,
    "passive": 1,
    "source_lease_active": 0,
    "target_sim": 0,
    "acq_busy": 0,
    "watch": 0,
}
HEALTH_B = {
    "passive": 1,
    "drive": 0,
    "adc_ok": 1,
    "watchdog_configured": 1,
    "clock_nominal_hz": 170000000,
}
PLAN_LIMITS = {
    "baseline_code": (1, 4094),
    "delta_code": (-4093, 4093),
    "delay_us": (0, 58000),
    "offset_us": (-58000, 58000),
    "width_us": (20, 10000),
    "gap_us": (0, 10000),
    "count": (1, 64),
    "lease_ms": (100, 1000),
}
TRIGGER_KINDS = {
    "pwm_range": 1,
    "sense_range": 2,
    "event_mask": 3,
    "elapsed_range": 4,
    "and": 5,
    "or": 6,
    "not": 7,
    "sense_rise": 8,
    "sense_fall": 9,
    "pwm_high_run": 10,
    "sense_run": 11,
    "pwm_high_rise": 12,
    "pwm_high_fall": 13,
    "pwm_period_rise": 14,
    "pwm_period_fall": 15,
    "pwm_duty_range": 16,
    "pwm_duty_run": 17,
}
RESPONSE_KINDS = {
    "sense_range": 1,
    "sense_delta": 2,
    "elapsed_range": 4,
    "sense_run": 5,
    "and": 6,
    "or": 7,
    "not": 8,
}
SIGNED_A_FIELDS = {
    "offset_us": 58000,
    "delta_code": 4093,
    "first": 58000,
    "step": 116000,
    "lower": 7200,
    "upper": 7200,
}
TERMINAL_STATES = (3, 4, 5, 6)
REVIEWED_CANDIDATES = {
    "board_a": (
        "board-a-rule-tim3-offset-admission-candidate.bin",
        "bc66e16f3fb58cb4643c36c5cdfc7dde6692e8b35d172fa9e12954387a8bd23e",
    ),
    "pico2": (
        "pico2-us-campaign-bridge-candidate.uf2",
        "f278c4041fc6743697d74042dbbd0ba725d8568b4ca7994a2c4f620ab32659c3",
    ),
}


def _object(value: Any, keys: set[str], label: str) -> dict[str, Any]:
    if type(value) is not dict or set(value) != keys:
        raise ValueError(label + " requires exactly " + ", ".join(sorted(keys)))
    return value


def _integer(value: Any, lower: int, upper: int, label: str) -> int:
    if type(value) is not int or not lower <= value <= upper:
        raise ValueError(
            label + " must be an integer in " + str(lower) + "…" + str(upper)
        )
    return value


def _kind(value: Any, names: dict[str, int], label: str) -> int:
    if type(value) is not str or value not in names:
        raise ValueError(label + " is not supported")
    return names[value]


def _hash_words(words: list[int]) -> int:
    result = 2166136261
    for word in words:
        result = ((result ^ (word & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return result


def _postfix(
    nodes: list[dict[str, int]], first: int, count: int, operators: tuple[int, int, int]
) -> None:
    depth = 0
    binary = operators[:2]
    unary = operators[2]
    for node in nodes[first : first + count]:
        kind = node["kind"]
        if kind in binary:
            if depth < 2:
                raise ValueError("postfix Boolean expression underflows")
            depth -= 1
        elif kind == unary:
            if depth < 1:
                raise ValueError("postfix Boolean NOT underflows")
        else:
            depth += 1
    if depth != 1:
        raise ValueError("postfix Boolean expression must leave one result")


def _external_response_guard(nodes: list[dict[str, int]]) -> bool:
    """Prove that TRUE cannot arise with all external SENSE inputs absent."""
    # Three-valued logic: -1 unknown, 0 false, 1 true.
    stack: list[set[int]] = []
    for node in nodes:
        kind = node["kind"]
        if kind in (1, 2, 5):
            stack.append({-1})
        elif kind == 4:
            stack.append({0, 1})
        elif kind == 8:
            operand = stack.pop()
            stack.append({-1 if value == -1 else 1 - value for value in operand})
        else:
            right = stack.pop()
            left = stack.pop()
            outcomes = set()
            for a, b in itertools.product(left, right):
                if kind == 6:  # AND
                    outcomes.add(0 if 0 in (a, b) else -1 if -1 in (a, b) else 1)
                else:  # OR
                    outcomes.add(1 if 1 in (a, b) else -1 if -1 in (a, b) else 0)
            stack.append(outcomes)
    return 1 not in stack[0]


def _validate_plan(value: Any) -> dict[str, int]:
    plan = _object(value, set(PLAN_LIMITS), "plan")
    checked = {
        name: _integer(plan[name], lower, upper, "plan." + name)
        for name, (lower, upper) in PLAN_LIMITS.items()
    }
    _validate_candidate(checked)
    return checked


def _validate_candidate(plan: dict[str, int]) -> int:
    for name, (lower, upper) in PLAN_LIMITS.items():
        _integer(plan[name], lower, upper, "candidate." + name)
    baseline = plan["baseline_code"]
    action = baseline + plan["delta_code"]
    if not 1 <= action <= 4094:
        raise ValueError("candidate action duty code leaves 1…4094")
    if plan["count"] > 1 and plan["gap_us"] < 20:
        raise ValueError("multiple pulses require at least 20 us gap")
    effective_start = plan["delay_us"] + plan["offset_us"]
    last_event = (
        effective_start
        + plan["count"] * plan["width_us"]
        + (plan["count"] - 1) * plan["gap_us"]
    )
    if effective_start < 100 or last_event > 59000:
        raise ValueError("candidate falls outside TIM3 100…59000 us event window")
    return last_event


def _validate_axes(
    value: Any, plan: dict[str, int]
) -> tuple[list[dict[str, int | str]], int, int]:
    if type(value) is not list or len(value) > 8:
        raise ValueError("axes must be a list of at most eight distinct fields")
    axes: list[dict[str, int | str]] = []
    seen: set[str] = set()
    candidates = 1
    for index, entry in enumerate(value):
        axis = _object(entry, {"field", "first", "step", "choices"}, "axis")
        field = axis["field"]
        if type(field) is not str or field not in PLAN_LIMITS or field in seen:
            raise ValueError("axis field is unknown or duplicated at " + str(index))
        seen.add(field)
        lower, upper = PLAN_LIMITS[field]
        first = _integer(axis["first"], lower, upper, "axis.first")
        step = _integer(axis["step"], lower - upper, upper - lower, "axis.step")
        choices = _integer(axis["choices"], 1, 32, "axis.choices")
        if choices > 1 and step == 0:
            raise ValueError("multi-choice axis needs a nonzero step")
        _integer(first + step * (choices - 1), lower, upper, "axis.last")
        if candidates > 500 // choices:
            raise ValueError("axis grid exceeds 500 candidates")
        candidates *= choices
        axes.append({"field": field, "first": first, "step": step, "choices": choices})
    maximum_last = 0
    choices_by_axis = [range(int(axis["choices"])) for axis in axes]
    for selected in itertools.product(*choices_by_axis):
        candidate = plan.copy()
        for axis, choice in zip(axes, selected):
            field = str(axis["field"])
            candidate[field] = int(axis["first"]) + int(axis["step"]) * choice
        maximum_last = max(maximum_last, _validate_candidate(candidate))
    return axes, candidates, maximum_last


def _validate_rule(value: Any) -> dict[str, Any]:
    rule = _object(value, {"timeout_ms", "nodes", "stages"}, "rule")
    timeout = _integer(rule["timeout_ms"], 1, 5000, "rule.timeout_ms")
    raw_nodes = rule["nodes"]
    raw_stages = rule["stages"]
    if type(raw_nodes) is not list or not 1 <= len(raw_nodes) <= 32:
        raise ValueError("rule.nodes requires 1…32 nodes")
    if type(raw_stages) is not list or not 1 <= len(raw_stages) <= 8:
        raise ValueError("rule.stages requires 1…8 stages")
    nodes: list[dict[str, int]] = []
    for entry in raw_nodes:
        node = _object(
            entry, {"kind", "lo", "hi", "aux_lo", "aux_hi", "age_ms"}, "rule node"
        )
        kind = _kind(node["kind"], TRIGGER_KINDS, "rule node kind")
        checked = {
            name: _integer(node[name], 0, 2147483647, "rule node." + name)
            for name in ("lo", "hi", "aux_lo", "aux_hi")
        }
        checked["age_ms"] = _integer(node["age_ms"], 0, 5000, "rule node.age_ms")
        checked["kind"] = kind
        if kind in (5, 6, 7) and any(
            checked[name] != 0 for name in ("lo", "hi", "aux_lo", "aux_hi", "age_ms")
        ):
            raise ValueError("Boolean rule node has unused nonzero fields")
        if kind == 3 and not (
            0 < checked["lo"] <= 7
            and checked["hi"] & ~checked["lo"] == 0
            and checked["aux_lo"] == checked["aux_hi"] == checked["age_ms"] == 0
        ):
            raise ValueError("event mask is outside connected hardware bits")
        if kind not in (3, 5, 6, 7) and checked["lo"] > checked["hi"]:
            raise ValueError("rule node lower bound exceeds upper bound")
        lo, hi = checked["lo"], checked["hi"]
        aux_lo, aux_hi, age = checked["aux_lo"], checked["aux_hi"], checked["age_ms"]
        if kind == 1 and not (
            1 <= lo <= hi <= 2046
            and (
                (aux_lo == aux_hi == 0)
                or (8 <= aux_lo <= aux_hi <= 2046 and lo < aux_hi)
            )
        ):
            raise ValueError("PWM range exceeds TIM2 sampled edge limits")
        if kind == 16 and not (hi <= 10000 and aux_lo == aux_hi == 0):
            raise ValueError(
                "PWM duty range must use basis points and zero auxiliary fields"
            )
        if kind == 2 and not (hi <= 7200 and aux_lo == aux_hi == 0):
            raise ValueError("SENSE range node exceeds ADC code limits")
        if kind == 4 and not (hi <= timeout and aux_lo == aux_hi == age == 0):
            raise ValueError("elapsed rule range exceeds the trigger timeout")
        if kind in (8, 9) and not (
            1 <= lo <= hi <= 7200 and 1 <= aux_lo <= aux_hi <= 5000 and age == 0
        ):
            raise ValueError("SENSE edge node has invalid threshold/window")
        if kind in (10, 11) and not (
            lo >= (1 if kind == 10 else 0)
            and hi <= (2045 if kind == 10 else 7200)
            and 2 <= aux_lo <= 5000
            and 1 <= aux_hi <= 5000
            and age == 0
        ):
            raise ValueError("sampled run node has invalid range/count/gap")
        if kind == 17 and not (
            hi <= 10000 and 2 <= aux_lo <= 5000 and 1 <= aux_hi <= 5000 and age == 0
        ):
            raise ValueError("PWM duty run has invalid ratio/count/gap/age")
        if kind in (12, 13, 14, 15) and not (
            1 <= lo <= hi <= 2046 and 1 <= aux_lo <= aux_hi <= 5000 and age == 0
        ):
            raise ValueError("PWM edge node has invalid threshold/window")
        nodes.append(checked)
    stages: list[dict[str, int]] = []
    next_first = 0
    for entry in raw_stages:
        stage = _object(entry, {"first", "count", "min_ms", "max_ms"}, "rule stage")
        first = _integer(stage["first"], 0, 31, "rule stage.first")
        count = _integer(stage["count"], 1, 32, "rule stage.count")
        minimum = _integer(stage["min_ms"], 0, 5000, "rule stage.min_ms")
        maximum = _integer(stage["max_ms"], minimum, 5000, "rule stage.max_ms")
        if first != next_first or first + count > len(nodes) or maximum > timeout:
            raise ValueError("rule stages must partition nodes inside timeout")
        _postfix(nodes, first, count, (5, 6, 7))
        stages.append(
            {"first": first, "count": count, "min_ms": minimum, "max_ms": maximum}
        )
        next_first += count
    if next_first != len(nodes):
        raise ValueError("rule stages do not cover every node")
    return {"timeout_ms": timeout, "nodes": nodes, "stages": stages}


def _validate_response(value: Any) -> dict[str, Any]:
    response = _object(
        value,
        {
            "window_start_ms",
            "window_end_ms",
            "timeout_ms",
            "cooldown_ms",
            "active_watchdog_ms",
            "nodes",
        },
        "response",
    )
    start = _integer(response["window_start_ms"], 0, 4999, "response.window_start_ms")
    end = _integer(response["window_end_ms"], start, 4999, "response.window_end_ms")
    timeout = _integer(response["timeout_ms"], end + 1, 5000, "response.timeout_ms")
    cooldown = _integer(response["cooldown_ms"], 0, 10000, "response.cooldown_ms")
    watchdog = _integer(
        response["active_watchdog_ms"], timeout, 5000, "response.active_watchdog_ms"
    )
    raw_nodes = response["nodes"]
    if type(raw_nodes) is not list or not 1 <= len(raw_nodes) <= 32:
        raise ValueError("response.nodes requires 1…32 nodes")
    nodes: list[dict[str, int]] = []
    for entry in raw_nodes:
        node = _object(
            entry,
            {"kind", "lower", "upper", "run_length", "maximum_gap_ms"},
            "response node",
        )
        kind = _kind(node["kind"], RESPONSE_KINDS, "response node kind")
        lower_bound = -7200 if kind == 2 else 0
        checked = {
            "kind": kind,
            "lower": _integer(node["lower"], lower_bound, 7200, "response node.lower"),
            "upper": _integer(node["upper"], lower_bound, 7200, "response node.upper"),
            "run_length": _integer(
                node["run_length"], 0, 5000, "response node.run_length"
            ),
            "maximum_gap_ms": _integer(
                node["maximum_gap_ms"], 0, 5000, "response node.maximum_gap_ms"
            ),
        }
        if checked["lower"] > checked["upper"]:
            raise ValueError("response lower exceeds upper")
        if kind in (6, 7, 8) and any(
            checked[name] != 0
            for name in ("lower", "upper", "run_length", "maximum_gap_ms")
        ):
            raise ValueError("Boolean response node has unused nonzero fields")
        if kind == 4 and checked["upper"] >= timeout:
            raise ValueError("elapsed response range must precede timeout")
        if kind == 5 and not (
            2 <= checked["run_length"] <= 5000 and checked["maximum_gap_ms"] >= 1
        ):
            raise ValueError("SENSE run needs count and maximum gap")
        if kind != 5 and (checked["run_length"] or checked["maximum_gap_ms"]):
            raise ValueError("non-run response node has run parameters")
        nodes.append(checked)
    _postfix(nodes, 0, len(nodes), (6, 7, 8))
    if not _external_response_guard(nodes):
        raise ValueError("response can match without fresh external SENSE evidence")
    return {
        "window_start_ms": start,
        "window_end_ms": end,
        "timeout_ms": timeout,
        "cooldown_ms": cooldown,
        "active_watchdog_ms": watchdog,
        "nodes": nodes,
    }


def validate(value: Any) -> dict[str, Any]:
    """Validate the finite JSON plan and all candidates without I/O."""
    root = _object(value, {"carrier", "plan", "axes", "rule", "response"}, "campaign")
    carrier = _object(
        root["carrier"], {"period_counts", "min_counts", "max_counts"}, "carrier"
    )
    period = _integer(carrier["period_counts"], 256, 65503, "carrier.period_counts")
    minimum = _integer(carrier["min_counts"], 96, period - 96, "carrier.min_counts")
    maximum = _integer(
        carrier["max_counts"], minimum, period - 96, "carrier.max_counts"
    )
    plan = _validate_plan(root["plan"])
    axes, candidates, last_event = _validate_axes(root["axes"], plan)
    rule = _validate_rule(root["rule"])
    response = _validate_response(root["response"])
    config_records = (
        25
        + 3 * len(rule["nodes"])
        + 2 * len(rule["stages"])
        + 3 * len(response["nodes"])
    )
    if config_records + 2 + 2 * candidates > 128:
        raise ValueError("finite campaign exceeds the 128-record volatile RAM journal")
    return {
        "carrier": {
            "period_counts": period,
            "min_counts": minimum,
            "max_counts": maximum,
        },
        "plan": plan,
        "axes": axes,
        "rule": rule,
        "response": response,
        "candidate_count": candidates,
        "max_last_event_us": last_event,
        "ram_record_reserve": config_records + 2 + 2 * candidates,
    }


def strict_json(text: str) -> Any:
    """Reject duplicate keys and Python's nonstandard NaN/Infinity tokens."""

    def unique_pairs(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
        value: dict[str, Any] = {}
        for key, item in pairs:
            if key in value:
                raise ValueError("duplicate JSON key: " + key)
            value[key] = item
        return value

    def reject_constant(value: str) -> Any:
        raise ValueError("non-JSON numeric token: " + value)

    return json.loads(
        text, object_pairs_hook=unique_pairs, parse_constant=reject_constant
    )


def reviewed_candidates() -> dict[str, dict[str, Any]]:
    """Pin reviewed local files; the protocol cannot attest installed bytes."""
    directory = (
        Path(__file__).resolve().parents[1] / "qualification" / "development-20261212"
    )
    found: dict[str, dict[str, Any]] = {}
    for name, (filename, expected_hash) in REVIEWED_CANDIDATES.items():
        path = directory / filename
        content = path.read_bytes()
        actual_hash = hashlib.sha256(content).hexdigest()
        if actual_hash != expected_hash:
            raise ValueError(name + " reviewed candidate digest changed")
        found[name] = {
            "path": str(path),
            "sha256": actual_hash,
            "bytes": len(content),
            "attestation": "local file only; installed bytes not remotely attested",
        }
    return found


def verify_compiled(config: dict[str, Any]) -> None:
    """Revalidate a library caller's compiled config before touching a client."""
    required = {
        "carrier",
        "plan",
        "axes",
        "rule",
        "response",
        "candidate_count",
        "max_last_event_us",
        "ram_record_reserve",
    }
    if type(config) is not dict or set(config) != required:
        raise ValueError("compiled campaign fields differ from validated schema")
    for name in ("candidate_count", "max_last_event_us", "ram_record_reserve"):
        if type(config[name]) is not int:
            raise ValueError("compiled campaign metadata has invalid type")
    trigger_names = {number: name for name, number in TRIGGER_KINDS.items()}
    response_names = {number: name for name, number in RESPONSE_KINDS.items()}
    try:
        if any(type(node["kind"]) is not int for node in config["rule"]["nodes"]):
            raise ValueError("compiled trigger kind has invalid type")
        if any(type(node["kind"]) is not int for node in config["response"]["nodes"]):
            raise ValueError("compiled response kind has invalid type")
        rule = {
            **config["rule"],
            "nodes": [
                {**node, "kind": trigger_names[node["kind"]]}
                for node in config["rule"]["nodes"]
            ],
        }
        response = {
            **config["response"],
            "nodes": [
                {**node, "kind": response_names[node["kind"]]}
                for node in config["response"]["nodes"]
            ],
        }
        source = {
            "carrier": config["carrier"],
            "plan": config["plan"],
            "axes": config["axes"],
            "rule": rule,
            "response": response,
        }
        checked = validate(source)
    except (KeyError, TypeError) as error:
        raise ValueError("compiled campaign contains invalid fields") from error
    if checked != config:
        raise ValueError("compiled campaign differs from validated finite plan")


def _equal(fields: dict[str, Any], expected: dict[str, Any], label: str) -> None:
    if any(fields.get(name) != value for name, value in expected.items()):
        raise ValueError(label + " readback mismatch: " + str(fields))


def _signed(value: int) -> tuple[str, int]:
    return ("down" if value < 0 else "up", abs(value))


def _rule_hash(rule: dict[str, Any]) -> int:
    words = [len(rule["nodes"]), len(rule["stages"]), rule["timeout_ms"]]
    for node in rule["nodes"]:
        words.extend(
            node[name] for name in ("kind", "lo", "hi", "aux_lo", "aux_hi", "age_ms")
        )
    for stage in rule["stages"]:
        words.extend(stage[name] for name in ("first", "count", "min_ms", "max_ms"))
    return _hash_words(words)


def _response_hash(response: dict[str, Any]) -> int:
    words = [
        len(response["nodes"]),
        response["window_start_ms"],
        response["window_end_ms"],
        response["timeout_ms"],
    ]
    for node in response["nodes"]:
        words.extend(
            node[name]
            for name in ("kind", "lower", "upper", "run_length", "maximum_gap_ms")
        )
    return _hash_words(words)


def _step(
    operation: str,
    params: Optional[dict[str, Any]] = None,
    expected: Optional[dict[str, Any]] = None,
    *,
    guarded: bool = False,
) -> dict[str, Any]:
    return {
        "operation": operation,
        "params": {} if params is None else params,
        "expected": {} if expected is None else expected,
        "safe_status_before": guarded,
    }


def render(config: dict[str, Any]) -> dict[str, Any]:
    """Return the finite, ordered typed operations without opening USB."""
    plan = config["plan"]
    rule = config["rule"]
    response = config["response"]
    operations: list[dict[str, Any]] = [
        _step(
            "a_campaign_clear",
            expected={"state": 0, "ready": 0, "log_used": 0},
            guarded=True,
        ),
        _step("a_us_status", expected={"mode": "tim3_pwm_unwired_dev", "active": 0}),
        _step(
            "set_period",
            {"period_counts": config["carrier"]["period_counts"]},
            {"per": config["carrier"]["period_counts"]},
            guarded=True,
        ),
        _step(
            "set_limits",
            {
                "min_counts": config["carrier"]["min_counts"],
                "max_counts": config["carrier"]["max_counts"],
            },
            {
                "lo": config["carrier"]["min_counts"],
                "hi": config["carrier"]["max_counts"],
            },
            guarded=True,
        ),
        _step("a_us_status", expected={"mode": "tim3_pwm_unwired_dev", "active": 0}),
    ]
    plan_without_offset = {
        name: value for name, value in plan.items() if name != "offset_us"
    }
    plan_readback = {"unit": "us", **plan, "points": 1, "trig": 8}
    operations.extend(
        (
            _step(
                "a_campaign_pwm_plan_us",
                plan_without_offset,
                {**plan_readback, "offset_us": 0},
                guarded=True,
            ),
            _step(
                "a_campaign_offset_us",
                {"offset_us": plan["offset_us"]},
                plan_readback,
                guarded=True,
            ),
            _step("a_campaign_us_plan_readback", expected=plan_readback),
        )
    )
    for index, axis in enumerate(config["axes"]):
        first_direction, first = _signed(int(axis["first"]))
        step_direction, step = _signed(int(axis["step"]))
        operations.extend(
            (
                _step(
                    "a_campaign_axis",
                    {
                        "field": axis["field"],
                        "first_direction": first_direction,
                        "first": first,
                        "step_direction": step_direction,
                        "step": step,
                        "choices": axis["choices"],
                    },
                    guarded=True,
                ),
                _step(
                    "a_campaign_us_axis_readback",
                    {"index": index},
                    {
                        "index": index,
                        "field": axis["field"],
                        "first": axis["first"],
                        "step": axis["step"],
                        "choices": axis["choices"],
                    },
                ),
            )
        )
    operations.append(
        _step(
            "a_campaign_rule_begin",
            {
                "nodes": len(rule["nodes"]),
                "stages": len(rule["stages"]),
                "timeout_ms": rule["timeout_ms"],
            },
            guarded=True,
        )
    )
    for index, node in enumerate(rule["nodes"]):
        operations.extend(
            (
                _step("a_campaign_rule_node", {"index": index, **node}, guarded=True),
                _step(
                    "a_campaign_rule_node_readback",
                    {"index": index},
                    {
                        "index": index,
                        "node_kind": node["kind"],
                        **{
                            key: node[key]
                            for key in ("lo", "hi", "aux_lo", "aux_hi", "age_ms")
                        },
                    },
                ),
            )
        )
    for index, stage in enumerate(rule["stages"]):
        expected = {"index": index, **stage}
        operations.extend(
            (
                _step("a_campaign_rule_stage", expected, guarded=True),
                _step("a_campaign_rule_stage_readback", {"index": index}, expected),
            )
        )
    operations.append(
        _step(
            "a_campaign_rule_readback",
            expected={
                "nodes": len(rule["nodes"]),
                "stages": len(rule["stages"]),
                "node_mask": (1 << len(rule["nodes"])) - 1,
                "stage_mask": (1 << len(rule["stages"])) - 1,
                "timeout_ms": rule["timeout_ms"],
                "hash": _rule_hash(rule),
                "valid": 1,
                "sampled_pwm": 1,
            },
        )
    )
    response_begin = {
        name: response[name]
        for name in (
            "window_start_ms",
            "window_end_ms",
            "timeout_ms",
            "cooldown_ms",
            "active_watchdog_ms",
        )
    }
    response_begin["nodes"] = len(response["nodes"])
    operations.append(_step("a_campaign_response_begin", response_begin, guarded=True))
    for index, node in enumerate(response["nodes"]):
        params = {
            "index": index,
            "kind": node["kind"],
            "run_length": node["run_length"],
            "maximum_gap_ms": node["maximum_gap_ms"],
        }
        if node["kind"] == 2:
            params["lower_direction"], params["lower"] = _signed(node["lower"])
            params["upper_direction"], params["upper"] = _signed(node["upper"])
        else:
            params["lower"] = node["lower"]
            params["upper"] = node["upper"]
        operations.extend(
            (
                _step("a_campaign_response_node", params, guarded=True),
                _step(
                    "a_campaign_response_node_readback",
                    {"index": index},
                    {
                        "index": index,
                        "node_kind": node["kind"],
                        **{
                            key: node[key]
                            for key in (
                                "lower",
                                "upper",
                                "run_length",
                                "maximum_gap_ms",
                            )
                        },
                    },
                ),
            )
        )
    operations.append(
        _step(
            "a_campaign_response_readback",
            expected={
                **response_begin,
                "node_mask": (1 << len(response["nodes"])) - 1,
                "hash": _response_hash(response),
                "valid": 1,
            },
        )
    )
    return {
        "candidate_count": config["candidate_count"],
        "max_last_event_us": config["max_last_event_us"],
        "ram_record_reserve": config["ram_record_reserve"],
        "operations": operations,
    }


def _parsed(payload: dict[str, Any], device: str) -> dict[str, Any]:
    if payload.get("device") != device:
        raise ValueError("unexpected UART device")
    fields = uart_line(unwrap_uart(payload))
    if fields.get("kind") != "OK":
        raise ValueError("Board " + device + " UART command rejected: " + str(fields))
    if device == "A":
        for key, maximum in SIGNED_A_FIELDS.items():
            value = fields.get(key)
            if isinstance(value, str):
                if re.fullmatch(r"-[1-9][0-9]*", value) is None:
                    raise ValueError("noncanonical signed Board A field " + key)
                number = int(value)
                if number < -maximum:
                    raise ValueError("out-of-range signed Board A field " + key)
                fields[key] = number
    return fields


def _safe(fields: dict[str, Any]) -> None:
    _equal(fields, SAFE_A, "Board A output/interlock")


def _safe_b(fields: dict[str, Any]) -> None:
    _equal(fields, SAFE_B, "Board B passive development gate")


def _flash_same(before: dict[str, Any], after: dict[str, Any]) -> None:
    _equal(
        after,
        {name: before[name] for name in ("status", "used", "free", "next_seq")},
        "Board A flash journal",
    )


class _Rig:
    def __init__(
        self,
        client: Any,
        report: dict[str, Any],
        journal: Optional[Callable[[dict[str, Any]], None]] = None,
    ) -> None:
        self.client = client
        self.report = report
        self.journal = journal
        self.session: Optional[int] = None
        self.b_session: Optional[int] = None

    def open(self) -> None:
        hello = self.client.discover()
        _equal(
            hello,
            {
                "a_profile": A_PROFILE,
                "b_profile": B_PROFILE,
                "a_control": True,
                "measurement_only": False,
            },
            "Pico profile",
        )
        self.report["pico_hello"] = hello
        self.record({"kind": "pico_hello", "reply": hello})
        session, payload = self.client.open("A")
        self.session = session
        identity = _parsed(payload, "A")
        _equal(
            identity, {**A_ID, "hclk": 170000000, "baud": 921600}, "Board A identity"
        )
        self.report["board_a_identity"] = identity
        self.record(
            {
                "kind": "board_a_identity",
                "reply": identity,
                "uart_hex": payload["uart_hex"],
            }
        )
        b_session, b_payload = self.client.open("B")
        self.b_session = b_session
        b_identity = _parsed(b_payload, "B")
        _equal(
            b_identity,
            {**B_ID, "hclk": 170000000, "baud": 921600, "acq": 1},
            "Board B identity",
        )
        self.report["board_b_identity"] = b_identity
        self.record(
            {
                "kind": "board_b_identity",
                "reply": b_identity,
                "uart_hex": b_payload["uart_hex"],
            }
        )

    def record(self, entry: dict[str, Any], *, optional: bool = False) -> None:
        if self.journal is not None:
            try:
                self.journal(entry)
            except Exception as error:  # STOP must survive evidence I/O failure.
                if not optional:
                    raise
                self.report.setdefault("journal_errors", []).append(
                    type(error).__name__ + ": " + str(error)
                )

    def call(
        self, operation: str, *, journal_optional: bool = False, **params: Any
    ) -> dict[str, Any]:
        if self.session is None:
            raise ValueError("Board A session is not open")
        self.record(
            {
                "kind": "operation_intent",
                "device": "A",
                "operation": operation,
                "params": params,
            },
            optional=journal_optional,
        )
        payload = self.client.request(self.session, operation, **params)
        fields = _parsed(payload, "A")
        entry = {
            "device": "A",
            "operation": operation,
            "params": params,
            "pico_us": payload["pico_us"],
            "uart_hex": payload["uart_hex"],
            "reply": fields,
        }
        self.report["operations"].append(entry)
        self.record(entry, optional=journal_optional)
        return fields

    def call_b(
        self, operation: str, *, journal_optional: bool = False, **params: Any
    ) -> dict[str, Any]:
        if self.b_session is None:
            raise ValueError("Board B development gate is not open")
        self.record(
            {
                "kind": "operation_intent",
                "device": "B",
                "operation": operation,
                "params": params,
            },
            optional=journal_optional,
        )
        payload = self.client.request(self.b_session, operation, **params)
        fields = _parsed(payload, "B")
        entry = {
            "device": "B",
            "operation": operation,
            "params": params,
            "pico_us": payload["pico_us"],
            "uart_hex": payload["uart_hex"],
            "reply": fields,
        }
        self.report["operations"].append(entry)
        self.record(entry, optional=journal_optional)
        return fields

    def safe_status(self, *, journal_optional: bool = False) -> dict[str, Any]:
        fields = self.call("query", query="status", journal_optional=journal_optional)
        _safe(fields)
        return fields

    def safe_b(self, *, journal_optional: bool = False) -> dict[str, Any]:
        fields = self.call_b("query", query="status", journal_optional=journal_optional)
        _safe_b(fields)
        _integer(fields.get("vdda"), 3000, 3600, "Board B measured VDDA")
        health = self.call_b("query", query="health", journal_optional=journal_optional)
        _equal(health, HEALTH_B, "Board B HEALTH")
        _equal(
            health,
            {name: fields[name] for name in ("passive", "drive")},
            "Board B status/HEALTH agreement",
        )
        return fields

    def heartbeat(self) -> None:
        if self.session is None:
            raise ValueError("Board A session is not open")
        payload = self.client.request(self.session, "keepalive")
        _equal(payload, {"ok": True, "lease_ms": 5000}, "Pico keepalive")
        if self.b_session is not None:
            b_payload = self.client.request(self.b_session, "keepalive")
            _equal(b_payload, {"ok": True, "lease_ms": 5000}, "Pico B keepalive")
            self.safe_b()
        self.report["heartbeats"] = self.report.get("heartbeats", 0) + 1


def _run_deadline_seconds(config: dict[str, Any]) -> float:
    per_candidate = (
        config["rule"]["timeout_ms"]
        + config["response"]["timeout_ms"]
        + config["response"]["cooldown_ms"]
        + config["plan"]["lease_ms"]
    ) / 1000.0 + 1.0
    return min(1200.0, max(10.0, 3.0 + config["candidate_count"] * per_candidate))


def _wait_terminal(
    rig: _Rig,
    timeout_s: float,
    cancel: Optional[Callable[[], bool]],
) -> dict[str, Any]:
    deadline = time.monotonic() + timeout_s
    heartbeat_at = time.monotonic() + 1.0
    final: dict[str, Any] = {}
    while time.monotonic() < deadline:
        if cancel is not None and cancel():
            raise RuntimeError("campaign cancelled by host")
        if time.monotonic() >= heartbeat_at:
            rig.heartbeat()
            heartbeat_at = time.monotonic() + 1.0
        final = rig.call("a_campaign_status")
        _equal(
            final,
            {
                "us_mode": 1,
                "offset_us": rig.report["config"]["plan"]["offset_us"],
                "storage": "ram",
                "volatile": 1,
                "log_volatile": 1,
            },
            "microsecond RAM campaign status",
        )
        if final.get("state") in TERMINAL_STATES:
            return final
        time.sleep(0.02)
    raise TimeoutError("bounded Board A campaign deadline exceeded: " + str(final))


def execute(
    config: dict[str, Any],
    client: Any,
    *,
    cancel: Optional[Callable[[], bool]] = None,
    journal: Optional[Callable[[dict[str, Any]], None]] = None,
) -> dict[str, Any]:
    """Run an already validated finite plan through an injected client.

    The caller checks physical Pico USB identity. This function owns the A/B
    development sessions, performs fresh safe guards and all readbacks, and
    always stops Board A.
    """
    verify_compiled(config)
    report: dict[str, Any] = {
        "kind": "weact_stm32g474ceu6_us_ram_campaign",
        "passed": False,
        "config": config,
        "config_sha256": hashlib.sha256(
            json.dumps(config, sort_keys=True, separators=(",", ":")).encode("utf-8")
        ).hexdigest(),
        "operations": [],
        "heartbeats": 0,
        "limitations": (
            "One-point bounded TIM3 duty-code output; software-sampled trigger and SENSE "
            "response; no calibrated rail voltage or common electrical trigger-to-LINE latency. "
            "The RAM log is volatile and the firmware owns all admission and stopping. "
            "The connected development rig requires passive Board B before LINE output. "
            "The transport does not attest installed image hashes."
        ),
    }
    rig = _Rig(client, report, journal)
    completed = False
    try:
        rig.open()
        rig.safe_status()
        rig.safe_b()
        flash_before = rig.call("a_flash_status")
        if flash_before.get("status") != 0:
            raise ValueError("Board A flash journal is not clean")
        report["flash_before"] = flash_before
        for step in render(config)["operations"]:
            if step["safe_status_before"]:
                rig.safe_status()
            fields = rig.call(step["operation"], **step["params"])
            _equal(fields, step["expected"], step["operation"])
        rig.safe_status()
        committed = rig.call("a_campaign_commit_ram_unwired", ack_reduced_protection=1)
        _equal(
            committed,
            {
                "ready": 1,
                "state": 0,
                "total": config["candidate_count"],
                "storage": "ram",
                "volatile": 1,
                "log_volatile": 0,
                "log_used": 0,
                "us_mode": 1,
                "trig": 8,
            },
            "RAM microsecond commit",
        )
        report["committed"] = committed
        _flash_same(flash_before, rig.call("a_flash_status"))
        rig.safe_b()
        rig.safe_status()
        started = rig.call("a_campaign_run_ram_unwired", ack_reduced_protection=1)
        _equal(
            started,
            {
                "ready": 1,
                "state": 1,
                "total": config["candidate_count"],
                "storage": "ram",
                "volatile": 1,
                "log_volatile": 1,
                "us_mode": 1,
                "trig": 8,
            },
            "RAM microsecond run",
        )
        report["started"] = started
        final = _wait_terminal(rig, _run_deadline_seconds(config), cancel)
        report["final"] = final
        if final.get("state") not in (3, 4) or final.get("error") != 0:
            raise ValueError("campaign terminated with a fault or cancellation")
        used = _integer(final.get("log_used"), 1, 128, "RAM log_used")
        logs = []
        for index in range(used):
            if index % 8 == 0:
                rig.heartbeat()
            record = rig.call("a_campaign_log", index=index)
            _equal(record, {"seq": index}, "RAM log sequence")
            logs.append(record)
        report["ram_records"] = logs
        report["matched"] = final["state"] == 3
        rig.safe_status()
        rig.safe_b()
        flash_after = rig.call("a_flash_status")
        _flash_same(flash_before, flash_after)
        report["flash_after"] = flash_after
        completed = True
    except KeyboardInterrupt:
        report["error"] = "KeyboardInterrupt: campaign cancelled by operator"
    except Exception as error:  # noqa: BLE001 - preserve partial experiment evidence
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if rig.session is not None:
            try:
                report["cleanup_stop"] = rig.call("stop", journal_optional=True)
            except Exception as error:  # noqa: BLE001 - independent final guards
                report["cleanup_stop_error"] = type(error).__name__ + ": " + str(error)
            try:
                report["final_safe_status"] = rig.safe_status(journal_optional=True)
                final_flash = rig.call("a_flash_status", journal_optional=True)
                if final_flash.get("status") != 0:
                    raise ValueError("Board A final flash journal is not clean")
                if "flash_before" in report:
                    _flash_same(report["flash_before"], final_flash)
                report["final_flash_status"] = final_flash
                report["cleanup_a_passed"] = "cleanup_stop_error" not in report
            except Exception as error:  # noqa: BLE001 - preserve cleanup evidence
                report["cleanup_a_error"] = type(error).__name__ + ": " + str(error)
            try:
                report["final_board_b_status"] = rig.safe_b(journal_optional=True)
                report["cleanup_b_passed"] = True
            except Exception as error:  # noqa: BLE001 - independent B evidence
                report["cleanup_b_error"] = type(error).__name__ + ": " + str(error)
            report["cleanup_passed"] = (
                report.get("cleanup_a_passed") is True
                and report.get("cleanup_b_passed") is True
            )
        try:
            client.close()
        except Exception as error:  # noqa: BLE001 - preserve transport close failure
            report["close_error"] = type(error).__name__ + ": " + str(error)
        report["pico_raw_hex"] = bytes(getattr(client, "rx", b"")).hex()
        report["pico_transmissions"] = getattr(client, "tx", [])
    report["passed"] = (
        completed
        and report.get("cleanup_passed") is True
        and "close_error" not in report
    )
    return report


def exact_pico_port(preferred: Optional[str] = None) -> str:
    """Resolve only the known Pico 2 W USB serial, ignoring other devices."""
    from serial.tools import list_ports  # type: ignore[import-untyped]

    matched = [
        port
        for port in list_ports.comports()
        if (port.vid, port.pid, port.serial_number) == PICO_ID
    ]
    if len(matched) != 1:
        raise ValueError(
            "the exact identified Pico 2 W USB port is unavailable or ambiguous"
        )
    if preferred is not None and matched[0].device != preferred:
        raise ValueError("the requested port does not belong to the exact Pico 2 W")
    return str(matched[0].device)


def reserve_evidence(
    output: Path, config: dict[str, Any], pins: dict[str, dict[str, Any]]
) -> Path:
    """Create durable pending JSON and a new append-only operation journal."""
    event_path = output.with_name(output.name + ".events.jsonl")
    pending = {
        "kind": "weact_stm32g474ceu6_us_ram_campaign",
        "state": "in_progress",
        "config": config,
        "local_candidate_pins": pins,
        "event_journal": str(event_path),
    }
    with output.open("x", encoding="utf-8") as stream:
        json.dump(pending, stream, indent=2, sort_keys=True)
        stream.write("\n")
        stream.flush()
        os.fsync(stream.fileno())
    with event_path.open("x", encoding="utf-8") as stream:
        stream.write(
            json.dumps({"kind": "campaign_reserved", "report": str(output)}) + "\n"
        )
        stream.flush()
        os.fsync(stream.fileno())
    return event_path


def publish_evidence(output: Path, report: dict[str, Any]) -> None:
    """Atomically replace pending JSON after writing and syncing final evidence."""
    with tempfile.NamedTemporaryFile(
        mode="w",
        encoding="utf-8",
        dir=output.parent,
        prefix=output.name + ".",
        suffix=".tmp",
        delete=False,
    ) as stream:
        temporary = Path(stream.name)
        json.dump(report, stream, indent=2, sort_keys=True)
        stream.write("\n")
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(temporary, output)


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Validate or explicitly run a finite Board A US RAM campaign"
    )
    parser.add_argument("config", type=Path, help="strict JSON campaign file")
    parser.add_argument(
        "--run", action="store_true", help="execute on the identified Pico/Board A"
    )
    parser.add_argument(
        "--ack-reduced-protection",
        action="store_true",
        help="acknowledge the firmware's reduced-protection LINE mode",
    )
    parser.add_argument("--port", help="exact Pico USB device; autodetected if omitted")
    parser.add_argument(
        "--output", type=Path, help="new JSON report path; required for --run"
    )
    args = parser.parse_args(argv)
    config = validate(strict_json(args.config.read_text(encoding="utf-8")))
    if not args.run:
        if args.ack_reduced_protection:
            parser.error("--ack-reduced-protection requires --run")
        print(json.dumps(render(config), indent=2, sort_keys=True))
        return 0
    if not args.ack_reduced_protection or args.output is None:
        parser.error("--run requires --ack-reduced-protection and --output")
    if args.output.exists():
        parser.error("report path already exists")
    pins = reviewed_candidates()
    event_path = reserve_evidence(args.output, config, pins)
    with event_path.open("a", encoding="utf-8") as event_stream:

        def append_event(entry: dict[str, Any]) -> None:
            event_stream.write(json.dumps(entry, sort_keys=True) + "\n")
            event_stream.flush()

        try:
            port = exact_pico_port(args.port)
            report = execute(config, Client(port, timeout_s=5.0), journal=append_event)
        except Exception as error:  # noqa: BLE001 - preserve preflight failure evidence
            report = {
                "kind": "weact_stm32g474ceu6_us_ram_campaign",
                "passed": False,
                "error": type(error).__name__ + ": " + str(error),
            }
        report["config"] = config
        report["local_candidate_pins"] = pins
        report["event_journal"] = str(event_path)
        append_event(
            {
                "kind": "campaign_final",
                "passed": report["passed"],
                "error": report.get("error"),
            }
        )
    publish_evidence(args.output, report)
    print(
        json.dumps(
            {
                "passed": report["passed"],
                "matched": report.get("matched"),
                "report": str(args.output),
            },
            sort_keys=True,
        )
    )
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
