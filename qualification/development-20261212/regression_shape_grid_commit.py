"""Adjudicate saved, no-output Board A shape-grid COMMIT evidence offline."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from typing import Any

from board_a_host import shape_campaign, us_campaign
from board_a_host.protocol import REQUEST, Decoder

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = ROOT / "qualification/development-20261212"
EXAMPLES = ROOT / "board_a_host/examples"
CASES = (
    ("physical-shape-grid-commit-only-second.json", "shape_campaign_331.json"),
    ("physical-shape-grid-commit-only-32.json", "shape_campaign_32_commit_only.json"),
    (
        "physical-shape-grid-commit-only-piecewise.json",
        "shape_campaign_piecewise_anchor_commit_only.json",
    ),
    (
        "physical-shape-grid-commit-only-ramp-triangle.json",
        "shape_campaign_ramp_triangle_fields_commit_only.json",
    ),
    (
        "physical-shape-grid-commit-only-six-fields-a.json",
        "shape_campaign_six_fields_a_commit_only.json",
    ),
    (
        "physical-shape-grid-commit-only-six-fields-b.json",
        "shape_campaign_six_fields_b_commit_only.json",
    ),
)
PICO_ID = [0x2E8A, 0x000A, "B182FB16D12053F4"]
ALLOWED_USB_OPS = {
    "hello",
    "open",
    "close",
    "keepalive",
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


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def load_json(path: Path) -> dict[str, Any]:
    value = json.loads(path.read_text())
    require(type(value) is dict, "JSON object required: " + str(path))
    return value


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        raise FileExistsError(str(args.output))

    cases = []
    varied_fields: set[str] = set()
    total_candidates = 0
    total_usb_requests = 0
    for evidence_name, config_name in CASES:
        evidence = load_json(EVIDENCE / evidence_name)
        config_path = EXAMPLES / config_name
        config_bytes = config_path.read_bytes()
        config = shape_campaign.validate(json.loads(config_bytes))
        preview = shape_campaign.render(config)
        count = preview["candidate_count"]
        require(evidence.get("passed") is True, evidence_name + " failed")
        recorded_hash = evidence.get("shape_config_sha256")
        require(
            recorded_hash == sha256(config_bytes)
            or (recorded_hash is None and evidence_name == CASES[0][0]),
            evidence_name + " config hash mismatch",
        )
        shape_steps = (
            preview["base_shape_typed_preview"] + preview["shape_grid_typed_preview"]
        )
        actual_steps = [
            entry
            for entry in evidence["operations"]
            if entry["operation"].startswith("a_campaign_shape_")
            and entry["operation"] != "a_campaign_shape_grid_readback"
        ]
        require(
            len(actual_steps) == len(shape_steps), evidence_name + " shape step count"
        )
        require(
            all(
                actual["operation"] == planned["operation"]
                and actual["params"] == planned["params"]
                for actual, planned in zip(actual_steps, shape_steps)
            ),
            evidence_name + " shape plan/axis order",
        )
        require(evidence.get("output_start_requests") == 0, "output start declared")
        committed = evidence["committed"]
        grid = evidence["grid"]
        require(
            all(
                committed.get(key) == value
                for key, value in {
                    "state": 0,
                    "ready": 1,
                    "total": count,
                    "storage": "ram",
                    "volatile": 1,
                    "log_volatile": 0,
                    "log_used": 0,
                    "flash_used": 2028,
                    "dac_on": 0,
                }.items()
            ),
            evidence_name + " COMMIT mismatch",
        )
        require(
            all(
                grid.get(key) == value
                for key, value in {
                    "axes": len(config["axes"]),
                    "total": count,
                    "ready": 1,
                    "anchor_mask": (1 << len(config["shape"]["anchors"])) - 1,
                }.items()
            ),
            evidence_name + " grid mismatch",
        )
        us_campaign._safe(evidence["status_committed"])
        us_campaign._safe(evidence["status_final"])
        flash_before = evidence["flash_before"]
        flash_after = evidence["flash_after"]
        require(
            all(
                flash_before.get(key) == flash_after.get(key)
                for key in ("status", "used", "free", "next_seq")
            ),
            evidence_name + " journal counters changed",
        )
        require(
            (
                flash_after.get("status"),
                flash_after.get("used"),
                flash_after.get("free"),
            )
            == (0, 2028, 20),
            evidence_name + " journal status mismatch",
        )
        operations = [entry["operation"] for entry in evidence["operations"]]
        require(operations.count("a_campaign_commit_ram_unwired") == 1, "COMMIT count")
        require(operations.count("a_campaign_clear") == 2, "CLEAR count")
        require(operations[-2:] == ["a_campaign_clear", "query"], "final clear order")
        require(set(operations) <= ALLOWED_USB_OPS, "unexpected recorded operation")
        transmitted = []
        for item in evidence["pico_transmissions"]:
            decoder = Decoder()
            packets = decoder.feed(bytes.fromhex(item["request_hex"]))
            decoder.finish()
            require(
                len(packets) == 1 and packets[0]["type"] == REQUEST, "Pico TX frame"
            )
            transmitted.append(packets[0]["payload"].get("op"))
        require(
            set(transmitted) <= ALLOWED_USB_OPS, "output-start request in raw Pico TX"
        )
        require(
            transmitted.count("a_campaign_commit_ram_unwired") == 1,
            "raw Pico COMMIT count",
        )
        require(transmitted.count("close") == 1, "Pico close count")
        varied_fields.update(
            axis["field"] for axis in config["axes"] if axis["choices"] > 1
        )
        total_candidates += count
        total_usb_requests += len(transmitted)
        cases.append(
            {
                "evidence": evidence_name,
                "config": config_name,
                "candidates": count,
                "axes": len(config["axes"]),
                "ram_record_reserve": preview["ram_record_reserve_connected"],
                "raw_usb_requests": len(transmitted),
                "shape": config["shape"]["kind"],
            }
        )

    require(
        varied_fields == set(shape_campaign.SWEEP_FIELD_IDS),
        "not all 16 shape fields varied",
    )
    require(total_candidates == 88, "aggregate candidate count")
    backup = (EVIDENCE / "board-a-pre-shape-grid-full-512k.bin").read_bytes()
    final = (EVIDENCE / "board-a-shape-grid-final-full-512k.bin").read_bytes()
    old_image = (
        EVIDENCE / "board-a-rule-tim3-offset-admission-candidate.bin"
    ).read_bytes()
    new_image = (
        EVIDENCE / "board-a-connected-shape-grid-c89-source-only.bin"
    ).read_bytes()
    require(len(backup) == len(final) == 0x80000, "512 KiB flash readback")
    require(backup[: len(old_image)] == old_image, "preflash application")
    require(final[: len(new_image)] == new_image, "final application")
    require(backup[0x70000:] == final[0x70000:], "journal changed")
    stack = (EVIDENCE / "board-a-shape-grid-final-stack.bin").read_bytes()
    require(len(stack) == 6372, "stack span length")
    untouched = 0
    marker = (0x5A5A5A5A).to_bytes(4, "little")
    for offset in range(0, len(stack), 4):
        if stack[offset : offset + 4] != marker:
            break
        untouched += 4
    require(untouched >= 1024, "stack margin below review floor")
    final_state = load_json(EVIDENCE / "physical-shape-grid-final-state.json")
    require(final_state.get("passed") is True, "final safe preflight")
    require(final_state.get("pico_id") == PICO_ID, "final Pico identity")
    require(final_state.get("board_b_observer_available") is False, "Board B status")
    us_campaign._safe(final_state["status_a"])
    require(final_state["flash_a"].get("used") == 2028, "final journal record count")
    watcher = load_json(
        EVIDENCE / "unattended-rule-tim3-20261212T100829Z-2315673f.json"
    )
    require(len(watcher.get("polls", [])) == 40, "watcher poll count")
    require(not watcher.get("case_reports"), "unexpected watcher output case")
    report = {
        "kind": "offline_shape_grid_commit_regression",
        "passed": True,
        "classification": "physical_configuration_and_readback_only_no_output_start",
        "cases": cases,
        "case_count": len(cases),
        "candidate_count": total_candidates,
        "varied_shape_fields": sorted(varied_fields),
        "raw_pico_usb_requests": total_usb_requests,
        "board_a_application_sha256": sha256(new_image),
        "board_a_journal_sha256": sha256(final[0x70000:]),
        "journal_byte_identical": True,
        "stack_untouched_leading_bytes": untouched,
        "stack_observed_used_upper_bound_bytes": len(stack) - untouched,
        "board_b_uart_available": False,
        "watcher_polls": 40,
        "watcher_output_cases": 0,
        "line_and_rail_waveform_qualified": False,
    }
    args.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
    print(
        json.dumps(
            {
                key: report[key]
                for key in (
                    "passed",
                    "case_count",
                    "candidate_count",
                    "raw_pico_usb_requests",
                )
            },
            sort_keys=True,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
