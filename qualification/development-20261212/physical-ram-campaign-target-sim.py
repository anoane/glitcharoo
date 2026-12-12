"""Run a bounded RAM-only Board A sweep against Board B's target emulator.

This targetless experiment consumes no Board A flash journal slots. Board B
stimulates PWM-IN/SENSE and independently captures LINE. The simulated SENSE
change is a development response, not evidence of a target MCU or rail fault.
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
FLASH_FIELDS = ("status", "used", "free", "next_seq")
TERMINAL_STATE = {"found": 3, "exhausted": 4}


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


def flash_same(before: dict[str, Any], after: dict[str, Any]) -> None:
    if any(after.get(key) != before.get(key) for key in FLASH_FIELDS):
        raise ValueError("Board A flash journal status changed")


def verify_records(records: list[dict[str, Any]], case: str) -> dict[str, Any]:
    if not 10 < len(records) <= 128:
        raise ValueError("RAM campaign log length")
    if any(row.get("seq") != index for index, row in enumerate(records)):
        raise ValueError("RAM campaign log sequence gap")
    config_count = len(records) - 10
    if not 15 <= config_count <= 100 or any(
        row.get("event") != 6 for row in records[:config_count]
    ):
        raise ValueError("RAM configuration prefix incomplete")
    attempt_records = records[config_count:]
    if [row.get("event") for row in attempt_records] != [
        1,
        2,
        3,
        2,
        3,
        2,
        3,
        2,
        3,
        5,
    ]:
        raise ValueError("RAM campaign event order")
    results = [attempt_records[index] for index in (2, 4, 6, 8)]
    if any(row.get("attempt") != index for index, row in enumerate(results)):
        raise ValueError("RAM candidate order")
    if any(row.get("data0") != 2 for row in results):
        raise ValueError("RAM SENSE observation kind")
    if any(
        not 900 <= row.get("data1", -1) <= 1100 or row.get("flags") != 2
        for row in results[:3]
    ):
        raise ValueError("early candidates unexpectedly matched")
    last_result = results[-1]
    terminal = attempt_records[-1]
    if case == "found":
        if (
            not 1200 <= last_result.get("data1", -1) <= 1400
            or last_result.get("flags") != 3
            or terminal.get("flags") != 3
            or terminal.get("data0") != 3
        ):
            raise ValueError("RAM target response did not stop on candidate 3")
    elif (
        not 900 <= last_result.get("data1", -1) <= 1100
        or last_result.get("flags") != 2
        or terminal.get("flags") != 4
        or terminal.get("data0") != 4
    ):
        raise ValueError("RAM campaign did not exhaust four candidates")
    return {"config_records": config_count, "attempt_records": 10}


def run(case: str, output: Path) -> int:
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    ports = [port for port in list_ports.comports() if port.device == PORT]
    if (
        len(ports) != 1
        or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
    ):
        raise ValueError("identified Pico 2 is unavailable")

    report: dict[str, Any] = {
        "kind": "physical_ram_only_targetless_campaign",
        "case": case,
        "passed": False,
        "pico_serial": PICO_ID[2],
        "success_attempt": 4 if case == "found" else 64,
        "operations": [],
        "limits": (
            "Board B emulates a target response by changing wired SENSE. "
            "Board A alone owns the four-candidate sweep and stop decision. "
            "No target rail or MCU is connected; RAM evidence is volatile."
        ),
    }
    client = Client(PORT, timeout_s=5.0)
    sessions: dict[str, Any] = {}
    simulator_active = False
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

        cleared = call("A", "a_campaign_clear")
        if cleared.get("log_used") != 0 or cleared.get("storage") != "flash":
            raise ValueError("campaign clear did not reset storage")
        safe_a(call("A", "query", query="status"))
        call("A", "set_period", period_counts=8059)
        safe_a(call("A", "query", query="status"))
        call("A", "set_limits", min_counts=96, max_counts=7963)
        safe_a(call("A", "query", query="status"))
        call(
            "A",
            "a_campaign_pwm_plan",
            baseline_code=2048,
            delta_code=480,
            direction="up",
            delay_ms=1,
            width_ms=1,
            interval_ms=0,
            count=1,
            lease_ms=1000,
        )
        safe_a(call("A", "query", query="status"))
        for field, first, step in (
            ("baseline_code", 2048, 48),
            ("delta_code", 480, 32),
        ):
            call(
                "A",
                "a_campaign_axis",
                field=field,
                first=first,
                first_direction="up",
                step=step,
                step_direction="up",
                choices=2,
            )
            safe_a(call("A", "query", query="status"))
        call(
            "A",
            "a_campaign_predicate",
            minimum_mv=1200,
            maximum_mv=1400,
            cooldown_ms=1,
            timeout_ms=500,
        )
        safe_a(call("A", "query", query="status"))
        committed = call("A", "a_campaign_commit_ram_unwired", ack_reduced_protection=1)
        report["committed"] = committed
        if (
            committed.get("ready") != 1
            or committed.get("total") != 4
            or committed.get("storage") != "ram"
            or committed.get("volatile") != 1
            or committed.get("log_used") != 0
        ):
            raise ValueError("RAM campaign commit failed")
        flash_same(before, call("A", "a_flash_status"))
        safe_a(call("A", "query", query="status"))

        safe_b(call("B", "query", query="status"))
        configured = call(
            "B",
            "target_sim_config",
            period_min_ticks=248,
            period_max_ticks=256,
            high_min_ticks=150,
            high_max_ticks=162,
            match_periods=16,
            release_periods=8,
            success_attempt=report["success_attempt"],
            baseline_mv=1000,
            response_mv=1300,
        )
        if configured.get("configured") != 1:
            raise ValueError("Board B target emulator configuration failed")
        safe_a(call("A", "query", query="status"))
        safe_b(call("B", "query", query="status"))
        simulator_active = True
        simulator = call("B", "target_sim_run", lease_ms=10000)
        if simulator.get("active") != 1 or simulator.get("dac_s_mv") != 1000:
            raise ValueError("Board B target emulator did not start")
        safe_a(call("A", "query", query="status"))

        started = call("A", "a_campaign_run_ram_unwired", ack_reduced_protection=1)
        report["run_start"] = started
        if (
            started.get("state") != 1
            or started.get("storage") != "ram"
            or started.get("volatile") != 1
            or started.get("log_used", 0) < 16
        ):
            raise ValueError("RAM campaign did not start with configuration log")
        deadline = time.monotonic() + 2.0
        final = None
        while time.monotonic() < deadline:
            final = call("A", "a_campaign_status")
            if final.get("state") in (3, 4, 5, 6):
                break
            time.sleep(0.03)
        report["campaign_final"] = final
        if (
            final is None
            or final.get("state") != TERMINAL_STATE[case]
            or final.get("attempt") != (3 if case == "found" else 4)
            or final.get("error") != 0
            or final.get("storage") != "ram"
            or final.get("volatile") != 1
            or final.get("events") != 2
        ):
            raise ValueError("Board A RAM campaign terminal state mismatch")

        target = call("B", "target_sim_status")
        report["target_final"] = target
        if (
            target.get("attempts") != 4
            or target.get("matched") != (1 if case == "found" else 0)
            or target.get("loss") != 0
            or target.get("dac_s_mv") != (1300 if case == "found" else 1000)
        ):
            raise ValueError("Board B simulated target response mismatch")
        waveforms = [call("B", "target_sim_attempt", index=index) for index in range(4)]
        report["target_attempt_waveforms"] = waveforms
        if any(
            item.get("count", 0) < 16
            or not 248 <= item.get("per_min", 0) <= item.get("per_max", 0) <= 256
            or not 145 <= item.get("hi_min", 0) <= item.get("hi_max", 0) <= 170
            for item in waveforms
        ):
            raise ValueError("Board B LINE capture was incomplete")
        records = [
            call("A", "a_campaign_log", index=index)
            for index in range(final["log_used"])
        ]
        report["ram_records"] = records
        report["ram_layout"] = verify_records(records, case)
        after = call("A", "a_flash_status")
        report["flash_after"] = after
        flash_same(before, after)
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
        if simulator_active and "B" in sessions:
            try:
                report["cleanup_b_simulator"] = parsed(
                    client.request(sessions["B"], "target_sim_stop"), "B"
                )
            except Exception as error:  # noqa: BLE001 - continue independent cleanup
                report["cleanup_b_simulator_error"] = str(error)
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
                report["flash_final"] = after
                flash_same(report["flash_before"], after)
            except Exception as error:  # noqa: BLE001 - preserve flash evidence failure
                report["flash_final_error"] = str(error)
                report["passed"] = False
        client.close()
        report["pico_raw_hex"] = bytes(client.rx).hex()
        report["pico_transmissions"] = client.tx
        if "final_a" not in report or "final_b" not in report:
            try:
                # A rejected UART reply can invalidate a Pico session. Closing
                # USB first invokes the bridge stop path, then a fresh exact-ID
                # session independently confirms the hardware state.
                recovery = Client(PORT, timeout_s=5.0)
                try:
                    recovery.discover()
                    for device, checker in (("A", safe_a), ("B", safe_b)):
                        try:
                            session, _identity = recovery.open(device)
                            if device == "A":
                                report["recovery_stop_a"] = parsed(
                                    recovery.request(session, "stop"), device
                                )
                            status = parsed(
                                recovery.request(session, "query", query="status"),
                                device,
                            )
                            if (
                                device == "B"
                                and simulator_active
                                and status.get("target_sim") == 1
                            ):
                                report["recovery_stop_b"] = parsed(
                                    recovery.request(session, "target_sim_stop"), device
                                )
                                status = parsed(
                                    recovery.request(session, "query", query="status"),
                                    device,
                                )
                            checker(status)
                            report["recovery_final_" + device.lower()] = status
                        except Exception as error:  # noqa: BLE001 - attempt both boards
                            report["recovery_" + device.lower() + "_error"] = (
                                type(error).__name__ + ": " + str(error)
                            )
                finally:
                    recovery.close()
            except Exception as error:  # noqa: BLE001 - retain initial failure
                report["recovery_error"] = type(error).__name__ + ": " + str(error)
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in (
                        "case",
                        "passed",
                        "error",
                        "ram_layout",
                        "campaign_final",
                        "target_final",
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
    parser.add_argument("case", choices=sorted(TERMINAL_STATE))
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    return run(args.case, args.output)


if __name__ == "__main__":
    raise SystemExit(main())
