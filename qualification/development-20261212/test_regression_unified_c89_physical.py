"""Tamper checks for the pinned C89 Board A and Board B bench evidence."""

from __future__ import annotations

import importlib.util
import json
from pathlib import Path
from typing import Any

import pytest


def adjudicator() -> Any:
    path = Path(__file__).with_name("regression_unified_c89_physical.py")
    spec = importlib.util.spec_from_file_location(
        "regression_unified_c89_physical", path
    )
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_pinned_three_shots_and_full_flash() -> None:
    report = adjudicator().adjudicate()
    assert report["qualified_targetless_three_pulses_both_directions"] is True
    assert report["positive_duty"]["line"]["pulse_widths_us"] == [
        197.035,
        198.512,
        197.029,
    ]
    assert report["negative_duty"]["line"]["pulse_widths_us"] == [
        198.518,
        198.518,
        198.594,
    ]
    assert (
        report["positive_duty_after_board_b_c89_install"]["line"]["snapshot_pairs"]
        == 2048
    )
    assert report["board_a_full_flash"]["journal_crc_valid_records"] == 2028
    assert report["board_b_loader_install"]["resident_loader_verified_full_image"]


def test_changed_period_pair_fails_dump_comparison() -> None:
    path = Path(__file__).with_name("physical-us-three-pulse-up-both-unified-c89.json")
    report = json.loads(path.read_text())
    report["b_watch_pairs"][1227][1] = 126
    with pytest.raises(ValueError, match="dump differs from stored pairs"):
        adjudicator().line_capture(report, "up")


def test_modified_candidate_fails_pinned_hash(tmp_path: Path) -> None:
    module = adjudicator()
    name = "board-a-unified-c89-source-only-us-dev.bin"
    data = bytearray((Path(__file__).parent / name).read_bytes())
    data[512] ^= 1
    (tmp_path / name).write_bytes(data)
    module.HERE = tmp_path
    with pytest.raises(ValueError, match="SHA-256 mismatch"):
        module.pinned(name)
