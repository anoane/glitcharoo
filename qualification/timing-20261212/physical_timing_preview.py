"""Measure Board A preparation counters and Pico input sampling without output.

Only the pinned Pico 2 USB serial is opened. The request allowlist has no RUN,
ARM for Board A, DAC, output-enable, or bus-opening operation. Pico observer ARM
configures input-only GP10/GP11 sampling; it does not arm Board A.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.us_campaign import _flash_same, _parsed, _safe

PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
BOARD_A_CLOCK_HZ = 170_000_000
BOARD_A_OPS = frozenset(
    {
        "query",
        "a_flash_status",
        "a_period_status",
        "a_period_begin",
        "a_period_step",
        "a_period_commit",
        "a_pmbus_status",
        "a_pmbus_dry_run",
        "a_timing_status",
    }
)
PICO_OPS = frozenset(
    {
        "pico_gpio",
        "pico_observer_arm",
        "pico_observer_status",
    }
)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def artifact(path: Path) -> dict[str, Any]:
    return {
        "path": str(path.resolve()),
        "bytes": path.stat().st_size,
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
    }


def run(report: dict[str, Any], with_observer: bool) -> None:
    matches = [
        port
        for port in list_ports.comports()
        if (port.vid, port.pid, port.serial_number) == PICO_ID
    ]
    require(len(matches) == 1, "exactly one pinned Pico 2 must be present")
    report["pico_usb"] = {
        "port": matches[0].device,
        "vid": PICO_ID[0],
        "pid": PICO_ID[1],
        "serial": PICO_ID[2],
    }
    client = Client(matches[0].device, timeout_s=2.5)
    try:
        hello = client.discover()
        require(
            hello.get("a_profile") == "weact_stm32g474ceu6_fi_dev",
            "unexpected Pico development profile",
        )
        session, opened = client.open("A")
        report["hello"] = hello
        report["opened"] = opened

        def board_a(op: str, **params: Any) -> dict[str, Any]:
            require(op in BOARD_A_OPS, "Board A operation outside no-output allowlist")
            start_ns = time.perf_counter_ns()
            response = _parsed(client.request(session, op, **params), "A")
            report["operations"].append(
                {
                    "operation": op,
                    "params": params,
                    "response": response,
                    "host_roundtrip_ns": time.perf_counter_ns() - start_ns,
                }
            )
            return response

        def pico(op: str, **params: Any) -> dict[str, Any]:
            require(op in PICO_OPS, "Pico operation outside input-only allowlist")
            response = client.request(0, op, **params)
            require(response.get("ok") is True, "Pico observer rejected " + op)
            report["operations"].append(
                {"operation": op, "params": params, "response": response}
            )
            return response

        def safe() -> dict[str, Any]:
            response = board_a("query", query="status")
            _safe(response)
            return response

        report["safe_before"] = safe()
        report["flash_before"] = board_a("a_flash_status")
        report["timing_before"] = board_a("a_timing_status")
        period_before = board_a("a_period_status")
        require(period_before.get("active") == 0, "period output already active")
        require(period_before.get("run_available") == 0, "period RUN is available")
        pmbus_before = board_a("a_pmbus_status")
        require(pmbus_before.get("bus_open") == 0, "PMBus bus already open")
        require(pmbus_before.get("run_available") == 0, "PMBus RUN is available")
        require(pmbus_before.get("target_profile") == 0, "PMBus target is bound")
        dry_run = board_a("a_pmbus_dry_run")
        require(dry_run.get("events") == 3, "synthetic PMBus event count")
        require(dry_run.get("unwired_refused") == 1, "unwired bus was accepted")

        cases = (
            ("two_step", ((0, 10, 2048), (10, 20, 2200))),
            (
                "max_1024_periods_32_steps",
                tuple(
                    (index * 32, (index + 1) * 32, 2000 + index) for index in range(32)
                ),
            ),
        )
        for name, steps in cases:
            safe()
            final_period = steps[-1][1]
            begun = board_a(
                "a_period_begin",
                background_code=2048,
                post_code=2048,
                lease_periods=final_period + 2,
                step_count=len(steps),
                minimum_code=1800,
                maximum_code=2200,
            )
            require(begun.get("ready") == 0, name + " begin unexpectedly ready")
            for index, (start, end, duty_code) in enumerate(steps):
                safe()
                staged = board_a(
                    "a_period_step",
                    index=index,
                    start_period=start,
                    end_period=end,
                    duty_code=duty_code,
                )
                require(staged.get("staged") == index + 1, name + " step mismatch")
            safe()
            committed = board_a("a_period_commit")
            cycles = committed.get("prepare_cycles")
            if not isinstance(cycles, int):
                raise TypeError(name + " preparation cycles missing")
            require(
                committed.get("ready") == 1
                and committed.get("periods") == final_period
                and committed.get("transfer") == final_period + 1,
                name + " compiled length mismatch",
            )
            require(
                0 < cycles <= 17_000_000,
                name + " preparation cycles unbounded",
            )
            period_status = board_a("a_period_status")
            require(
                period_status.get("ready") == 1
                and period_status.get("active") == 0
                and period_status.get("run_available") == 0
                and period_status.get("prepare_cycles") == cycles,
                name + " output state or preparation counter changed",
            )
            report["cases"].append(
                {
                    "name": name,
                    "steps": len(steps),
                    "periods": final_period,
                    "prepare_cycles": cycles,
                    "prepare_ns_at_170mhz": (cycles * 1_000_000_000)
                    // BOARD_A_CLOCK_HZ,
                    "commit_host_roundtrip_ns": report["operations"][-2][
                        "host_roundtrip_ns"
                    ],
                }
            )

        if with_observer:
            report["observer"] = []
            for rate_mhz in (75, 150):
                safe()
                gpio_before = pico("pico_gpio")
                require(gpio_before.get("pa9") == 1, "Board A PA9 gate is not high")
                pico("pico_observer_arm", rate_mhz=rate_mhz, duration_us=100)
                deadline = time.monotonic() + 7.0
                status = pico("pico_observer_status")
                while status.get("state") in ("armed", "capturing"):
                    require(time.monotonic() < deadline, "Pico observer timed out")
                    time.sleep(0.1)
                    status = pico("pico_observer_status")
                require(
                    status.get("state") == "timeout",
                    "Pico observer saw an unexpected gate or failed",
                )
                require(status.get("error") == 0, "Pico capture error")
                require(
                    status.get("received") == 0
                    and status.get("samples") == 0
                    and status.get("gate_edges") == 0
                    and status.get("line_edges") == 0,
                    "Pico captured samples despite no Board A gate",
                )
                gpio_after = pico("pico_gpio")
                require(gpio_after.get("pa9") == 1, "Board A PA9 gate fell")
                require(
                    gpio_after.get("pa9_falls", -1) == gpio_before.get("pa9_falls"),
                    "Board A PA9 falling edge occurred during idle observer",
                )
                safe()
                report["observer"].append(
                    {
                        "rate_mhz": rate_mhz,
                        "configured_sample_grid_ns": 1000 / rate_mhz,
                        "note": "No Board A gate, so no electrical latency measured",
                        "status": status,
                        "gpio_before": gpio_before,
                        "gpio_after": gpio_after,
                    }
                )

        report["pmbus_after"] = board_a("a_pmbus_status")
        require(report["pmbus_after"].get("bus_open") == 0, "PMBus bus opened")
        report["flash_after"] = board_a("a_flash_status")
        _flash_same(report["flash_before"], report["flash_after"])
        report["timing_after"] = board_a("a_timing_status")
        report["safe_after"] = safe()
        report["passed"] = True
    finally:
        client.close()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--board-a-bin", type=Path, required=True)
    parser.add_argument("--pico-uf2", type=Path, required=True)
    parser.add_argument("--observer", action="store_true")
    arguments = parser.parse_args()
    require(not arguments.output.exists(), "evidence output already exists")
    report: dict[str, Any] = {
        "time_utc": datetime.now(timezone.utc).isoformat(),
        "artifacts": {
            "board_a": artifact(arguments.board_a_bin),
            "pico2": artifact(arguments.pico_uf2),
        },
        "operations": [],
        "cases": [],
        "board_a_output_start_requests": 0,
        "trigger_to_line_latency_ns": None,
        "passed": False,
    }
    try:
        run(report, arguments.observer)
    except (OSError, ValueError, TimeoutError, KeyError, TypeError) as exc:
        report["error"] = type(exc).__name__ + ": " + str(exc)
    arguments.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
    if not report["passed"]:
        print("FAIL no-output timing preview: " + report["error"])
        return 1
    print(
        "PASS no-output timing preview: 2+32 steps, 1024-period maximum, "
        "PMBus dry run, Board A safe, flash journal unchanged"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
