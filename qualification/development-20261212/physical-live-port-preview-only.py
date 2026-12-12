"""Exercise the installed Board A live-port preview without starting output.

This script opens only the enumerated Pico 2 with the pinned USB identity. It
never sends a RUN, ARM, DAC, or PMBus bus-opening command.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.us_campaign import _parsed, _safe

EVIDENCE = Path(__file__).resolve().parent
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
ALLOWED_OPS = {
    "query",
    "a_flash_status",
    "a_campaign_status",
    "a_period_status",
    "a_period_begin",
    "a_period_step",
    "a_period_commit",
    "a_pmbus_status",
    "a_pmbus_dry_run",
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run() -> dict[str, Any]:
    matches = [
        port
        for port in list_ports.comports()
        if (port.vid, port.pid, port.serial_number) == PICO_ID
    ]
    require(len(matches) == 1, "exactly one expected Pico 2 must be present")
    report: dict[str, Any] = {
        "time_utc": datetime.now(timezone.utc).isoformat(),
        "pico_usb": {
            "port": matches[0].device,
            "vid": PICO_ID[0],
            "pid": PICO_ID[1],
            "serial": PICO_ID[2],
        },
        "artifacts": {
            "board_a_bin_sha256": sha256(EVIDENCE / "board-a-live-port-gated.bin"),
            "pico2_uf2_sha256": sha256(
                EVIDENCE / "pico2-period-pmbus-preview-candidate.uf2"
            ),
        },
        "operations": [],
        "output_start_requests": 0,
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

        def call(op: str, **params: Any) -> dict[str, Any]:
            require(op in ALLOWED_OPS, "operation is outside the preview allowlist")
            response = _parsed(client.request(session, op, **params), "A")
            report["operations"].append(
                {"operation": op, "params": params, "response": response}
            )
            return response

        def safe() -> dict[str, Any]:
            status = call("query", query="status")
            _safe(status)
            return status

        report["safe_before"] = safe()
        flash_before = call("a_flash_status")
        report["flash_before"] = flash_before
        period_before = call("a_period_status")
        require(period_before.get("run_available") == 0, "period RUN is available")
        require(period_before.get("active") == 0, "period output is active")
        pmbus_before = call("a_pmbus_status")
        require(pmbus_before.get("run_available") == 0, "PMBus RUN is available")
        require(pmbus_before.get("bus_open") == 0, "PMBus bus is open")
        require(pmbus_before.get("target_profile") == 0, "PMBus target is bound")
        dry_run = call("a_pmbus_dry_run")
        require(dry_run.get("events") == 3, "synthetic PMBus event count")
        require(dry_run.get("unwired_refused") == 1, "unwired bus was accepted")
        report["campaign_status"] = call("a_campaign_status")

        cases = (
            ("two_step", ((0, 10, 2048), (10, 20, 2200))),
            (
                "thirty_two_step",
                tuple((index, index + 1, 2000 + index) for index in range(32)),
            ),
        )
        case_results = []
        for name, steps in cases:
            safe()
            begun = call(
                "a_period_begin",
                background_code=2048,
                post_code=2048,
                lease_periods=steps[-1][1] + 2,
                step_count=len(steps),
                minimum_code=1800,
                maximum_code=2200,
            )
            require(begun.get("ready") == 0, name + " begin unexpectedly ready")
            for index, (start, end, duty_code) in enumerate(steps):
                safe()
                staged = call(
                    "a_period_step",
                    index=index,
                    start_period=start,
                    end_period=end,
                    duty_code=duty_code,
                )
                require(staged.get("staged") == index + 1, name + " step mismatch")
            safe()
            committed = call("a_period_commit")
            require(committed.get("ready") == 1, name + " was not compiled")
            require(
                committed.get("periods") == steps[-1][1]
                and committed.get("transfer") == steps[-1][1] + 1,
                name + " compiled length mismatch",
            )
            period_status = call("a_period_status")
            require(
                period_status.get("ready") == 1
                and period_status.get("active") == 0
                and period_status.get("run_available") == 0,
                name + " output state changed",
            )
            case_results.append(
                {
                    "name": name,
                    "steps": len(steps),
                    "begin": begun,
                    "commit": committed,
                    "status": period_status,
                }
            )

        report["cases"] = case_results
        report["pmbus_after"] = call("a_pmbus_status")
        require(report["pmbus_after"].get("bus_open") == 0, "PMBus bus opened")
        report["flash_after"] = call("a_flash_status")
        require(report["flash_after"] == flash_before, "flash journal changed")
        report["safe_after"] = safe()
        report["passed"] = True
        return report
    finally:
        client.close()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    arguments = parser.parse_args()
    require(not arguments.output.exists(), "evidence output already exists")
    report = run()
    arguments.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
    print(
        "PASS preview: 2+32 period steps, 3 PMBus synthetic events, "
        "Board A safe, flash journal unchanged"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
