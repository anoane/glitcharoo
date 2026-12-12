"""Independently adjudicate pinned, targetless RAM mixed-rule bench evidence.

The original physical runners reported false because their postchecks assumed
an ideal carrier period at output handoff or let the Pico A session expire
after a successful reject run. This validator retains those failures and
qualifies only the observations supported by the raw files.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path
from typing import Any

from board_a_host.protocol import Decoder, uart_line

ROOT = Path(__file__).resolve().parent
EXPECTED_SHA256 = {
    "physical-ram-mixed-rule-match-capture.json": (
        "61153e8921ee15133e7a9370f11a0df6cf9f8632c5ed5faf7cae38f68f5ec43b"
    ),
    "physical-ram-mixed-rule-match-capture-reviewed.json": (
        "15a1539795ff614d4f7379ea8e31fa8b13ab70fab69cdcf542b1e908efb8e859"
    ),
    "physical-ram-mixed-rule-capture-oracle-failed-safe-readback.json": (
        "24db0f3f5e9f9dd641ec096a469e8f6e56bfccc86c44c899d61161fc084eedea"
    ),
    "physical-ram-mixed-rule-match-capture-recovery.json": (
        "25ebf8d76105cf7cd0b2975cb6ce4c71834d787ba4ded14f49e790e0ab8d034d"
    ),
    "physical-ram-mixed-rule-reject.json": (
        "c4bb4fbdc2b8183384fcc27ffbe58c07b1e8713f13e545103f485197ad1f7c34"
    ),
    "physical-ram-mixed-rule-reject-recovery.json": (
        "cfb3ecf83035d132f57535570ed02118ee72bcb2262cf41430f2430845ef899f"
    ),
    "board-a-after-ram-mixed-rule-validation.json": (
        "6a81b854897765189697c76f0cdde1ff5f292e64eba30991ca7f87e68948aa1f"
    ),
}
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
PICO_ID = [0x2E8A, 0x000A, "B182FB16D12053F4"]
A_ID = {
    "ext": A_PROFILE,
    "fw": "dutbus",
    "ver": 3,
    "profile": "connected_hrtim",
    "hclk": 170000000,
    "clk": "HSE",
}
B_ID = {
    "ext": B_PROFILE,
    "fw": "tester",
    "ver": 3,
    "profile": "dual_mode",
    "hclk": 170000000,
    "clk": "HSE",
    "acq": 1,
}
APP_SHA256 = "e29011d0d9fb2b0ede5f41401dec9037ed3efcc64ab61b8ea2179bb84fb9c856"
FULL_SHA256 = "e344247db22a5aa278c5fb5fe9afbe2f2391fadfeb420907a90df24c4d235cd5"
FLASH_FIELDS = {"status": 0, "used": 2028, "free": 20, "next_seq": 2028}
CONFIG_RECORDS = 33
CONFIG_PAYLOADS = (
    (0, 1, 20261212),
    (1, 1, 1),
    (2, 1, 1),
    (3, 8, 2048),
    (4, 0, 300000000),
    (5, 1000000, 0),
    (6, 1, 1000000000),
    (7, 1, 0),
    (8, 480, 0),
    (9, 0, 0),
    (10, 0, 0),
    (11, 0, 0),
    (12, 0, 0),
    (13, 0, 0),
    (14, 0, 0),
    (15, 0, 0),
    (16, 2, 0),
    (17, 0, 900),
    (18, 1100, 0),
    (19, 1000, 3306),
    (65392, 65539, 900),
    (65393, 3896231542, 1),
    (65280, 1, 70),
    (65281, 95, 240),
    (65282, 260, 0),
    (65283, 2, 900),
    (65284, 1100, 0),
    (65285, 0, 1),
    (65286, 5, 0),
    (65287, 0, 0),
    (65288, 0, 0),
    (65376, 0, 3),
    (65377, 0, 900),
)


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def digest(raw: bytes) -> str:
    return hashlib.sha256(raw).hexdigest()


def load_pinned(name: str) -> dict[str, Any]:
    raw = (ROOT / name).read_bytes()
    require(digest(raw) == EXPECTED_SHA256[name], "input SHA-256 mismatch: " + name)
    parsed = json.loads(raw)
    require(type(parsed) is dict, "input is not a JSON object: " + name)
    return parsed


def check_transport(report: dict[str, Any], name: str) -> dict[str, int]:
    require(type(report.get("pico_raw_hex")) is str, "Pico bytes missing: " + name)
    decoder = Decoder()
    frames = decoder.feed(bytes.fromhex(report["pico_raw_hex"]))
    decoder.finish()
    operations = report.get("operations", [])
    require(type(operations) is list, "operations missing: " + name)
    for index, operation in enumerate(operations):
        require(type(operation) is dict, "operation type: " + name)
        raw_uart = bytes.fromhex(operation["uart_hex"])
        require(
            uart_line(raw_uart) == operation["reply"],
            "UART field mismatch: " + name + ":" + str(index),
        )
    return {
        "crc_valid_pico_frames": len(frames),
        "uart_replies_checked": len(operations),
    }


def check_identity(report: dict[str, Any], name: str) -> None:
    hello = report.get("hello")
    if not isinstance(hello, dict):
        raise TypeError("HELLO missing: " + name)
    require(
        hello.get("a_profile") == A_PROFILE and hello.get("b_profile") == B_PROFILE,
        "Pico profile mismatch: " + name,
    )
    require(
        hello.get("firmware") == "pico_v61"
        and hello.get("version") == 61
        and hello.get("protocol") == 1,
        "Pico firmware mismatch: " + name,
    )
    if "pico_id" in report:
        require(report["pico_id"] == PICO_ID, "Pico USB identity mismatch: " + name)
    else:
        require(
            report.get("pico_serial") == PICO_ID[2], "Pico serial mismatch: " + name
        )
    for device, expected in (("a", A_ID), ("b", B_ID)):
        identity = report.get("identity_" + device)
        require(
            type(identity) is dict
            and all(identity.get(key) == value for key, value in expected.items()),
            "Board identity mismatch: " + name + ":" + device,
        )


def check_safe(a: dict[str, Any], b: dict[str, Any], name: str) -> None:
    safe_a = {
        "armed": 0,
        "out": 0,
        "dac_on": 0,
        "flt": 0,
        "pa9": 1,
        "pa10": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    safe_b = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "passive": 1,
        "source_lease_active": 0,
        "target_sim": 0,
        "acq_busy": 0,
        "watch": 0,
    }
    require(
        all(a.get(key) == value for key, value in safe_a.items()),
        "Board A unsafe: " + name,
    )
    require(
        all(b.get(key) == value for key, value in safe_b.items()),
        "Board B unsafe: " + name,
    )


def check_flash(fields: dict[str, Any], name: str) -> None:
    require(
        all(fields.get(key) == value for key, value in FLASH_FIELDS.items()),
        "flash status changed: " + name,
    )


def check_recovery(report: dict[str, Any], name: str, *, found: bool) -> dict[str, Any]:
    require(report.get("passed") is True, "recovery failed: " + name)
    check_identity(report, name)
    check_safe(report["status_a"], report["status_b"], name)
    check_flash(report["flash"], name)
    campaign = report["campaign"]
    expected_state = 3 if found else 6
    expected_error = 0 if found else 7
    expected_events = 2 if found else 0
    count = 37 if found else 35
    require(
        campaign.get("state") == expected_state
        and campaign.get("error") == expected_error
        and campaign.get("events") == expected_events
        and campaign.get("log_used") == count
        and campaign.get("storage") == "ram"
        and campaign.get("volatile") == 1
        and campaign.get("log_volatile") == 1
        and campaign.get("trig") == 8
        and campaign.get("trig_loss") == 0
        and campaign.get("rule_samples", 0) > 0
        and campaign.get("trig_n", 0) > 0,
        "Board A campaign state mismatch: " + name,
    )
    records = report["ram_records"]
    require(
        type(records) is list and len(records) == count,
        "RAM record count mismatch: " + name,
    )
    require(
        all(
            row.get("kind") == "OK"
            and row.get("seq") == index
            and row.get("attempt") == 0
            for index, row in enumerate(records)
        ),
        "RAM record sequence/attempt mismatch: " + name,
    )
    require(
        all(row.get("event") == 6 for row in records[:CONFIG_RECORDS]),
        "RAM configuration prefix mismatch: " + name,
    )
    require(
        [
            (row.get("flags"), row.get("data0"), row.get("data1"))
            for row in records[:CONFIG_RECORDS]
        ]
        == list(CONFIG_PAYLOADS),
        "RAM configuration payload mismatch: " + name,
    )
    suffix = [1, 2, 3, 5] if found else [1, 5]
    require(
        [row.get("event") for row in records[CONFIG_RECORDS:]] == suffix,
        "RAM event order mismatch: " + name,
    )
    terminal = records[-1]
    require(
        terminal.get("flags") == expected_state
        and terminal.get("data0") == 0
        and terminal.get("data1") == expected_error,
        "RAM terminal mismatch: " + name,
    )
    if found:
        result = records[-2]
        start = records[-3]
        require(
            records[-4].get("data0") == 1
            and records[-4].get("data1") == 1
            and start.get("data0") == 0
            and start.get("data1") == 1
            and start.get("flags") == 0
            and result.get("flags") == 3
            and result.get("data0") == 2
            and 900 <= result.get("data1", -1) <= 1100
            and 300 <= result["uptime_ms"] - start["uptime_ms"] <= 305,
            "RAM action/result mismatch: " + name,
        )
        return {
            "state": expected_state,
            "events": expected_events,
            "configuration_records": CONFIG_RECORDS,
            "run_records": len(suffix),
            "result_sense_mv": result["data1"],
            "attempt_start_to_result_ms": result["uptime_ms"] - start["uptime_ms"],
            "trigger_pwm_period_ticks": campaign["trig_per"],
            "trigger_pwm_high_ticks": campaign["trig_hi"],
        }
    start = records[-2]
    require(
        start.get("data0") == 1
        and start.get("data1") == 1
        and start.get("flags") == 0
        and terminal["uptime_ms"] - start["uptime_ms"] == 900,
        "RAM timeout duration mismatch: " + name,
    )
    return {
        "state": expected_state,
        "error": expected_error,
        "events": expected_events,
        "configuration_records": CONFIG_RECORDS,
        "run_records": len(suffix),
        "trigger_wait_to_timeout_ms": terminal["uptime_ms"] - start["uptime_ms"],
        "trigger_pwm_period_ticks": campaign["trig_per"],
        "trigger_pwm_high_ticks": campaign["trig_hi"],
    }


def check_capture(report: dict[str, Any], name: str, *, found: bool) -> dict[str, int]:
    check_identity(report, name)
    baseline = report["line_baseline"]
    action = report["line_action_window"]
    for label, capture, minimum in (
        ("baseline", baseline, 1000),
        ("action", action, 10000),
    ):
        require(capture.get("kind") == "OK", "B capture reply: " + name + ":" + label)
        require(
            capture.get("n", 0) >= minimum
            and all(capture.get(key) == 0 for key in ("miss", "extra", "ovf", "gaps"))
            and 1450000 <= capture.get("per_mean", 0) <= 1520000,
            "B capture incomplete/lossy: " + name + ":" + label,
        )
    require(
        400000 <= baseline.get("hi_max", 0) <= 500000,
        "B passive LINE baseline high time: " + name,
    )
    delta = action["hi_max"] - baseline["hi_max"]
    if found:
        require(
            850000 <= action["hi_max"] <= 1000000 and delta >= 117000,
            "B LINE action excursion absent: " + name,
        )
        require(
            700000 <= action["per_min"] <= 1520000
            and 1450000 <= action["per_max"] <= 2000000,
            "B LINE transition period out of observed bound: " + name,
        )
    else:
        require(
            0 <= delta <= 59000
            and 1450000 <= action["per_min"] <= action["per_max"] <= 1520000,
            "B LINE nonmatch excursion or period anomaly: " + name,
        )
    return {
        "baseline_periods": baseline["n"],
        "action_window_periods": action["n"],
        "baseline_high_max_ps": baseline["hi_max"],
        "action_high_max_ps": action["hi_max"],
        "high_max_delta_ps": delta,
        "action_period_min_ps": action["per_min"],
        "action_period_mean_ps": action["per_mean"],
        "action_period_max_ps": action["per_max"],
        "reported_capture_loss": sum(
            action[key] for key in ("miss", "extra", "ovf", "gaps")
        ),
    }


def check_full_flash(validation: dict[str, Any]) -> dict[str, Any]:
    after = (ROOT / "board-a-after-ram-mixed-rule-full-flash.bin").read_bytes()
    before = (ROOT / "board-a-after-ram-found-exhaust-full-flash.bin").read_bytes()
    application = (ROOT / "board-a-ram-unwired-source-candidate.bin").read_bytes()
    require(len(after) == len(before) == 524288, "full flash readback size")
    require(digest(after) == FULL_SHA256, "full flash readback SHA-256")
    require(after == before, "Board A full flash changed during RAM runs")
    require(
        len(application) == 73284
        and digest(application) == APP_SHA256
        and after[: len(application)] == application,
        "installed Board A application mismatch",
    )
    journal = after[0x70000:]
    require(len(journal) == 65536, "journal region size")
    for slot in range(2048):
        record = journal[slot * 32 : (slot + 1) * 32]
        if slot >= 2028:
            require(record == b"\xff" * 32, "journal free slot not erased")
            continue
        magic, tag, sequence = struct.unpack_from("<III", record)
        event = (tag >> 16) & 0xFF
        crc = struct.unpack_from("<I", record, 28)[0]
        require(
            magic == 0x46494C47
            and tag >> 24 == 1
            and 1 <= event <= 6
            and sequence == slot
            and zlib.crc32(record[:28]) == crc,
            "journal record invalid at slot " + str(slot),
        )
    require(
        validation.get("application_bytes") == len(application)
        and validation.get("application_sha256") == APP_SHA256
        and validation.get("readback_sha256") == FULL_SHA256
        and validation.get("exact_journal_preserved") is True
        and validation.get("previous_journal_used") == 2028
        and validation.get("journal")
        == {"free": 20, "last_sequence": 2027, "used": 2028},
        "full flash validator result mismatch",
    )
    return {
        "installed_application_bytes": len(application),
        "installed_application_sha256": APP_SHA256,
        "readback_bytes": len(after),
        "readback_sha256": FULL_SHA256,
        "journal_used": 2028,
        "journal_free": 20,
        "journal_exactly_unchanged": True,
        "journal_crc_valid_records": 2028,
    }


def adjudicate() -> dict[str, Any]:
    inputs = {name: load_pinned(name) for name in EXPECTED_SHA256}
    first = inputs["physical-ram-mixed-rule-match-capture.json"]
    second = inputs["physical-ram-mixed-rule-match-capture-reviewed.json"]
    first_status = inputs[
        "physical-ram-mixed-rule-capture-oracle-failed-safe-readback.json"
    ]
    match_recovery = inputs["physical-ram-mixed-rule-match-capture-recovery.json"]
    reject = inputs["physical-ram-mixed-rule-reject.json"]
    reject_recovery = inputs["physical-ram-mixed-rule-reject-recovery.json"]
    validation = inputs["board-a-after-ram-mixed-rule-validation.json"]
    transport = {
        name: check_transport(report, name)
        for name, report in inputs.items()
        if "pico_raw_hex" in report
    }
    match_captures = []
    for report, name in (
        (first, "physical-ram-mixed-rule-match-capture.json"),
        (second, "physical-ram-mixed-rule-match-capture-reviewed.json"),
    ):
        require(report.get("passed") is False, "preserved runner outcome: " + name)
        require(
            report.get("error") == "ValueError: Board B LINE action capture lost edges",
            "unexpected runner failure: " + name,
        )
        check_flash(report["flash_before"], name)
        check_flash(report["flash_final"], name)
        check_safe(report["final_a"], report["final_b"], name)
        match_captures.append(check_capture(report, name, found=True))
    require(
        match_captures[0]["action_period_min_ps"] < 1000000
        and match_captures[1]["action_period_max_ps"] > 1600000,
        "phase-boundary period anomalies missing",
    )
    require(first_status.get("passed") is True, "first match recovery failed")
    check_identity(first_status, "first match safe readback")
    check_safe(
        first_status["status_a"], first_status["status_b"], "first match safe readback"
    )
    check_flash(first_status["flash"], "first match safe readback")
    require(
        first_status["campaign"].get("state") == 3
        and first_status["campaign"].get("error") == 0
        and first_status["campaign"].get("events") == 2
        and first_status["campaign"].get("log_used") == 37,
        "first match Board A terminal mismatch",
    )
    match_board_a = check_recovery(match_recovery, "match RAM recovery", found=True)
    require(
        reject.get("passed") is False and reject.get("error") is None,
        "reject runner outcome",
    )
    check_identity(reject, "reject raw")
    require(
        "session_lease_expired" in reject.get("final_a_error", "")
        and "unknown_session" in reject.get("flash_final_error", ""),
        "reject Pico session failure not preserved",
    )
    check_safe(
        reject["recovery_final_a"], reject["recovery_final_b"], "reject raw recovery"
    )
    check_flash(reject["flash_before"], "reject flash before")
    check_flash(reject["flash_after"], "reject flash after")
    reject_capture = check_capture(reject, "reject raw", found=False)
    reject_board_a = check_recovery(reject_recovery, "reject RAM recovery", found=False)
    require(
        reject["ram_records"] == reject_recovery["ram_records"]
        and reject["campaign_final"] == reject_recovery["campaign"],
        "reject raw/recovery record disagreement",
    )
    flash = check_full_flash(validation)
    return {
        "schema": "glitcharoo.ram-mixed-rule-adjudication/1",
        "qualified_targetless_action_observed": True,
        "qualified_no_action_on_nonmatch": True,
        "inputs_sha256": EXPECTED_SHA256,
        "transport_checks": transport,
        "match": {
            "board_a": match_board_a,
            "board_b_captures": match_captures,
            "runner_failures_preserved": [
                "first rejected one 794117 ps shortened transition period",
                "second rejected one 1752941 ps lengthened transition period",
            ],
        },
        "reject": {
            "board_a": reject_board_a,
            "board_b_capture": reject_capture,
            "runner_failure_preserved": (
                "Pico A session lease expired after successful core checks and STOP; "
                "fresh exact-ID recovery found both boards safe"
            ),
        },
        "board_a_flash": flash,
        "limits": [
            "Board B supplied synthetic PWM-IN and SENSE; no target MCU or rail was connected.",
            "Aggregate LINE extrema and zero reported loss do not prove every carrier cycle.",
            "The two output-handoff period anomalies prevent a clean periodic-waveform claim.",
            "Trigger-to-output electrical latency and rail voltage were not measured.",
            "FI_LOG? returns decoded RAM fields, so RAM record CRC bytes cannot be recomputed offline.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("output already exists: " + str(args.output))
    report = adjudicate()
    args.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
    print(
        json.dumps(
            {
                "qualified_targetless_action_observed": report[
                    "qualified_targetless_action_observed"
                ],
                "qualified_no_action_on_nonmatch": report[
                    "qualified_no_action_on_nonmatch"
                ],
                "board_a_flash": report["board_a_flash"],
            },
            sort_keys=True,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
