"""Check Board A response admission while every output stays disarmed.

Each invocation configures one RAM-only campaign and never issues RUN. The
negative cases intentionally make Pico reject Board A's `valid=0` summary;
Pico then sends STOP and invalidates its A session. A fresh session performs
the final safe-state, journal, and campaign-clear checks.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any, Optional

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import ERROR, Decoder, uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
PROFILES = {
    "A": "weact_stm32g474ceu6_fi_dev",
    "B": "weact_stm32g474ceu6_target_sim_dev",
}
FLASH = {"kind": "OK", "status": 0, "used": 2028, "free": 20, "next_seq": 2028}
RESPONSE_CONFIG = {
    "window_start_ms": 0,
    "window_end_ms": 300,
    "timeout_ms": 500,
    "cooldown_ms": 0,
    "active_watchdog_ms": 600,
}
# (kind, lower, upper, run_length, maximum_gap_ms). The elapsed branch of
# the OR expression can become TRUE without any external SENSE observation.
CASES: dict[str, tuple[tuple[int, int, int, int, int], ...]] = {
    "elapsed_only": ((4, 0, 100, 0, 0),),
    "or_bypass": ((1, 900, 1100, 0, 0), (4, 0, 100, 0, 0), (7, 0, 0, 0, 0)),
    "sense_and_elapsed": (
        (1, 900, 1100, 0, 0),
        (4, 0, 100, 0, 0),
        (6, 0, 0, 0, 0),
    ),
}


def response_hash(nodes: tuple[tuple[int, int, int, int, int], ...]) -> int:
    """Recompute Board A's FNV-style response configuration hash."""
    words = [len(nodes), 0, 300, 500]
    for node in nodes:
        words.extend(node)
    value = 2166136261
    for word in words:
        value = ((value ^ (word & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return value


def require_pico() -> None:
    """Reject every port except the previously identified Pico 2 W."""
    ports = [port for port in list_ports.comports() if port.device == PORT]
    if (
        len(ports) != 1
        or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
    ):
        raise ValueError("exact Pico 2 W identity is unavailable")


def parsed(payload: dict[str, Any], device: str) -> dict[str, Any]:
    """Require a successful typed UART envelope from the selected board."""
    if payload.get("device") != device:
        raise ValueError("unexpected UART device")
    fields = uart_line(unwrap_uart(payload))
    if fields.get("kind") != "OK":
        raise ValueError("UART command rejected: " + str(fields))
    return fields


def safe_a(fields: dict[str, Any]) -> None:
    required = {
        "armed": 0,
        "out": 0,
        "dac_on": 0,
        "flt": 0,
        "pa9": 1,
        "pa10": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    if any(fields.get(key) != value for key, value in required.items()):
        raise ValueError("Board A output or interlock is not safe: " + str(fields))


def safe_b(fields: dict[str, Any]) -> None:
    required = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "passive": 1,
        "source_lease_active": 0,
        "target_sim": 0,
        "acq_busy": 0,
    }
    if any(fields.get(key) != value for key, value in required.items()):
        raise ValueError("Board B is not passive: " + str(fields))


def check_identity(device: str, fields: dict[str, Any]) -> None:
    expected = (
        {"fw": "dutbus", "ver": 3, "hclk": 170000000, "profile": "connected_hrtim"}
        if device == "A"
        else {"fw": "tester", "ver": 3, "hclk": 170000000, "profile": "dual_mode"}
    )
    expected["ext"] = PROFILES[device]
    if any(fields.get(key) != value for key, value in expected.items()):
        raise ValueError("unexpected " + device + " firmware identity")


def check_summary(
    fields: dict[str, Any],
    nodes: tuple[tuple[int, int, int, int, int], ...],
    valid: int,
) -> None:
    """Check all summary settings, including the guard's validity bit."""
    expected = {
        "kind": "OK",
        "nodes": len(nodes),
        "node_mask": (1 << len(nodes)) - 1,
        "window_start_ms": 0,
        "window_end_ms": 300,
        "timeout_ms": 500,
        "cooldown_ms": 0,
        "active_watchdog_ms": 600,
        "hash": response_hash(nodes),
        "valid": valid,
    }
    if any(fields.get(key) != value for key, value in expected.items()):
        raise ValueError("Board A response summary mismatch: " + str(fields))


def rejected_summary(
    client: Client, session: int, nodes: tuple[tuple[int, int, int, int, int], ...]
) -> dict[str, Any]:
    """Recover the exact Board A `valid=0` reply from Pico's error frame."""
    prior = len(client.tx)
    try:
        client.request(session, "a_campaign_response_readback")
    except ValueError:
        pass
    else:
        raise ValueError("Pico accepted an externally ungrounded response rule")
    if len(client.tx) != prior + 1:
        raise ValueError("negative readback never reached Pico")
    sent = client.tx[-1]
    decoder = Decoder()
    frames = decoder.feed(bytes(client.rx))
    decoder.finish()
    replies = [
        frame
        for frame in frames
        if frame["session"] == sent["session"]
        and frame["sequence"] == sent["sequence"]
        and frame["type"] == ERROR
    ]
    if len(replies) != 1:
        raise ValueError("missing exact Pico rejection frame")
    frame = replies[0]
    payload = frame["payload"]
    if (
        payload.get("ok") is not False
        or payload.get("error") != "a_command_or_readback_failed"
        or type(payload.get("uart_hex")) is not str
    ):
        raise ValueError("Pico rejected for a different reason")
    try:
        uart = bytes.fromhex(payload["uart_hex"])
    except ValueError:
        raise ValueError("invalid rejected UART evidence") from None
    if payload.get("uart_len") != len(uart):
        raise ValueError("rejected UART length mismatch")
    fields = uart_line(uart)
    check_summary(fields, nodes, 0)
    return {
        "pico_error": payload,
        "board_a_summary": fields,
        "pico_frame_hex": frame["raw"].hex(),
        "request_session": sent["session"],
        "request_sequence": sent["sequence"],
    }


def open_checked(client: Client, report: dict[str, Any]) -> dict[str, int]:
    """Discover both fixed profiles and open their verified UART sessions."""
    hello = client.discover()
    if any(
        hello.get(device.lower() + "_profile") != profile
        for device, profile in PROFILES.items()
    ):
        raise ValueError("Pico development profiles changed")
    report["hello"] = hello
    sessions: dict[str, int] = {}
    for device in ("A", "B"):
        session, identity = client.open(device)
        sessions[device] = session
        fields = parsed(identity, device)
        check_identity(device, fields)
        report["identity_" + device.lower()] = fields
    return sessions


def call(
    client: Client,
    sessions: dict[str, int],
    operations: list[dict[str, Any]],
    device: str,
    operation: str,
    **params: Any,
) -> dict[str, Any]:
    payload = client.request(sessions[device], operation, **params)
    fields = parsed(payload, device)
    operations.append(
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


def safe_status(
    client: Client, sessions: dict[str, int], operations: list[dict[str, Any]]
) -> dict[str, Any]:
    status = call(client, sessions, operations, "A", "query", query="status")
    safe_a(status)
    return status


def configure(
    client: Client,
    sessions: dict[str, int],
    report: dict[str, Any],
    nodes: tuple[tuple[int, int, int, int, int], ...],
) -> None:
    operations = report["operations"]
    safe_status(client, sessions, operations)
    safe_b(call(client, sessions, operations, "B", "query", query="status"))
    flash = call(client, sessions, operations, "A", "a_flash_status")
    if flash != FLASH:
        raise ValueError("Board A journal checkpoint changed before test")
    report["flash_before"] = flash
    cleared = call(client, sessions, operations, "A", "a_campaign_clear")
    if (
        cleared.get("state") != 0
        or cleared.get("ready") != 0
        or cleared.get("log_used") != 0
    ):
        raise ValueError("campaign clear failed")
    safe_status(client, sessions, operations)
    baseline = call(client, sessions, operations, "A", "a_campaign_status")
    if baseline.get("state") != 0 or baseline.get("log_used") != 0:
        raise ValueError("campaign was active before admission test")
    report["events_before"] = baseline.get("events")
    call(client, sessions, operations, "A", "set_period", period_counts=8059)
    safe_status(client, sessions, operations)
    call(
        client, sessions, operations, "A", "set_limits", min_counts=96, max_counts=7963
    )
    safe_status(client, sessions, operations)
    plan = {
        "baseline_code": 2048,
        "delta_code": 480,
        "direction": "up",
        "delay_ms": 1,
        "width_ms": 1,
        "interval_ms": 0,
        "count": 1,
        "lease_ms": 1000,
    }
    call(client, sessions, operations, "A", "a_campaign_pwm_plan", **plan)
    safe_status(client, sessions, operations)
    call(
        client,
        sessions,
        operations,
        "A",
        "a_campaign_response_begin",
        nodes=len(nodes),
        **RESPONSE_CONFIG,
    )
    safe_status(client, sessions, operations)
    for index, node in enumerate(nodes):
        kind, lower, upper, run_length, maximum_gap_ms = node
        call(
            client,
            sessions,
            operations,
            "A",
            "a_campaign_response_node",
            index=index,
            kind=kind,
            lower=lower,
            upper=upper,
            run_length=run_length,
            maximum_gap_ms=maximum_gap_ms,
        )
        safe_status(client, sessions, operations)
        readback = call(
            client,
            sessions,
            operations,
            "A",
            "a_campaign_response_node_readback",
            index=index,
        )
        expected = {
            "index": index,
            "node_kind": kind,
            "lower": lower,
            "upper": upper,
            "run_length": run_length,
            "maximum_gap_ms": maximum_gap_ms,
        }
        if any(readback.get(key) != value for key, value in expected.items()):
            raise ValueError("response node readback mismatch")
        safe_status(client, sessions, operations)


def recover(
    report: dict[str, Any],
    events_before: Optional[int],  # noqa: UP045 - Python 3.9 syntax
) -> None:
    """Use a fresh Pico session after any expected invalid-summary abort."""
    require_pico()
    client = Client(PORT, timeout_s=5.0)
    recovery: dict[str, Any] = {"operations": []}
    report["recovery"] = recovery
    try:
        sessions = open_checked(client, recovery)
        operations = recovery["operations"]
        recovery["status_a_before_clear"] = safe_status(client, sessions, operations)
        recovery["status_b_before_clear"] = call(
            client, sessions, operations, "B", "query", query="status"
        )
        safe_b(recovery["status_b_before_clear"])
        campaign = call(client, sessions, operations, "A", "a_campaign_status")
        recovery["campaign_before_clear"] = campaign
        if (
            campaign.get("state") != 0
            or campaign.get("log_used") != 0
            or (events_before is not None and campaign.get("events") != events_before)
        ):
            raise ValueError("campaign ran or logged during admission test")
        flash = call(client, sessions, operations, "A", "a_flash_status")
        if flash != FLASH:
            raise ValueError("Board A journal changed during admission test")
        recovery["flash_before_clear"] = flash
        cleared = call(client, sessions, operations, "A", "a_campaign_clear")
        if (
            cleared.get("state") != 0
            or cleared.get("ready") != 0
            or cleared.get("log_used") != 0
        ):
            raise ValueError("final campaign clear failed")
        recovery["cleared"] = cleared
        recovery["status_a"] = safe_status(client, sessions, operations)
        recovery["status_b"] = call(
            client, sessions, operations, "B", "query", query="status"
        )
        safe_b(recovery["status_b"])
        recovery["flash"] = call(client, sessions, operations, "A", "a_flash_status")
        if recovery["flash"] != FLASH:
            raise ValueError("Board A journal changed during cleanup")
        recovery["passed"] = True
    finally:
        client.close()
        recovery["pico_raw_hex"] = bytes(client.rx).hex()
        recovery["pico_transmissions"] = client.tx


def run(output: Path, case: str) -> int:
    """Run one bounded disarmed case and retain recovery evidence on failure."""
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    if case not in CASES:
        raise ValueError("unknown response guard case")
    report: dict[str, Any] = {
        "kind": "physical_targetless_response_guard_admission",
        "case": case,
        "nodes": CASES[case],
        "pico_serial": PICO_ID[2],
        "passed": False,
        "operations": [],
        "run_command_sent": False,
        "limits": (
            "This configures an unwired RAM-only plan but never sends RUN. "
            "It tests admission and output-off state, not target response "
            "or electrical fault timing. A separate ST-LINK readback is "
            "needed to attest the installed application image."
        ),
    }
    client: Optional[Client] = None  # noqa: UP045 - Python 3.9 syntax
    configured = False
    try:
        require_pico()
        client = Client(PORT, timeout_s=5.0)
        sessions = open_checked(client, report)
        nodes = CASES[case]
        configure(client, sessions, report, nodes)
        configured = True
        safe_status(client, sessions, report["operations"])
        if case == "sense_and_elapsed":
            summary = call(
                client,
                sessions,
                report["operations"],
                "A",
                "a_campaign_response_readback",
            )
            check_summary(summary, nodes, 1)
            report["response_summary"] = summary
            safe_status(client, sessions, report["operations"])
            committed = call(
                client,
                sessions,
                report["operations"],
                "A",
                "a_campaign_commit_ram_unwired",
                ack_reduced_protection=1,
            )
            report["committed"] = committed
            if (
                committed.get("state") != 0
                or committed.get("ready") != 1
                or committed.get("storage") != "ram"
                or committed.get("volatile") != 1
                or committed.get("log_used") != 0
            ):
                raise ValueError("SENSE-grounded RAM admission failed")
        else:
            report["rejected"] = rejected_summary(client, sessions["A"], nodes)
        report["configuration_passed"] = True
    except Exception as error:  # noqa: BLE001 - retain exact physical failure
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            try:
                client.close()
            except Exception as error:  # noqa: BLE001 - continue independent recovery
                report["primary_close_error"] = type(error).__name__ + ": " + str(error)
            report["pico_raw_hex"] = bytes(client.rx).hex()
            report["pico_transmissions"] = client.tx
        try:
            recover(report, report.get("events_before") if configured else None)
        except Exception as error:  # noqa: BLE001 - preserve recovery failure
            report["recovery_error"] = type(error).__name__ + ": " + str(error)
        report["passed"] = (
            report.get("configuration_passed") is True
            and report.get("recovery", {}).get("passed") is True
            and "error" not in report
            and "primary_close_error" not in report
            and "recovery_error" not in report
        )
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in ("case", "passed", "error", "recovery_error")
                },
                sort_keys=True,
            ),
            flush=True,
        )
    return 0 if report["passed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=sorted(CASES))
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    return run(args.output, args.case)


if __name__ == "__main__":
    raise SystemExit(main())
