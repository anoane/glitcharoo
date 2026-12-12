"""Exercise a bounded post-action SENSE delta rule on the targetless bench."""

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
EXPECTED_RECORDS = 29
MIN_FREE_AFTER = 16


def response_hash() -> int:
    words = (1, 0, 300, 500, 2, 200, 400, 0, 0)
    value = 2166136261
    for word in words:
        value = ((value ^ word) * 16777619) & 0xFFFFFFFF
    return value


def parsed(payload: dict[str, Any], device: str) -> dict[str, Any]:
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
        raise ValueError("Board A not safely off: " + str(fields))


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
        "kind": "physical_response_rule_smoke",
        "pico_serial": PICO_ID[2],
        "passed": False,
        "operations": [],
        "limits": (
            "Board B supplies a simulated SENSE response; this does not measure "
            "target rail voltage or electrical trigger-to-LINE latency"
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
        for device, expected_profile in (("A", A_PROFILE), ("B", B_PROFILE)):
            session, identity = client.open(device)
            sessions[device] = session
            fields = parsed(identity, device)
            report["identity_" + device.lower()] = fields
            if fields.get("ext") != expected_profile:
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
        if before.get("status") != 0 or before.get("free", 0) < (
            EXPECTED_RECORDS + MIN_FREE_AFTER
        ):
            raise ValueError("Board A journal capacity is insufficient")

        call("A", "a_campaign_clear")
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
            delay_ms=5,
            width_ms=20,
            interval_ms=0,
            count=1,
            lease_ms=1000,
        )
        safe_a(call("A", "query", query="status"))
        call(
            "A",
            "a_campaign_response_begin",
            nodes=1,
            window_start_ms=0,
            window_end_ms=300,
            timeout_ms=500,
            cooldown_ms=0,
            active_watchdog_ms=600,
        )
        safe_a(call("A", "query", query="status"))
        call(
            "A",
            "a_campaign_response_node",
            index=0,
            kind=2,
            lower=200,
            upper=400,
            run_length=0,
            maximum_gap_ms=0,
        )
        safe_a(call("A", "query", query="status"))
        node = call("A", "a_campaign_response_node_readback", index=0)
        expected_node = {
            "index": 0,
            "node_kind": 2,
            "lower": 200,
            "upper": 400,
            "run_length": 0,
            "maximum_gap_ms": 0,
        }
        if any(node.get(key) != value for key, value in expected_node.items()):
            raise ValueError("response node readback mismatch")
        safe_a(call("A", "query", query="status"))
        summary = call("A", "a_campaign_response_readback")
        report["response_rule"] = summary
        expected_summary = {
            "nodes": 1,
            "node_mask": 1,
            "window_start_ms": 0,
            "window_end_ms": 300,
            "timeout_ms": 500,
            "cooldown_ms": 0,
            "active_watchdog_ms": 600,
            "hash": response_hash(),
            "valid": 1,
        }
        if any(summary.get(key) != value for key, value in expected_summary.items()):
            raise ValueError("response summary readback mismatch")
        safe_a(call("A", "query", query="status"))
        committed = call("A", "a_campaign_commit")
        if committed.get("ready") != 1 or committed.get("total") != 1:
            raise ValueError("Board A response campaign not ready")
        safe_a(call("A", "query", query="status"))

        safe_b(call("B", "query", query="status"))
        configured = call(
            "B",
            "target_sim_config",
            period_min_ticks=248,
            period_max_ticks=256,
            high_min_ticks=145,
            high_max_ticks=170,
            match_periods=2,
            release_periods=2,
            success_attempt=1,
            baseline_mv=1000,
            response_mv=1300,
        )
        if configured.get("configured") != 1:
            raise ValueError("Board B target simulator configuration failed")
        safe_b(call("B", "query", query="status"))
        safe_a(call("A", "query", query="status"))
        simulator_active = True
        simulator = call("B", "target_sim_run", lease_ms=5000)
        if simulator.get("active") != 1 or simulator.get("dac_s_mv") != 1000:
            raise ValueError("Board B target simulator did not start")

        report["run_start"] = call(
            "A", "a_campaign_run_unwired", ack_reduced_protection=1
        )
        deadline = time.monotonic() + 2.0
        while time.monotonic() < deadline:
            final = call("A", "a_campaign_status")
            if final.get("state") in (3, 4, 5, 6):
                break
            time.sleep(0.03)
        else:
            raise TimeoutError("Board A response campaign did not terminate")
        report["campaign_final"] = final
        if (
            final.get("state") != 3
            or final.get("attempt") != 0
            or final.get("error") != 0
            or final.get("events") != 2
        ):
            raise ValueError("Board A did not stop on the first measured response")

        target = call("B", "target_sim_status")
        report["target_final"] = target
        if (
            target.get("attempts") != 1
            or target.get("matched") != 1
            or target.get("loss") != 0
            or target.get("dac_s_mv") != 1300
        ):
            raise ValueError("Board B simulated response mismatch")
        capture = call("B", "target_sim_attempt", index=0)
        report["target_attempt_waveform"] = capture
        if (
            capture.get("count", 0) < 2
            or not (
                248 <= capture.get("per_min", 0) <= capture.get("per_max", 0) <= 256
            )
            or not (145 <= capture.get("hi_min", 0) <= capture.get("hi_max", 0) <= 170)
        ):
            raise ValueError("Board B did not independently capture LINE")

        ram_records = [
            call("A", "a_campaign_log", index=index)
            for index in range(final["log_used"])
        ]
        report["campaign_log"] = ram_records
        after = call("A", "a_flash_status")
        report["flash_after"] = after
        if (
            after.get("status") != 0
            or after.get("used") != before["used"] + EXPECTED_RECORDS
            or after.get("free", 0) < MIN_FREE_AFTER
        ):
            raise ValueError("Board A journal count or headroom mismatch")
        records = [
            call("A", "a_flash_log", index=index)
            for index in range(before["used"], after["used"])
        ]
        report["flash_new_records"] = records
        encoded_response = records[-2].get("data1", 0) if len(records) >= 2 else 0
        baseline_mv = encoded_response & 0x1FFF
        final_mv = (encoded_response >> 13) & 0x1FFF
        rule_matched = (encoded_response >> 26) & 1
        report["response_measurement"] = {
            "baseline_mv": baseline_mv,
            "final_mv": final_mv,
            "delta_mv": final_mv - baseline_mv,
            "rule_matched": rule_matched,
        }
        if (
            len(ram_records) != 4
            or [item.get("event") for item in ram_records] != [1, 2, 3, 5]
            or len(records) != EXPECTED_RECORDS
            or sum(item.get("event") == 6 for item in records) != 25
            or [item.get("flags") for item in records[20:25]]
            != [0xFE70, 0xFE71, 0xFE00, 0xFE01, 0xFE02]
            or records[20].get("data0") != 1
            or records[20].get("data1") != (300 | (500 << 16))
            or records[21].get("data0") != response_hash()
            or records[21].get("data1") != 1
            or [(item.get("data0"), item.get("data1")) for item in records[22:25]]
            != [(2, 200), (400, 0), (0, 0)]
            or [item.get("event") for item in records[-4:]] != [1, 2, 3, 5]
            or records[-2].get("flags") != 3
            or records[-2].get("data0") != 5
            or (encoded_response & ~0x7FFFFFF) != 0
            or rule_matched != 1
            or not 900 <= baseline_mv <= 1100
            or not 1200 <= final_mv <= 1400
            or not 200 <= final_mv - baseline_mv <= 400
            or records[-1].get("flags") != 3
        ):
            raise ValueError("response campaign journal payload mismatch")
        for flash_record, ram_record in zip(records[-4:], ram_records):
            if any(
                flash_record.get(field) != ram_record.get(field)
                for field in ("event", "flags", "attempt", "data0", "data1")
            ):
                raise ValueError("RAM and flash campaign records disagree")
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve failure in physical evidence
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if "A" in sessions:
            try:
                report["cleanup_a"] = parsed(client.request(sessions["A"], "stop"), "A")
            except Exception as error:  # noqa: BLE001 - preserve cleanup failure
                report["cleanup_a_error"] = str(error)
                report["passed"] = False
        if simulator_active and "B" in sessions:
            try:
                report["cleanup_b_simulator"] = parsed(
                    client.request(sessions["B"], "target_sim_stop"), "B"
                )
            except Exception as error:  # noqa: BLE001 - preserve cleanup failure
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
                except Exception as error:  # noqa: BLE001 - preserve cleanup evidence
                    report["final_" + device.lower() + "_error"] = str(error)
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
                        "campaign_final",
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
