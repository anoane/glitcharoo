"""Adjudicate a pinned targetless Board A RAM campaign WATCH capture.

This checks the raw Pico transport, all saved Board B TIM2 period/high pairs,
the Board A volatile log and final off state. The observed duty pulse is not a
measurement of target rail voltage or of electrical trigger-to-output delay.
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
PINNED = {
    "physical-ram-mixed-rule-match-watch.json": (
        "00e7c20d9921944816dfd666c5ad60464c4d06dd4d1a8ec1bdb4cd19ba594657"
    ),
    "physical-ram-post-watch-install-safe-readback.json": (
        "1e33c441d57149dc73a2683a945ac792fe8078fd63d4a65ebbe6af1c7d1b8843"
    ),
    "physical-ram-post-watch-final-safe-readback.json": (
        "315fc9ddceb1cc26fd1e62b1d61a04e5a4260a356941b23bc7238feafdf3a436"
    ),
    "board-a-after-ram-watch-validation.json": (
        "88004e1b3bdfa5419acc20e1ce2c9283f694a0aac9c0f30cd895733baf2afe75"
    ),
    "board-a-after-ram-watch-full-flash.bin": (
        "e344247db22a5aa278c5fb5fe9afbe2f2391fadfeb420907a90df24c4d235cd5"
    ),
    "board-a-after-ram-mixed-rule-full-flash.bin": (
        "e344247db22a5aa278c5fb5fe9afbe2f2391fadfeb420907a90df24c4d235cd5"
    ),
    "board-a-ram-unwired-source-candidate.bin": (
        "e29011d0d9fb2b0ede5f41401dec9037ed3efcc64ab61b8ea2179bb84fb9c856"
    ),
    "pico2-watch-line-candidate.uf2": (
        "96e7a53780a9284b6ab91425a52dcf5d3c628ccb458838f25aaeee3ea3d1f2a0"
    ),
    "pico2-watch-line-install.log": (
        "b5be648843ccb015062dcb8f7fdfbc3a0764a4213b812d53684fc224daa55145"
    ),
    "pico2-watch-line-preflash-rom-info.log": (
        "96b61f8fd4f07fdc529af2a98cf0fead9b5dbd5f9cf2f12461cac8b3f0098537"
    ),
}
PICO_SERIAL = "B182FB16D12053F4"
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
FLASH = {"status": 0, "used": 2028, "free": 20, "next_seq": 2028}
PICO_CONTROL_OPS = {"hello", "open", "keepalive", "close", "stop"}
EXPECTED_CONFIG = (
    (0, 1, 20261212),
    (1, 1, 1),
    (2, 1, 1),
    (3, 8, 2048),
    (4, 0, 500000000),
    (5, 1000000, 0),
    (6, 1, 1200000000),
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
    (19, 1000, None),  # measured Board A VDDA is allowed to vary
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


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def pinned(name: str) -> bytes:
    data = (ROOT / name).read_bytes()
    require(sha256(data) == PINNED[name], "input SHA-256 mismatch: " + name)
    return data


def pinned_json(name: str) -> dict[str, Any]:
    result = json.loads(pinned(name))
    require(type(result) is dict, "JSON object required: " + name)
    return result


def identity(report: dict[str, Any]) -> None:
    hello = report["hello"]
    require(
        hello.get("ok") is True
        and hello.get("firmware") == "pico_v61"
        and hello.get("version") == 61
        and hello.get("protocol") == 1
        and hello.get("session_limit") == 128
        and hello.get("a_profile") == A_PROFILE
        and hello.get("b_profile") == B_PROFILE,
        "Pico identity/profile mismatch",
    )
    require(
        report.get("pico_serial") == PICO_SERIAL
        or report.get("pico_id") == [0x2E8A, 0x000A, PICO_SERIAL],
        "Pico USB identity mismatch",
    )
    a = report["identity_a"]
    b = report["identity_b"]
    require(
        a.get("fw") == "dutbus"
        and a.get("ver") == 3
        and a.get("ext") == A_PROFILE
        and a.get("profile") == "connected_hrtim"
        and a.get("hclk") == 170000000
        and a.get("clk") == "HSE",
        "Board A identity mismatch",
    )
    require(
        b.get("fw") == "tester"
        and b.get("ver") == 3
        and b.get("ext") == B_PROFILE
        and b.get("profile") == "dual_mode"
        and b.get("hclk") == 170000000
        and b.get("clk") == "HSE"
        and b.get("acq") == 1,
        "Board B identity mismatch",
    )


def safe(a: dict[str, Any], b: dict[str, Any]) -> None:
    expected_a = {
        "armed": 0,
        "out": 0,
        "dac_on": 0,
        "flt": 0,
        "pa9": 1,
        "pa10": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    expected_b = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "passive": 1,
        "source_lease_active": 0,
        "target_sim": 0,
        "acq_busy": 0,
        "watch": 0,
    }
    require(all(a.get(k) == v for k, v in expected_a.items()), "Board A not off")
    require(all(b.get(k) == v for k, v in expected_b.items()), "Board B not passive")


def flash(fields: dict[str, Any]) -> None:
    require(all(fields.get(k) == v for k, v in FLASH.items()), "flash status changed")


def decode_one(raw_hex: str) -> dict[str, Any]:
    decoder = Decoder()
    frames = decoder.feed(bytes.fromhex(raw_hex))
    decoder.finish()
    require(len(frames) == 1, "one Pico request frame required")
    return frames[0]


def transport(report: dict[str, Any]) -> dict[str, int]:
    decoder = Decoder()
    replies = decoder.feed(bytes.fromhex(report["pico_raw_hex"]))
    decoder.finish()
    transmissions = report["pico_transmissions"]
    require(len(replies) == len(transmissions) == 199, "Pico frame count mismatch")
    paired = []
    sessions: dict[int, int] = {}
    for index, (sent, received) in enumerate(zip(transmissions, replies)):
        request = decode_one(sent["request_hex"])
        require(request["type"] == 1 and received["type"] == 2, "Pico frame type")
        require(
            request["session"] == received["session"] == sent["session"]
            and request["sequence"] == received["sequence"] == sent["sequence"],
            "Pico request/reply mismatch: " + str(index),
        )
        require(received["payload"].get("ok") is True, "Pico rejected request")
        session = request["session"]
        sessions[session] = max(sessions.get(session, 0), request["sequence"])
        paired.append((request, received))
    require(
        len(sessions) == 3 and sorted(sessions.values()) == [0, 90, 106],
        "Pico session budget changed",
    )
    operations = report["operations"]
    operation_frames = [
        (request, received)
        for request, received in paired
        if request["payload"]["op"] not in PICO_CONTROL_OPS
    ]
    require(len(operations) == 151 and len(operation_frames) == 157, "operation count")
    for index, (operation, (request, received)) in enumerate(
        zip(operations, operation_frames)
    ):
        raw_uart = bytes.fromhex(operation["uart_hex"])
        require(
            operation["operation"] == request["payload"]["op"]
            and request["payload"]
            == {"op": operation["operation"], **operation["params"]}
            and operation["uart_hex"] == received["payload"].get("uart_hex")
            and operation["reply"] == uart_line(raw_uart)
            and received["payload"].get("uart_len") == len(raw_uart)
            and received["payload"].get("device") == operation["device"]
            and received["payload"].get("queue_dropped") == 0,
            "Pico/UART operation mismatch: " + str(index),
        )
    cleanup = operation_frames[len(operations) :]
    require(
        [request["payload"] for request, _ in cleanup]
        == [
            {"op": "gpu_out", "mode": "z"},
            {"op": "dac_s", "mode": "off"},
            {"op": "source_lease", "lease_ms": 0},
            {"op": "query", "query": "status"},
            {"op": "query", "query": "status"},
            {"op": "a_flash_status"},
        ],
        "Pico cleanup operation sequence",
    )
    cleanup_replies = [
        uart_line(bytes.fromhex(received["payload"]["uart_hex"]))
        for _, received in cleanup
    ]
    require(
        cleanup_replies
        == [
            report["cleanup_b_gpu"],
            report["cleanup_b_dac_s"],
            report["cleanup_b_lease"],
            report["final_a"],
            report["final_b"],
            report["flash_final"],
        ],
        "Pico cleanup UART replies",
    )
    return {
        "crc_valid_reply_frames": len(replies),
        "matched_request_frames": len(transmissions),
        "uart_operations_checked": len(operations),
        "maximum_a_sequence": 90,
        "maximum_b_sequence": 106,
    }


def check_ram(report: dict[str, Any]) -> dict[str, int]:
    committed = report["committed"]
    run = report["run_start"]
    active = report["campaign_active_before_watch"]
    final = report["campaign_final"]
    require(
        committed.get("ready") == 1
        and committed.get("storage") == "ram"
        and committed.get("log_used") == 0
        and committed.get("volatile") == 1
        and committed.get("log_volatile") == 0,
        "RAM commit mismatch",
    )
    require(
        run.get("state") == 1
        and run.get("storage") == "ram"
        and run.get("log_used") == 34
        and run.get("log_volatile") == 1,
        "RAM run start mismatch",
    )
    require(
        active.get("state") == 2
        and active.get("storage") == "ram"
        and active.get("log_used") == 35
        and active.get("log_volatile") == 1
        and active.get("trig") == 8
        and active.get("trig_loss") == 0
        and 70 <= active.get("trig_hi", 0) <= 95
        and 240 <= active.get("trig_per", 0) <= 260
        and 900 <= active.get("trig_mv", 0) <= 1100,
        "RAM mixed trigger mismatch before WATCH",
    )
    require(
        final.get("state") == 3
        and final.get("error") == 0
        and final.get("events") == 2
        and final.get("attempt") == 0
        and final.get("storage") == "ram"
        and final.get("log_used") == 37
        and final.get("log_volatile") == 1
        and final.get("trig_loss") == 0,
        "RAM terminal mismatch",
    )
    records = report["ram_records"]
    require(len(records) == 37, "RAM record count")
    require(
        all(
            record.get("kind") == "OK"
            and record.get("seq") == index
            and record.get("attempt") == 0
            for index, record in enumerate(records)
        ),
        "RAM sequence gap",
    )
    for index, (flags, data0, data1) in enumerate(EXPECTED_CONFIG):
        record = records[index]
        require(record.get("event") == 6 and record.get("flags") == flags, "RAM config")
        require(record.get("data0") == data0, "RAM config data0")
        if data1 is None:
            require(3200 <= record.get("data1", 0) <= 3400, "Board A VDDA")
        else:
            require(record.get("data1") == data1, "RAM config data1")
    require(
        [record.get("event") for record in records[33:]] == [1, 2, 3, 5],
        "RAM event order",
    )
    require(
        records[33].get("data0") == 1
        and records[33].get("data1") == 1
        and records[34].get("data0") == 0
        and records[34].get("data1") == 1
        and records[35].get("flags") == 3
        and records[35].get("data0") == 2
        and 900 <= records[35].get("data1", 0) <= 1100
        and records[36].get("flags") == 3
        and records[36].get("data0") == 0
        and records[36].get("data1") == 0,
        "RAM action/terminal payload mismatch",
    )
    elapsed_ms = records[35]["uptime_ms"] - records[34]["uptime_ms"]
    require(500 <= elapsed_ms <= 505, "Board A action record timing")
    return {
        "configuration_records": 33,
        "run_records": 4,
        "attempt_start_to_result_ms": elapsed_ms,
        "trigger_pwm_high_ticks": active["trig_hi"],
        "trigger_pwm_period_ticks": active["trig_per"],
        "trigger_sense_mv": active["trig_mv"],
        "result_sense_mv": records[35]["data1"],
    }


def check_watch(report: dict[str, Any]) -> dict[str, Any]:
    baseline = report["line_baseline"]
    watch = report["line_transition_watch"]
    require(report["watch_started"] == {"kind": "OK", "watch": 1}, "WATCH start")
    require(
        baseline.get("n", 0) >= 20000
        and all(baseline.get(k) == 0 for k in ("miss", "extra", "ovf", "gaps"))
        and 400000 <= baseline.get("hi_mean", 0) <= 500000,
        "Board B passive baseline capture",
    )
    require(
        watch.get("kind") == "OK"
        and watch.get("n", 0) >= 500000
        and watch.get("snap") == 2048
        and watch.get("tpos") == 1023
        and all(watch.get(k) == 0 for k in ("miss", "extra", "ovf", "gaps"))
        and 1450000 <= watch.get("per_mean", 0) <= 1520000
        and 850000 <= watch.get("hi_max", 0) <= 1000000,
        "Board B WATCH summary",
    )
    offset = report["watch_offset"]
    require(offset == watch["tpos"] - 128 == 895, "WATCH dump offset")
    operations = report["operations"]
    dumps = [
        operation
        for operation in operations
        if operation["operation"] == "v2_capture_dump"
    ]
    require(len(dumps) == 73, "WATCH DUMP request count")
    recovered: list[list[int]] = []
    next_offset = offset
    for block in dumps:
        start = block["params"]["offset"]
        count = block["params"]["count"]
        require(start == next_offset and 1 <= count <= 16, "WATCH DUMP range")
        entries = block["reply"].get("d", "").split(",")
        require(len(entries) == count, "WATCH DUMP pair count")
        for entry in entries:
            pieces = entry.split(":")
            require(len(pieces) == 2, "WATCH DUMP pair syntax")
            period, pulse_high = (int(value) for value in pieces)
            require(0 < pulse_high < period < 1000, "WATCH DUMP pair bound")
            recovered.append([period, pulse_high])
        next_offset += count
    require(next_offset == watch["snap"], "WATCH DUMP coverage")
    require(
        recovered == report["watch_period_high_ticks"], "WATCH DUMP/raw pair mismatch"
    )
    high_values = [pair[1] for pair in recovered]
    action = [index for index, value in enumerate(high_values) if value >= 145]
    require(len(action) == 674, "WATCH pulse duration in carrier periods")
    require(
        action == list(range(128, 128 + 674)),
        "WATCH action plateau is not contiguous",
    )
    require(
        all(value in (125, 126) for value in high_values[:128])
        and all(value in (155, 156) for value in high_values[128:802])
        and all(value in (75, 76) for value in high_values[802:]),
        "WATCH baseline/action/bypass high-time classes",
    )
    outliers = [
        {"index": offset + index, "period_ticks": period, "high_ticks": pulse_high}
        for index, (period, pulse_high) in enumerate(recovered)
        if period not in (251, 252)
    ]
    require(
        outliers == [{"index": 1696, "period_ticks": 273, "high_ticks": 156}],
        "WATCH handoff period anomaly changed",
    )
    observed = report["watch_analysis"]
    require(
        observed.get("baseline_high_ticks") == 126
        and observed.get("passive_bypass_high_ticks") == 76
        and observed.get("restored_high_ticks") == 76
        and observed.get("action_first") == 1023
        and observed.get("action_last") == 1696
        and observed.get("action_periods") == 674
        and observed.get("period_outliers") == outliers,
        "WATCH host analysis mismatch",
    )
    plateau_ticks = sum(period for period, _ in recovered[128:802])
    require(169000 <= plateau_ticks <= 170000, "WATCH pulse-width estimate")
    return {
        "captured_periods_total": watch["n"],
        "snapshot_pairs": watch["snap"],
        "stored_transition_pairs": len(recovered),
        "dump_requests": len(dumps),
        "trigger_position": watch["tpos"],
        "armed_baseline_high_ticks": 126,
        "action_high_ticks": [155, 156],
        "passive_bypass_high_ticks": 76,
        "action_carrier_periods": len(action),
        "action_span_ticks": plateau_ticks,
        "action_span_us_at_170mhz": round(plateau_ticks / 170, 3),
        "handoff_period_outliers": outliers,
        "reported_miss_extra_overflow_gaps": 0,
    }


def check_full_flash() -> dict[str, Any]:
    after = pinned("board-a-after-ram-watch-full-flash.bin")
    before = pinned("board-a-after-ram-mixed-rule-full-flash.bin")
    application = pinned("board-a-ram-unwired-source-candidate.bin")
    validation = pinned_json("board-a-after-ram-watch-validation.json")
    require(len(after) == len(before) == 524288, "full ST-LINK read size")
    require(after == before, "Board A full flash changed during WATCH run")
    require(
        len(application) == 73284 and after[: len(application)] == application,
        "Board A application changed",
    )
    journal = after[0x70000:]
    require(len(journal) == 65536, "journal region size")
    for slot in range(2048):
        record = journal[slot * 32 : (slot + 1) * 32]
        if slot >= 2028:
            require(record == b"\xff" * 32, "journal free slot not erased")
            continue
        magic, tag, sequence = struct.unpack_from("<III", record)
        crc = struct.unpack_from("<I", record, 28)[0]
        require(
            magic == 0x46494C47
            and tag >> 24 == 1
            and 1 <= (tag >> 16) & 0xFF <= 6
            and sequence == slot
            and zlib.crc32(record[:28]) == crc,
            "journal record invalid at slot " + str(slot),
        )
    require(
        validation.get("application_bytes") == len(application)
        and validation.get("application_sha256")
        == PINNED["board-a-ram-unwired-source-candidate.bin"]
        and validation.get("readback_sha256")
        == PINNED["board-a-after-ram-watch-full-flash.bin"]
        and validation.get("exact_journal_preserved") is True
        and validation.get("previous_journal_used") == 2028
        and validation.get("journal")
        == {"free": 20, "last_sequence": 2027, "used": 2028},
        "full ST-LINK validator disagrees",
    )
    return {
        "readback_bytes": len(after),
        "readback_sha256": PINNED["board-a-after-ram-watch-full-flash.bin"],
        "installed_application_bytes": len(application),
        "installed_application_sha256": PINNED[
            "board-a-ram-unwired-source-candidate.bin"
        ],
        "journal_crc_valid_records": 2028,
        "journal_free": 20,
        "flash_byte_identical_to_pre_watch": True,
    }


def adjudicate() -> dict[str, Any]:
    raw = pinned_json("physical-ram-mixed-rule-match-watch.json")
    preflight = pinned_json("physical-ram-post-watch-install-safe-readback.json")
    postflight = pinned_json("physical-ram-post-watch-final-safe-readback.json")
    candidate = pinned("pico2-watch-line-candidate.uf2")
    install = pinned("pico2-watch-line-install.log").decode("ascii")
    rom = pinned("pico2-watch-line-preflash-rom-info.log").decode("ascii")
    require(len(candidate) == 270848, "Pico UF2 size changed")
    require(
        "Verifying Flash:" in install and "\n  OK\n" in install, "Pico flash verify"
    )
    require("chipid:                 0xb182fb16d12053f4" in rom, "Pico ROM identity")
    require(raw.get("passed") is True and raw.get("case") == "match", "runner outcome")
    require(
        raw.get("kind") == "physical_ram_only_mixed_rule_transition_watch",
        "runner kind",
    )
    identity(raw)
    identity(preflight)
    identity(postflight)
    require(preflight.get("passed") is True, "post-install preflight")
    require(postflight.get("passed") is True, "post-WATCH safe readback")
    require(
        raw["hello"]["boot_id"]
        == preflight["hello"]["boot_id"]
        == postflight["hello"]["boot_id"],
        "Pico reboot between reports",
    )
    safe(preflight["status_a"], preflight["status_b"])
    safe(raw["final_a"], raw["final_b"])
    safe(postflight["status_a"], postflight["status_b"])
    for fields in (
        preflight["flash"],
        raw["flash_before"],
        raw["flash_after"],
        raw["flash_final"],
        postflight["flash"],
    ):
        flash(fields)
    return {
        "schema": "glitcharoo.ram-watch-adjudication/1",
        "inputs_sha256": PINNED,
        "qualified_targetless_transition_centered_duty_pulse": True,
        "pico_transport": transport(raw),
        "board_a_ram_campaign": check_ram(raw),
        "board_b_line_watch": check_watch(raw),
        "board_a_full_flash": check_full_flash(),
        "final_a_off_b_passive": True,
        "limits": [
            "Board B generated PWM-IN and SENSE; no target MCU or rail was connected.",
            "Only 1153 transition-centered period/high pairs were stored; the full WATCH capture reports zero loss but does not expose every period.",
            "The 273-tick period at the handoff is an observed waveform anomaly, not a clean carrier transition.",
            "TIM2 pairs share a 170 MHz local clock; there is no common physical trigger-to-LINE latency measurement.",
            "The ~999 us pulse span is inferred from period pairs and does not prove a target voltage shape.",
            "A full ST-LINK read after WATCH was byte-identical to the pre-WATCH image, including 2028 CRC-valid journal records and 20 erased slots.",
            "The Pico UF2 was verified by picotool; no independent Pico full-flash readback was made.",
            "RAM record CRC bytes are not exported by FI_LOG?, and formal MISRA compliance is unverified.",
        ],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("output already exists: " + str(args.output))
    result = adjudicate()
    args.output.write_text(json.dumps(result, indent=2, sort_keys=True) + "\n")
    print(
        json.dumps(
            {
                "qualified_targetless_transition_centered_duty_pulse": result[
                    "qualified_targetless_transition_centered_duty_pulse"
                ],
                "board_b_line_watch": result["board_b_line_watch"],
            },
            sort_keys=True,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
