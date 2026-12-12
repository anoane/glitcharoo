"""FI_DIAG wire integrity, bounded analysis and regression behavior."""

from __future__ import annotations

import copy
import json
import zlib

import pytest

from board_a_host.fi_diag import (
    InvalidDiagnostic,
    analyze,
    canonical_bytes,
    decode,
    parse_transcript,
    regression,
    report_json,
    transition_aligned_regression,
)
from board_a_host.fi_diag_report import main, read_transcript


def transcript(
    codes: tuple[int, ...] = (0, 100, 201, 200, 4095, 200, 100, 0, 201),
    *,
    state: str = "complete",
    interval_ms: int = 10,
    tick_start: int = 100,
    ticks: tuple[int, ...] | None = None,
) -> str:
    expected = len(codes) if state == "complete" else 9
    if ticks is None:
        ticks = tuple(
            (tick_start + index * interval_ms) & 0xFFFFFFFF
            for index in range(len(codes))
        )
    assert len(ticks) == len(codes)
    capture = {
        "id": 7,
        "interval_ms": interval_ms,
        "expected": expected,
        "low_code": 100,
        "high_code": 200,
        "count": len(codes),
        "state": state,
        "samples": [
            {
                "index": index,
                "code": code,
                "tick_ms": ticks[index],
            }
            for index, code in enumerate(codes)
        ],
    }
    crc = zlib.crc32(canonical_bytes(capture))
    below = sum(code < 100 for code in codes)
    above = sum(code > 200 for code in codes)
    status = (
        f"OK diag=status configured=1 id=7 state={state} count={len(codes)} "
        f"expected={expected} interval_ms={interval_ms} low_code=100 high_code=200 "
        f"below={below} above={above} crc={crc} armed=0 out=0"
    )
    lines = [status]
    for page in range((len(codes) + 7) // 8):
        first = page * 8
        data = ",".join(
            f"{code}:{ticks[index]}"
            for index, code in enumerate(codes[first : first + 8], first)
        )
        lines.append(
            f"OK diag=page id=7 state={state} page={page} first={first} "
            f"n={len(codes[first : first + 8])} total={len(codes)} crc={crc} d={data}"
        )
    return "\n".join(lines) + "\n"


def test_complete_capture_zero_is_valid_and_cross_page_crc() -> None:
    capture = parse_transcript(transcript())
    assert capture["count"] == 9
    assert capture["samples"][0]["code"] == 0
    assert capture["samples"][8]["elapsed_ms"] == 80
    assert capture["below"] == 2
    assert capture["above"] == 3
    assert len(capture["sha256"]) == 64


def test_tick_wrap_and_cancelled_partial_are_retained() -> None:
    capture = parse_transcript(
        transcript((0, 100), state="cancelled", tick_start=0xFFFFFFFE)
    )
    assert capture["samples"][1]["tick_ms"] == 8
    assert capture["samples"][1]["elapsed_ms"] == 10
    assert analyze(capture)["events"][-1]["kind"] == "terminal_cancelled"


def test_crc_valid_but_off_schedule_tick_is_rejected() -> None:
    with pytest.raises(InvalidDiagnostic, match="configured interval"):
        parse_transcript(transcript((0, 100), state="cancelled", ticks=(100, 120)))
    capture = parse_transcript(
        transcript((0, 100), state="cancelled", ticks=(100, 111))
    )
    assert capture["samples"][1]["elapsed_ms"] == 11


@pytest.mark.parametrize(
    "alter",
    [
        lambda lines: lines[:1],
        lambda lines: [lines[0], lines[2], lines[1]],
        lambda lines: [lines[0].replace("armed=0", "armed=1"), *lines[1:]],
        lambda lines: [lines[0].replace("below=2", "below=3"), *lines[1:]],
        lambda lines: [lines[0].replace("state=complete", "state=running"), *lines[1:]],
        lambda lines: [lines[0], lines[1].replace("0:100", "1:100"), lines[2]],
        lambda lines: [lines[0], lines[1].replace("page=0", "page=1"), lines[2]],
        lambda lines: [lines[0], lines[1], lines[2].replace("crc=", "crc=0")],
        lambda lines: [lines[0].replace("count=9", "count=10"), *lines[1:]],
        lambda lines: [lines[0] + " crc=1", *lines[1:]],
    ],
)
def test_malformed_transcripts_fail_closed(alter) -> None:
    lines = transcript().splitlines()
    with pytest.raises(InvalidDiagnostic):
        decode(alter(lines)[0], alter(lines)[1:])


def test_analysis_filters_events_and_exact_integer_waveform() -> None:
    capture = parse_transcript(transcript())
    result = analyze(
        capture, start_ms=10, end_ms=60, min_code=100, max_code=201, gap_ms=15
    )
    assert result["selected_count"] == 5
    assert result["waveform"]["maximum_code"] == 201
    assert result["waveform"]["minimum_code"] == 100
    assert result["waveform"]["peak_to_peak_code"] == 101
    assert result["waveform"]["mean_code_numerator"] == 801
    assert [event["kind"] for event in result["events"]] == [
        "threshold_within",
        "threshold_above",
        "threshold_within",
        "threshold_within",
    ]
    assert result["selected_samples"][0]["elapsed_ms"] == 10
    assert result["resolution_note"].startswith("Transitions are known only")
    assert json.loads(report_json(result))["source_sha256"] == capture["sha256"]


def test_analysis_rejects_bad_filter_bounds() -> None:
    capture = parse_transcript(transcript())
    for settings in (
        {"start_ms": -1},
        {"end_ms": True},
        {"min_code": 300, "max_code": 200},
        {"gap_ms": 0},
    ):
        with pytest.raises(ValueError):
            analyze(capture, **settings)


def test_regression_requires_complete_matching_configuration_and_bounded_deltas() -> (
    None
):
    baseline = parse_transcript(transcript())
    close = parse_transcript(transcript((0, 100, 202, 200, 4095, 200, 100, 0, 201)))
    result = regression(baseline, close, max_abs_delta_code=1)
    assert result["passed"] is True
    assert result["observed_max_abs_delta_code"] == 1
    assert regression(baseline, close)["failure_reasons"] == [
        "code_delta_exceeds_limit"
    ]
    shifted = parse_transcript(transcript(tick_start=500))
    assert regression(baseline, shifted)["passed"] is True
    incomplete = parse_transcript(transcript((0, 100), state="stale"))
    assert "incomplete_recording" in regression(baseline, incomplete)["failure_reasons"]
    changed = copy.deepcopy(baseline)
    changed["high_code"] = 201
    assert "configuration_mismatch" in regression(baseline, changed)["failure_reasons"]


def test_cli_analysis_and_regression_and_symlink_rejection(tmp_path, capsys) -> None:
    source = tmp_path / "source.txt"
    source.write_text(transcript(), encoding="ascii")
    assert main([str(source), "--start-ms", "10", "--end-ms", "50"]) == 0
    analysis = json.loads(capsys.readouterr().out)
    assert analysis["selected_count"] == 5
    assert main([str(source), "--baseline", str(source)]) == 0
    assert json.loads(capsys.readouterr().out)["passed"] is True
    linked = tmp_path / "linked.txt"
    linked.symlink_to(source)
    with pytest.raises(InvalidDiagnostic):
        read_transcript(linked)


def test_transition_alignment_checks_every_plateau_sample() -> None:
    baseline = parse_transcript(transcript((50, 51, 50, 51, 250, 251, 250, 251)))
    shifted = parse_transcript(transcript((50, 51, 50, 51, 50, 250, 251, 250)))
    assert regression(baseline, shifted, max_abs_delta_code=2)["passed"] is False
    result = transition_aligned_regression(
        baseline,
        shifted,
        max_transition_shift_samples=1,
        max_plateau_delta_code=2,
    )
    assert result["passed"] is True
    assert result["transition_direction"] == "rising"
    assert result["baseline_transition_index"] == 4
    assert result["candidate_transition_index"] == 5
    assert result["transition_shift_samples"] == 1
    assert len(result["deltas"]) == 7
    assert len(result["unmatched_plateau_samples"]) == 2
    assert result["observed_max_plateau_delta_code"] <= 2
    assert result["observed_max_tick_jitter_ms"] == 0
    assert transition_aligned_regression(baseline, shifted, max_plateau_delta_code=2)[
        "failure_reasons"
    ] == ["transition_shift_exceeds_limit"]


def test_transition_alignment_rejects_noise_and_mismatched_direction() -> None:
    baseline = parse_transcript(transcript((50, 51, 50, 51, 250, 251, 250, 251)))
    extra_outlier = parse_transcript(transcript((50, 51, 50, 51, 90, 250, 251, 250)))
    assert (
        "plateau_code_delta_exceeds_limit"
        in transition_aligned_regression(
            baseline,
            extra_outlier,
            max_transition_shift_samples=1,
            max_plateau_delta_code=2,
        )["failure_reasons"]
    )
    for codes in (
        (50, 51, 50, 51, 150, 250, 251, 250),
        (50, 51, 50, 250, 50, 250, 251, 250),
        (50, 51, 50, 51, 50, 51, 50, 51),
    ):
        candidate = parse_transcript(transcript(codes))
        result = transition_aligned_regression(
            baseline,
            candidate,
            max_transition_shift_samples=1,
            max_plateau_delta_code=2,
        )
        assert result["passed"] is False
        assert result["failure_reasons"]
    falling = parse_transcript(transcript((250, 251, 250, 251, 50, 51, 50, 51)))
    assert (
        "transition_direction_mismatch"
        in transition_aligned_regression(baseline, falling)["failure_reasons"]
    )


def test_transition_alignment_requires_bounded_code_and_clock() -> None:
    baseline = parse_transcript(transcript((50, 51, 50, 51, 250, 251, 250, 251)))
    shifted = parse_transcript(
        transcript(
            (50, 51, 50, 51, 50, 270, 251, 250),
            ticks=(100, 110, 120, 130, 140, 151, 161, 171),
        )
    )
    result = transition_aligned_regression(
        baseline,
        shifted,
        max_transition_shift_samples=1,
        max_plateau_delta_code=2,
    )
    assert result["passed"] is False
    assert "plateau_code_delta_exceeds_limit" in result["failure_reasons"]
    assert "tick_jitter_exceeds_limit" in result["failure_reasons"]
    assert result["observed_max_tick_jitter_ms"] == 1
    for options in (
        {"max_transition_shift_samples": True},
        {"max_transition_shift_samples": 27},
        {"max_plateau_delta_code": -1},
        {"max_tick_jitter_ms": 101},
    ):
        with pytest.raises(ValueError):
            transition_aligned_regression(baseline, shifted, **options)


def test_transition_aligned_cli_is_explicit(tmp_path, capsys) -> None:
    baseline = tmp_path / "baseline.txt"
    candidate = tmp_path / "candidate.txt"
    baseline.write_text(transcript((50, 51, 50, 51, 250, 251, 250, 251)))
    candidate.write_text(transcript((50, 51, 50, 51, 50, 250, 251, 250)))
    assert (
        main(
            [
                str(candidate),
                "--baseline",
                str(baseline),
                "--transition-aligned",
                "--max-transition-shift-samples",
                "1",
                "--max-plateau-delta-code",
                "2",
            ]
        )
        == 0
    )
    assert json.loads(capsys.readouterr().out)["passed"] is True
    with pytest.raises(SystemExit):
        main([str(candidate), "--max-transition-shift-samples", "1"])
    with pytest.raises(SystemExit):
        main(
            [
                str(candidate),
                "--baseline",
                str(baseline),
                "--max-plateau-delta-code",
                "2",
            ]
        )
    with pytest.raises(SystemExit):
        main(
            [
                str(candidate),
                "--baseline",
                str(baseline),
                "--transition-aligned",
                "--max-abs-delta-code",
                "0",
            ]
        )
