"""Read exact three-board identities and off states before a RAM campaign update."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any, Optional

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
PROFILES = {
    "A": "weact_stm32g474ceu6_fi_dev",
    "B": "weact_stm32g474ceu6_target_sim_dev",
}


def parsed(payload: dict[str, Any], device: str) -> dict[str, Any]:
    if payload.get("device") != device:
        raise ValueError("unexpected UART device")
    fields = uart_line(unwrap_uart(payload))
    if fields.get("kind") != "OK":
        raise ValueError("UART command rejected: " + str(fields))
    return fields


def check_status(device: str, fields: dict[str, Any]) -> None:
    required: dict[str, Any] = (
        {
            "armed": 0,
            "out": 0,
            "dac_on": 0,
            "flt": 0,
            "pa9": 1,
            "pa10": 1,
            "prot_state": 1,
            "unwired": 0,
        }
        if device == "A"
        else {
            "out": "Z",
            "dacs": "-1",
            "dacg": "-1",
            "passive": 1,
            "source_lease_active": 0,
            "target_sim": 0,
            "acq_busy": 0,
        }
    )
    if any(fields.get(key) != value for key, value in required.items()):
        raise ValueError(device + " not off/passive: " + str(fields))


def run(output: Path, download_ram: bool = False) -> int:
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    report: dict[str, Any] = {
        "kind": "physical_ram_campaign_preflight",
        "passed": False,
    }
    client: Optional[Client] = None  # noqa: UP045 - Python 3.9 syntax
    try:
        ports = [port for port in list_ports.comports() if port.device == PORT]
        if (
            len(ports) != 1
            or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
        ):
            raise ValueError("exact Pico 2 identity is unavailable")
        report["pico_id"] = PICO_ID
        client = Client(PORT, timeout_s=5.0)
        report["hello"] = client.discover()
        if any(
            report["hello"].get(device.lower() + "_profile") != profile
            for device, profile in PROFILES.items()
        ):
            raise ValueError("unexpected Pico target profiles")
        for device, profile in PROFILES.items():
            session, identity = client.open(device)
            identity_fields = parsed(identity, device)
            if identity_fields.get("ext") != profile:
                raise ValueError("unexpected " + device + " identity")
            report["identity_" + device.lower()] = identity_fields
            status = parsed(client.request(session, "query", query="status"), device)
            check_status(device, status)
            report["status_" + device.lower()] = status
            if device == "A":
                flash = parsed(client.request(session, "a_flash_status"), device)
                if flash.get("status") != 0:
                    raise ValueError("flash journal status is not clean")
                report["flash"] = flash
                campaign = parsed(client.request(session, "a_campaign_status"), device)
                report["campaign"] = campaign
                if download_ram:
                    count = campaign.get("log_used")
                    if (
                        campaign.get("log_volatile") != 1
                        or type(count) is not int
                        or not 1 <= count <= 128
                    ):
                        raise ValueError("no bounded volatile RAM log to download")
                    records = [
                        parsed(
                            client.request(session, "a_campaign_log", index=index),
                            device,
                        )
                        for index in range(count)
                    ]
                    if any(
                        record.get("seq") != index
                        for index, record in enumerate(records)
                    ):
                        raise ValueError("volatile RAM log sequence gap")
                    report["ram_records"] = records
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve exact preflight failure
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            client.close()
            report["pico_raw_hex"] = bytes(client.rx).hex()
            report["pico_transmissions"] = client.tx
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {key: report.get(key) for key in ("passed", "error", "flash")},
                sort_keys=True,
            )
        )
    return 0 if report["passed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--download-ram", action="store_true")
    args = parser.parse_args()
    return run(args.output, download_ram=args.download_ram)


if __name__ == "__main__":
    raise SystemExit(main())
