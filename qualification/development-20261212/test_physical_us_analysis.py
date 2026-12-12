"""Synthetic Board B WATCH records for the targetless TIM3 runner."""

from __future__ import annotations

import importlib.util
from pathlib import Path
from typing import Any

import pytest


def runner() -> Any:
    path = Path(__file__).with_name("physical-us-three-pulse.py")
    spec = importlib.util.spec_from_file_location("physical_us_three_pulse", path)
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def watch_pairs() -> list[tuple[int, int]]:
    position = 1023
    pairs = [(252, 76)] * 2048
    for index in range(position, 2048):
        pairs[index] = (252, 126)
    pairs[position] = (273, 126)
    for first in (position + 200, position + 435, position + 670):
        for index in range(first, first + 134):
            pairs[index] = (252, 146)
    for index in range(position + 806, 2048):
        pairs[index] = (252, 76)
    return pairs


def test_three_pulses_and_single_handoff_outlier() -> None:
    result = runner().analyze_watch(watch_pairs(), 1023)
    assert result["pulse_count"] == 3
    assert [pulse["periods"] for pulse in result["pulses"]] == [134, 134, 134]
    assert all(198 <= pulse["width_us"] <= 199 for pulse in result["pulses"])
    assert all(149 <= gap <= 150 for gap in result["gaps_us"])
    assert result["passive_high_ticks"] == 76
    assert result["board_a_baseline_high_ticks"] == 126
    assert result["tail_high_ticks"] == 76
    assert result["period_outliers"] == [
        {"index": 1023, "period_ticks": 273, "high_ticks": 126}
    ]


def test_missing_third_pulse_rejected() -> None:
    pairs = watch_pairs()
    for index in range(1023 + 670, 1023 + 804):
        pairs[index] = (252, 126)
    with pytest.raises(ValueError, match="three bounded LINE pulses"):
        runner().analyze_watch(pairs, 1023)


def test_three_downward_pulses_distinct_from_passive_tail() -> None:
    pairs = watch_pairs()
    for first in (1023 + 200, 1023 + 435, 1023 + 670):
        for index in range(first, first + 134):
            pairs[index] = (252, 106)
    result = runner().analyze_watch(pairs, 1023, "down")
    assert result["pulse_count"] == 3
    assert result["direction"] == "down"
    assert result["tail_high_ticks"] == 76
    assert all(pulse["median_high_ticks"] == 106 for pulse in result["pulses"])


def test_third_restore_near_snapshot_end_rejected() -> None:
    pairs = watch_pairs()
    for index in range(1023 + 670, 1023 + 804):
        pairs[index] = (252, 126)
    for index in range(1910, 2044):
        pairs[index] = (252, 146)
    with pytest.raises(ValueError, match="three bounded LINE pulses"):
        runner().analyze_watch(pairs, 1023)


def test_carrier_period_outlier_inside_pulse_rejected() -> None:
    pairs = watch_pairs()
    pairs[1023 + 250] = (300, 146)
    with pytest.raises(ValueError, match="three bounded LINE pulses"):
        runner().analyze_watch(pairs, 1023)
