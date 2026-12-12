"""Qualify the optional shape grid through RAM COMMIT without starting output.

Run only after the unattended watcher has exited and exact Board A/Pico images
have been installed and independently read back. Board B is never opened here.
"""

from __future__ import annotations

# ruff: noqa: UP045 - Optional annotations also parse on Python 3.9.
import argparse
import hashlib
import json
from pathlib import Path
from typing import Any, Optional

from serial.tools import list_ports

from board_a_host import shape_campaign, us_campaign
from board_a_host.live import Client
from board_a_host.protocol import unwrap_uart

PICO_PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
ROOT = Path(__file__).resolve().parents[2]
SHAPE_EXAMPLE = ROOT / "board_a_host/examples/shape_campaign_331.json"
US_EXAMPLE = ROOT / "board_a_host/examples/us_campaign_331.json"
ALLOWED_OPERATIONS = {
    "query",
    "a_us_status",
    "a_campaign_status",
    "a_flash_status",
    "a_campaign_clear",
    "set_period",
    "set_limits",
    "a_campaign_shape_plan",
    "a_campaign_shape_timing",
    "a_campaign_shape_anchor",
    "a_campaign_shape_dormant_anchor",
    "a_campaign_shape_lateness",
    "a_campaign_shape_compile",
    "a_campaign_shape_readback",
    "a_campaign_shape_anchor_readback",
    "a_campaign_shape_dormant_anchor_readback",
    "a_campaign_shape_axis",
    "a_campaign_shape_axis_readback",
    "a_campaign_shape_grid_readback",
    "a_campaign_rule_begin",
    "a_campaign_rule_node",
    "a_campaign_rule_node_readback",
    "a_campaign_rule_stage",
    "a_campaign_rule_stage_readback",
    "a_campaign_rule_readback",
    "a_campaign_response_begin",
    "a_campaign_response_node",
    "a_campaign_response_node_readback",
    "a_campaign_response_readback",
    "a_campaign_commit_ram_unwired",
}
SHAPE_REPORT_OPERATIONS = {
    "a_campaign_shape_plan",
    "a_campaign_shape_timing",
    "a_campaign_shape_lateness",
    "a_campaign_shape_compile",
    "a_campaign_shape_readback",
}


def expect(actual: dict[str, Any], expected: dict[str, Any], label: str) -> None:
    wrong = {
        key: (actual.get(key), value)
        for key, value in expected.items()
        if actual.get(key) != value
    }
    if wrong:
        raise ValueError(label + " readback mismatch: " + str(wrong))


