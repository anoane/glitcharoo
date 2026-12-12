"""Tests for the P1 format, including adversarial storage conditions."""

import json
import os
import struct
import sys
import zlib
from pathlib import Path
from typing import Any, cast
from unittest.mock import patch

import pytest

import observation_report as reader
from observation_report.__main__ import main

DATA = Path(__file__).parent / "data"
REFERENCE = (DATA / "simulated_adc.pad").read_bytes()


def checksum(body: bytes) -> bytes:
    return body + zlib.crc32(body).to_bytes(4, "little")


def recording(rows: list[tuple[int, int, int]], state: int = 1, identifier: int = 1) -> bytes:
    head = struct.pack("<4sIHH", b"PAD1", identifier, len(rows), state)
    return checksum(head + b"".join(struct.pack("<HHI", *row) for row in rows))


def test_import_and_reference() -> None:
    assert (
        Path(reader.__file__).resolve().parent == DATA.resolve().parents[1] / "observation_report"
    )
    lines = (DATA / "simulated_adc.txt").read_text(encoding="ascii").splitlines()
    assert lines[0] == "OK ADC period_us=1000 complete=1 first=100 count=4"
    assert lines[-1] == "END"
    rows = [
        (int(line.split()[1]), int(line.split()[2]), 100 + i) for i, line in enumerate(lines[1:-1])
    ]
    assert REFERENCE == recording(rows)
    report = json.loads(reader.report(REFERENCE))
    assert report["historical_only"] is True
    assert report["unit"] == "adc_code"
    assert report["status"] == "complete"
    assert report["count"] == 4
    assert report["samples"] == [
        dict(index=i, code=code, tick_ms=tick, elapsed_ms=i) for i, code, tick in rows
    ]


def test_rollover() -> None:
    body = recording([(0, 0, 0xFFFFFFFF), (1, 4095, 0), (2, 1, 1000)])
    samples = json.loads(reader.report(body))["samples"]
    assert [row["elapsed_ms"] for row in samples] == [0, 1, 1001]


@pytest.mark.parametrize(("state", "name"), [(2, "disconnected"), (3, "unavailable"), (4, "stale")])
@pytest.mark.parametrize("count", [0, 1, 63])
def test_interruptions(state: int, name: str, count: int) -> None:
    body = recording([(i, 0, i) for i in range(count)], state)
    report = reader.decode(body)
    assert report["status"] == name
    assert report["count"] == count
    assert report["historical_only"] is True


def test_full() -> None:
    data = recording([(i, i, i) for i in range(64)], 5)
    assert len(data) == 528
    assert reader.decode(data)["status"] == "full"


@pytest.mark.parametrize(
    "data",
    [
        b"",
        REFERENCE + b"!",
        REFERENCE * 2,
        bytes(529),
        checksum(b"BAD1" + REFERENCE[4:-4]),
        recording([], 2, 0),
        recording([], 1),
        recording([], 6),
        recording([], 0),
        recording([(0, 0, 0)], 5),
        recording([(i, 1, i) for i in range(64)]),
        recording([(0, 4096, 1)]),
        recording([(0, 1, 1), (0, 1, 2)]),
        recording([(1, 1, 1), (0, 1, 2)]),
        recording([(0, 1, 1), (2, 1, 2)]),
        recording([(0, 1, 1), (1, 1, 1)]),
        recording([(0, 1, 1), (1, 1, 0)]),
        recording([(0, 1, 1), (1, 1, 1002)]),
    ],
    ids=[
        "empty",
        "trailing",
        "concatenated",
        "oversize",
        "format",
        "zero-id",
        "empty-complete",
        "open",
        "empty-state",
        "premature-full",
        "capacity-not-full",
        "code",
        "duplicate",
        "reordered",
        "gap",
        "clock-duplicate",
        "clock-reversed",
        "stale",
    ],
)
def test_invalid(data: bytes) -> None:
    with pytest.raises(reader.InvalidRecording):
        reader.decode(data)


def test_every_truncation_and_one_bit_change() -> None:
    for size in range(len(REFERENCE)):
        with pytest.raises(reader.InvalidRecording):
            reader.decode(REFERENCE[:size])
        for shift in range(8):
            damaged = bytearray(REFERENCE)
            damaged[size] ^= 1 << shift
            with pytest.raises(reader.InvalidRecording):
                reader.decode(bytes(damaged))


