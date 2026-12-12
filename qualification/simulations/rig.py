"""Bounded, targetless Pico 2 and Board B role simulation for campaign tests.

This module exercises the real host campaign planner, predicate evaluator and
SQLite event/artifact store. Its trigger recognizer and electrical traces are
explicitly simulated; they do not execute or qualify Board A firmware.
"""

from __future__ import annotations

import argparse
import hashlib
import itertools
import json
from copy import deepcopy
from typing import Any

from board_a_host.common import encode, integer
from board_a_host.fault_campaign import SCHEMA, run_campaign
from board_a_host.store import Store

MAX_CYCLES = 64
MAX_SENSE = 64
MAX_EVENTS = 16
MAX_PATTERN = 16
MAX_STAGES = 8
MAX_TICK_NS = 1_000_000_000
ACTION_FIELDS = frozenset(
    (
        "delay_ns",
        "offset_ns",
        "pulse_width_ns",
        "gap_ns",
        "interval_ns",
        "count",
        "shift_counts",
        "shape",
        "lease_ns",
    )
)


def _range(value: Any, minimum: int, maximum: int, name: str) -> tuple[int, int]:
    if type(value) is not list or len(value) != 2:
        raise ValueError(name + " needs two integer bounds")
    low = integer(value[0], minimum, maximum, name + " lower")
    high = integer(value[1], low, maximum, name + " upper")
    return low, high


def validate_stimulus(stimulus: Any) -> dict[str, Any]:
    """Reject nonfinite, unordered or overlong simulated probe schedules."""
    if type(stimulus) is not dict or set(stimulus) != {"pwm_cycles", "sense", "events"}:
        raise ValueError("stimulus fields")
    limits = (("pwm_cycles", MAX_CYCLES), ("sense", MAX_SENSE), ("events", MAX_EVENTS))
    for key, maximum in limits:
        rows = stimulus[key]
        if type(rows) is not list or len(rows) > maximum:
            raise ValueError(key + " length")
        previous_time = -1
        previous_id = -1
        for row in rows:
            if type(row) is not dict:
                raise ValueError(key + " row")
            tick = integer(row.get("tick_ns"), 0, MAX_TICK_NS, key + " tick")
            if tick <= previous_time:
                raise ValueError(key + " time order")
            previous_time = tick
            if key == "pwm_cycles":
                if set(row) != {"sample_id", "tick_ns", "period_ticks", "high_ticks"}:
                    raise ValueError("PWM cycle fields")
                sample_id = integer(row["sample_id"], 0, 1_000_000, "PWM sample ID")
                period = integer(row["period_ticks"], 8, 2046, "PWM period")
                integer(row["high_ticks"], 1, period - 1, "PWM high")
                if sample_id <= previous_id:
                    raise ValueError("PWM sample ID order")
                previous_id = sample_id
            elif key == "sense":
                if set(row) != {"tick_ns", "code"}:
                    raise ValueError("SENSE fields")
                integer(row["code"], 0, 4095, "SENSE code")
            else:
                if set(row) != {"tick_ns", "bits"}:
                    raise ValueError("event fields")
                integer(row["bits"], 1, 0xFFFF, "event bits")
    return deepcopy(stimulus)


def _validate_flat_trigger(trigger: Any) -> None:
    """Validate one bounded conjunction of Pico and Board B observations."""
    required = {
        "pwm_pattern",
        "sense_rule",
        "event_mask",
        "max_skew_ns",
    }
    if (
        type(trigger) is not dict
        or not required <= set(trigger)
        or set(trigger) - required - {"pwm_duty_rule"}
    ):
        raise ValueError("trigger fields")
    pattern = trigger["pwm_pattern"]
    if type(pattern) is not list or len(pattern) > MAX_PATTERN:
        raise ValueError("PWM pattern length")
    for step in pattern:
        if type(step) is not dict or set(step) != {"high_ticks", "period_ticks"}:
            raise ValueError("PWM pattern step")
        _range(step["high_ticks"], 1, 2045, "PWM high range")
        _range(step["period_ticks"], 8, 2046, "PWM period range")
    duty = trigger.get("pwm_duty_rule")
    if duty is not None:
        if type(duty) is not dict or set(duty) != {
            "kind",
            "basis_points",
            "run_count",
            "max_gap_ns",
        }:
            raise ValueError("PWM duty rule fields")
        if duty["kind"] not in ("range", "run"):
            raise ValueError("PWM duty rule kind")
        _range(duty["basis_points"], 0, 10000, "PWM duty basis points")
        integer(
            duty["run_count"],
            2 if duty["kind"] == "run" else 1,
            16,
            "PWM duty run count",
        )
        integer(duty["max_gap_ns"], 1, MAX_TICK_NS, "PWM duty gap")
        if duty["kind"] == "range" and duty["run_count"] != 1:
            raise ValueError("PWM duty range run count")
    sense = trigger["sense_rule"]
    if sense is not None:
        if type(sense) is not dict or set(sense) != {
            "kind",
            "code_range",
            "delta_code",
            "run_count",
            "max_gap_ns",
        }:
            raise ValueError("SENSE rule fields")
        if sense["kind"] not in ("range", "rise", "fall", "run"):
            raise ValueError("SENSE rule kind")
        _range(sense["code_range"], 0, 4095, "SENSE range")
        integer(sense["delta_code"], 0, 4095, "SENSE delta")
        integer(sense["run_count"], 1, 32, "SENSE run count")
        integer(sense["max_gap_ns"], 1, MAX_TICK_NS, "SENSE gap")
    integer(trigger["event_mask"], 0, 0xFFFF, "event mask")
    integer(trigger["max_skew_ns"], 0, MAX_TICK_NS, "trigger skew")
    if not pattern and duty is None and sense is None and trigger["event_mask"] == 0:
        raise ValueError("trigger needs an input")


