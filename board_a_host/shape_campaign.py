"""Offline, bounded planner for optional Board A PWM duty-code shapes.

This module never opens a serial port or drives a board. Its candidate/event
tables describe the C shape compiler's finite schedule for source review.
"""

# ruff: noqa: UP045 - Optional annotations also parse on Python 3.9.

from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any, Optional

from . import us_campaign

SHAPES = {"rectangle": 1, "ramp": 2, "triangle": 3, "piecewise": 4}
SHAPE_NAMES = {number: name for name, number in SHAPES.items()}
FIELD_LIMITS = {
    "kind": (1, 4),
    "baseline_code": (1, 4094),
    "delta_code": (-4095, 4095),
    "delay_us": (0, 58000),
    "offset_us": (-58000, 58000),
    "width_us": (40, 10000),
    "gap_us": (0, 10000),
    "pulse_count": (1, 16),
    "interval_us": (0, 10000),
    "burst_count": (1, 8),
    "lease_ms": (100, 1000),
    "max_lateness_us": (0, 10),
    "steps": (0, 8),
    "anchor_count": (0, 8),
    "anchor_at_us": (0, 9999),
    "anchor_delta_code": (-4095, 4095),
}
SWEEP_FIELD_IDS = {
    "kind": 1,
    "baseline_code": 2,
    "delta_code": 3,
    "delay_us": 4,
    "offset_us": 5,
    "width_us": 6,
    "gap_us": 7,
    "pulse_count": 8,
    "interval_us": 9,
    "burst_count": 10,
    "lease_ms": 11,
    "max_lateness_us": 12,
    "steps": 13,
    "anchor_count": 14,
    "anchor_at_us": 15,
    "anchor_delta_code": 16,
}
SHAPE_KEYS = set(FIELD_LIMITS) - {"kind", "anchor_at_us", "anchor_delta_code"}
SHAPE_KEYS.update(("kind", "anchors"))
BRIDGE_AXIS_FIELDS = {
    "baseline_code",
    "delta_code",
    "delay_us",
    "offset_us",
    "interval_us",
    "burst_count",
    "lease_ms",
}
MAX_AXES = 8
MAX_GRID = 64
RAM_RECORDS = 128
MIN_DWELL_US = 20
FIRST_EVENT_MIN_US = 100
LAST_EVENT_MAX_US = 59000


def _integer(value: Any, bounds: tuple[int, int], label: str) -> int:
    return us_campaign._integer(value, bounds[0], bounds[1], label)


def _shape(value: Any) -> dict[str, Any]:
    source = us_campaign._object(value, SHAPE_KEYS, "shape")
    if type(source["kind"]) is not str or source["kind"] not in SHAPES:
        raise ValueError("shape.kind must name a supported shape")
    checked: dict[str, Any] = {"kind": SHAPES[source["kind"]]}
    for name in sorted(SHAPE_KEYS - {"kind", "anchors"}):
        checked[name] = _integer(source[name], FIELD_LIMITS[name], "shape." + name)
    raw_anchors = source["anchors"]
    if type(raw_anchors) is not list or len(raw_anchors) > 8:
        raise ValueError("shape.anchors must contain at most eight entries")
    anchors = []
    for index, anchor in enumerate(raw_anchors):
        entry = us_campaign._object(anchor, {"at_us", "delta_code"}, "shape anchor")
        anchors.append(
            {
                "at_us": _integer(
                    entry["at_us"],
                    FIELD_LIMITS["anchor_at_us"],
                    "shape.anchors[" + str(index) + "].at_us",
                ),
                "delta_code": _integer(
                    entry["delta_code"],
                    FIELD_LIMITS["anchor_delta_code"],
                    "shape.anchors[" + str(index) + "].delta_code",
                ),
            }
        )
    checked["anchors"] = anchors
    if checked["anchor_count"] > len(anchors):
        raise ValueError("shape.anchor_count exceeds supplied anchors")
    if any(anchor["at_us"] >= checked["width_us"] for anchor in anchors):
        raise ValueError("shape anchor staging requires at_us below base width_us")
    return checked


