"""Regression checks against the first physical variable-duty capture."""

import json
import runpy
import sys
import unittest
from pathlib import Path
from types import ModuleType
from typing import Any
from unittest.mock import patch

EVIDENCE_DIR = Path(__file__).resolve().parents[1] / "development-20261212"


def load_validator() -> Any:
    """Load the pure validator without importing serial hardware dependencies."""
    serial = ModuleType("serial")
    serial_tools = ModuleType("serial.tools")
    serial_ports = ModuleType("serial.tools.list_ports")
    board_a_live = ModuleType("board_a_host.live")
    board_a_protocol = ModuleType("board_a_host.protocol")
    serial_tools.list_ports = serial_ports  # type: ignore[attr-defined]
    board_a_live.Client = object  # type: ignore[attr-defined]
    board_a_protocol.uart_line = lambda _: {}  # type: ignore[attr-defined]
    board_a_protocol.unwrap_uart = lambda _: b""  # type: ignore[attr-defined]
    with patch.dict(
        sys.modules,
        {
            "serial": serial,
            "serial.tools": serial_tools,
            "serial.tools.list_ports": serial_ports,
            "board_a_host.live": board_a_live,
            "board_a_host.protocol": board_a_protocol,
        },
    ):
        return runpy.run_path(str(EVIDENCE_DIR / "physical-variable-duty-follower.py"))[
            "capture_ok"
        ]


VALIDATOR = load_validator()


def captures() -> tuple[dict[str, Any], dict[str, Any], dict[str, Any]]:
    report = json.loads(
        (EVIDENCE_DIR / "physical-variable-duty-follower.json").read_text()
    )
    operations = report["operations"]
    gpu = next(
        item["reply"]
        for item in operations
        if item["operation"] == "v2_capture" and item["params"]["source"] == "GPU"
    )
    rising = next(
        item["reply"]
        for item in operations
        if item["operation"] == "v2_delay" and item["params"]["edge"] == "R"
    )
    falling = next(
        item["reply"]
        for item in operations
        if item["operation"] == "v2_delay" and item["params"]["edge"] == "F"
    )
    return gpu, rising, falling


class VariableDutyCaptureValidationTests(unittest.TestCase):
    def test_physical_falling_periods_match_variable_duty_envelope(self) -> None:
        gpu, rising, falling = captures()
        VALIDATOR(gpu, "GPU", 150)
        VALIDATOR(rising, "rising delay", 100)
        VALIDATOR(falling, "falling delay", 100, gpu)
        self.assertLess(falling["per_min"], 1_400_000)
        self.assertGreater(falling["per_max"], 1_400_000)

    def test_falling_period_outside_duty_envelope_is_rejected(self) -> None:
        gpu, _, falling = captures()
        bad = dict(falling)
        bad["per_max"] = gpu["per_max"] + gpu["hi_max"] - gpu["hi_min"] + 100_000
        with self.assertRaisesRegex(ValueError, "outside PWM envelope"):
            VALIDATOR(bad, "falling delay", 100, gpu)

    def test_loss_is_rejected_even_when_falling_periods_are_plausible(self) -> None:
        gpu, _, falling = captures()
        bad = dict(falling)
        bad["miss"] = 1
        with self.assertRaisesRegex(ValueError, "incomplete or lossy"):
            VALIDATOR(bad, "falling delay", 100, gpu)