def validate_trigger(trigger: Any) -> dict[str, Any]:
    """Validate either one mixed rule or a bounded sequence of mixed rules."""
    if type(trigger) is dict and set(trigger) == {"stages"}:
        stages = trigger["stages"]
        if type(stages) is not list or not 1 <= len(stages) <= MAX_STAGES:
            raise ValueError("trigger stage count")
        for stage in stages:
            if type(stage) is not dict or set(stage) != {
                "rule",
                "minimum_delay_ns",
                "maximum_delay_ns",
            }:
                raise ValueError("trigger stage fields")
            _validate_flat_trigger(stage["rule"])
            minimum = integer(
                stage["minimum_delay_ns"], 0, MAX_TICK_NS, "stage minimum delay"
            )
            integer(
                stage["maximum_delay_ns"],
                minimum,
                MAX_TICK_NS,
                "stage maximum delay",
            )
        return deepcopy(trigger)
    _validate_flat_trigger(trigger)
    return deepcopy(trigger)


def validate_action(action: Any) -> None:
    """Prevalidate an entire candidate before the campaign calls ready/fire."""
    if type(action) is not dict or set(action) != ACTION_FIELDS:
        raise ValueError("action fields")
    delay = integer(action["delay_ns"], 0, 10_000_000, "delay_ns")
    offset = integer(action["offset_ns"], -10_000_000, 10_000_000, "offset_ns")
    width = integer(action["pulse_width_ns"], 1, 1_000_000, "pulse_width_ns")
    gap = integer(action["gap_ns"], 0, 1_000_000, "gap_ns")
    interval = integer(action["interval_ns"], 0, 1_000_000, "interval_ns")
    count = integer(action["count"], 1, 32, "count")
    integer(action["shift_counts"], -1024, 1024, "shift_counts")
    lease = integer(action["lease_ns"], 1, 30_000_000, "lease_ns")
    if action["shape"] not in ("rect", "biphasic", "staircase", "triangle"):
        raise ValueError("shape")
    if action["shape"] == "biphasic" and count < 2:
        raise ValueError("biphasic shape needs two pulses")
    if action["shape"] == "staircase" and count < 2:
        raise ValueError("staircase shape needs two pulses")
    if action["shape"] == "triangle" and count < 3:
        raise ValueError("triangle shape needs three pulses")
    if delay + offset < 0:
        raise ValueError("offset would start before trigger")
    last_end = delay + offset + count * width + (count - 1) * (gap + interval)
    if last_end > lease:
        raise ValueError("action exceeds finite lease")


def _pwm_matches(
    pattern: list[dict[str, Any]], cycles: list[dict[str, int]]
) -> list[int]:
    if not pattern:
        return []
    count = len(pattern)
    matches = []
    for start in range(len(cycles) - count + 1):
        window = cycles[start : start + count]
        if any(
            window[index]["sample_id"] != window[index - 1]["sample_id"] + 1
            for index in range(1, count)
        ):
            continue
        if all(
            step["high_ticks"][0] <= cycle["high_ticks"] <= step["high_ticks"][1]
            and step["period_ticks"][0]
            <= cycle["period_ticks"]
            <= step["period_ticks"][1]
            for cycle, step in zip(window, pattern)
        ):
            last = window[-1]
            matches.append(last["tick_ns"] + last["period_ticks"] * 6)
    return matches


def _pwm_duty_matches(
    rule: dict[str, Any] | None, cycles: list[dict[str, int]]
) -> list[int]:
    """Use integer cross-products so duty boundaries cannot round differently."""
    if rule is None:
        return []
    low, high = rule["basis_points"]
    count = rule["run_count"]
    matches = []
    for start in range(len(cycles) - count + 1):
        window = cycles[start : start + count]
        if any(
            window[index]["sample_id"] != window[index - 1]["sample_id"] + 1
            or window[index]["tick_ns"] - window[index - 1]["tick_ns"]
            > rule["max_gap_ns"]
            for index in range(1, count)
        ):
            continue
        if all(
            low * cycle["period_ticks"]
            <= 10000 * cycle["high_ticks"]
            <= high * cycle["period_ticks"]
            for cycle in window
        ):
            last = window[-1]
            matches.append(last["tick_ns"] + last["period_ticks"] * 6)
    return matches


def _sense_matches(
    rule: dict[str, Any] | None, rows: list[dict[str, int]]
) -> list[int]:
    if rule is None:
        return []
    low, high = rule["code_range"]
    kind = rule["kind"]
    matches = []
    for index, row in enumerate(rows):
        code = row["code"]
        if kind == "range" and low <= code <= high:
            matches.append(row["tick_ns"])
        if kind in ("rise", "fall") and index:
            prior = rows[index - 1]
            delta = code - prior["code"]
            gap = row["tick_ns"] - prior["tick_ns"]
            if gap <= rule["max_gap_ns"] and (
                (kind == "rise" and delta >= rule["delta_code"])
                or (kind == "fall" and -delta >= rule["delta_code"])
            ):
                matches.append(row["tick_ns"])
        if kind == "run" and index + 1 >= rule["run_count"]:
            window = rows[index + 1 - rule["run_count"] : index + 1]
            if all(low <= entry["code"] <= high for entry in window) and all(
                window[j]["tick_ns"] - window[j - 1]["tick_ns"] <= rule["max_gap_ns"]
                for j in range(1, len(window))
            ):
                matches.append(row["tick_ns"])
    return matches