def _axes(value: Any, shape: dict[str, Any]) -> tuple[list[dict[str, Any]], int]:
    if type(value) is not list or len(value) > MAX_AXES:
        raise ValueError("axes must be a list of at most eight fields")
    checked: list[dict[str, Any]] = []
    seen: set[tuple[str, int]] = set()
    total = 1
    for number, item in enumerate(value):
        if type(item) is not dict:
            raise ValueError("axis must be an object")
        field = item.get("field")
        if type(field) is not str or field not in FIELD_LIMITS:
            raise ValueError("axis field is unsupported at " + str(number))
        anchored = field in ("anchor_at_us", "anchor_delta_code")
        keys = (
            {"field", "first", "step", "choices", "anchor_index"}
            if anchored
            else {"field", "first", "step", "choices"}
        )
        us_campaign._object(item, keys, "axis")
        anchor_index = (
            _integer(item["anchor_index"], (0, 7), "axis.anchor_index")
            if anchored
            else 0
        )
        if anchored and anchor_index >= len(shape["anchors"]):
            raise ValueError("anchor axis requires a supplied anchor entry")
        coordinate = (field, anchor_index)
        if coordinate in seen:
            raise ValueError("axis coordinate is duplicated")
        seen.add(coordinate)
        lower, upper = FIELD_LIMITS[field]
        first = _integer(item["first"], (lower, upper), "axis.first")
        step = _integer(item["step"], (lower - upper, upper - lower), "axis.step")
        choices = _integer(item["choices"], (1, 32), "axis.choices")
        if choices > 1 and step == 0:
            raise ValueError("multi-choice axis needs a nonzero step")
        if choices == 1 and step != 0:
            raise ValueError("single-choice axis must have zero step")
        _integer(first + step * (choices - 1), (lower, upper), "axis.last")
        if total > MAX_GRID // choices:
            raise ValueError("connected shape sweep exceeds 64 candidates")
        total *= choices
        checked.append(
            {
                "field": field,
                "anchor_index": anchor_index,
                "first": first,
                "step": step,
                "choices": choices,
            }
        )
    return checked, total


def _selected(
    shape: dict[str, Any], axes: list[dict[str, Any]], index: int
) -> dict[str, Any]:
    candidate = {**shape, "anchors": [anchor.copy() for anchor in shape["anchors"]]}
    for axis in axes:
        digit = index % axis["choices"]
        index //= axis["choices"]
        value = axis["first"] + digit * axis["step"]
        field = axis["field"]
        if field == "anchor_at_us":
            candidate["anchors"][axis["anchor_index"]]["at_us"] = value
        elif field == "anchor_delta_code":
            candidate["anchors"][axis["anchor_index"]]["delta_code"] = value
        else:
            candidate[field] = value
    for axis in axes:
        if (
            axis["field"] in ("anchor_at_us", "anchor_delta_code")
            and axis["anchor_index"] >= candidate["anchor_count"]
        ):
            raise ValueError("anchor axis refers to an inactive candidate anchor")
    return candidate


