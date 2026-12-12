"""Check normal software lease expiry for Board A's targetless follower.

This does not test a halted core, an independent watchdog, a missing input
edge, target voltage, or transient shutdown timing.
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
        raise ValueError("Board A not safely off: " + str(fields))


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
    ports = [port for port in list_ports.comports() if port.device == PORT]
    if (
        len(ports) != 1
        or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
    ):
        raise ValueError("identified Pico 2 is unavailable")
    report: dict[str, Any] = {
        "kind": "physical_variable_duty_software_lease_expiry",
        "passed": False,
        "pico_serial": PICO_ID[2],
        "operations": [],
        "limits": (
            "Normal SysTick/main-loop lease expiry only; no watchdog, core "
            "stall, target rail, or output-off transient measurement"
        ),
    }
    client = Client(PORT, timeout_s=5.0)
    sessions: dict[str, Any] = {}
    b_source_started = False
    try:
        hello = client.discover()
        if hello.get("a_profile") != A_PROFILE or hello.get("b_profile") != B_PROFILE:
            raise ValueError("unexpected Pico profile")
        report["hello"] = hello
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
        b_source_started = True
        lease = call("B", "source_lease", lease_ms=2000)
        if lease.get("source_lease_active") != 1:
            raise ValueError("Board B source lease failed")
        call("B", "gpu_period", period_counts=8059)
        call("B", "gpu_duty", compare_counts=2418)
        call("B", "gpu_out", mode="on")
        source = call("B", "query", query="status")
        if source.get("out") != 1 or source.get("source_lease_active") != 1:
            raise ValueError("Board B PWM source is not active")
        modulation = call(
            "B",
            "gpu_mod",
            shape="sqr",
            low_counts=1800,
            high_counts=3200,
            period_ms=2,
            cycles=500,
        )
        if modulation.get("mod") != "SQR":
            raise ValueError("Board B variable duty modulation rejected")
        safe_a(call("A", "query", query="status"))
        source = call("B", "query", query="status")
        if (
            source.get("out") != 1
            or source.get("mod") != 8
            or source.get("source_lease_active") != 1
        ):
            raise ValueError("Board B source not live before follower start")
        started = call(
            "A",
            "clone_follow_extend_unwired",
            capture_ms=3,
            period_min_ticks=248,
            period_max_ticks=256,
            high_min_ticks=50,
            high_max_ticks=140,
            extend_counts=400,
            lease_ms=100,
            ack_reduced_protection=1,
        )
        report["follower_start"] = started
        if (
            started.get("mode") != "pwm_in_variable_duty_extend"
            or started.get("active") != 1
            or started.get("out") != 1
            or started.get("extend_counts") != 400
            or started.get("lease_ms") != 100
        ):
            raise ValueError("Board A finite follower did not start")
        began = time.monotonic()
        time.sleep(0.18)
        report["host_wait_ms"] = int((time.monotonic() - began) * 1000)
        expired = call("A", "clone_follow_status")
        report["follower_expired"] = expired
        if any(
            expired.get(key) != value
            for key, value in {
                "mode": "pwm_in_variable_duty_extend",
                "active": 0,
                "armed": 0,
                "out": 0,
                "unwired": 0,
                "extend_counts": 400,
                "loss": 0,
                "lease_left_ms": 0,
                "cause": 2,
            }.items()
        ):
            raise ValueError("Board A did not disarm on software lease expiry")
        if expired.get("source_edges", 0) < 1000:
            raise ValueError("no PWM-IN source edges were observed before expiry")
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
                ("cleanup_b_mod", "gpu_mod", {"shape": "off"}),
                ("cleanup_b_gpu", "gpu_out", {"mode": "z"}),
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
                except Exception as error:  # noqa: BLE001 - preserve missing safe readback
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
                    raise ValueError("Board A journal changed during follower test")
            except Exception as error:  # noqa: BLE001 - preserve journal evidence
                report["flash_after_error"] = str(error)
                report["passed"] = False
        client.close()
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
                        "host_wait_ms",
                        "follower_expired",
                        "final_a",
                        "final_b",
                    )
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