def _flat_match_times(trigger: dict[str, Any], stimulus: dict[str, Any]) -> list[int]:
    """Return every complete mixed match; later aligned events remain usable."""
    streams = []
    if trigger["pwm_pattern"]:
        streams.append(_pwm_matches(trigger["pwm_pattern"], stimulus["pwm_cycles"]))
    if trigger.get("pwm_duty_rule") is not None:
        streams.append(
            _pwm_duty_matches(trigger["pwm_duty_rule"], stimulus["pwm_cycles"])
        )
    if trigger["sense_rule"] is not None:
        streams.append(_sense_matches(trigger["sense_rule"], stimulus["sense"]))
    if trigger["event_mask"]:
        streams.append(
            [
                row["tick_ns"]
                for row in stimulus["events"]
                if row["bits"] & trigger["event_mask"] == trigger["event_mask"]
            ]
        )
    if any(not stream for stream in streams):
        return []
    return sorted(
        {
            max(observed)
            for observed in itertools.product(*streams)
            if max(observed) - min(observed) <= trigger["max_skew_ns"]
        }
    )


def recognize(trigger: dict[str, Any], stimulus: dict[str, Any]) -> int | None:
    """Find the earliest valid mixed or staged Pico/Board B observation."""
    spec = validate_trigger(trigger)
    inputs = validate_stimulus(stimulus)
    if "stages" not in spec:
        times = _flat_match_times(spec, inputs)
        return times[0] if times else None
    references = [0]
    for stage in spec["stages"]:
        times = _flat_match_times(stage["rule"], inputs)
        references = [
            tick
            for tick in times
            if any(
                stage["minimum_delay_ns"] <= tick - prior <= stage["maximum_delay_ns"]
                for prior in references
            )
        ]
        if not references:
            return None
    return references[0]


def pulse_schedule(action: dict[str, Any], trigger_ns: int) -> list[dict[str, int]]:
    validate_action(action)
    integer(trigger_ns, 0, MAX_TICK_NS, "trigger_ns")
    first = trigger_ns + action["delay_ns"] + action["offset_ns"]
    spacing = action["pulse_width_ns"] + action["gap_ns"] + action["interval_ns"]
    pulses = []
    for index in range(action["count"]):
        shift = action["shift_counts"]
        if action["shape"] == "biphasic" and index % 2:
            shift = -shift
        elif action["shape"] == "staircase":
            magnitude = abs(shift) * (index + 1) // action["count"]
            shift = -magnitude if shift < 0 else magnitude
        elif action["shape"] == "triangle":
            scale = min(index + 1, action["count"] - index)
            peak = (action["count"] + 1) // 2
            magnitude = abs(shift) * scale // peak
            shift = -magnitude if shift < 0 else magnitude
        start = first + index * spacing
        pulses.append(
            {
                "index": index,
                "start_ns": start,
                "end_ns": start + action["pulse_width_ns"],
                "shift_counts": shift,
            }
        )
    return pulses