def test_cli(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    source = tmp_path / "input.pad"
    with patch.object(sys, "argv", ["report", str(source)]):
        for size in (None, 0, 17, 47, 529):
            if size is not None:
                source.write_bytes(bytes(size))
            assert main() == 2
            capture = capsys.readouterr()
            assert capture.out == ""
            assert "Cannot read recording" in capture.err
        source.write_bytes(REFERENCE)
        assert main() == 0
        capture = capsys.readouterr()
        assert capture.err == ""
        assert capture.out == reader.report(REFERENCE) + "\n"
        assert source.read_bytes() == REFERENCE


def test_nonregular(tmp_path: Path) -> None:
    link = tmp_path / "link"
    link.symlink_to(DATA / "simulated_adc.pad")
    fifo = tmp_path / "fifo"
    os.mkfifo(fifo)
    for path in (link, fifo, tmp_path):
        with pytest.raises(reader.InvalidRecording):
            reader.read_recording(path)


def test_replacement_and_short_read(tmp_path: Path) -> None:
    source = tmp_path / "input"
    source.write_bytes(REFERENCE)
    with patch.object(os.path, "samestat", return_value=False):
        with pytest.raises(reader.InvalidRecording, match="replaced"):
            reader.read_recording(source)
    with patch.object(os, "read", return_value=b""):
        with pytest.raises(reader.InvalidRecording, match="changed"):
            reader.read_recording(source)


def test_analysis_thresholds_filter_and_sample_resolution() -> None:
    body = recording([(0, 100, 100), (1, 150, 110), (2, 250, 120), (3, 150, 130), (4, 50, 140)])
    result = reader.analyze(body, lower_code=100, upper_code=200, gap_ms=5, start_ms=10, end_ms=30)
    assert result["source_count"] == 5
    assert result["selected_count"] == 3
    assert [row["index"] for row in cast(list[dict[str, Any]], result["selected_samples"])] == [
        1,
        2,
        3,
    ]
    assert result["waveform"] == {
        "minimum_code": 150,
        "maximum_code": 250,
        "peak_to_peak_code": 100,
        "mean_code_numerator": 550,
        "mean_code_denominator": 3,
        "median_code_numerator": 150,
        "median_code_denominator": 1,
        "variance_code_squared_numerator": 20000,
        "variance_code_squared_denominator": 9,
        "first_code": 150,
        "last_code": 150,
        "span_ms": 20,
        "rising_steps": 1,
        "falling_steps": 1,
        "flat_steps": 0,
        "maximum_step_code": 100,
        "adjacent_pairs": 2,
        "minimum_interval_ms": 10,
        "maximum_interval_ms": 10,
    }
    assert [event["kind"] for event in cast(list[dict[str, Any]], result["events"])] == [
        "threshold_within",
        "sample_gap",
        "threshold_above",
        "sample_gap",
        "threshold_within",
    ]
    assert (
        json.loads(reader.analysis_report(body, start_ms=10))["source_sha256"]
        == reader.decode(body)["sha256"]
    )


def test_analysis_does_not_infer_steps_across_filtered_samples() -> None:
    body = recording([(0, 5, 0), (1, 200, 1), (2, 5, 2)])
    result = reader.analyze(body, max_code=5, lower_code=10)
    assert result["selected_count"] == 2
    waveform = cast(dict[str, object], result["waveform"])
    assert waveform["adjacent_pairs"] == 0
    assert waveform["maximum_step_code"] is None
    assert [event["kind"] for event in cast(list[dict[str, Any]], result["events"])] == [
        "threshold_below",
        "threshold_below",
    ]


def test_analysis_even_median_and_zero_variance() -> None:
    body = recording([(0, 100, 0), (1, 200, 1), (2, 200, 2), (3, 300, 3)])
    waveform = cast(dict[str, int], reader.analyze(body)["waveform"])
    assert waveform["median_code_numerator"] == 400
    assert waveform["median_code_denominator"] == 2
    assert waveform["variance_code_squared_numerator"] == 80000
    assert waveform["variance_code_squared_denominator"] == 16
    constant = recording([(0, 4095, 0), (1, 4095, 1)])
    constant_waveform = cast(dict[str, int], reader.analyze(constant)["waveform"])
    assert constant_waveform["variance_code_squared_numerator"] == 0


def test_analysis_empty_selection_and_interrupted_record() -> None:
    body = recording([(0, 0, 0)], state=2)
    result = reader.analyze(body, min_code=1)
    assert result["selected_count"] == 0
    assert result["waveform"] == {}
    assert result["events"] == [{"kind": "terminal_disconnected", "index": 0, "elapsed_ms": 0}]


@pytest.mark.parametrize(
    "settings",
    [
        {"lower_code": -1},
        {"upper_code": 4096},
        {"gap_ms": 0},
        {"start_ms": -1},
        {"end_ms": 63001},
        {"min_code": True},
        {"lower_code": 200, "upper_code": 100},
        {"min_code": 200, "max_code": 100},
        {"start_ms": 20, "end_ms": 10},
    ],
)
def test_invalid_analysis_options(settings: dict[str, int]) -> None:
    with pytest.raises(ValueError):
        reader.analyze(REFERENCE, **settings)


def test_regression_aligns_relative_ticks_and_applies_tolerance() -> None:
    baseline = recording([(0, 100, 100), (1, 200, 110), (2, 300, 120)])
    candidate = recording([(0, 101, 800), (1, 199, 810), (2, 300, 820)], identifier=2)
    failed = reader.regression(baseline, candidate)
    assert failed["same_relative_tick_grid"] is True
    assert failed["observed_max_abs_delta_code"] == 1
    assert failed["passed"] is False
    assert failed["failure_reasons"] == ["code_delta_exceeds_limit"]
    passed = reader.regression(baseline, candidate, max_abs_delta_code=1)
    assert passed["passed"] is True
    assert passed["failure_reasons"] == []
    assert [row["delta_code"] for row in cast(list[dict[str, Any]], passed["deltas"])] == [
        1,
        -1,
        0,
    ]
    assert json.loads(reader.regression_report(baseline, candidate, max_abs_delta_code=1)) == passed


def test_regression_rejects_misaligned_or_incomplete_capture() -> None:
    baseline = recording([(0, 100, 100), (1, 200, 110)])
    changed_grid = recording([(0, 100, 100), (1, 200, 111)])
    interrupted = recording([(0, 100, 100), (1, 200, 110)], state=2)
    assert reader.regression(baseline, changed_grid)["passed"] is False
    assert reader.regression(baseline, changed_grid)["deltas"] == []
    assert reader.regression(baseline, changed_grid)["failure_reasons"] == [
        "relative_tick_grid_mismatch"
    ]
    assert reader.regression(interrupted, interrupted)["both_complete"] is False
    assert reader.regression(interrupted, interrupted)["passed"] is False
    assert reader.regression(interrupted, interrupted)["failure_reasons"] == [
        "incomplete_recording"
    ]
    assert reader.regression(baseline, interrupted)["failure_reasons"] == [
        "terminal_status_mismatch",
        "incomplete_recording",
    ]
    shorter = recording([(0, 100, 100)])
    assert reader.regression(baseline, shorter)["failure_reasons"] == ["sample_count_mismatch"]
    with pytest.raises(ValueError):
        reader.regression(baseline, baseline, max_abs_delta_code=-1)


def test_cli_analysis_and_regression(tmp_path: Path, capsys: pytest.CaptureFixture[str]) -> None:
    source = tmp_path / "input.pad"
    source.write_bytes(REFERENCE)
    with patch.object(sys, "argv", ["report", str(source), "--analyze", "--upper-code", "2000"]):
        assert main() == 0
        result = json.loads(capsys.readouterr().out)
        assert result["type"] == "passive_analysis"
        assert [event["kind"] for event in result["events"]] == [
            "threshold_within",
            "threshold_above",
        ]
    with patch.object(sys, "argv", ["report", str(source), "--baseline", str(source)]):
        assert main() == 0
        assert json.loads(capsys.readouterr().out)["passed"] is True
    with patch.object(sys, "argv", ["report", str(source), "--min-code", "100"]):
        assert main() == 2
        result = capsys.readouterr()
        assert result.out == ""
        assert "require --analyze" in result.err
    assert source.read_bytes() == REFERENCE
