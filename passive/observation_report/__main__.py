"""Command-line entry point for P1 recordings on POSIX hosts."""

import argparse
import sys
from pathlib import Path

from . import analysis_report, read_recording, regression_report, report


def main() -> int:
    """Print a validated report or a diagnostic on stderr."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recording", type=Path)
    operation = parser.add_mutually_exclusive_group()
    operation.add_argument("--analyze", action="store_true", help="summarize historical samples")
    operation.add_argument("--baseline", type=Path, help="compare against this recording")
    parser.add_argument("--lower-code", type=int, help="log samples entering below this code")
    parser.add_argument("--upper-code", type=int, help="log samples entering above this code")
    parser.add_argument("--gap-ms", type=int, help="log adjacent sample intervals above this value")
    parser.add_argument("--start-ms", type=int, help="first relative millisecond to include")
    parser.add_argument("--end-ms", type=int, help="last relative millisecond to include")
    parser.add_argument("--min-code", type=int, help="minimum included ADC code")
    parser.add_argument("--max-code", type=int, help="maximum included ADC code")
    parser.add_argument("--max-abs-delta-code", type=int, help="regression tolerance in codes")
    args = parser.parse_args()
    analysis_options = {
        "lower_code": args.lower_code,
        "upper_code": args.upper_code,
        "gap_ms": args.gap_ms,
        "start_ms": args.start_ms,
        "end_ms": args.end_ms,
        "min_code": args.min_code,
        "max_code": args.max_code,
    }
    try:
        if args.baseline is not None:
            if any(value is not None for value in analysis_options.values()):
                raise ValueError("analysis settings require --analyze")
            result = regression_report(
                read_recording(args.baseline),
                read_recording(args.recording),
                max_abs_delta_code=args.max_abs_delta_code or 0,
            )
        elif args.analyze:
            if args.max_abs_delta_code is not None:
                raise ValueError("regression tolerance requires --baseline")
            result = analysis_report(read_recording(args.recording), **analysis_options)
        else:
            if any(value is not None for value in analysis_options.values()):
                raise ValueError("analysis settings require --analyze")
            if args.max_abs_delta_code is not None:
                raise ValueError("regression tolerance requires --baseline")
            result = report(read_recording(args.recording))
    except (OSError, ValueError) as error:
        print(f"Cannot read recording: {error}", file=sys.stderr)
        return 2
    print(result)
    return 0


if __name__ == "__main__":
    sys.exit(main())