def _rounded_step(delta: int, numerator: int, denominator: int) -> int:
    magnitude = (abs(delta) * numerator + denominator // 2) // denominator
    return -magnitude if delta < 0 else magnitude


def _pulse_points(shape: dict[str, Any]) -> list[tuple[int, int]]:
    kind = shape["kind"]
    delta = shape["delta_code"]
    width = shape["width_us"]
    steps = shape["steps"]
    if kind == SHAPES["rectangle"]:
        return [(0, delta)]
    if kind == SHAPES["ramp"]:
        quantum = width // steps
        return [
            ((index - 1) * quantum, _rounded_step(delta, index, steps))
            for index in range(1, steps + 1)
        ]
    if kind == SHAPES["triangle"]:
        quantum = width // (2 * steps)
        points = [(0, 0)]
        for index in range(1, 2 * steps):
            fraction = index if index <= steps else 2 * steps - index
            points.append((index * quantum, _rounded_step(delta, fraction, steps)))
        return points
    return [
        (anchor["at_us"], delta + anchor["delta_code"])
        for anchor in shape["anchors"][: shape["anchor_count"]]
    ]


def compile_candidate(shape: dict[str, Any]) -> dict[str, Any]:
    """Reproduce the finite C shape schedule without touching hardware."""
    for name in SHAPE_KEYS - {"kind", "anchors"}:
        _integer(shape[name], FIELD_LIMITS[name], "candidate." + name)
    _integer(shape["kind"], FIELD_LIMITS["kind"], "candidate.kind")
    if shape["anchor_count"] > len(shape["anchors"]):
        raise ValueError("candidate anchor count exceeds supplied anchors")
    baseline = shape["baseline_code"]
    delta = shape["delta_code"]
    kind = shape["kind"]
    width = shape["width_us"]
    pulse_count = shape["pulse_count"]
    gap = shape["gap_us"]
    bursts = shape["burst_count"]
    interval = shape["interval_us"]
    steps = shape["steps"]
    anchors = shape["anchors"][: shape["anchor_count"]]
    if (pulse_count == 1 and gap != 0) or (pulse_count > 1 and gap < MIN_DWELL_US):
        raise ValueError("pulse gap is incompatible with pulse count")
    if (bursts == 1 and interval != 0) or (bursts > 1 and interval < MIN_DWELL_US):
        raise ValueError("burst interval is incompatible with burst count")
    if kind == SHAPES["piecewise"]:
        if steps != 0 or not anchors or len(anchors) > 8 or anchors[0]["at_us"] != 0:
            raise ValueError("piecewise shape needs 1…8 anchors beginning at zero")
        previous = None
        for anchor in anchors:
            at = anchor["at_us"]
            code = baseline + delta + anchor["delta_code"]
            if at >= width or (previous is not None and at - previous < MIN_DWELL_US):
                raise ValueError("piecewise anchor spacing is too short")
            if not 1 <= code <= 4094:
                raise ValueError("piecewise duty code leaves 1…4094")
            previous = at
        if width - anchors[-1]["at_us"] < MIN_DWELL_US:
            raise ValueError("final anchor has insufficient dwell")
    else:
        if anchors or delta == 0 or not 1 <= baseline + delta <= 4094:
            raise ValueError("shape peak duty code or anchors are invalid")
        if kind == SHAPES["rectangle"]:
            if steps != 0:
                raise ValueError("rectangle requires zero steps")
        else:
            if not 2 <= steps <= 8 or abs(delta) < steps:
                raise ValueError("ramp/triangle steps or amplitude are invalid")
            divisor = steps if kind == SHAPES["ramp"] else 2 * steps
            if width % divisor or width // divisor < MIN_DWELL_US:
                raise ValueError("ramp/triangle step dwell is too short")
    relative = _pulse_points(shape)
    point_count = pulse_count * len(relative) + pulse_count - 1
    event_count = (point_count + 1) * bursts
    if point_count > 32 or event_count > 128:
        raise ValueError("shape exceeds 32 points or 128 events")
    first = shape["delay_us"] + shape["offset_us"]
    period = pulse_count * width + (pulse_count - 1) * gap
    last = first + bursts * period + (bursts - 1) * interval
    if first < FIRST_EVENT_MIN_US or last > LAST_EVENT_MAX_US:
        raise ValueError("shape events leave the 100…59000 us TIM3 window")
    if last + shape["max_lateness_us"] + 1 > shape["lease_ms"] * 1000:
        raise ValueError("shape event and lateness exceed the lease")
    events: list[dict[str, Any]] = []
    for burst in range(bursts):
        burst_origin = first + burst * (period + interval)
        for pulse in range(pulse_count):
            pulse_origin = burst_origin + pulse * (width + gap)
            for at, level in relative:
                events.append(
                    {
                        "at_us": pulse_origin + at,
                        "duty_code": baseline + level,
                        "kind": "apply",
                        "burst": burst,
                        "pulse": pulse,
                    }
                )
            if pulse + 1 < pulse_count:
                events.append(
                    {
                        "at_us": pulse_origin + width,
                        "duty_code": baseline,
                        "kind": "apply",
                        "burst": burst,
                        "pulse": pulse,
                    }
                )
        events.append(
            {
                "at_us": burst_origin + period,
                "duty_code": baseline,
                "kind": "restore",
                "burst": burst,
                "pulse": pulse_count - 1,
            }
        )
    if (
        len(events) != event_count
        or events[0]["at_us"] != first
        or events[-1]["at_us"] != last
    ):
        raise ValueError("internal shape timeline mismatch")
    if any(
        right["at_us"] - left["at_us"] < MIN_DWELL_US
        for left, right in zip(events, events[1:])
    ):
        raise ValueError("shape has an event dwell below 20 us")
    return {
        "shape": SHAPE_NAMES[kind],
        "first_event_us": first,
        "last_event_us": last,
        "period_us": period,
        "point_count": point_count,
        "event_count": event_count,
        "events": events,
    }


def _sampled_rule_check(rule: dict[str, Any]) -> None:
    total_earliest = 0
    for stage_index, stage in enumerate(rule["stages"]):
        stack: list[int] = []
        for node in rule["nodes"][stage["first"] : stage["first"] + stage["count"]]:
            kind = node["kind"]
            if kind == 7:
                continue
            if kind in (5, 6):
                right, left = stack.pop(), stack.pop()
                stack.append(max(left, right) if kind == 5 else min(left, right))
            else:
                if kind in (10, 11, 17) and node["aux_hi"] < 1:
                    raise ValueError("sampled run gap cannot be below one tick")
                if kind in (10, 11, 17):
                    stack.append(node["aux_lo"] - 1)
                elif (
                    stage_index == 0
                    and stage["min_ms"] == 0
                    and kind in (8, 9, 12, 13, 14, 15)
                ):
                    stack.append(1)
                else:
                    stack.append(0)
        earliest = stage["min_ms"]
        if stage_index != 0 and earliest == 0:
            earliest = 1
        earliest += stack[0]
        if (
            earliest > stage["max_ms"]
            or total_earliest + earliest >= rule["timeout_ms"]
        ):
            raise ValueError("RULE stage cannot match at the 1 ms sample rate")
        total_earliest += earliest


def _sampled_response_check(response: dict[str, Any]) -> None:
    available = response["window_end_ms"] - response["window_start_ms"]
    for node in response["nodes"]:
        if node["kind"] == 5 and (
            node["run_length"] - 1 > available or node["maximum_gap_ms"] < 1
        ):
            raise ValueError("response run cannot fit its sampled window")
        if node["kind"] == 4 and (
            node["upper"] < response["window_start_ms"]
            or node["lower"] > response["window_end_ms"]
        ):
            raise ValueError("elapsed response range misses its window")


def _carrier_compare_check(
    compiled: dict[str, Any],
    baseline_code: int,
    period: int,
    minimum: int,
    maximum: int,
    label: str,
) -> None:
    for code in [baseline_code, *(event["duty_code"] for event in compiled["events"])]:
        compare = (code * period + 2047) // 4095
        if not minimum <= compare <= maximum:
            raise ValueError(label + " duty code falls outside carrier compare limits")


def validate(value: Any) -> dict[str, Any]:
    """Validate every source-only shape candidate and the stop condition."""
    root = us_campaign._object(
        value, {"carrier", "shape", "axes", "rule", "response"}, "campaign"
    )
    carrier = us_campaign._object(
        root["carrier"], {"period_counts", "min_counts", "max_counts"}, "carrier"
    )
    period = _integer(carrier["period_counts"], (256, 65503), "carrier.period_counts")
    minimum = _integer(carrier["min_counts"], (96, period - 96), "carrier.min_counts")
    maximum = _integer(
        carrier["max_counts"], (minimum, period - 96), "carrier.max_counts"
    )
    shape = _shape(root["shape"])
    # The optional typed protocol stages and compiles the base shape before
    # any sweep axis, even when every axis candidate overrides one field.
    base_compiled = compile_candidate(shape)
    axes, total = _axes(root["axes"], shape)
    if not axes:
        _carrier_compare_check(
            base_compiled,
            shape["baseline_code"],
            period,
            minimum,
            maximum,
            "base shape",
        )
    rule = us_campaign._validate_rule(root["rule"])
    response = us_campaign._validate_response(root["response"])
    _sampled_rule_check(rule)
    _sampled_response_check(response)
    candidates = []
    maximum_last = 0
    maximum_points = base_compiled["point_count"]
    maximum_anchors = shape["anchor_count"]
    for index in range(total):
        candidate = _selected(shape, axes, index)
        try:
            compiled = compile_candidate(candidate)
            _carrier_compare_check(
                compiled,
                candidate["baseline_code"],
                period,
                minimum,
                maximum,
                "shape candidate " + str(index),
            )
        except ValueError as error:
            raise ValueError(
                "shape candidate " + str(index) + ": " + str(error)
            ) from error
        candidates.append({"index": index, "parameters": candidate, **compiled})
        maximum_last = max(maximum_last, compiled["last_event_us"])
        maximum_points = max(maximum_points, compiled["point_count"])
        maximum_anchors = max(maximum_anchors, candidate["anchor_count"])
    # Keep the older conservative estimate for comparison with the legacy
    # fixed-point journal. Connected shape grids use a distinct exact schema.
    config_records = (
        (41 if len(axes) > 2 else 20)
        + maximum_points
        - 1
        + 2
        + 3 * len(rule["nodes"])
        + 2 * len(rule["stages"])
        + 2
        + 3 * len(response["nodes"])
        + 1
        + 4
        + maximum_anchors
    )
    reserve = config_records + 2 + 2 * total
    connected_records = (
        12
        + len(shape["anchors"])
        + 2 * len(axes)
        + 2
        + 3 * len(rule["nodes"])
        + 2 * len(rule["stages"])
        + 2
        + 3 * len(response["nodes"])
    )
    shape_floor = (
        (41 if len(axes) > 2 else 20) + maximum_points - 1 + 5 + maximum_anchors
    )
    connected_reserve = max(connected_records, shape_floor) + 2 + 2 * total
    if axes and connected_reserve > RAM_RECORDS:
        raise ValueError("connected shape sweep exceeds the 128-record RAM reserve")
    if not axes and reserve > RAM_RECORDS:
        raise ValueError("shape sweep exceeds the conservative 128-record RAM reserve")
    unsupported = [
        axis["field"]
        for axis in axes
        if axis["field"] not in BRIDGE_AXIS_FIELDS
        or (
            axis["field"] == "delta_code"
            and (shape["kind"] != 1 or shape["pulse_count"] != 1)
        )
    ]
    return {
        "carrier": {
            "period_counts": period,
            "min_counts": minimum,
            "max_counts": maximum,
        },
        "shape": shape,
        "axes": axes,
        "rule": rule,
        "response": response,
        "candidate_count": total,
        "base_event_count": base_compiled["event_count"],
        "max_last_event_us": maximum_last,
        "ram_record_reserve_conservative": reserve,
        "ram_record_config_connected": connected_records,
        "ram_record_reserve_connected": connected_reserve,
        "optional_bridge_unsupported_axes": [],
        "legacy_bridge_unsupported_axes": unsupported,
        "candidates": candidates,
    }


def render(config: dict[str, Any]) -> dict[str, Any]:
    """Render a deterministic source review report; no connected RUN path."""
    shape = config["shape"]
    operations: list[dict[str, Any]] = [
        {
            "operation": "a_campaign_shape_plan",
            "params": {
                name: shape[name]
                for name in (
                    "kind",
                    "baseline_code",
                    "delta_code",
                    "delay_us",
                    "offset_us",
                    "width_us",
                    "lease_ms",
                )
            },
        },
        {
            "operation": "a_campaign_shape_timing",
            "params": {
                name: shape[name]
                for name in (
                    "pulse_count",
                    "gap_us",
                    "burst_count",
                    "interval_us",
                    "steps",
                )
            },
        },
    ]
    operations.extend(
        {"operation": "a_campaign_shape_anchor", "params": {"index": index, **anchor}}
        for index, anchor in enumerate(shape["anchors"][: shape["anchor_count"]])
    )
    operations.extend(
        {
            "operation": "a_campaign_shape_dormant_anchor",
            "params": {"index": index, **anchor},
        }
        for index, anchor in enumerate(
            shape["anchors"][shape["anchor_count"] :], shape["anchor_count"]
        )
    )
    operations.extend(
        (
            {
                "operation": "a_campaign_shape_lateness",
                "params": {"max_lateness_us": shape["max_lateness_us"]},
            },
            {"operation": "a_campaign_shape_compile", "params": {}},
            {"operation": "a_campaign_shape_readback", "params": {}},
        )
    )
    operations.extend(
        {"operation": "a_campaign_shape_anchor_readback", "params": {"index": index}}
        for index in range(shape["anchor_count"])
    )
    operations.extend(
        {
            "operation": "a_campaign_shape_dormant_anchor_readback",
            "params": {"index": index},
        }
        for index in range(shape["anchor_count"], len(shape["anchors"]))
    )
    axis_operations: list[dict[str, Any]] = []
    for index, axis in enumerate(config["axes"]):
        axis_operations.append(
            {
                "operation": "a_campaign_shape_axis",
                "params": {
                    "field": axis["field"],
                    "anchor_index": axis["anchor_index"],
                    "first": axis["first"],
                    "step": axis["step"],
                    "choices": axis["choices"],
                },
                "field_id": SWEEP_FIELD_IDS[axis["field"]],
            }
        )
        axis_operations.append(
            {"operation": "a_campaign_shape_axis_readback", "params": {"index": index}}
        )
    return {
        "kind": "source_only_shape_campaign_preview",
        "connected_execution": False,
        "time_unit": "us_after_TIM3_start",
        "output_unit": "12_bit_PWM_duty_code_not_rail_millivolts",
        "candidate_order": "axis_0_fastest",
        "candidate_count": config["candidate_count"],
        "max_last_event_us": config["max_last_event_us"],
        "ram_record_reserve_conservative": config["ram_record_reserve_conservative"],
        "ram_record_config_connected": config["ram_record_config_connected"],
        "ram_record_reserve_connected": config["ram_record_reserve_connected"],
        "optional_bridge_unsupported_axes": config["optional_bridge_unsupported_axes"],
        "legacy_bridge_unsupported_axes": config["legacy_bridge_unsupported_axes"],
        "base_shape_typed_preview": operations,
        "shape_grid_typed_preview": axis_operations,
        "post_commit_typed_preview": [
            {"operation": "a_campaign_shape_grid_readback", "params": {}}
        ]
        if axis_operations
        else [],
        "base_event_count": config["base_event_count"],
        "rule": config["rule"],
        "response": config["response"],
        "candidates": config["candidates"],
    }


def _u32(value: int) -> int:
    return value & 0xFFFFFFFF


def expected_grid_config(
    config: dict[str, Any],
) -> list[tuple[int, Optional[int], Optional[int]]]:
    """Return ordered (flag, data0, data1) rows for the connected RAM journal."""
    shape = config["shape"]
    axes = config["axes"]
    rule = config["rule"]
    response = config["response"]
    carrier = config["carrier"]
    if not axes:
        raise ValueError("grid log requires at least one shape axis")
    anchor_mask = (1 << len(shape["anchors"])) - 1
    rows: list[tuple[int, Optional[int], Optional[int]]] = [
        (0xFA80, 0x53475244, config["candidate_count"] | (len(axes) << 16)),
        (0xFA81, 20261212, None),  # VDDA is measured at run time.
        (0xFA82, 1, response["cooldown_ms"]),
        (0xFA83, rule["timeout_ms"], carrier["period_counts"]),
        (0xFA84, carrier["min_counts"], carrier["max_counts"]),
        (
            0xFA85,
            shape["kind"] | (shape["steps"] << 16),
            shape["pulse_count"] | (shape["burst_count"] << 16),
        ),
        (
            0xFA86,
            shape["width_us"] | (shape["gap_us"] << 16),
            shape["interval_us"] | (shape["lease_ms"] << 16),
        ),
        (0xFA87, shape["delay_us"], _u32(shape["offset_us"])),
        (
            0xFA88,
            _u32(shape["delta_code"]),
            shape["anchor_count"] | (shape["max_lateness_us"] << 16),
        ),
        (0xFA89, shape["baseline_code"], anchor_mask),
        (0xFA8A, response["active_watchdog_ms"], 0),
    ]
    rows.extend(
        (0xFA90 + index, anchor["at_us"], _u32(anchor["delta_code"]))
        for index, anchor in enumerate(shape["anchors"])
    )
    for index, axis in enumerate(axes):
        rows.append(
            (
                0xFAA0 + 2 * index,
                SWEEP_FIELD_IDS[axis["field"]]
                | (axis["anchor_index"] << 16)
                | (axis["choices"] << 24),
                _u32(axis["first"]),
            )
        )
        rows.append((0xFAA0 + 2 * index + 1, _u32(axis["step"]), index))
    rows.append((0xFD00, 1000, 2))  # TIM3 quantum and shaped mode.
    rows.append(
        (
            0xFE70,
            len(response["nodes"]) | (response["window_start_ms"] << 16),
            response["window_end_ms"] | (response["timeout_ms"] << 16),
        )
    )
    rows.append((0xFE71, us_campaign._response_hash(response), 1))
    for index, node in enumerate(response["nodes"]):
        rows.extend(
            [
                (0xFE00 + 3 * index, node["kind"], _u32(node["lower"])),
                (0xFE00 + 3 * index + 1, _u32(node["upper"]), node["run_length"]),
                (0xFE00 + 3 * index + 2, node["maximum_gap_ms"], index),
            ]
        )
    rows.append(
        (0xFF70, len(rule["nodes"]) | (len(rule["stages"]) << 16), rule["timeout_ms"])
    )
    rows.append((0xFF71, us_campaign._rule_hash(rule), 1))
    for index, node in enumerate(rule["nodes"]):
        rows.extend(
            [
                (0xFF00 + 3 * index, node["kind"], node["lo"]),
                (0xFF00 + 3 * index + 1, node["hi"], node["aux_lo"]),
                (0xFF00 + 3 * index + 2, node["aux_hi"], node["age_ms"]),
            ]
        )
    for index, stage in enumerate(rule["stages"]):
        rows.extend(
            [
                (0xFF60 + 2 * index, stage["first"], stage["count"]),
                (0xFF60 + 2 * index + 1, stage["min_ms"], stage["max_ms"]),
            ]
        )
    if len(rows) != config["ram_record_config_connected"]:
        raise ValueError("internal connected configuration record count mismatch")
    return rows


def validate_grid_log(config: dict[str, Any], value: Any) -> dict[str, Any]:
    """Check a saved complete FI_LOG? transcript against a reviewed grid."""
    expected = expected_grid_config(config)
    if type(value) is not list or len(value) < len(expected) + 2:
        raise ValueError("grid log is missing configuration or campaign records")
    rows: list[dict[str, int]] = []
    keys = {"event", "flags", "seq", "attempt", "uptime_ms", "data0", "data1"}
    for index, raw in enumerate(value):
        entry = us_campaign._object(raw, keys, "grid log record")
        row = {name: _integer(entry[name], (0, 0xFFFFFFFF), name) for name in keys}
        if row["seq"] != index:
            raise ValueError("grid log sequence differs at record " + str(index))
        rows.append(row)
    for index, (flag, data0, data1) in enumerate(expected):
        row = rows[index]
        if row["event"] != 6 or row["attempt"] != 0 or row["flags"] != flag:
            raise ValueError(
                "grid log configuration flag differs at record " + str(index)
            )
        if data0 is not None and row["data0"] != data0:
            raise ValueError(
                "grid log configuration data0 differs at record " + str(index)
            )
        if data1 is not None and row["data1"] != data1:
            raise ValueError(
                "grid log configuration data1 differs at record " + str(index)
            )
    vdda_mv = rows[1]["data1"]
    if not 1800 <= vdda_mv <= 3600:
        raise ValueError("grid log VDDA leaves Board A's committed range")
    campaign = rows[len(expected)]
    if (
        campaign["event"] != 1
        or campaign["flags"] != 0
        or campaign["data0"] != config["candidate_count"]
        or campaign["data1"] != 1
        or campaign["attempt"] != 0
    ):
        raise ValueError("grid log campaign header differs")
    cursor = len(expected) + 1
    attempts: list[dict[str, Any]] = []
    while cursor < len(rows) and rows[cursor]["event"] != 5:
        if cursor + 1 >= len(rows):
            raise ValueError("grid log attempt has no result")
        start, outcome = rows[cursor], rows[cursor + 1]
        index = len(attempts)
        if (
            index >= config["candidate_count"]
            or start["event"] != 2
            or start["flags"] != 0
            or start["attempt"] != index
            or start["data0"] != index
            or start["data1"] != 1
            or outcome["event"] not in (3, 4)
            or outcome["attempt"] != index
            or outcome["flags"] & ~3
            or (outcome["event"] == 4 and outcome["flags"] != 0)
            or (outcome["event"] == 4 and outcome["data0"] != 0)
            or (outcome["event"] == 4 and outcome["data1"] > 7)
        ):
            raise ValueError(
                "grid log attempt index or result differs at " + str(index)
            )
        packed = outcome["data1"]
        baseline_mv = packed & 0x1FFF
        final_mv = (packed >> 13) & 0x1FFF
        if outcome["event"] == 3 and (
            outcome["flags"] & 2 == 0
            or outcome["data0"] != 5
            or packed >> 27 != 0
            or baseline_mv > 7200
            or final_mv > 7200
            or bool(outcome["flags"] & 1) != bool(packed & (1 << 26))
        ):
            raise ValueError("grid log RESPONSE_RULE result differs at " + str(index))
        attempts.append(
            {
                "index": index,
                "parameters": config["candidates"][index]["parameters"],
                "event_count": config["candidates"][index]["event_count"],
                "result_event": outcome["event"],
                "matched": bool(outcome["flags"] & 1),
                "observation_valid": bool(outcome["flags"] & 2),
                "observation_kind": outcome["data0"],
                "observation_value_u32": outcome["data1"],
                "baseline_sense_mv": baseline_mv if outcome["event"] == 3 else None,
                "final_sense_mv": final_mv if outcome["event"] == 3 else None,
            }
        )
        cursor += 2
        if outcome["event"] == 4 or outcome["flags"] & 1:
            break
    if cursor != len(rows) - 1 or rows[cursor]["event"] != 5:
        raise ValueError("grid log terminal is missing or out of order")
    terminal = rows[cursor]
    if (
        terminal["flags"] not in (3, 4, 5, 6)
        or terminal["attempt"] > config["candidate_count"]
        or terminal["data0"] != terminal["attempt"]
        or (terminal["flags"] in (3, 4, 5) and terminal["data1"] != 0)
        or (terminal["flags"] == 6 and terminal["data1"] == 0)
    ):
        raise ValueError("grid log terminal candidate index is out of range")
    if terminal["flags"] == 3 and (
        not attempts
        or not attempts[-1]["matched"]
        or terminal["attempt"] != len(attempts) - 1
    ):
        raise ValueError("grid log success terminal differs from last attempt")
    if terminal["flags"] == 4 and (
        len(attempts) != config["candidate_count"]
        or terminal["attempt"] != len(attempts)
        or any(
            attempt["matched"] or attempt["result_event"] != 3 for attempt in attempts
        )
    ):
        raise ValueError("grid log exhausted terminal differs from candidate count")
    if terminal["flags"] in (5, 6) and (
        any(attempt["matched"] for attempt in attempts)
        or terminal["attempt"]
        != len(attempts) - (1 if attempts and attempts[-1]["result_event"] == 4 else 0)
        or (
            terminal["flags"] == 5
            and attempts
            and attempts[-1]["result_event"] == 4
            and attempts[-1]["observation_value_u32"] != 0
        )
    ):
        raise ValueError("grid log cancelled or fault terminal differs from attempts")
    return {
        "kind": "source_only_shape_grid_log_validation",
        "config_records": len(expected),
        "candidate_count": config["candidate_count"],
        "vdda_mv": vdda_mv,
        "attempt_count": len(attempts),
        "attempts": attempts,
        "terminal_state": terminal["flags"],
        "terminal_attempt": terminal["attempt"],
        "terminal_error": terminal["data1"],
    }


def main(argv: Optional[list[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path, help="strict JSON shape campaign")
    parser.add_argument("--log", type=Path, help="saved decoded FI_LOG? JSON list")
    args = parser.parse_args(argv)
    try:
        source = us_campaign.strict_json(args.config.read_text(encoding="utf-8"))
        checked = validate(source)
        result = render(checked)
        if args.log is not None:
            records = us_campaign.strict_json(args.log.read_text(encoding="utf-8"))
            result["grid_log_validation"] = validate_grid_log(checked, records)
    except (OSError, ValueError) as error:
        parser.exit(2, "shape campaign: " + str(error) + "\n")
    print(json.dumps(result, sort_keys=True, separators=(",", ":")))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
