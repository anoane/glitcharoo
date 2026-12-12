"""Read exact Pico and Board A identities and off state before a shape flash.

This opens Board A read-only and records Board B's observer availability. It
does not configure, flash, or start either board.
"""

from __future__ import annotations

# ruff: noqa: UP045 - Optional annotations also parse on Python 3.9.
import argparse
import json
from pathlib import Path
from typing import Any, Optional

from serial.tools import list_ports

from board_a_host import us_campaign
from board_a_host.live import Client

PICO_PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
A_PROFILE = "weact_stm32g474ceu6_fi_dev"


def expect(actual: dict[str, Any], expected: dict[str, Any], label: str) -> None:
    wrong = {
        key: (actual.get(key), value)
        for key, value in expected.items()
        if actual.get(key) != value
    }
    if wrong:
        raise ValueError(label + " mismatch: " + str(wrong))


def run(output: Path) -> int:
    if output.exists():
        raise FileExistsError(str(output))
    report: dict[str, Any] = {
        "kind": "physical_shape_grid_a_only_preflash",
        "passed": False,
        "board_b_observer_available": False,
    }
    client: Optional[Client] = None
    try:
        ports = [port for port in list_ports.comports() if port.device == PICO_PORT]
        if (
            len(ports) != 1
            or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
        ):
            raise ValueError("exact Pico 2 W USB identity is unavailable")
        report["pico_id"] = PICO_ID
        client = Client(PICO_PORT, timeout_s=5.0)
        hello = client.discover()
        expect(hello, {"a_profile": A_PROFILE}, "Pico profile")
        report["hello"] = hello
        session, identity = client.open("A")
        identity_fields = us_campaign._parsed(identity, "A")
        expect(
            identity_fields,
            {
                "fw": "dutbus",
                "ver": 3,
                "baud": 921600,
                "ext": A_PROFILE,
                "profile": "connected_hrtim",
                "hclk": 170000000,
            },
            "Board A identity",
        )
        report["identity_a"] = identity_fields

        def call(operation: str, **params: Any) -> dict[str, Any]:
            lease = client.request(session, "keepalive")
            expect(lease, {"ok": True, "lease_ms": 5000}, "Pico session lease")
            return us_campaign._parsed(
                client.request(session, operation, **params), "A"
            )

        status = call("query", query="status")
        us_campaign._safe(status)
        report["status_a"] = status
        us = call("a_us_status")
        expect(
            us,
            {"mode": "tim3_pwm_unwired_dev", "active": 0, "applied": 0},
            "TIM3",
        )
        report["us_a"] = us
        campaign = call("a_campaign_status")
        if campaign.get("state") not in (0, 3, 4, 5, 6):
            raise ValueError("Board A campaign is active: " + str(campaign))
        report["campaign_a"] = campaign
        flash = call("a_flash_status")
        expect(
            flash,
            {"status": 0, "used": 2028, "free": 20, "next_seq": 2028},
            "flash journal",
        )
        report["flash_a"] = flash
        try:
            _b_session, b_identity = client.open("B")
            report["identity_b"] = us_campaign._parsed(b_identity, "B")
            report["board_b_observer_available"] = True
            client.close_session("B")
        except (OSError, ValueError, TimeoutError) as error:
            report["board_b_error"] = type(error).__name__ + ": " + str(error)
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve exact preflight failure
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            try:
                client.close()
            except (OSError, ValueError, TimeoutError) as error:
                report["close_error"] = type(error).__name__ + ": " + str(error)
            report["pico_raw_hex"] = bytes(client.rx).hex()
            report["pico_transmissions"] = client.tx
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in (
                        "passed",
                        "error",
                        "board_b_observer_available",
                        "board_b_error",
                    )
                },
                sort_keys=True,
            )
        )
    return 0 if report["passed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    return run(args.output)


if __name__ == "__main__":
    raise SystemExit(main())
