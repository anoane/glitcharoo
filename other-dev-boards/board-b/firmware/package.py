"""Wrap the offline review BIN for the existing Board B resident loader."""

from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent


def main() -> None:
    sys.path.insert(0, str(HERE.parent))
    sys.path.insert(0, str(PROJECT))
    from mkimage import app_image
    from tools.tester_update import validate_image

    raw = (HERE / "build/weact_stm32g474ceu6_target_sim_dev-review.bin").read_bytes()
    wrapped = app_image(raw)
    if not validate_image(wrapped):
        raise SystemExit("resident-loader image validation failed")
    target = HERE / "build/weact_stm32g474ceu6_target_sim_dev-app.bin"
    target.write_bytes(wrapped)
    print(f"wrapped {len(raw)} raw bytes into {len(wrapped)} validated app bytes")


if __name__ == "__main__":
    main()
