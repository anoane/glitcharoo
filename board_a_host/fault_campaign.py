"""Bounded fault-campaign control with explicit physical-evidence admission.

This module contains no device driver. A backend must validate every proposed
command before the first shot, capture Pico 2 and Board B physical probe data,
and prove the actuator returned to its safe state after each attempt.
"""

from __future__ import annotations

import copy
import itertools
import math
import time
from collections.abc import Callable, Iterator
from pathlib import Path
from typing import Any, Protocol

from .common import CLASSES, encode, integer, sha

SCHEMA = "demotest.fault-campaign/1"
MAX_CANDIDATES = 10000
MAX_AXES = 8
MAX_AXIS_VALUES = 256
MODES = ("pwm_vid", "analog_ref", "pmbus", "rail_stage")
OPERATORS = (
    "eq",
    "ne",
    "lt",
    "le",
    "gt",
    "ge",
    "contains",
    "in_range",
    "sample_pattern",
)
MAX_PATTERN_LEVELS = 64
MAX_OBSERVED_SAMPLES = 4096


class FaultBackend(Protocol):
    """Physical backends must make validation pure and restore idempotent."""

    classification: str

    def validate_candidate(self, mode: str, candidate: dict[str, Any]) -> None: ...

    def ready(self, mode: str) -> dict[str, Any]: ...

    def fire(self, mode: str, candidate: dict[str, Any]) -> dict[str, Any]: ...

    def restore(self) -> dict[str, Any]: ...


def _parts(path: Any) -> list[str]:
    if type(path) is not str or not 1 <= len(path) <= 128:
        raise ValueError("invalid field path")
    parts = path.split(".")
    if any(
        not part
        or any(
            char
            not in "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"
            for char in part
        )
        for part in parts
    ):
        raise ValueError("invalid field path")
    return parts


def _lookup(value: Any, path: str) -> Any:
    for part in _parts(path):
        if type(value) is dict:
            value = value[part]
        elif type(value) is list and part.isdigit():
            value = value[int(part)]
        else:
            raise ValueError("field path does not exist: " + path)
    return value


def _replace(value: dict[str, Any], path: str, replacement: Any) -> None:
    parts = _parts(path)
    parent: Any = value
    for part in parts[:-1]:
        if type(parent) is dict:
            parent = parent[part]
        elif type(parent) is list and part.isdigit():
            parent = parent[int(part)]
        else:
            raise ValueError("axis path does not exist: " + path)
    last = parts[-1]
    if type(parent) is dict and last in parent:
        parent[last] = replacement
    elif type(parent) is list and last.isdigit() and int(last) < len(parent):
        parent[int(last)] = replacement
    else:
        raise ValueError("axis path does not exist: " + path)


def _finite_number(value: Any) -> bool:
    if type(value) not in (int, float):
        return False
    try:
        return bool(math.isfinite(value))
    except OverflowError:
        return False


def _numeric_range(value: Any) -> bool:
    return (
        type(value) is list
        and len(value) == 2
        and all(_finite_number(bound) for bound in value)
        and value[0] <= value[1]
    )


def _predicate(rule: Any, depth: int = 0) -> None:
    if depth > 4 or type(rule) is not dict:
        raise ValueError("external predicate depth or type")
    if set(rule) in ({"all"}, {"any"}):
        key = next(iter(rule))
        children = rule[key]
        if type(children) is not list or not 1 <= len(children) <= 16:
            raise ValueError("external predicate children")
        for child in children:
            _predicate(child, depth + 1)
        return
    if set(rule) == {"not"}:
        _predicate(rule["not"], depth + 1)
        return
    if set(rule) != {"path", "operator", "value"}:
        raise ValueError("external predicate fields")
    if type(rule["path"]) is not str or not rule["path"].startswith("external."):
        raise ValueError("success predicate must read external evidence")
    if len(_parts(rule["path"])) < 2:
        raise ValueError("success predicate must read external evidence")
    if rule["operator"] not in OPERATORS:
        raise ValueError("external predicate operator")
    if rule["operator"] == "in_range" and not _numeric_range(rule["value"]):
        raise ValueError("external numeric range needs [minimum, maximum]")
    if rule["operator"] == "sample_pattern":
        levels = rule["value"]
        if (
            type(levels) is not list
            or not 2 <= len(levels) <= MAX_PATTERN_LEVELS
            or not all(_numeric_range(level) for level in levels)
        ):
            raise ValueError("sample pattern needs 2..64 numeric ranges")
    encode(rule["value"])


