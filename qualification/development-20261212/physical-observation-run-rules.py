"""Exercise bounded sampled PWM or SENSE run rules on the connected bench."""

import argparse
import json
import time
from pathlib import Path
from typing import Any, TypedDict

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"


class CaseSettings(TypedDict):
    node: tuple[int, int, int, int, int, int]
    sense_mv: int
    match: bool
    min_samples: int


CASES: dict[str, CaseSettings] = {
    "pwm-run-match": {
        "node": (10, 70, 95, 3, 2, 0),
        "sense_mv": 1000,
        "match": True,
        "min_samples": 3,
    },
    "sense-run-match": {
        "node": (11, 900, 1100, 3, 2, 0),
        "sense_mv": 1000,
        "match": True,
        "min_samples": 3,
    },
    "sense-run-reject": {
        "node": (11, 900, 1100, 3, 2, 0),
        "sense_mv": 1500,
        "match": False,
        "min_samples": 3,
    },
    "event-edge-match": {
        "node": (3, 4, 4, 0, 0, 0),
        "sense_mv": 1000,
        "match": True,
        "min_samples": 1,
    },
}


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


def rule_hash(node: tuple[int, int, int, int, int, int]) -> int:
    words = (1, 1, 900, *node, 0, 1, 0, 900)
    value = 2166136261
    for word in words:
        value = ((value ^ word) * 16777619) & 0xFFFFFFFF
    return value


def run(case: str, output: Path) -> int:
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    ports = [port for port in list_ports.comports() if port.device == PORT]
    if (
        len(ports) != 1
        or (
            ports[0].vid,
            ports[0].pid,
            ports[0].serial_number,
        )
        != PICO_ID
    ):
        raise ValueError("identified Pico 2 is unavailable")

    settings = CASES[case]
    node = settings["node"]
    expected_match = settings["match"]
    report: dict[str, Any] = {
        "kind": "physical_observation_run_rule",
        "case": case,
        "pico_serial": PICO_ID[2],
        "passed": False,
        "operations": [],
    }
    client = Client(PORT, timeout_s=5.0)
    sessions: dict[str, Any] = {}
    source_active = False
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
        if before.get("status") != 0 or before.get("free", 0) < 35:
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
            delay_ms=0,
            width_ms=1,
            interval_ms=0,
            count=1,
            lease_ms=1000,
        )
        safe_a(call("A", "query", query="status"))
        call("A", "a_campaign_rule_begin", nodes=1, stages=1, timeout_ms=900)
        call(
            "A",
            "a_campaign_rule_node",
            index=0,
            kind=node[0],
            lo=node[1],
            hi=node[2],
            aux_lo=node[3],
            aux_hi=node[4],
            age_ms=node[5],
        )
        node_fields = call("A", "a_campaign_rule_node_readback", index=0)
        expected_node = dict(
            zip(
                ("node_kind", "lo", "hi", "aux_lo", "aux_hi", "age_ms"),
                node,
            )
        )
        expected_node["index"] = 0
        if any(node_fields.get(key) != value for key, value in expected_node.items()):
            raise ValueError("rule node readback mismatch")
        call(
            "A",
            "a_campaign_rule_stage",
            index=0,
            first=0,
            count=1,
            min_ms=0,
            max_ms=900,
        )
        stage = call("A", "a_campaign_rule_stage_readback", index=0)
        if any(
            stage.get(key) != value
            for key, value in {
                "index": 0,
                "first": 0,
                "count": 1,
                "min_ms": 0,
                "max_ms": 900,
            }.items()
        ):
            raise ValueError("rule stage readback mismatch")
        summary = call("A", "a_campaign_rule_readback")
        expected_summary = {
            "nodes": 1,
            "stages": 1,
            "node_mask": 1,
            "stage_mask": 1,
            "timeout_ms": 900,
            "hash": rule_hash(node),
            "valid": 1,
            "sampled_pwm": 1,
        }
        if any(summary.get(key) != value for key, value in expected_summary.items()):
            raise ValueError("rule summary readback mismatch")
        call(
            "A",
            "a_campaign_predicate",
            minimum_mv=6500,
            maximum_mv=7000,
            cooldown_ms=0,
            timeout_ms=1000,
        )
        ready = call("A", "a_campaign_commit")
        if (
            ready.get("ready") != 1
            or ready.get("trig") != 8
            or ready.get("rule_nodes") != 1
            or ready.get("rule_stages") != 1
            or ready.get("total") != 1
        ):
            raise ValueError("Board A campaign not ready")
        safe_a(call("A", "query", query="status"))

        lease = call("B", "source_lease", lease_ms=3000)
        if lease.get("source_lease_active") != 1:
            raise ValueError("Board B source lease rejected")
        source_active = True
        call("B", "gpu_period", period_counts=8059)
        call("B", "gpu_duty", compare_counts=2418)
        call("B", "gpu_out", mode="on")
        call("B", "dac_s", millivolts=settings["sense_mv"])
        source = call("B", "query", query="status")
        if (
            source.get("out") != 1
            or source.get("per") != 8059
            or source.get("cmp") != 2418
            or source.get("dacs") != settings["sense_mv"]
        ):
            raise ValueError("Board B stimulus mismatch")
        safe_a(call("A", "query", query="status"))
        report["run_start"] = call(
            "A", "a_campaign_run_unwired", ack_reduced_protection=1
        )
        deadline = time.monotonic() + 1.8
        while time.monotonic() < deadline:
            final = call("A", "a_campaign_status")
            if final.get("state") in (3, 4, 5, 6):
                break
            time.sleep(0.06)
        else:
            raise TimeoutError("Board A campaign did not terminate")
        report["campaign_final"] = final
        if expected_match:
            if (
                final.get("state") != 4
                or final.get("attempt") != 1
                or final.get("error") != 0
                or final.get("events") != 2
                or final.get("trig_loss") != 0
                or final.get("rule_samples", 0) < settings["min_samples"]
            ):
                raise ValueError("matching run rule did not complete one action")
        elif (
            final.get("state") != 6
            or final.get("error") != 7
            or final.get("attempt") != 0
            or final.get("events") != 0
            or final.get("rule_samples", 0) < settings["min_samples"]
        ):
            raise ValueError("nonmatching run rule caused an action")
        report["flash_after"] = call("A", "a_flash_status")
        if (
            report["flash_after"].get("status") != 0
            or report["flash_after"].get("used", 0) <= before["used"]
        ):
            raise ValueError("Board A journal did not advance")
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
        if source_active and "B" in sessions:
            for label, operation, params in (
                ("cleanup_b_gpu", "gpu_out", {"mode": "z"}),
                ("cleanup_b_dac_s", "dac_s", {"mode": "off"}),
                ("cleanup_b_lease", "source_lease", {"lease_ms": 0}),
            ):
                try:
                    report[label] = parsed(
                        client.request(sessions["B"], operation, **params), "B"
                    )
                except Exception as error:  # noqa: BLE001 - preserve cleanup failure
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
    parser.add_argument("--case", choices=sorted(CASES), required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    return run(args.case, args.output)


if __name__ == "__main__":
    raise SystemExit(main())
