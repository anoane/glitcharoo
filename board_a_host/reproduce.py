#!/usr/bin/env python3
"""Run Board A host tests and optional historical offline suites."""

import argparse
import os
import subprocess  # nosec B404
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
archive_root = root.parent / "hrtim-demotest-v6.1-laboratory" / "hrtim-demotest-v2-copy"
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--preserved", action="store_true")
a = p.parse_args()
env = dict(
    os.environ,
    PYTHONDONTWRITEBYTECODE="1",
    ASAN_OPTIONS=os.environ.get("ASAN_OPTIONS", "detect_leaks=0"),
)
commands = [
    (
        [
            sys.executable,
            "-m",
            "unittest",
            "discover",
            "-s",
            "board_a_host/tests",
            "-v",
        ],
        root,
    )
]
if a.preserved:
    commands += [
        ([sys.executable, "rd_v60/reproduce_baseline.py"], archive_root),
        (
            [sys.executable, "-m", "unittest", "discover", "-s", "tests", "-v"],
            archive_root / "rd_v60",
        ),
    ]
failed = False
for command, cwd in commands:
    # Commands contain only this interpreter and fixed local test entry points.
    result = subprocess.run(command, cwd=cwd, env=env, check=False)  # nosec B603
    failed |= bool(result.returncode)
raise SystemExit(1 if failed else 0)
