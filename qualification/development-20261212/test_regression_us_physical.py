"""Independent checks of the pinned targetless TIM3 evidence adjudicator."""

from __future__ import annotations

import importlib.util
import json
from pathlib import Path
from typing import Any

import pytest


def adjudicator() -> Any:
    path = Path(__file__).with_name("regression_us_physical.py")
    spec = importlib.util.spec_from_file_location("regression_us_physical", path)
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_pinned_up_down_flash_and_stack_evidence() -> None:
    report = adjudicator().adjudicate()
    assert report["qualified_targetless_three_pulses_both_directions"] is True
    assert report["board_a_full_flash"]["journal_crc_valid_records"] == 2028
    assert report["board_a_stack"]["observed_untouched_prefix_bytes"] == 5860
    assert len(report["positive_duty"]["line"]["pulse_widths_us"]) == 3
    assert len(report["negative_duty"]["line"]["pulse_widths_us"]) == 3


def test_saved_period_pairs_must_match_uart_dump() -> None:
    path = Path(__file__).with_name("physical-us-three-pulse-up-urs.json")
    report = json.loads(path.read_text())
    report["b_watch_pairs"][1223][1] = 126
    with pytest.raises(ValueError, match="DUMP/pair disagreement"):
        adjudicator().check_watch(report, "up")