class SimulatedRig:
    """Synthetic Board B source/target and Pico 2 observer for the real host run."""

    classification = "simulated"

    def __init__(
        self,
        stimulus: dict[str, Any],
        trigger: dict[str, Any],
        *,
        reset_above_counts: int = 700,
        changed_delay_ns: tuple[int, int] = (300, 450),
        changed_shift_counts: tuple[int, int] = (180, 260),
        changed_width_ns: tuple[int, int] = (1, 1_000_000),
        changed_gap_ns: tuple[int, int] = (0, 1_000_000),
        changed_interval_ns: tuple[int, int] = (0, 1_000_000),
        changed_count: int = 3,
        changed_shape: str = "rect",
        malformed_attempts: tuple[int, ...] = (),
        false_rail_attempts: tuple[int, ...] = (),
        missing_external_attempts: tuple[int, ...] = (),
        lost_observer_attempts: tuple[int, ...] = (),
    ) -> None:
        self.stimulus = validate_stimulus(stimulus)
        self.trigger = validate_trigger(trigger)
        self.reset_above_counts = integer(
            reset_above_counts, 0, 1024, "reset threshold"
        )
        self.changed_delay_ns = changed_delay_ns
        self.changed_shift_counts = changed_shift_counts
        self.changed_width_ns = changed_width_ns
        self.changed_gap_ns = changed_gap_ns
        self.changed_interval_ns = changed_interval_ns
        self.changed_count = integer(changed_count, 1, 32, "changed count")
        if changed_shape not in ("rect", "biphasic", "staircase", "triangle"):
            raise ValueError("changed shape")
        self.changed_shape = changed_shape
        self.malformed_attempts = malformed_attempts
        self.false_rail_attempts = false_rail_attempts
        self.missing_external_attempts = missing_external_attempts
        self.lost_observer_attempts = lost_observer_attempts
        self.ready_calls = 0
        self.validate_calls = 0
        self.prevalidated_candidates = 0
        self.fire_calls = 0
        self.restore_calls = 0
        self.shots: list[dict[str, Any]] = []
        _range(list(changed_delay_ns), 0, 10_000_000, "changed delay")
        _range(list(changed_shift_counts), -1024, 1024, "changed shift")
        _range(list(changed_width_ns), 1, 1_000_000, "changed width")
        _range(list(changed_gap_ns), 0, 1_000_000, "changed gap")
        _range(list(changed_interval_ns), 0, 1_000_000, "changed interval")
        for label, attempts in (
            ("malformed", malformed_attempts),
            ("false rail", false_rail_attempts),
            ("missing external", missing_external_attempts),
            ("lost observer", lost_observer_attempts),
        ):
            if type(attempts) is not tuple or any(
                type(index) is not int or index < 0 or index >= 10000
                for index in attempts
            ):
                raise ValueError(label + " attempt indices")

    def validate_candidate(self, mode: str, candidate: dict[str, Any]) -> None:
        self.validate_calls += 1
        if mode != "pwm_vid":
            raise ValueError("simulation supports PWM-VID only")
        validate_action(candidate)

    def ready(self, mode: str) -> dict[str, Any]:
        self.ready_calls += 1
        self.prevalidated_candidates = self.validate_calls
        return {"ready": mode == "pwm_vid", "identity": "simulated_pico2_board_b"}

    def restore(self) -> dict[str, Any]:
        self.restore_calls += 1
        return {"output_off": True, "classification": "simulated"}

    def fire(self, mode: str, candidate: dict[str, Any]) -> dict[str, Any]:
        self.validate_candidate(mode, candidate)
        index = self.fire_calls
        self.fire_calls += 1
        trigger_ns = recognize(self.trigger, self.stimulus)
        pulses = pulse_schedule(candidate, trigger_ns) if trigger_ns is not None else []
        if trigger_ns is None:
            outcome = "no_response"
        elif index in self.malformed_attempts:
            outcome = "malformed"
        elif abs(candidate["shift_counts"]) > self.reset_above_counts:
            outcome = "reset"
        elif (
            self.changed_delay_ns[0]
            <= candidate["delay_ns"] + candidate["offset_ns"]
            <= self.changed_delay_ns[1]
            and self.changed_shift_counts[0]
            <= candidate["shift_counts"]
            <= self.changed_shift_counts[1]
            and self.changed_width_ns[0]
            <= candidate["pulse_width_ns"]
            <= self.changed_width_ns[1]
            and self.changed_gap_ns[0] <= candidate["gap_ns"] <= self.changed_gap_ns[1]
            and self.changed_interval_ns[0]
            <= candidate["interval_ns"]
            <= self.changed_interval_ns[1]
            and candidate["count"] == self.changed_count
            and candidate["shape"] == self.changed_shape
        ):
            outcome = "changed"
        else:
            outcome = "nominal"
        if outcome == "changed":
            rail = [1000, 997, 875, 1002, 1001]
        elif outcome == "reset":
            rail = [1000, 710, 650, 720, 1000]
        else:
            rail = [1000, 999, 1001, 1000, 999]
        if index in self.false_rail_attempts and outcome == "nominal":
            rail = [1000, 997, 875, 1002, 1001]
        external = {
            "outcome": outcome,
            "trigger_timed_out": trigger_ns is None,
            "rail_samples_mv": rail,
            "response_valid": outcome not in ("no_response", "malformed"),
        }
        if index in self.missing_external_attempts:
            del external["outcome"]
        board_b = {
            "classification": "simulated",
            "role": "board_b",
            "pwm_cycles": self.stimulus["pwm_cycles"],
            "sense": self.stimulus["sense"],
            "target_outcome": outcome,
            "line_pulses": pulses,
        }
        pico2 = {
            "classification": "simulated",
            "role": "pico2",
            "event_bits": self.stimulus["events"],
            "trigger_ns": trigger_ns,
            "line_edges_ns": [
                edge
                for pulse in pulses
                for edge in (pulse["start_ns"], pulse["end_ns"])
            ],
        }
        shot = {
            "index": index,
            "trigger_ns": trigger_ns,
            "pulses": pulses,
            "outcome": outcome,
            "rail_samples_mv": rail,
        }
        self.shots.append(shot)
        return {
            "external": external,
            "actuator_verified": True,
            "rail_verified": True,
            "observers": {
                "pico2": {
                    "raw": encode(pico2),
                    "complete": True,
                    "lost": 0,
                    "resolution_ns": 1,
                },
                "board_b": {
                    "raw": encode(board_b),
                    "complete": True,
                    "lost": 1 if index in self.lost_observer_attempts else 0,
                    "resolution_ns": 1,
                },
            },
        }


def stimulus(seed: int = 1701) -> dict[str, Any]:
    """Stable three-step PWM pattern, SENSE rise and one Pico event bit."""
    integer(seed, 0, 0xFFFFFFFF, "simulation seed")
    noise = [
        hashlib.sha256(f"{seed}:{index}".encode("ascii")).digest()[0] % 5 - 2
        for index in range(3)
    ]
    return {
        "pwm_cycles": [
            {"sample_id": 1, "tick_ns": 0, "period_ticks": 250, "high_ticks": 80},
            {"sample_id": 2, "tick_ns": 1500, "period_ticks": 250, "high_ticks": 100},
            {"sample_id": 3, "tick_ns": 3000, "period_ticks": 250, "high_ticks": 120},
        ],
        "sense": [
            {"tick_ns": 1000, "code": 500 + noise[0]},
            {"tick_ns": 2500, "code": 510 + noise[1]},
            {"tick_ns": 4000, "code": 900 + noise[2]},
        ],
        "events": [{"tick_ns": 4200, "bits": 1}],
    }


def mixed_trigger() -> dict[str, Any]:
    """Three consecutive PWM cycles AND SENSE rise AND a Pico event."""
    return {
        "pwm_pattern": [
            {"high_ticks": [79, 81], "period_ticks": [248, 252]},
            {"high_ticks": [99, 101], "period_ticks": [248, 252]},
            {"high_ticks": [119, 121], "period_ticks": [248, 252]},
        ],
        "sense_rule": {
            "kind": "rise",
            "code_range": [0, 4095],
            "delta_code": 300,
            "run_count": 1,
            "max_gap_ns": 2000,
        },
        "event_mask": 1,
        "max_skew_ns": 700,
    }


