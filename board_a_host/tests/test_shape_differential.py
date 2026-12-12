"""Differential fuzzing of Python shape previews against the real C compiler.

The C helper links fi_shape_compile, fi_us_schedule and fi_plan. It does not
model their algorithms in Python or access a connected board.
"""

from __future__ import annotations

import copy
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Any

import pytest

from board_a_host.shape_campaign import compile_candidate

ROOT = Path(__file__).resolve().parents[2]
FAULT = ROOT / "board-a" / "firmware" / "fault"
DRIVER = Path(__file__).with_name("shape_schedule_driver.c")
SEED = 1701
VALID_CASES = 450
INVALID_CASES = 450


class Lcg:
    """Fixed 32-bit generator so Python versions produce identical vectors."""

    def __init__(self, seed: int) -> None:
        self.state = seed

    def pick(self, upper: int) -> int:
        self.state = (self.state * 1664525 + 1013904223) & 0xFFFFFFFF
        return self.state % upper


def _generated_shape(generator: Lcg, kind: int) -> dict[str, Any]:
    baseline = 1000 + generator.pick(2000)
    amplitude = 10 + generator.pick(240)
    delta = amplitude if generator.pick(2) == 0 else -amplitude
    steps = 0
    anchors: list[dict[str, int]] = []
    quantum = 20 + generator.pick(70)
    if kind == 2 or kind == 3:
        steps = 2 + generator.pick(5)
        width = quantum * steps * (2 if kind == 3 else 1)
    elif kind == 4:
        anchor_count = 1 + generator.pick(4)
        anchors = [
            {"at_us": index * quantum, "delta_code": generator.pick(201) - 100}
            for index in range(anchor_count)
        ]
        width = (anchor_count + 1) * quantum
    else:
        width = 40 + generator.pick(500)
    pulse_count = 1 + generator.pick(4)
    burst_count = 1 + generator.pick(3)
    return {
        "kind": kind,
        "baseline_code": baseline,
        "delta_code": delta,
        "delay_us": 200 + generator.pick(3000),
        "offset_us": generator.pick(161) - 80,
        "width_us": width,
        "gap_us": 0 if pulse_count == 1 else 20 + generator.pick(120),
        "pulse_count": pulse_count,
        "interval_us": 0 if burst_count == 1 else 20 + generator.pick(120),
        "burst_count": burst_count,
        "lease_ms": 100,
        "max_lateness_us": generator.pick(11),
        "steps": steps,
        "anchor_count": len(anchors),
        "anchors": anchors,
    }


def _accepted(shape: dict[str, Any]) -> bool:
    try:
        compile_candidate(shape)
    except ValueError:
        return False
    return True


def _invalid_variant(source: dict[str, Any], index: int) -> dict[str, Any]:
    shape = copy.deepcopy(source)
    choice = index % 16
    if choice == 0:
        shape["baseline_code"] = 0
    elif choice == 1:
        shape["width_us"] = 39
    elif choice == 2:
        shape["delay_us"] = 0
        shape["offset_us"] = 0
    elif choice == 3:
        shape["pulse_count"] = 17
    elif choice == 4:
        shape["lease_ms"] = 99
    elif choice == 5:
        shape["max_lateness_us"] = 11
    elif choice == 6:
        shape["burst_count"] = 9
    elif choice == 7:
        shape["offset_us"] = -58000
    elif choice == 8:
        shape["kind"] = 5
    elif choice == 9:
        shape["gap_us"] = 1 if shape["pulse_count"] == 1 else 0
    elif choice == 10:
        shape["interval_us"] = 1 if shape["burst_count"] == 1 else 0
    elif choice == 11:
        shape["steps"] = 1 if shape["kind"] in (1, 4) else 9
    elif choice == 12:
        shape["delta_code"] = 4095
    elif choice == 13:
        if shape["kind"] == 4:
            shape["anchor_count"] = 0
        else:
            shape["anchor_count"] = 1
            shape["anchors"] = [{"at_us": 0, "delta_code": 0}]
    elif choice == 14:
        shape["width_us"] = 10001
    else:
        shape["delay_us"] = 58000
        shape["offset_us"] = 58000
    return shape


def _boundary_shapes() -> list[dict[str, Any]]:
    cases = []
    for kind, width in ((1, 40), (2, 40), (3, 80), (4, 40)):
        for baseline, delta in ((1, 4), (4094, -4)):
            cases.append(
                {
                    "kind": kind,
                    "baseline_code": baseline,
                    "delta_code": delta,
                    "delay_us": 100,
                    "offset_us": 0,
                    "width_us": width,
                    "gap_us": 0,
                    "pulse_count": 1,
                    "interval_us": 0,
                    "burst_count": 1,
                    "lease_ms": 100,
                    "max_lateness_us": 10,
                    "steps": 2 if kind in (2, 3) else 0,
                    "anchor_count": 1 if kind == 4 else 0,
                    "anchors": [{"at_us": 0, "delta_code": 0}] if kind == 4 else [],
                }
            )
    latest = copy.deepcopy(cases[0])
    latest.update(baseline_code=2048, delta_code=-4, delay_us=58000, width_us=1000)
    cases.append(latest)
    past = copy.deepcopy(latest)
    past["width_us"] = 1001
    cases.append(past)
    early = copy.deepcopy(cases[0])
    early.update(delay_us=58000, offset_us=-57900)
    cases.append(early)
    too_early = copy.deepcopy(early)
    too_early["offset_us"] = -57901
    cases.append(too_early)
    return cases


