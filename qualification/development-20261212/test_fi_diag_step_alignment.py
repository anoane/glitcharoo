"""Pin the explicit one-sample SENSE-step comparison to saved wire evidence."""

from __future__ import annotations

import hashlib
from pathlib import Path

from board_a_host.fi_diag import (
    parse_transcript,
    report_json,
    transition_aligned_regression,
)

HERE = Path(__file__).parent
BASELINE = HERE / "physical-active-diag-sense-unsigned-fix-repeat.txt"
CANDIDATE = HERE / "physical-active-diag-sense-after-urs-b-crlf.txt"
REPORT = HERE / "physical-active-diag-transition-regression-py39.json"


def test_saved_step_alignment_matches_pinned_report() -> None:
    assert hashlib.sha256(BASELINE.read_bytes()).hexdigest() == (
        "ede365114383281a68f6d54a7e96d4ca7a0b292f57101815f7d8e21f14a12b67"
    )
    assert hashlib.sha256(CANDIDATE.read_bytes()).hexdigest() == (
        "df3e1b1e36f26404711af11d00b1a626f9488c281ddaf1cc5ba7723b40e56ae6"
    )
    baseline = parse_transcript(BASELINE.read_text(encoding="ascii"))
    candidate = parse_transcript(CANDIDATE.read_text(encoding="ascii"))
    result = transition_aligned_regression(
        baseline,
        candidate,
        max_transition_shift_samples=1,
        max_plateau_delta_code=4,
        max_tick_jitter_ms=0,
    )
    assert result["passed"] is True
    assert result["baseline_transition_index"] == 8
    assert result["candidate_transition_index"] == 9
    assert report_json(result) + "\n" == REPORT.read_text(encoding="ascii")