def staged_trigger() -> dict[str, Any]:
    """A PWM/event preamble followed by a debounced SENSE stage."""
    preamble = mixed_trigger()
    preamble["sense_rule"] = None
    preamble["max_skew_ns"] = 500
    stable_sense = {
        "pwm_pattern": [],
        "sense_rule": {
            "kind": "run",
            "code_range": [990, 1010],
            "delta_code": 0,
            "run_count": 3,
            "max_gap_ns": 1200,
        },
        "event_mask": 0,
        "max_skew_ns": 0,
    }
    return {
        "stages": [
            {"rule": preamble, "minimum_delay_ns": 0, "maximum_delay_ns": 5000},
            {
                "rule": stable_sense,
                "minimum_delay_ns": 2000,
                "maximum_delay_ns": 3000,
            },
        ]
    }


def staged_stimulus(seed: int = 1701) -> dict[str, Any]:
    """Add three fresh SENSE samples after the PWM/event preamble."""
    inputs = stimulus(seed)
    inputs["sense"].extend(
        [
            {"tick_ns": 5000, "code": 999},
            {"tick_ns": 6000, "code": 1002},
            {"tick_ns": 7000, "code": 998},
        ]
    )
    return inputs


def staged_duty_geometry_stimulus(seed: int = 1701) -> dict[str, Any]:
    """Synthetic Board B duty/period ramp, Pico event, then SENSE rise."""
    inputs = stimulus(seed)
    inputs["pwm_cycles"].extend(
        [
            {"sample_id": 4, "tick_ns": 6000, "period_ticks": 250, "high_ticks": 100},
            {"sample_id": 5, "tick_ns": 7500, "period_ticks": 260, "high_ticks": 110},
            {"sample_id": 6, "tick_ns": 9000, "period_ticks": 270, "high_ticks": 120},
        ]
    )
    inputs["sense"].extend(
        [
            {"tick_ns": 10000, "code": 900},
            {"tick_ns": 11000, "code": 1000},
            {"tick_ns": 12000, "code": 1300},
        ]
    )
    inputs["events"].append({"tick_ns": 10800, "bits": 1})
    return inputs


def staged_duty_geometry_trigger() -> dict[str, Any]:
    """Require exact PWM geometry/duty and Pico event before SENSE rise."""
    preamble = {
        "pwm_pattern": [
            {"high_ticks": [99, 101], "period_ticks": [249, 251]},
            {"high_ticks": [109, 111], "period_ticks": [259, 261]},
            {"high_ticks": [119, 121], "period_ticks": [269, 271]},
        ],
        "pwm_duty_rule": {
            "kind": "range",
            "basis_points": [4400, 4500],
            "run_count": 1,
            "max_gap_ns": 2000,
        },
        "sense_rule": None,
        "event_mask": 1,
        "max_skew_ns": 300,
    }
    later_sense = {
        "pwm_pattern": [],
        "sense_rule": {
            "kind": "rise",
            "code_range": [0, 4095],
            "delta_code": 250,
            "run_count": 1,
            "max_gap_ns": 1500,
        },
        "event_mask": 0,
        "max_skew_ns": 0,
    }
    return {
        "stages": [
            {"rule": preamble, "minimum_delay_ns": 0, "maximum_delay_ns": 11000},
            {
                "rule": later_sense,
                "minimum_delay_ns": 1000,
                "maximum_delay_ns": 1500,
            },
        ]
    }


def base_action() -> dict[str, Any]:
    return {
        "delay_ns": 200,
        "offset_ns": 0,
        "pulse_width_ns": 198_000,
        "gap_ns": 150_000,
        "interval_ns": 0,
        "count": 3,
        "shift_counts": 100,
        "shape": "rect",
        "lease_ns": 2_000_000,
    }


def plan(*, max_attempts: int = 4) -> dict[str, Any]:
    return {
        "schema": SCHEMA,
        "mode": "pwm_vid",
        "base": base_action(),
        "axes": [
            {"path": "delay_ns", "values": [200, 350]},
            {"path": "shift_counts", "values": [100, 220]},
        ],
        "max_attempts": max_attempts,
        "max_total_ms": 10_000,
        "cooldown_ms": 1,
        "success": {
            "all": [
                {"path": "external.outcome", "operator": "eq", "value": "changed"},
                {
                    "path": "external.rail_samples_mv",
                    "operator": "sample_pattern",
                    "value": [[990, 1010], [850, 900], [990, 1010]],
                },
            ]
        },
    }


def run_case(
    name: str,
    inputs: dict[str, Any],
    trigger: dict[str, Any],
    campaign: dict[str, Any],
    cancel_after_attempts: int | None = None,
    clock_step_ms: int | None = None,
    **rig_options: Any,
) -> dict[str, Any]:
    rig = SimulatedRig(inputs, trigger, **rig_options)
    if cancel_after_attempts is not None:
        integer(cancel_after_attempts, 0, 10000, "cancel after attempts")
    if clock_step_ms is not None:
        integer(clock_step_ms, 1, 1000, "clock step")

    class CancelAfter:
        def is_set(self) -> bool:
            return (
                cancel_after_attempts is not None
                and rig.fire_calls >= cancel_after_attempts
            )

    times = itertools.count()

    def clock() -> float:
        return next(times) * (clock_step_ms or 0) / 1000.0

    with Store(":memory:") as store:
        outcome = run_campaign(
            store,
            campaign,
            rig,
            cancel=CancelAfter() if cancel_after_attempts is not None else None,
            sleeper=lambda _: None,
            **({"clock": clock} if clock_step_ms is not None else {}),
        )
        record = store.get(outcome["experiment_id"])
        audit = store.audit()
    return {
        "name": name,
        "classification": "simulated",
        "status": outcome["status"],
        "attempts": outcome["attempts"],
        "winner_index": outcome["winner"]["index"] if outcome["winner"] else None,
        "ready_calls": rig.ready_calls,
        "prevalidated_candidates": rig.prevalidated_candidates,
        "fire_calls": rig.fire_calls,
        "restore_calls": rig.restore_calls,
        "shots": rig.shots,
        "artifact_count": len(record["artifacts"]),
        "event_kinds": [event["kind"] for event in record["events"]],
        "audit_valid": audit["valid"],
    }