def vectors() -> list[dict[str, Any]]:
    generator = Lcg(SEED)
    accepted: list[dict[str, Any]] = []
    index = 0
    while len(accepted) < VALID_CASES:
        shape = _generated_shape(generator, 1 + index % 4)
        if _accepted(shape):
            accepted.append(shape)
        index += 1
        if index > 10000:
            raise AssertionError("valid generator did not converge")
    rejected = [
        _invalid_variant(accepted[index], index) for index in range(INVALID_CASES)
    ]
    if any(_accepted(shape) for shape in rejected):
        raise AssertionError("invalid generator produced an accepted shape")
    return accepted + rejected + _boundary_shapes()


def _serialize(shape: dict[str, Any]) -> list[int]:
    fields = [
        "kind",
        "baseline_code",
        "delta_code",
        "delay_us",
        "offset_us",
        "width_us",
        "gap_us",
        "pulse_count",
        "interval_us",
        "burst_count",
        "lease_ms",
        "max_lateness_us",
        "steps",
        "anchor_count",
    ]
    values = [int(shape[field]) for field in fields]
    for index in range(8):
        anchor = shape["anchors"][index] if index < len(shape["anchors"]) else None
        values.extend(
            [int(anchor["at_us"]), int(anchor["delta_code"])]
            if anchor is not None
            else [0, 0]
        )
    if len(values) != 30:
        raise AssertionError("driver field count changed")
    return values


def _build_driver(directory: Path) -> Path:
    compiler = shutil.which("clang")
    if compiler is None:
        raise RuntimeError("clang is required for the native differential check")
    output = directory / "shape_schedule_driver"
    command = [
        compiler,
        "-std=c89",
        "-pedantic-errors",
        "-Wall",
        "-Wextra",
        "-Werror",
        "-O1",
        "-g",
        "-fsanitize=address,undefined",
        "-fno-omit-frame-pointer",
        "-I" + str(FAULT),
        str(DRIVER),
        str(FAULT / "fi_shape_compile.c"),
        str(FAULT / "fi_us_schedule.c"),
        str(FAULT / "fi_plan.c"),
        "-o",
        str(output),
    ]
    subprocess.run(command, cwd=ROOT, check=True, capture_output=True, text=True)
    return output


def run_differential() -> dict[str, Any]:
    """Return a deterministic summary, raising on any C/Python disagreement."""
    shapes = vectors()
    source = (
        "\n".join(" ".join(str(value) for value in _serialize(s)) for s in shapes)
        + "\n"
    )
    with tempfile.TemporaryDirectory(prefix="glitcharoo-shape-diff-") as temporary:
        driver = _build_driver(Path(temporary))
        environment = dict(os.environ)
        environment["ASAN_OPTIONS"] = "detect_leaks=0"
        process = subprocess.run(
            [str(driver)],
            input=source,
            cwd=ROOT,
            env=environment,
            check=True,
            capture_output=True,
            text=True,
        )
    lines = process.stdout.splitlines()
    if len(lines) != len(shapes):
        raise AssertionError(
            "native driver emitted "
            + str(len(lines))
            + " lines for "
            + str(len(shapes))
        )
    rows = []
    accepted = 0
    for index, (shape, line) in enumerate(zip(shapes, lines)):
        try:
            preview = compile_candidate(shape)
        except ValueError:
            preview = None
        parts = line.split()
        if not parts or parts[0] not in ("O", "E"):
            raise AssertionError(
                "native driver failed at case "
                + str(index)
                + ": "
                + line
                + "; input="
                + json.dumps(_serialize(shape))
            )
        if preview is None:
            if parts[0] != "E":
                raise AssertionError(
                    "Python rejected, C accepted case "
                    + str(index)
                    + "; input="
                    + json.dumps(_serialize(shape))
                )
            rows.append({"input": _serialize(shape), "c_error": int(parts[1])})
            continue
        if parts[0] != "O":
            raise AssertionError(
                "Python accepted, C rejected case "
                + str(index)
                + ": "
                + line
                + "; input="
                + json.dumps(_serialize(shape))
            )
        event_count, point_count, bursts = (int(value) for value in parts[1:4])
        numbers = [int(value) for value in parts[4:]]
        if len(numbers) != event_count * 3:
            raise AssertionError("native event count mismatch at case " + str(index))
        c_events = [
            tuple(numbers[offset : offset + 3]) for offset in range(0, len(numbers), 3)
        ]
        py_events = [
            (event["at_us"], event["duty_code"], 1 if event["kind"] == "apply" else 2)
            for event in preview["events"]
        ]
        if (
            event_count != preview["event_count"]
            or point_count != preview["point_count"]
            or bursts != shape["burst_count"]
            or c_events != py_events
        ):
            raise AssertionError(
                "C/Python event disagreement at case "
                + str(index)
                + ": "
                + json.dumps(_serialize(shape))
            )
        accepted += 1
        rows.append({"input": _serialize(shape), "events": c_events})
    payload = json.dumps(rows, sort_keys=True, separators=(",", ":")).encode("ascii")
    return {
        "kind": "source_only_c_python_shape_differential",
        "seed": SEED,
        "cases": len(shapes),
        "accepted": accepted,
        "rejected": len(shapes) - accepted,
        "fingerprint_sha256": hashlib.sha256(payload).hexdigest(),
        "physical_measurement": False,
    }


def test_shape_compiler_differential_fuzz() -> None:
    if shutil.which("clang") is None:
        pytest.skip("clang is unavailable")
    report = run_differential()
    assert report["cases"] >= 900
    assert report["accepted"] >= 450
    assert report["rejected"] >= 450


if __name__ == "__main__":
    print(json.dumps(run_differential(), sort_keys=True, separators=(",", ":")))
