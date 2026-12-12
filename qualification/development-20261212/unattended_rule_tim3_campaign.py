"""Wait for the exact targetless rig, then run four bounded RAM cases once.

Source-only until explicitly launched with ``--execute-reviewed-cases``. The
default command only prints a dry plan. Read-only Pico/Board B UART probes
establish Board B power before the full safe preflight permits any LINE action.
"""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import secrets
import time
from datetime import datetime, timezone
from pathlib import Path
from types import ModuleType
from typing import Any

from board_a_host.live import Client

HERE = Path(__file__).resolve().parent
CASES = ("watch_up", "watch_down", "sweep_found", "sweep_exhausted")
MAX_PROBES = 40  # Pico accepts at most 128 distinct sessions per boot.


def load_runner() -> ModuleType:
    script = HERE / "physical_rule_tim3_campaign.py"
    spec = importlib.util.spec_from_file_location("physical_rule_tim3_campaign", script)
    if spec is None or spec.loader is None:
        raise ValueError("cannot load reviewed physical runner")
    runner = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(runner)
    return runner


def write_report(path: Path, report: dict[str, Any]) -> None:
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
    temporary.replace(path)


def healthy_b(fields: dict[str, Any]) -> None:
    """Require a live, passive Board B with its ADC and watchdog operational."""
    expected = {
        "passive": 1,
        "drive": 0,
        "adc_ok": 1,
        "watchdog_configured": 1,
        "clock_nominal_hz": 170000000,
    }
    if any(fields.get(key) != value for key, value in expected.items()):
        raise ValueError("Board B HEALTH is not ready: " + str(fields))


def powered_safe_b(runner: ModuleType, fields: dict[str, Any]) -> None:
    """Require a passive Board B and a plausible measured 3.3 V supply."""
    runner.safe_b(fields)
    vdda = fields.get("vdda")
    if type(vdda) is not int or not 3000 <= vdda <= 3600:
        raise ValueError("Board B VDDA is not in the powered range: " + str(fields))


def probe_b(runner: ModuleType) -> dict[str, Any]:
    """Read-only B identity/status/HEALTH; no Board A or source command."""
    runner.require_pico()
    client = Client(runner.PORT, timeout_s=5.0)
    try:
        hello = client.discover()
        runner.equal_fields(
            hello,
            {"a_profile": runner.PROFILES["A"], "b_profile": runner.PROFILES["B"]},
            "Pico profile",
        )
        session, identity = client.open("B")
        fields = runner.parsed(identity, "B")
        runner.equal_fields(
            fields,
            {
                "fw": "tester",
                "ver": 3,
                "hclk": 170000000,
                "profile": "dual_mode",
                "ext": runner.PROFILES["B"],
            },
            "Board B identity",
        )
        status = runner.parsed(client.request(session, "query", query="status"), "B")
        powered_safe_b(runner, status)
        health = runner.parsed(client.request(session, "query", query="health"), "B")
        healthy_b(health)
        if status.get("passive") != health.get("passive") or status.get(
            "drive"
        ) != health.get("drive"):
            raise ValueError("Board B status/HEALTH disagreement")
        return {
            "hello": hello,
            "identity_b": fields,
            "status_b": status,
            "health_b": health,
        }
    finally:
        client.close()


def full_preflight(runner: ModuleType) -> dict[str, Any]:
    """Recheck both UARTs, B HEALTH, and safe states before any LINE action."""
    runner.require_pico()
    client = Client(runner.PORT, timeout_s=5.0)
    report: dict[str, Any] = {"operations": []}
    rig = runner.Rig(client, report)
    try:
        rig.open(board_b=True)
        status_a = rig.call("A", "query", query="status")
        runner.safe_a(status_a)
        status_b = rig.call("B", "query", query="status")
        powered_safe_b(runner, status_b)
        health_b = rig.call("B", "query", query="health")
        healthy_b(health_b)
        if status_b.get("passive") != health_b.get("passive") or status_b.get(
            "drive"
        ) != health_b.get("drive"):
            raise ValueError("Board B status/HEALTH disagreement")
        flash = rig.call("A", "a_flash_status")
        if flash.get("status") != 0:
            raise ValueError("Board A flash journal not clean")
        return {
            "identity_a": report["identity_a"],
            "identity_b": report["identity_b"],
            "flash": flash,
            "safe_a": status_a,
            "safe_b": status_b,
            "health_b": health_b,
        }
    finally:
        client.close()


def transient_b_silence(error: Exception) -> bool:
    message = str(error)
    return (
        isinstance(error, TimeoutError)
        or "exact Pico 2 W is unavailable" in message
        or "uart_timeout" in message
        or "no bounded response to open" in message
    )