def run_suite(seed: int = 1701) -> dict[str, Any]:
    inputs = stimulus(seed)
    trigger = mixed_trigger()
    found = run_case("mixed_pattern_found", inputs, trigger, plan())
    missing = deepcopy(inputs)
    missing["pwm_cycles"][1]["sample_id"] = 4
    missing["pwm_cycles"][2]["sample_id"] = 5
    timeout = run_case("missing_cycle_timeout", missing, trigger, plan(max_attempts=2))
    malformed = run_case(
        "malformed_response_then_found",
        inputs,
        trigger,
        plan(),
        malformed_attempts=(1,),
    )
    exhausted_plan = plan(max_attempts=3)
    exhausted = run_case("bounded_exhaustion", inputs, trigger, exhausted_plan)
    near_period = deepcopy(inputs)
    near_period["pwm_cycles"][2]["period_ticks"] = 253
    period_timeout = run_case(
        "near_period_timeout", near_period, trigger, plan(max_attempts=1)
    )
    no_event = deepcopy(trigger)
    no_event["event_mask"] = 2
    event_timeout = run_case(
        "missing_event_timeout", inputs, no_event, plan(max_attempts=1)
    )
    falling = deepcopy(inputs)
    falling["sense"] = [
        {"tick_ns": 1000, "code": 900},
        {"tick_ns": 2500, "code": 890},
        {"tick_ns": 4000, "code": 500},
    ]
    fall_trigger = deepcopy(trigger)
    fall_trigger["pwm_pattern"] = []
    fall_trigger["event_mask"] = 0
    fall_trigger["sense_rule"]["kind"] = "fall"
    reset_plan = plan(max_attempts=1)
    reset_plan["axes"] = []
    reset_plan["base"]["shift_counts"] = 900
    reset = run_case("sense_fall_reset", falling, fall_trigger, reset_plan)
    running = deepcopy(inputs)
    running["sense"] = [
        {"tick_ns": 1000, "code": 500},
        {"tick_ns": 2500, "code": 503},
        {"tick_ns": 4000, "code": 498},
    ]
    run_trigger = deepcopy(fall_trigger)
    run_trigger["sense_rule"].update(
        {"kind": "run", "code_range": [495, 505], "run_count": 2}
    )
    shape_plan = plan(max_attempts=1)
    shape_plan["axes"] = []
    shape_plan["base"].update({"shape": "biphasic", "count": 2, "shift_counts": -220})
    biphasic = run_case("sense_run_biphasic", running, run_trigger, shape_plan)
    signed_plan = plan(max_attempts=1)
    signed_plan["axes"] = []
    signed_plan["base"].update(
        {
            "delay_ns": 351_000,
            "offset_ns": -60_000,
            "pulse_width_ns": 198_000,
            "gap_ns": 150_000,
            "interval_ns": 0,
            "count": 3,
            "shift_counts": -331,
        }
    )
    signed = run_case(
        "signed_offset_target_response",
        inputs,
        trigger,
        signed_plan,
        changed_delay_ns=(290_000, 292_000),
        changed_shift_counts=(-340, -320),
    )
    staged_inputs = staged_stimulus(seed)
    staged = run_case("staged_mixed_found", staged_inputs, staged_trigger(), plan())
    interrupted_sense = deepcopy(staged_inputs)
    interrupted_sense["sense"][4]["code"] = 800
    staged_timeout = run_case(
        "staged_noise_timeout",
        interrupted_sense,
        staged_trigger(),
        plan(max_attempts=1),
    )
    late_event = deepcopy(inputs)
    late_event["events"] = [
        {"tick_ns": 1000, "bits": 1},
        {"tick_ns": 4600, "bits": 1},
    ]
    late_alignment = run_case(
        "later_event_alignment_found", late_event, trigger, plan()
    )
    period_ramp = deepcopy(inputs)
    period_ramp["pwm_cycles"][1]["period_ticks"] = 260
    period_ramp["pwm_cycles"][2]["period_ticks"] = 270
    period_ramp["pwm_cycles"][2]["tick_ns"] = 3060
    ramp_trigger = deepcopy(trigger)
    ramp_trigger["pwm_pattern"][1]["period_ticks"] = [258, 262]
    ramp_trigger["pwm_pattern"][2]["period_ticks"] = [268, 272]
    ramp_found = run_case(
        "pwm_high_period_ramp_found", period_ramp, ramp_trigger, plan()
    )
    staircase_plan = plan(max_attempts=8)
    staircase_plan["base"]["count"] = 4
    staircase_plan["axes"] = [
        {"path": "delay_ns", "values": [200, 350]},
        {"path": "shape", "values": ["staircase", "rect"]},
        {"path": "shift_counts", "values": [100, 220]},
    ]
    staircase_found = run_case(
        "staircase_sweep_external_stop",
        inputs,
        trigger,
        staircase_plan,
        changed_count=4,
        changed_shape="staircase",
    )
    triangle_plan = plan(max_attempts=1)
    triangle_plan["axes"] = []
    triangle_plan["base"].update({"shape": "triangle", "count": 5, "shift_counts": 900})
    triangle_reset = run_case(
        "triangle_overstress_reset", inputs, trigger, triangle_plan
    )
    width_gap_plan = plan()
    width_gap_plan["base"].update({"delay_ns": 350, "shift_counts": 220})
    width_gap_plan["axes"] = [
        {"path": "pulse_width_ns", "values": [180_000, 198_000]},
        {"path": "gap_ns", "values": [120_000, 150_000]},
    ]
    width_gap_found = run_case(
        "width_gap_window_found",
        inputs,
        trigger,
        width_gap_plan,
        changed_width_ns=(195_000, 201_000),
        changed_gap_ns=(145_000, 155_000),
    )
    interval_count_plan = plan()
    interval_count_plan["base"].update({"delay_ns": 350, "shift_counts": 220})
    interval_count_plan["axes"] = [
        {"path": "interval_ns", "values": [0, 20_000]},
        {"path": "count", "values": [2, 3]},
    ]
    interval_count_found = run_case(
        "interval_count_window_found",
        inputs,
        trigger,
        interval_count_plan,
        changed_interval_ns=(15_000, 25_000),
    )
    signed_grid_plan = plan()
    signed_grid_plan["base"].update(
        {"delay_ns": 351_000, "offset_ns": -80_000, "shift_counts": -220}
    )
    signed_grid_plan["axes"] = [
        {"path": "offset_ns", "values": [-80_000, -60_000]},
        {"path": "shift_counts", "values": [-220, -331]},
    ]
    signed_grid_found = run_case(
        "negative_offset_amplitude_window_found",
        inputs,
        trigger,
        signed_grid_plan,
        changed_delay_ns=(290_000, 292_000),
        changed_shift_counts=(-340, -320),
    )
    reset_stop_plan = plan(max_attempts=2)
    reset_stop_plan["base"]["delay_ns"] = 350
    reset_stop_plan["axes"] = [{"path": "shift_counts", "values": [300, 900]}]
    reset_stop_plan["success"] = {
        "all": [
            {"path": "external.outcome", "operator": "eq", "value": "reset"},
            {
                "path": "external.rail_samples_mv",
                "operator": "sample_pattern",
                "value": [
                    [990, 1010],
                    [600, 750],
                    [600, 750],
                    [600, 750],
                    [990, 1010],
                ],
            },
        ]
    }
    reset_stop = run_case(
        "external_reset_condition_stops_scan", inputs, trigger, reset_stop_plan
    )
    overlapping = deepcopy(inputs)
    overlapping["pwm_cycles"] = [
        {"sample_id": 1, "tick_ns": 0, "period_ticks": 250, "high_ticks": 80},
        {"sample_id": 2, "tick_ns": 1500, "period_ticks": 250, "high_ticks": 100},
        {"sample_id": 3, "tick_ns": 3000, "period_ticks": 250, "high_ticks": 80},
        {"sample_id": 4, "tick_ns": 4500, "period_ticks": 250, "high_ticks": 100},
        {"sample_id": 5, "tick_ns": 6000, "period_ticks": 250, "high_ticks": 120},
    ]
    overlapping["sense"] = [
        {"tick_ns": 5000, "code": 500},
        {"tick_ns": 6500, "code": 510},
        {"tick_ns": 8000, "code": 900},
    ]
    overlapping["events"] = [{"tick_ns": 8200, "bits": 1}]
    overlap_found = run_case(
        "overlapping_preamble_later_match", overlapping, trigger, plan()
    )
    long_highs = [80 + index % 3 for index in range(MAX_PATTERN)]
    long_cycles = [
        {
            "sample_id": index + 1 + (1 if index >= 8 else 0),
            "tick_ns": index * 1500,
            "period_ticks": 250,
            "high_ticks": high,
        }
        for index, high in enumerate(long_highs)
    ]
    long_trigger = {
        "pwm_pattern": [
            {"high_ticks": [high, high], "period_ticks": [250, 250]}
            for high in long_highs
        ],
        "sense_rule": None,
        "event_mask": 0,
        "max_skew_ns": 0,
    }
    long_gap_timeout = run_case(
        "sixteen_cycle_gap_timeout",
        {"pwm_cycles": long_cycles, "sense": [], "events": []},
        long_trigger,
        plan(max_attempts=1),
    )
    geometry_highs = [80, 90, 100, 90, 80, 70]
    geometry_cycles = [
        {
            "sample_id": index + 1,
            "tick_ns": index * 1500,
            "period_ticks": 250,
            "high_ticks": high,
        }
        for index, high in enumerate([80, 90, 80] + geometry_highs)
    ]
    geometry_trigger = {
        "pwm_pattern": [
            {"high_ticks": [high, high], "period_ticks": [250, 250]}
            for high in geometry_highs
        ],
        "sense_rule": None,
        "event_mask": 0,
        "max_skew_ns": 0,
    }
    geometry_found = run_case(
        "geometric_late_match_found",
        {"pwm_cycles": geometry_cycles, "sense": [], "events": []},
        geometry_trigger,
        plan(),
    )
    stale_sense = deepcopy(inputs)
    stale_sense["sense"] = [
        {"tick_ns": 1000, "code": 500},
        {"tick_ns": 4001, "code": 900},
    ]
    stale_trigger = deepcopy(trigger)
    stale_trigger["pwm_pattern"] = []
    stale_trigger["event_mask"] = 0
    stale_gap_timeout = run_case(
        "stale_sense_gap_timeout",
        stale_sense,
        stale_trigger,
        plan(max_attempts=1),
    )
    false_rail = run_case(
        "rail_pattern_without_outcome_rejected",
        inputs,
        trigger,
        plan(),
        false_rail_attempts=(0,),
    )
    missing_response = run_case(
        "missing_external_field_aborts",
        inputs,
        trigger,
        plan(max_attempts=2),
        missing_external_attempts=(0,),
    )
    lost_capture = run_case(
        "board_b_capture_loss_aborts",
        inputs,
        trigger,
        plan(max_attempts=2),
        lost_observer_attempts=(0,),
    )
    cancelled = run_case(
        "cancel_after_one_attempt",
        inputs,
        trigger,
        plan(),
        cancel_after_attempts=1,
    )
    timed = plan()
    timed["max_total_ms"] = 3
    time_budget = run_case(
        "time_budget_after_one_attempt",
        inputs,
        trigger,
        timed,
        clock_step_ms=2,
    )
    eight_axis = plan(max_attempts=16)
    eight_axis["axes"] = [
        {"path": "delay_ns", "values": [351_000, 200_000]},
        {"path": "offset_ns", "values": [-60_000, 0]},
        {"path": "pulse_width_ns", "values": [198_000, 180_000]},
        {"path": "gap_ns", "values": [150_000, 120_000]},
        {"path": "interval_ns", "values": [20_000, 0]},
        {"path": "count", "values": [2, 3]},
        {"path": "shift_counts", "values": [-220, -331]},
        {"path": "shape", "values": ["rect", "biphasic"]},
    ]
    eight_axis_found = run_case(
        "eight_axis_biphasic_search_found",
        inputs,
        trigger,
        eight_axis,
        changed_delay_ns=(290_000, 292_000),
        changed_shift_counts=(-340, -320),
        changed_width_ns=(195_000, 201_000),
        changed_gap_ns=(145_000, 155_000),
        changed_interval_ns=(15_000, 25_000),
        changed_shape="biphasic",
    )
    duty_range_trigger: dict[str, Any] = {
        "pwm_pattern": [],
        "pwm_duty_rule": {
            "kind": "range",
            "basis_points": [4000, 4000],
            "run_count": 1,
            "max_gap_ns": 2000,
        },
        "sense_rule": None,
        "event_mask": 1,
        "max_skew_ns": 1500,
    }
    duty_range_found = run_case(
        "pwm_duty_exact_ratio_event_found", inputs, duty_range_trigger, plan()
    )
    duty_run_trigger = deepcopy(duty_range_trigger)
    duty_run_trigger["pwm_duty_rule"] = {
        "kind": "run",
        "basis_points": [3000, 5000],
        "run_count": 3,
        "max_gap_ns": 2000,
    }
    duty_run_trigger["max_skew_ns"] = 500
    duty_run_found = run_case(
        "pwm_duty_run_event_found", inputs, duty_run_trigger, plan()
    )
    missing_duty_cycle = deepcopy(inputs)
    missing_duty_cycle["pwm_cycles"][1]["sample_id"] = 3
    missing_duty_cycle["pwm_cycles"][2]["sample_id"] = 4
    duty_run_gap_timeout = run_case(
        "pwm_duty_run_sample_gap_timeout",
        missing_duty_cycle,
        duty_run_trigger,
        plan(max_attempts=2),
    )
    geometry_inputs = staged_duty_geometry_stimulus(seed)
    staged_geometry_rule = staged_duty_geometry_trigger()
    geometry_search = plan(max_attempts=8)
    geometry_search["axes"] = [
        {"path": "delay_ns", "values": [200_000, 351_000]},
        {"path": "offset_ns", "values": [0, -60_000]},
        {"path": "shift_counts", "values": [-220, -331]},
    ]
    geometry_response_found = run_case(
        "staged_geometric_duty_response_found",
        geometry_inputs,
        staged_geometry_rule,
        geometry_search,
        changed_delay_ns=(290_000, 292_000),
        changed_shift_counts=(-340, -320),
    )
    near_geometry = deepcopy(geometry_inputs)
    near_geometry["pwm_cycles"][-1]["period_ticks"] = 272
    geometry_period_timeout = run_case(
        "staged_geometric_wrong_period_exhausted",
        near_geometry,
        staged_geometry_rule,
        plan(max_attempts=2),
    )
    stale_geometry = deepcopy(geometry_inputs)
    stale_geometry["sense"][-1]["tick_ns"] = 12700
    broad_stage = deepcopy(staged_geometry_rule)
    broad_stage["stages"][1]["maximum_delay_ns"] = 2500
    geometry_sense_timeout = run_case(
        "staged_geometric_stale_sense_exhausted",
        stale_geometry,
        broad_stage,
        plan(max_attempts=2),
    )
    result: dict[str, Any] = {
        "schema": "glitcharoo.simulated-rig/1",
        "classification": "simulated",
        "seed": seed,
        "cases": [
            found,
            timeout,
            malformed,
            exhausted,
            period_timeout,
            event_timeout,
            reset,
            biphasic,
            signed,
            staged,
            staged_timeout,
            late_alignment,
            ramp_found,
            staircase_found,
            triangle_reset,
            width_gap_found,
            interval_count_found,
            signed_grid_found,
            reset_stop,
            overlap_found,
            long_gap_timeout,
            geometry_found,
            stale_gap_timeout,
            false_rail,
            missing_response,
            lost_capture,
            cancelled,
            time_budget,
            eight_axis_found,
            duty_range_found,
            duty_run_found,
            duty_run_gap_timeout,
            geometry_response_found,
            geometry_period_timeout,
            geometry_sense_timeout,
        ],
    }
    if [case["status"] for case in result["cases"]] != [
        "success",
        "exhausted",
        "success",
        "exhausted",
        "exhausted",
        "exhausted",
        "exhausted",
        "exhausted",
        "success",
        "success",
        "exhausted",
        "success",
        "success",
        "success",
        "exhausted",
        "success",
        "success",
        "success",
        "success",
        "success",
        "exhausted",
        "success",
        "exhausted",
        "success",
        "incomplete",
        "incomplete",
        "cancelled",
        "time_budget",
        "success",
        "success",
        "success",
        "exhausted",
        "success",
        "exhausted",
        "exhausted",
    ]:
        raise ValueError("simulation scenario oracle mismatch")
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seed", type=int, default=1701)
    args = parser.parse_args()
    print(json.dumps(run_suite(args.seed), sort_keys=True, separators=(",", ":")))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
