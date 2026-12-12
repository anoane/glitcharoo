"""Install the exact reviewed Board B UART parser image through the Pico 2.

This command intentionally has no image or port override. Board A must be
off, Board B must be passive, and the identified Pico 2 must expose the
development loader profile. The resident loader verifies every write and
the complete image CRC before starting the application.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path
from typing import Any, Optional

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "other-dev-boards" / "board-b" / "tools"
IMAGE = Path(__file__).with_name("board-b-uart-crlf-candidate.bin")
IMAGE_SHA256 = "a7e46f3be8bef9d2933e1f22393f67e53ae1b289fa256d1e833c8a7b3fac6c85"
PORT = "/dev/cu.usbmodem12401"


def reviewed_image() -> bytes:
    """Reject any image different from the pinned loader-valid build."""
    if str(TOOLS) not in sys.path:
        sys.path.insert(0, str(TOOLS))
    import tester_update

    image = IMAGE.read_bytes()
    tester_update.validate_reviewed_image(image, IMAGE_SHA256)
    return image


def run(output: Path) -> int:
    """Run one bounded update and retain transport evidence on either result."""
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    report: dict[str, Any] = {
        "kind": "identified_board_b_uart_crlf_resident_loader_update",
        "image": str(IMAGE),
        "image_sha256_expected": IMAGE_SHA256,
        "pico_serial_expected": "B182FB16D12053F4",
        "port": PORT,
        "passed": False,
        "progress": [],
    }
    client: Optional[Any] = None  # noqa: UP045 - Python 3.9 syntax
    try:
        image = reviewed_image()
        report["image_bytes"] = len(image)
        report["image_sha256_actual"] = hashlib.sha256(image).hexdigest()
        import tester_update

        tester_update.require_pico_port(PORT)
        from board_a_host.live import Client

        client = Client(PORT, timeout_s=5.0)

        def record(*parts: object) -> None:
            line = " ".join(str(part) for part in parts)
            report["progress"].append(line)
            print(line, flush=True)

        report["running_identity"] = tester_update.update(
            client, image, report=record, expected_sha256=IMAGE_SHA256
        )
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve exact loader failure
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            report["pico_hello"] = client.hello
            try:
                client.close()
            except Exception as error:  # noqa: BLE001 - retain cleanup failure
                report["close_error"] = type(error).__name__ + ": " + str(error)
                report["passed"] = False
            report["pico_raw_hex"] = bytes(client.rx).hex()
            report["pico_transmissions"] = client.tx
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in ("passed", "error", "close_error", "running_identity")
                },
                sort_keys=True,
            ),
            flush=True,
        )
    return 0 if report["passed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    return run(args.output)


if __name__ == "__main__":
    raise SystemExit(main())