def _evaluate(rule: dict[str, Any], evidence: dict[str, Any]) -> bool:
    if "all" in rule:
        return all(_evaluate(child, evidence) for child in rule["all"])
    if "any" in rule:
        return any(_evaluate(child, evidence) for child in rule["any"])
    if "not" in rule:
        return not _evaluate(rule["not"], evidence)
    try:
        left = _lookup(evidence, rule["path"])
        right = rule["value"]
        operation = rule["operator"]
        if operation == "eq":
            return bool(left == right)
        if operation == "ne":
            return bool(left != right)
        if operation == "contains":
            return bool(right in left) if type(left) in (str, list, dict) else False
        if operation == "in_range":
            return bool(_finite_number(left) and right[0] <= left <= right[1])
        if operation == "sample_pattern":
            if not _valid_samples(left):
                return False
            size = len(right)
            return any(
                all(
                    lo <= left[start + offset] <= hi
                    for offset, (lo, hi) in enumerate(right)
                )
                for start in range(len(left) - size + 1)
            )
        if not _finite_number(left) or not _finite_number(right):
            return False
        if operation == "lt":
            return bool(left < right)
        if operation == "le":
            return bool(left <= right)
        if operation == "gt":
            return bool(left > right)
        return bool(left >= right)
    except (KeyError, IndexError, TypeError, ValueError):
        return False


def _valid_samples(value: Any) -> bool:
    return (
        type(value) is list
        and 2 <= len(value) <= MAX_OBSERVED_SAMPLES
        and all(_finite_number(sample) for sample in value)
    )


def _paths_present(rule: dict[str, Any], evidence: dict[str, Any]) -> bool:
    if "all" in rule:
        return all(_paths_present(child, evidence) for child in rule["all"])
    if "any" in rule:
        return all(_paths_present(child, evidence) for child in rule["any"])
    if "not" in rule:
        return _paths_present(rule["not"], evidence)
    try:
        value = _lookup(evidence, rule["path"])
    except (KeyError, IndexError, TypeError, ValueError):
        return False
    if rule["operator"] == "in_range":
        return _finite_number(value)
    if rule["operator"] == "sample_pattern":
        return _valid_samples(value)
    return value is not None


def validate_plan(spec: Any) -> dict[str, Any]:
    """Validate a finite JSON plan without opening an instrument."""
    required = {
        "schema",
        "mode",
        "base",
        "axes",
        "max_attempts",
        "max_total_ms",
        "cooldown_ms",
        "success",
    }
    if type(spec) is not dict or set(spec) != required:
        raise ValueError("fault campaign fields")
    if spec["schema"] != SCHEMA or spec["mode"] not in MODES:
        raise ValueError("fault campaign schema or mode")
    if type(spec["base"]) is not dict or not spec["base"]:
        raise ValueError("fault campaign base command")
    if type(spec["axes"]) is not list or len(spec["axes"]) > MAX_AXES:
        raise ValueError("fault campaign axis count")
    integer(spec["max_attempts"], 1, MAX_CANDIDATES, "attempt budget")
    integer(spec["max_total_ms"], 1, 24 * 60 * 60 * 1000, "time budget")
    integer(spec["cooldown_ms"], 0, 60 * 1000, "cooldown")
    _predicate(spec["success"])
    count = 1
    paths: set[str] = set()
    for axis in spec["axes"]:
        if type(axis) is not dict or set(axis) != {"path", "values"}:
            raise ValueError("fault campaign axis fields")
        path = axis["path"]
        _lookup(spec["base"], path)
        if any(
            path == other
            or path.startswith(other + ".")
            or other.startswith(path + ".")
            for other in paths
        ):
            raise ValueError("duplicate or overlapping fault campaign axis")
        paths.add(path)
        values = axis["values"]
        if type(values) is not list or not 1 <= len(values) <= MAX_AXIS_VALUES:
            raise ValueError("fault campaign axis values")
        if len({sha(encode(value)) for value in values}) != len(values):
            raise ValueError("duplicate fault campaign axis value")
        count *= len(values)
        if count > MAX_CANDIDATES:
            raise ValueError("fault campaign grid exceeds budget")
    normalized = copy.deepcopy(spec)
    if len(encode(normalized)) > 1024 * 1024:
        raise ValueError("fault campaign configuration too large")
    return normalized


def candidates(plan: dict[str, Any]) -> Iterator[tuple[int, dict[str, Any]]]:
    """Yield the stable Cartesian order of a validated campaign."""
    spec = validate_plan(plan)
    axes = spec["axes"]
    for index, values in enumerate(
        itertools.product(*(axis["values"] for axis in axes))
    ):
        command = copy.deepcopy(spec["base"])
        for axis, value in zip(axes, values):
            _replace(command, axis["path"], value)
        yield index, command


def _restored(value: Any) -> bool:
    return type(value) is dict and value.get("output_off") is True