def run(output: Path, shape_file: Path, expected_candidates: int) -> int:
    if output.exists():
        raise FileExistsError(str(output))
    report: dict[str, Any] = {
        "kind": "physical_shape_grid_ram_commit_only",
        "passed": False,
        "output_start_requests": 0,
        "operations": [],
    }
    client: Optional[Client] = None
    try:
        ports = [port for port in list_ports.comports() if port.device == PICO_PORT]
        if (
            len(ports) != 1
            or (
                ports[0].vid,
                ports[0].pid,
                ports[0].serial_number,
            )
            != PICO_ID
        ):
            raise ValueError("exact Pico 2 W USB identity is unavailable")
        report["pico_id"] = PICO_ID
        shape_bytes = shape_file.read_bytes()
        report["shape_config_sha256"] = hashlib.sha256(shape_bytes).hexdigest()
        report["shape_config_path"] = str(shape_file.resolve())
        shape_config = shape_campaign.validate(json.loads(shape_bytes))
        preview = shape_campaign.render(shape_config)
        us_config = us_campaign.validate(json.loads(US_EXAMPLE.read_text()))
        if (
            shape_config["carrier"] != us_config["carrier"]
            or shape_config["rule"] != us_config["rule"]
            or shape_config["response"] != us_config["response"]
            or preview["candidate_count"] != expected_candidates
            or preview["ram_record_reserve_connected"] > 128
        ):
            raise ValueError("offline examples or RAM bounds changed")
        client = Client(PICO_PORT, timeout_s=5.0)
        hello = client.discover()
        report["hello"] = hello
        expect(hello, {"a_profile": A_PROFILE}, "Pico profile")
        session, identity = client.open("A")
        identity_fields = us_campaign._parsed(identity, "A")
        expect(
            identity_fields,
            {
                "fw": "dutbus",
                "ver": 3,
                "baud": 921600,
                "ext": A_PROFILE,
                "profile": "connected_hrtim",
                "hclk": 170000000,
            },
            "Board A identity",
        )
        report["identity_a"] = identity_fields

        def call(operation: str, **params: Any) -> dict[str, Any]:
            if operation not in ALLOWED_OPERATIONS:
                raise ValueError(
                    "output or unsupported operation prohibited: " + operation
                )
            lease = client.request(session, "keepalive")
            expect(lease, {"ok": True, "lease_ms": 5000}, "Pico session lease")
            payload = client.request(session, operation, **params)
            if operation in SHAPE_REPORT_OPERATIONS:
                # The UART status marker and shape parameter both use "kind".
                # Preserve the raw Pico reply in evidence and rename only the
                # parameter in a private copy for the generic host parser.
                raw = unwrap_uart(payload)
                if raw.count(b" kind=") != 1:
                    raise ValueError("shape reply lacks one kind parameter")
                normalized = raw.replace(b" kind=", b" shape_kind=", 1)
                parsed_payload = dict(payload)
                parsed_payload["uart_hex"] = normalized.hex()
                parsed_payload["uart_len"] = len(normalized)
                fields = us_campaign._parsed(parsed_payload, "A")
            else:
                fields = us_campaign._parsed(payload, "A")
            report["operations"].append(
                {
                    "operation": operation,
                    "params": params,
                    "reply": fields,
                    "pico_us": payload.get("pico_us"),
                    "uart_hex": payload.get("uart_hex"),
                }
            )
            return fields

        def safe() -> dict[str, Any]:
            fields = call("query", query="status")
            us_campaign._safe(fields)
            return fields

        report["status_before"] = safe()
        expect(
            call("a_us_status"),
            {"active": 0, "applied": 0, "mode": "tim3_pwm_unwired_dev"},
            "TIM3",
        )
        expect(call("a_campaign_status"), {"state": 0, "log_used": 0}, "idle campaign")
        flash_before = call("a_flash_status")
        expect(
            flash_before,
            {"status": 0, "used": 2028, "free": 20, "next_seq": 2028},
            "flash journal",
        )
        report["flash_before"] = flash_before
        safe()
        expect(
            call("a_campaign_clear"), {"state": 0, "ready": 0, "log_used": 0}, "clear"
        )
        carrier = shape_config["carrier"]
        safe()
        expect(
            call("set_period", period_counts=carrier["period_counts"]),
            {"per": carrier["period_counts"]},
            "carrier period",
        )
        safe()
        expect(
            call(
                "set_limits",
                min_counts=carrier["min_counts"],
                max_counts=carrier["max_counts"],
            ),
            {"lo": carrier["min_counts"], "hi": carrier["max_counts"]},
            "carrier limits",
        )
        safe()
        expect(
            call("a_us_status"),
            {"active": 0, "applied": 0, "mode": "tim3_pwm_unwired_dev"},
            "TIM3",
        )

        for item in preview["base_shape_typed_preview"]:
            operation = item["operation"]
            if not operation.endswith("readback"):
                safe()
            reply = call(operation, **item["params"])
            if operation == "a_campaign_shape_readback":
                expect(
                    reply,
                    {
                        "unit": "us",
                        "staged": 1,
                        "compiled": 1,
                        "events": preview["base_event_count"],
                        "shape_kind": shape_config["shape"]["kind"],
                        **{
                            key: value
                            for key, value in shape_config["shape"].items()
                            if key not in ("anchors", "kind")
                        },
                    },
                    "compiled shape",
                )
        for item in preview["shape_grid_typed_preview"]:
            operation = item["operation"]
            if operation == "a_campaign_shape_axis":
                safe()
            reply = call(operation, **item["params"])
            if operation == "a_campaign_shape_axis_readback":
                axis = shape_config["axes"][item["params"]["index"]]
                expect(
                    reply,
                    {
                        "index": item["params"]["index"],
                        "field": shape_campaign.SWEEP_FIELD_IDS[axis["field"]],
                        "anchor_index": axis["anchor_index"],
                        "first": axis["first"],
                        "step": axis["step"],
                        "choices": axis["choices"],
                    },
                    "shape axis",
                )

        us_operations = us_campaign.render(us_config)["operations"]
        rule_start = next(
            index
            for index, item in enumerate(us_operations)
            if item["operation"] == "a_campaign_rule_begin"
        )
        for item in us_operations[rule_start:]:
            if item.get("guarded"):
                safe()
            reply = call(item["operation"], **item.get("params", {}))
            if item.get("expected"):
                expect(reply, item["expected"], item["operation"])

        report["status_precommit"] = safe()
        committed = call("a_campaign_commit_ram_unwired", ack_reduced_protection=1)
        expect(
            committed,
            {
                "state": 0,
                "ready": 1,
                "total": expected_candidates,
                "storage": "ram",
                "volatile": 1,
                "log_volatile": 0,
                "log_used": 0,
                "log_free": 128,
                "flash_used": 2028,
            },
            "RAM commit",
        )
        report["committed"] = committed
        grid = call("a_campaign_shape_grid_readback")
        expect(
            grid,
            {
                "axes": len(shape_config["axes"]),
                "total": expected_candidates,
                "ready": 1,
                "anchor_mask": (1 << len(shape_config["shape"]["anchors"])) - 1,
            },
            "shape grid",
        )
        report["grid"] = grid
        report["status_committed"] = safe()
        expect(call("a_us_status"), {"active": 0, "applied": 0}, "TIM3 after commit")
        expect(
            call("a_campaign_status"),
            {"state": 0, "ready": 1, "log_used": 0},
            "campaign after commit",
        )
        flash_after = call("a_flash_status")
        expect(
            flash_after,
            {key: flash_before[key] for key in ("status", "used", "free", "next_seq")},
            "unchanged flash journal",
        )
        report["flash_after"] = flash_after
        safe()
        expect(
            call("a_campaign_clear"),
            {"state": 0, "ready": 0, "log_used": 0},
            "final clear",
        )
        report["status_final"] = safe()
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve exact physical failure
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            try:
                client.close()
            except (OSError, ValueError, TimeoutError) as error:
                report["close_error"] = type(error).__name__ + ": " + str(error)
            report["pico_raw_hex"] = bytes(client.rx).hex()
            report["pico_transmissions"] = client.tx
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in ("passed", "error", "committed", "grid")
                },
                sort_keys=True,
            )
        )
    return 0 if report["passed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--shape-config", type=Path, default=SHAPE_EXAMPLE)
    parser.add_argument("--expected-candidates", type=int, default=4)
    args = parser.parse_args()
    return run(args.output, args.shape_config, args.expected_candidates)


if __name__ == "__main__":
    raise SystemExit(main())
