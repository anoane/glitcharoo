"""Exercise disarmed Board A SENSE recording with a Board B voltage step.

This targetless test uses Board B's DAC as a slow SENSE stimulus. It does not
measure a target regulator rail or qualify fault-injection output timing.
"""

from __future__ import annotations

import argparse
import json
import time
from pathlib import Path
from typing import Any

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"


def parsed(payload: dict[str, Any], device: str) -> dict[str, Any]:
    if payload.get("device") != device:
        raise ValueError("unexpected UART device")
    fields = uart_line(unwrap_uart(payload))
    if fields.get("kind") != "OK":
        raise ValueError("UART command rejected: " + str(fields))
    return fields


def safe_a(fields: dict[str, Any]) -> None:
    expected = {
        "armed": 0,
        "out": 0,
        "dac_on": 0,
        "flt": 0,
        "pa9": 1,
        "pa10": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    if any(fields.get(key) != value for key, value in expected.items()):
        raise ValueError("Board A output not safely off: " + str(fields))


def safe_b(fields: dict[str, Any]) -> None:
    expected = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "passive": 1,
        "source_lease_active": 0,
        "target_sim": 0,
        "acq_busy": 0,
    }
    if any(fields.get(key) != value for key, value in expected.items()):
        raise ValueError("Board B not passive: " + str(fields))