def _shot_evidence(
    store: Any, experiment_id: str, index: int, shot: Any, classification: str
) -> dict[str, Any]:
    """Store both raw traces before returning JSON-only shot metadata."""
    if type(shot) is not dict or not {
        "external",
        "observers",
        "actuator_verified",
        "rail_verified",
    } <= set(shot):
        raise ValueError("shot evidence fields")
    if type(shot["external"]) is not dict or type(shot["observers"]) is not dict:
        raise ValueError("shot evidence type")
    if set(shot["observers"]) != {"pico2", "board_b"}:
        raise ValueError("both physical observers required")
    if shot["actuator_verified"] is not True or shot["rail_verified"] is not True:
        raise ValueError("actuator and target rail must be verified")
    result = copy.deepcopy(shot)
    for name in ("pico2", "board_b"):
        observer = result["observers"][name]
        if type(observer) is not dict or not {
            "raw",
            "complete",
            "lost",
            "resolution_ns",
        } <= set(observer):
            raise ValueError("physical observer fields")
        raw = observer.pop("raw")
        if (
            type(raw) is not bytes
            or not raw
            or observer["complete"] is not True
            or type(observer["lost"]) is not int
            or observer["lost"] != 0
            or type(observer["resolution_ns"]) not in (int, float)
            or not math.isfinite(observer["resolution_ns"])
            or observer["resolution_ns"] <= 0
        ):
            raise ValueError("incomplete physical observer trace")
        artifact_id = store.artifact(
            experiment_id,
            "fault_trace",
            f"attempt_{index:05d}_{name}",
            raw,
            classification,
            "application/octet-stream",
        )
        observer["artifact_id"] = artifact_id
        observer["sha256"] = sha(raw)
    encode(result)
    return result


def run_campaign(
    store: Any,
    plan: dict[str, Any],
    backend: FaultBackend,
    *,
    cancel: Any | None = None,
    sleeper: Callable[[float], None] = time.sleep,
    clock: Callable[[], float] = time.monotonic,
) -> dict[str, Any]:
    """Run only prevalidated shots; stop on verified external success or loss."""
    spec = validate_plan(plan)
    if backend.classification not in CLASSES or backend.classification == "calculated":
        raise ValueError("fault backend classification")
    prepared = list(candidates(spec))
    for _, candidate in prepared:
        backend.validate_candidate(spec["mode"], copy.deepcopy(candidate))
    experiment_id = store.begin(
        "fault campaign",
        "fault-campaign",
        spec,
        classification=backend.classification,
        firmware={"host_fault_campaign_sha256": sha(Path(__file__).read_bytes())},
    )
    status = "exhausted"
    terminal = "completed"
    attempts = 0
    winner: dict[str, Any] | None = None
    started = clock()
    try:
        ready = backend.ready(spec["mode"])
        store.event(experiment_id, "preflight", ready)
        if type(ready) is not dict or ready.get("ready") is not True:
            raise ValueError("fault backend not ready")
        for index, candidate in prepared[: spec["max_attempts"]]:
            if cancel is not None and cancel.is_set():
                status, terminal = "cancelled", "cancelled"
                break
            if (clock() - started) * 1000 >= spec["max_total_ms"]:
                status, terminal = "time_budget", "completed"
                break
            before = backend.restore()
            store.event(experiment_id, "before", {"index": index, "state": before})
            if not _restored(before):
                raise ValueError("actuator was not off before attempt")
            store.event(
                experiment_id, "attempt_started", {"index": index, "command": candidate}
            )
            attempts += 1
            shot: dict[str, Any] | None = None
            fire_error: Exception | None = None
            try:
                shot = backend.fire(spec["mode"], copy.deepcopy(candidate))
            except Exception as exc:  # noqa: BLE001 - restoration must follow any backend error
                fire_error = exc
            after = backend.restore()
            store.event(experiment_id, "after", {"index": index, "state": after})
            if not _restored(after):
                raise ValueError("actuator was not off after attempt")
            if fire_error is not None:
                raise fire_error
            evidence = _shot_evidence(
                store, experiment_id, index, shot, backend.classification
            )
            store.event(
                experiment_id, "attempt_result", {"index": index, "evidence": evidence}
            )
            if not _paths_present(spec["success"], evidence):
                raise ValueError("external outcome field missing")
            if _evaluate(spec["success"], evidence):
                status = "success"
                winner = {"index": index, "command": candidate, "evidence": evidence}
                break
            if index + 1 < min(len(prepared), spec["max_attempts"]):
                sleeper(spec["cooldown_ms"] / 1000.0)
    except Exception as exc:  # noqa: BLE001 - record failure and restore physical output
        status, terminal = "incomplete", "incomplete"
        store.event(experiment_id, "campaign_error", {"error": str(exc)})
    finally:
        try:
            final_state = backend.restore()
            store.event(experiment_id, "final_state", final_state)
            if not _restored(final_state):
                status, terminal = "incomplete", "incomplete"
        except Exception as exc:  # noqa: BLE001 - preserve restoration failure in journal
            status, terminal = "incomplete", "incomplete"
            store.event(experiment_id, "restore_error", {"error": str(exc)})
        store.finish(
            experiment_id,
            terminal,
            error=None if terminal == "completed" else status,
            statistics={"attempts": attempts, "outcome": status},
        )
    return {
        "schema": SCHEMA,
        "experiment_id": experiment_id,
        "classification": backend.classification,
        "status": status,
        "attempts": attempts,
        "winner": winner,
    }
