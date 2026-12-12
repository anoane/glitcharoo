"""Offline CLI for verified Board A FI_DIAG UART transcripts."""

from __future__ import annotations

import argparse
import os
import stat
from collections.abc import Sequence
from pathlib import Path

from .fi_diag import (
    MAX_TRANSCRIPT,
    InvalidDiagnostic,
    analyze,
    parse_transcript,
    regression,
    report_json,
    transition_aligned_regression,
)


def read_transcript(path: Path) -> str:
    """Read a bounded regular file once, without following a symbolic link."""
    before = path.lstat()
    if not stat.S_ISREG(before.st_mode) or before.st_size > MAX_TRANSCRIPT:
        raise InvalidDiagnostic("expected a bounded regular transcript")
    descriptor = os.open(path, os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW)
    try:
        active = os.fstat(descriptor)
        if not stat.S_ISREG(active.st_mode) or not os.path.samestat(before, active):
            raise InvalidDiagnostic("transcript replaced before read")
        data = os.read(descriptor, MAX_TRANSCRIPT + 1)
        after = os.fstat(descriptor)
        if (
            len(data) != before.st_size
            or after.st_size != before.st_size
            or before.st_mtime_ns != after.st_mtime_ns
            or before.st_ctime_ns != after.st_ctime_ns
        ):
            raise InvalidDiagnostic("transcript changed during read")
        try:
            return data.decode("ascii")
        except UnicodeDecodeError as error:
            raise InvalidDiagnostic("transcript is not ASCII") from error
    finally:
        os.close(descriptor)


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "transcript",
        type=Path,
        help="terminal FI_DIAG? line followed by ordered FI_DIAG_PAGE replies",
    )
    parser.add_argument(
        "--baseline", type=Path, help="compare complete capture against this transcript"
    )
    parser.add_argument("--max-abs-delta-code", type=int)
    parser.add_argument("--max-tick-jitter-ms", type=int)
    parser.add_argument("--transition-aligned", action="store_true")
    parser.add_argument("--max-transition-shift-samples", type=int)
    parser.add_argument("--max-plateau-delta-code", type=int)
    parser.add_argument("--start-ms", type=int)
    parser.add_argument("--end-ms", type=int)
    parser.add_argument("--min-code", type=int)
    parser.add_argument("--max-code", type=int)
    parser.add_argument("--gap-ms", type=int)
    args = parser.parse_args(argv)
    capture = parse_transcript(read_transcript(args.transcript))
    if args.baseline is not None:
        if any(
            value is not None
            for value in (
                args.start_ms,
                args.end_ms,
                args.min_code,
                args.max_code,
                args.gap_ms,
            )
        ):
            parser.error("recording filters cannot be combined with --baseline")
        baseline = parse_transcript(read_transcript(args.baseline))
        if args.transition_aligned:
            if args.max_abs_delta_code is not None:
                parser.error(
                    "exact-index code limit cannot be combined with transition alignment"
                )
            result = transition_aligned_regression(
                baseline,
                capture,
                max_transition_shift_samples=(
                    args.max_transition_shift_samples
                    if args.max_transition_shift_samples is not None
                    else 0
                ),
                max_plateau_delta_code=(
                    args.max_plateau_delta_code
                    if args.max_plateau_delta_code is not None
                    else 0
                ),
                max_tick_jitter_ms=(
                    args.max_tick_jitter_ms
                    if args.max_tick_jitter_ms is not None
                    else 0
                ),
            )
        else:
            if (
                args.max_transition_shift_samples is not None
                or args.max_plateau_delta_code is not None
            ):
                parser.error("transition alignment limits require --transition-aligned")
            result = regression(
                baseline,
                capture,
                max_abs_delta_code=(
                    args.max_abs_delta_code
                    if args.max_abs_delta_code is not None
                    else 0
                ),
                max_tick_jitter_ms=(
                    args.max_tick_jitter_ms
                    if args.max_tick_jitter_ms is not None
                    else 0
                ),
            )
    else:
        if (
            args.max_abs_delta_code is not None
            or args.max_tick_jitter_ms is not None
            or args.transition_aligned
            or args.max_transition_shift_samples is not None
            or args.max_plateau_delta_code is not None
        ):
            parser.error("regression limits require --baseline")
        result = analyze(
            capture,
            start_ms=args.start_ms,
            end_ms=args.end_ms,
            min_code=args.min_code,
            max_code=args.max_code,
            gap_ms=args.gap_ms,
        )
    print(report_json(result))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
