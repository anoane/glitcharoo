"""Exercise offset sweep order and outside SENSE stop on the connected fixture."""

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
        "kind": "physical_offset_predicate_smoke",
        "pico_serial": PICO_ID[2],
        "passed": False,
        "operations": [],
        "limits": (
            "1 ms scheduler; Board B confirms each LINE duty window, but this "
            "fixture does not measure electrical trigger-to-LINE offset timing"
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
        if before.get("status") != 0 or before.get("free", 0) < 40:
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
            delay_ms=2,
            width_ms=20,
            interval_ms=0,
            count=1,
            lease_ms=1000,
        )
        safe_a(call("A", "query", query="status"))
        offset = call("A", "a_campaign_offset", offset_ms=5)
        if offset.get("offset_ms") != 5:
            raise ValueError("Board A offset reply mismatch")
        safe_a(call("A", "query", query="status"))
        call(
            "A",
            "a_campaign_axis",
            field="offset_ms",
            first_direction="up",
            first=5,
            step_direction="up",
            step=1,
            choices=2,
        )
        safe_a(call("A", "query", query="status"))
        call(
            "A",
            "a_campaign_predicate_mode",
            mode=2,
            minimum_mv=900,
            maximum_mv=1100,
            cooldown_ms=100,
            timeout_ms=1000,
        )
        predicate = call("A", "a_campaign_predicate_mode_readback")
        expected = {
            "mode": 2,
            "min_mv": 900,
            "max_mv": 1100,
            "cooldown_ms": 100,
            "trigger_timeout_ms": 1000,
        }
        if any(predicate.get(key) != value for key, value in expected.items()):
            raise ValueError("predicate mode readback mismatch")
        ready = call("A", "a_campaign_commit")
        if (
            ready.get("ready") != 1
            or ready.get("total") != 2
            or ready.get("trig") != 6
            or ready.get("offset_ms") != 5
        ):
            raise ValueError("Board A campaign not ready")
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
            success_attempt=2,
            baseline_mv=1000,
            response_mv=1500,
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
        deadline = time.monotonic() + 3.0
        while time.monotonic() < deadline:
            final = call("A", "a_campaign_status")
            if final.get("state") in (3, 4, 5, 6):
                break
            time.sleep(0.06)
        else:
            raise TimeoutError("Board A campaign did not terminate")
        report["campaign_final"] = final
        if (
            final.get("state") != 3
            or final.get("attempt") != 1
            or final.get("error") != 0
            or final.get("events") != 2
            or final.get("offset_ms") != 5
            or final.get("trig_loss") != 0
        ):
            raise ValueError("offset/outside campaign did not stop on second attempt")
        records = [
            call("A", "a_campaign_log", index=index)
            for index in range(final["log_used"])
        ]
        starts = [item for item in records if item.get("event") == 2]
        if [item.get("attempt") for item in starts] != [0, 1]:
            raise ValueError("both offset candidates were not attempted in order")
        report["campaign_log"] = records
        target = call("B", "target_sim_status")
        report["target_final"] = target
        if (
            target.get("attempts") != 2
            or target.get("matched") != 1
            or target.get("loss") != 0
            or target.get("dac_s_mv") != 1500
        ):
            raise ValueError("Board B did not produce the second-attempt response")
        captures = [call("B", "target_sim_attempt", index=index) for index in range(2)]
        if any(
            item.get("count", 0) < 2
            or not (248 <= item.get("per_min", 0) <= item.get("per_max", 0) <= 256)
            or not (145 <= item.get("hi_min", 0) <= item.get("hi_max", 0) <= 170)
            for item in captures
        ):
            raise ValueError("Board B independent LINE captures missed a candidate")
        report["target_attempt_waveforms"] = captures
        after = call("A", "a_flash_status")
        report["flash_after"] = after
        if after.get("status") != 0 or after.get("used") != before["used"] + 26:
            raise ValueError("Board A journal did not advance")
        flash_records = [
            call("A", "a_flash_log", index=index)
            for index in range(before["used"], after["used"])
        ]
        report["flash_new_records"] = flash_records
        config = flash_records[:20]
        if (
            len(records) != 6
            or len(flash_records) != 26
            or [item.get("event") for item in config] != [6] * 20
            or [item.get("flags") for item in config] != list(range(20))
            or config[3].get("data0") != 6  # Timer trigger.
            or config[4].get("data0") != 5_000_000  # Base offset in ns.
            or config[9].get("data0") != 3  # Offset axis field.
            or config[9].get("data1") != 0  # Axis point index.
            or config[10].get("data0") != 2  # Two choices.
            or config[10].get("data1") != 5_000_000
            or config[11].get("data0") != 0
            or config[11].get("data1") != 1_000_000
            or config[12].get("data0") != 0
            or config[16].get("data0") != 2  # FI_OBS_ANALOG_RANGE.
            or config[16].get("data1") != 2  # Outside-range mode.
            or [item.get("event") for item in flash_records[-6:]] != [1, 2, 3, 2, 3, 5]
        ):
            raise ValueError("offset sweep configuration or event journal mismatch")
        for flash_record, ram_record in zip(flash_records[-6:], records):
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
                except Exception as error:  # noqa: BLE001 - preserve safe readback failure
                    report["final_" + device.lower() + "_error"] = str(error)
                    report["passed"] = False
        client.close()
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
