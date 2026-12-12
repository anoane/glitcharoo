"""Tamper checks for the pinned targetless response-guard adjudicator."""

from __future__ import annotations

import copy
import importlib.util
from pathlib import Path
from typing import Any

import pytest


def validator() -> Any:
    path = Path(__file__).with_name("regression_response_guard_physical.py")
    spec = importlib.util.spec_from_file_location(
        "regression_response_guard_physical", path
    )
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_pinned_physical_evidence_passes_all_stated_checks() -> None:
    module = validator()
    result = module.adjudicate()
    assert result["qualified_disarmed_response_admission"] is True
    assert result["qualified_targetless_timer_three_pulses_both_directions"] is True
    assert result["positive_duty"]["line"]["snapshot_pairs"] == 2048
    assert result["negative_duty"]["line"]["snapshot_pairs"] == 2048
    assert result["board_a_full_flash"]["journal"] == {
        "crc_valid_records": 2028,
        "erased_slots": 20,
    }


def test_changed_line_cycle_disagrees_with_raw_uart_pages() -> None:
    module = validator()
    report = copy.deepcopy(
        module.pinned_json("physical-us-three-pulse-up-response-guard.json")
    )
    report["b_watch_pairs"][1300][1] += 1
    with pytest.raises(ValueError, match="WATCH raw dump/pairs mismatch"):
        module.shot_watch(report, "up")


def test_corrupt_pico_crc_is_rejected_before_interpretation() -> None:
    module = validator()
    report = copy.deepcopy(module.pinned_json("physical-response-guard-or-bypass.json"))
    raw = bytearray.fromhex(report["pico_raw_hex"])
    raw[-1] ^= 0x01
    report["pico_raw_hex"] = raw.hex()
    with pytest.raises(ValueError):
        module.check_guard(report, "or_bypass")


def test_changed_published_guard_decision_disagrees_with_raw_error() -> None:
    module = validator()
    report = copy.deepcopy(
        module.pinned_json("physical-response-guard-elapsed-only.json")
    )
    report["rejected"]["board_a_summary"]["valid"] = 1
    with pytest.raises(ValueError, match="ungrounded response rejection evidence"):
        module.check_guard(report, "elapsed_only")


def test_output_run_claim_and_journal_corruption_are_rejected() -> None:
    module = validator()
    report = copy.deepcopy(
        module.pinned_json("physical-response-guard-sense-and-elapsed.json")
    )
    report["run_command_sent"] = True
    with pytest.raises(ValueError, match="guard case or preflight mismatch"):
        module.check_guard(report, "sense_and_elapsed")
    flash = bytearray(
        module.pinned("board-a-after-response-guard-regression-full-flash.bin")
    )
    flash[0x70000 + 12] ^= 0x01
    with pytest.raises(ValueError, match="journal CRC/sequence mismatch"):
        module.scan_journal(bytes(flash))