def run(output: Path) -> int:
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    transcript_path = output.with_suffix(".txt")
    if transcript_path.exists():
        raise ValueError("transcript file already exists: " + str(transcript_path))
    ports = [port for port in list_ports.comports() if port.device == PORT]
    if (
        len(ports) != 1
        or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
    ):
        raise ValueError("identified Pico 2 is unavailable")

    report: dict[str, Any] = {
        "kind": "active_image_disarmed_sense_diagnostic",
        "passed": False,
        "pico_serial": PICO_ID[2],
        "stimulus": {"low_mv": 800, "high_mv": 1400},
        "operations": [],
        "limits": (
            "Board B DAC drives a wired SENSE input while Board A remains "
            "disarmed. ADC codes and millisecond ticks are uncalibrated; "
            "this does not measure a target rail or validate injection."
        ),
    }
    client = Client(PORT, timeout_s=5.0)
    sessions: dict[str, Any] = {}
    b_source_started = False
    try:
        hello = client.discover()
        report["hello"] = hello
        if hello.get("a_profile") != A_PROFILE or hello.get("b_profile") != B_PROFILE:
            raise ValueError("unexpected Pico profile")
        for device, profile in (("A", A_PROFILE), ("B", B_PROFILE)):
            session, identity = client.open(device)
            sessions[device] = session
            fields = parsed(identity, device)
            report["identity_" + device.lower()] = fields
            if fields.get("ext") != profile:
                raise ValueError("unexpected " + device + " identity")

        def call(device: str, operation: str, **params: Any) -> dict[str, Any]:
            payload = client.request(sessions[device], operation, **params)
            fields = parsed(payload, device)
            report["operations"].append(
                {
                    "device": device,
                    "operation": operation,
                    "params": params,
                    "pico_us": payload["pico_us"],
                    "uart_hex": payload["uart_hex"],
                    "reply": fields,
                }
            )
            return fields

        safe_a(call("A", "query", query="status"))
        safe_b(call("B", "query", query="status"))
        before = call("A", "a_flash_status")
        report["flash_before"] = before
        if before.get("status") != 0:
            raise ValueError("Board A journal status is not clean")

        configured = call(
            "A", "a_diag_config", interval_ms=40, count=32, low_code=600, high_code=800
        )
        if (
            configured.get("diag") != "cfg"
            or configured.get("channel") != "SENSE"
            or configured.get("expected") != 32
        ):
            raise ValueError("diagnostic configuration was not accepted")
        b_source_started = True
        if call("B", "source_lease", lease_ms=6000).get("source_lease_active") != 1:
            raise ValueError("Board B source lease was not accepted")
        low_stimulus = call("B", "dac_s", millivolts=800)
        if low_stimulus.get("dac") != "S" or low_stimulus.get("mv") != 800:
            raise ValueError("Board B low SENSE stimulus was not accepted")
        safe_a(call("A", "query", query="status"))
        started = call("A", "a_diag_start")
        if (
            started.get("diag") != "start"
            or started.get("state") != "running"
            or started.get("count") != 0
            or started.get("expected") != 32
        ):
            raise ValueError("Board A diagnostic did not start")
        report["start"] = started
        safe_a(call("A", "query", query="status"))
        time.sleep(0.25)
        high_stimulus = call("B", "dac_s", millivolts=1400)
        if high_stimulus.get("dac") != "S" or high_stimulus.get("mv") != 1400:
            raise ValueError("Board B high SENSE stimulus was not accepted")

        # UART status replies can occupy the Board A main loop for multiple
        # milliseconds. Let its finite recorder finish without host polling.
        time.sleep(1.15)
        deadline = time.monotonic() + 3.0
        terminal = None
        while time.monotonic() < deadline:
            status = call("A", "a_diag_status")
            if status.get("state") != "running":
                terminal = status
                break
            time.sleep(0.04)
        report["terminal"] = terminal
        if (
            terminal is None
            or terminal.get("state") != "complete"
            or terminal.get("count") != 32
            or terminal.get("expected") != 32
            or terminal.get("armed") != 0
            or terminal.get("out") != 0
            or terminal.get("below", 0) < 2
            or terminal.get("above", 0) < 2
        ):
            raise ValueError("Board A did not record both SENSE levels safely")
        pages = [call("A", "a_diag_page", page=page) for page in range(4)]
        report["pages"] = pages
        if any(
            page.get("diag") != "page"
            or page.get("id") != terminal["id"]
            or page.get("state") != "complete"
            or page.get("page") != index
            or page.get("first") != index * 8
            or page.get("n") != 8
            or page.get("total") != 32
            or page.get("crc") != terminal["crc"]
            for index, page in enumerate(pages)
        ):
            raise ValueError("diagnostic page sequence failed")
        diagnostic_replies = [
            operation
            for operation in report["operations"]
            if operation["operation"] in ("a_diag_status", "a_diag_page")
        ]
        transcript_replies = diagnostic_replies[-5:]
        if [item["operation"] for item in transcript_replies] != ["a_diag_status"] + [
            "a_diag_page"
        ] * 4:
            raise ValueError("terminal diagnostic transcript is incomplete")
        report["diag_transcript"] = "".join(
            bytes.fromhex(item["uart_hex"]).decode("ascii")
            for item in transcript_replies
        )
        safe_a(call("A", "query", query="status"))
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve physical failure evidence
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if "A" in sessions:
            try:
                report["cleanup_a"] = parsed(client.request(sessions["A"], "stop"), "A")
            except Exception as error:  # noqa: BLE001 - continue independent cleanup
                report["cleanup_a_error"] = str(error)
                report["passed"] = False
        if b_source_started and "B" in sessions:
            for label, operation, params in (
                ("cleanup_b_dac", "dac_s", {"mode": "off"}),
                ("cleanup_b_lease", "source_lease", {"lease_ms": 0}),
            ):
                try:
                    report[label] = parsed(
                        client.request(sessions["B"], operation, **params), "B"
                    )
                except Exception as error:  # noqa: BLE001 - continue independent cleanup
                    report[label + "_error"] = str(error)
                    report["passed"] = False
        for device, checker in (("A", safe_a), ("B", safe_b)):
            if device in sessions:
                try:
                    fields = parsed(
                        client.request(sessions[device], "query", query="status"),
                        device,
                    )
                    checker(fields)
                    report["final_" + device.lower()] = fields
                except Exception as error:  # noqa: BLE001 - preserve safe readback failure
                    report["final_" + device.lower() + "_error"] = str(error)
                    report["passed"] = False
        if "A" in sessions:
            try:
                after = parsed(client.request(sessions["A"], "a_flash_status"), "A")
                report["flash_after"] = after
                prior = report.get("flash_before")
                if prior is None or any(
                    after.get(key) != prior.get(key)
                    for key in ("status", "used", "free", "next_seq")
                ):
                    raise ValueError("Board A journal changed during diagnostic")
            except Exception as error:  # noqa: BLE001 - preserve journal evidence
                report["flash_after_error"] = str(error)
                report["passed"] = False
        client.close()
        report["pico_raw_hex"] = bytes(client.rx).hex()
        report["pico_transmissions"] = client.tx
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        if "diag_transcript" in report:
            transcript_path.write_text(report["diag_transcript"])
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in ("passed", "error", "terminal", "final_a", "final_b")
                },
                indent=2,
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