def check_case_report(runner: ModuleType, case: str, report: dict[str, Any]) -> None:
    if report.get("case") != case or report.get("passed") is not True:
        raise ValueError(case + " did not pass")
    if (
        report.get("cleanup_passed") is not True
        or report.get("experiment_passed") is not True
    ):
        raise ValueError(case + " did not clean up safely")
    runner.safe_a(report["final_a"])
    runner.safe_b(report["final_b"])
    runner.flash_same(report["flash_before"], report["flash_final"])
    if report.get("campaign_final", {}).get("storage") != "ram":
        raise ValueError(case + " did not use RAM storage")


def execute(
    runner: ModuleType, output_dir: Path, deadline_seconds: int, poll_seconds: int
) -> dict[str, Any]:
    if not 60 <= deadline_seconds <= 7200 or not 180 <= poll_seconds <= 600:
        raise ValueError("bounded unattended deadline/poll interval required")
    images = runner.require_images()
    run_id = (
        datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
        + "-"
        + secrets.token_hex(4)
    )
    summary_path = output_dir / ("unattended-rule-tim3-" + run_id + ".json")
    if summary_path.exists():
        raise ValueError("summary path already exists")
    summary: dict[str, Any] = {
        "kind": "unattended_targetless_rule_tim3_campaign",
        "run_id": run_id,
        "passed": False,
        "candidate_hashes": {name: image["sha256"] for name, image in images.items()},
        "cases": list(CASES),
        "polls": [],
        "case_reports": [],
        "limits": "Read-only exact Pico/Board B identity, passive status/VDDA, and HEALTH "
        "plus full A/B safe preflight establish Board B power before any LINE "
        "action; no target MCU/rail is connected; stop on first failure",
    }
    write_report(summary_path, summary)
    deadline = time.monotonic() + deadline_seconds
    try:
        for attempt in range(MAX_PROBES):
            if time.monotonic() >= deadline:
                break
            try:
                snapshot = probe_b(runner)
                summary["board_b_ready"] = snapshot
                summary["polls"].append({"attempt": attempt + 1, "ready": True})
                write_report(summary_path, summary)
                break
            except (OSError, ValueError, TimeoutError) as error:
                summary["polls"].append(
                    {
                        "attempt": attempt + 1,
                        "ready": False,
                        "error": type(error).__name__ + ": " + str(error),
                    }
                )
                write_report(summary_path, summary)
                if not transient_b_silence(error):
                    raise
                remaining = deadline - time.monotonic()
                if attempt + 1 < MAX_PROBES and remaining > 0:
                    time.sleep(min(float(poll_seconds), remaining))
        else:
            raise TimeoutError("bounded Board B probe budget exhausted")
        if "board_b_ready" not in summary:
            raise TimeoutError("Board B did not respond before unattended deadline")
        summary["preflight"] = full_preflight(runner)
        summary["board_b_power_established"] = True
        write_report(summary_path, summary)
        for case in CASES:
            case_path = output_dir / (
                "physical-rule-tim3-" + run_id + "-" + case + ".json"
            )
            if case_path.exists():
                raise ValueError("case evidence path already exists: " + str(case_path))
            exit_code = runner.run(case, case_path)
            report = json.loads(case_path.read_text())
            check_case_report(runner, case, report)
            if exit_code != 0:
                raise ValueError(case + " runner returned failure")
            summary["case_reports"].append(
                {
                    "case": case,
                    "path": str(case_path),
                    "sha256": hashlib.sha256(case_path.read_bytes()).hexdigest(),
                    "terminal": report["campaign_final"]["state"],
                    "ram_records": len(report["ram_records"]),
                }
            )
            write_report(summary_path, summary)
        summary["final_preflight"] = full_preflight(runner)
        summary["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve unattended failure evidence
        summary["error"] = type(error).__name__ + ": " + str(error)
    finally:
        write_report(summary_path, summary)
    return {
        "summary": str(summary_path),
        "passed": summary["passed"],
        "completed": len(summary["case_reports"]),
        "error": summary.get("error"),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=HERE)
    parser.add_argument("--deadline-seconds", type=int, default=7200)
    parser.add_argument("--poll-seconds", type=int, default=180)
    parser.add_argument("--execute-reviewed-cases", action="store_true")
    args = parser.parse_args()
    runner = load_runner()
    if not args.execute_reviewed_cases:
        print(
            json.dumps(
                {
                    "dry_run": True,
                    "cases": list(CASES),
                    "candidate_hashes": {
                        name: image["sha256"]
                        for name, image in runner.require_images().items()
                    },
                    "deadline_seconds": args.deadline_seconds,
                    "poll_seconds": args.poll_seconds,
                },
                sort_keys=True,
            )
        )
        return 0
    args.output_dir.mkdir(parents=True, exist_ok=True)
    result = execute(runner, args.output_dir, args.deadline_seconds, args.poll_seconds)
    print(json.dumps(result, sort_keys=True), flush=True)
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
