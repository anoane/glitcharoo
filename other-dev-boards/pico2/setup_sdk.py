#!/usr/bin/env python3
"""Fetch pinned source dependencies with fixed Git argv and no shell.

This utility never flashes or contacts a board.
"""

import argparse
import pathlib
import subprocess  # nosec B404

SDK_COMMIT = "079c6f39023649b154152db30f1d781e884879bc"
TINYUSB_COMMIT = "86ad6e56c1700e85f1c5678607a762cfe3aa2f47"


def run(*args):
    return subprocess.check_output(args, text=True).strip()  # nosec B603


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=pathlib.Path)
    a = parser.parse_args()
    root = a.destination.resolve()
    if root.exists():
        raise SystemExit(
            "Choose a new destination; existing sources are never overwritten."
        )
    run(
        "git",
        "clone",
        "--branch",
        "2.3.1",
        "--depth",
        "1",
        "https://github.com/raspberrypi/pico-sdk.git",
        str(root),
    )
    if run("git", "-C", str(root), "rev-parse", "HEAD") != SDK_COMMIT:
        raise SystemExit("SDK tag does not match the reviewed immutable commit.")
    run(
        "git",
        "-C",
        str(root),
        "submodule",
        "update",
        "--init",
        "--depth",
        "1",
        "lib/tinyusb",
    )
    if (
        run("git", "-C", str(root / "lib/tinyusb"), "rev-parse", "HEAD")
        != TINYUSB_COMMIT
    ):
        raise SystemExit("TinyUSB revision mismatch.")
    print(root)


if __name__ == "__main__":
    main()
