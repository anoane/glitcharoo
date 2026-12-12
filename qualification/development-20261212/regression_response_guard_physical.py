"""Independently adjudicate pinned targetless response-guard hardware evidence.

Board B measures PWM LINE, while Pico 2 transports typed commands. Neither
device measures a target MCU rail or electrical trigger-to-output latency.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import statistics
import struct
import zlib
from pathlib import Path
from typing import Any

from board_a_host.protocol import ERROR, Decoder, uart_line

HERE = Path(__file__).resolve().parent
PINNED = {
    "physical-us-three-pulse-up-response-guard.json": "3bfe93556bfac6f174edb718125c2ca6203d68153a4c251d643631df4216ef69",
    "physical-us-three-pulse-down-response-guard.json": "320d1b9a5ab65f9b0cd45ca7f86203f20aa248fdc4074b8e94f43987a33301e1",
    "physical-ram-campaign-found-response-guard.json": "4cc06f6ebd98a8351f1e7bdad5e2397f0ee70350b330db2adf1b05ab7e901cb8",
    "physical-ram-campaign-exhausted-response-guard.json": "ab74e3913154f496558913af72eef34f742097dc3e4c71d88011eaaff2cc1417",
    "physical-response-guard-elapsed-only.json": "7e6ce344d1cdcb26ce67e2221407b7a6cf1828b436fe2a7d92050fdca1eb0aa7",
    "physical-response-guard-or-bypass.json": "80dfe47464d2258d0b8142c4eb3edc74c327eb977a834f13b48033f1e003d170",
    "physical-response-guard-sense-and-elapsed.json": "fbc812716848542ebdbf77f056ed18bc716e6e2bd1592a0327a88ca0c219d4b9",
    "board-a-response-guard-candidate.manifest.json": "cebb6d3b7678b7c987e49a6a52f03190e8566df46418fb43f6260570ff4302ba",
    "board-a-response-guard-tim3-candidate.bin": "b78fca1fcb8871c095f7355520488b48b88191acb1c5eaf49ac7ce3512c25218",
    "pico2-us-watch-candidate.uf2": "e44256e9758635c6140021a1a07b5c7ce0d64a85dedbd9f040a721d447356494",
    "board-b-c89-source-only-candidate.bin": "171f55af24f18b80789a3962ab05133eb3de2aa6fded70d8b2ec2cc60166d310",
    "board-a-after-response-guard-install-full-flash.bin": "c56459150754760f7aab0a92d083543680e60e449efb97e84c6fd829cbb312e1",
    "board-a-after-response-guard-regression-full-flash.bin": "c56459150754760f7aab0a92d083543680e60e449efb97e84c6fd829cbb312e1",
    "board-a-after-response-guard-install-validation.json": "b82c1d5c425cf797c9efa001b7cabdaef1e839eb77a2a3b88fb3395cc30eb98d",
    "board-a-after-response-guard-regression-validation.json": "845faba0a547fef0179502a2856a40b477283c125601ad117b073099cf4d57cd",
    "board-a-after-response-guard-regression-stack.bin": "81178b68d994209eb87f356f788af79c24b42863f11dda48dbf2de2beeb659dd",
    "physical-after-response-guard-stack-safe-readback.json": "db86e3abc50defc550ccafa0475a702c5f20150c4e61c36d3a58f34c39ddee7f",
    "board-a-response-guard-tim3-install.log": "a65d81432bc9cd183024b833ba6ae8c34ff94f836ce95d2cdc08ec311076a106",
}
PICO_SERIAL = "B182FB16D12053F4"
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
FLASH = {"kind": "OK", "status": 0, "used": 2028, "free": 20, "next_seq": 2028}
IGNORED = {"hello", "open", "keepalive", "close", "pico_gpio"}
EXPECTED_NODES = {
    "elapsed_only": [[4, 0, 100, 0, 0]],
    "or_bypass": [[1, 900, 1100, 0, 0], [4, 0, 100, 0, 0], [7, 0, 0, 0, 0]],
    "sense_and_elapsed": [
        [1, 900, 1100, 0, 0],
        [4, 0, 100, 0, 0],
        [6, 0, 0, 0, 0],
    ],
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def pinned(name: str) -> bytes:
    data = (HERE / name).read_bytes()
    require(
        hashlib.sha256(data).hexdigest() == PINNED[name], "SHA-256 mismatch: " + name
    )
    return data


def pinned_json(name: str) -> dict[str, Any]:
    result = json.loads(pinned(name))
    require(type(result) is dict, "JSON object required: " + name)
    return result


def decode_frames(raw_hex: str) -> list[dict[str, Any]]:
    decoder = Decoder()
    frames = decoder.feed(bytes.fromhex(raw_hex))
    decoder.finish()
    return frames


def decode_request(raw_hex: str) -> dict[str, Any]:
    frames = decode_frames(raw_hex)
    require(len(frames) == 1 and frames[0]["type"] == 1, "one request frame required")
    return frames[0]


def safe(a: dict[str, Any], b: dict[str, Any]) -> None:
    a_expected = {
        "armed": 0,
        "out": 0,
        "dac_on": 0,
        "flt": 0,
        "pa9": 1,
        "pa10": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    b_expected = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "drive": 0,
        "passive": 1,
        "source_lease_active": 0,
        "target_sim": 0,
        "acq_busy": 0,
        "watch": 0,
    }
    require(
        all(a.get(key) == value for key, value in a_expected.items()), "Board A not off"
    )
    require(
        all(b.get(key) == value for key, value in b_expected.items()),
        "Board B not passive",
    )


def identity(report: dict[str, Any], *, nested_recovery: bool = False) -> None:
    hello = report["hello"]
    a = report["identity_a"]
    b = report["identity_b"]
    require(
        (nested_recovery or report.get("pico_serial") == PICO_SERIAL)
        and hello.get("ok") is True
        and hello.get("firmware") == "pico_v61"
        and hello.get("version") == 61
        and hello.get("protocol") == 1
        and hello.get("a_profile") == A_PROFILE
        and hello.get("b_profile") == B_PROFILE,
        "Pico identity mismatch",
    )
    require(
        a.get("fw") == "dutbus"
        and a.get("ver") == 3
        and a.get("hclk") == 170000000
        and a.get("ext") == A_PROFILE
        and a.get("profile") == "connected_hrtim"
        and b.get("fw") == "tester"
        and b.get("ver") == 3
        and b.get("hclk") == 170000000
        and b.get("ext") == B_PROFILE
        and b.get("profile") == "dual_mode"
        and b.get("acq") == 1,
        "WeAct identity mismatch",
    )


def shot_transport(report: dict[str, Any]) -> dict[str, int]:
    frames = decode_frames(report["pico_raw_hex"])
    sent = report["pico_transmissions"]
    require(len(frames) == len(sent) == 197, "Pico shot frame count")
    pairs = []
    for index, (transmission, reply) in enumerate(zip(sent, frames)):
        request = decode_request(transmission["request_hex"])
        require(
            request["session"] == reply["session"] == transmission["session"]
            and request["sequence"] == reply["sequence"] == transmission["sequence"]
            and reply["type"] == 2
            and reply["payload"].get("ok") is True,
            "Pico shot sequence/reply mismatch at " + str(index),
        )
        pairs.append((request, reply))
    stop_positions = [
        index
        for index, (request, _) in enumerate(pairs)
        if request["payload"]["op"] == "stop"
    ]
    require(stop_positions == [191], "Pico STOP position")
    operational = [
        (request, reply)
        for request, reply in pairs[:191]
        if request["payload"]["op"] not in IGNORED
    ]
    operations = report["operations"]
    require(len(operational) == len(operations) == 152, "shot operation count")
    for index, (operation, (request, reply)) in enumerate(zip(operations, operational)):
        uart = bytes.fromhex(operation["uart_hex"])
        require(
            request["payload"] == {"op": operation["operation"], **operation["params"]}
            and reply["payload"].get("uart_hex") == operation["uart_hex"]
            and reply["payload"].get("uart_len") == len(uart)
            and reply["payload"].get("device") == operation["device"]
            and reply["payload"].get("queue_dropped") == 0
            and uart_line(uart) == operation["reply"],
            "shot UART mismatch at " + str(index),
        )
    require(
        [request["payload"]["op"] for request, _ in pairs[191:]]
        == ["stop", "query", "query", "a_flash_status", "close", "close"],
        "shot cleanup sequence",
    )
    cleanup = [
        uart_line(bytes.fromhex(reply["payload"]["uart_hex"]))
        for _, reply in pairs[191:195]
    ]
    require(
        cleanup
        == [
            report["cleanup_a"],
            report["final_a"],
            report["final_b"],
            report["flash_final"],
        ],
        "shot cleanup UART mismatch",
    )
    return {"crc_valid_pico_frames": 197, "uart_operations_checked": 152}


def shot_watch(report: dict[str, Any], direction: str) -> dict[str, Any]:
    summary = report["b_watch"]
    require(
        report["b_watch_started"] == {"kind": "OK", "watch": 1}
        and report["line_passive_baseline"].get("n", 0) >= 10000
        and all(
            report["line_passive_baseline"].get(key) == 0
            for key in ("miss", "extra", "ovf", "gaps")
        )
        and summary.get("kind") == "OK"
        and summary.get("snap") == 2048
        and summary.get("tpos") == 1023
        and summary.get("n", 0) >= 100000
        and all(summary.get(key) == 0 for key in ("miss", "extra", "ovf", "gaps")),
        "WATCH summary",
    )
    pairs = report["b_watch_pairs"]
    require(
        len(pairs) == 2048
        and all(
            type(pair) is list
            and len(pair) == 2
            and type(pair[0]) is int
            and type(pair[1]) is int
            and 0 < pair[1] < pair[0] < 1000
            for pair in pairs
        ),
        "WATCH pair bounds",
    )
    dump_operations = [
        item for item in report["operations"] if item["operation"] == "v2_capture_dump"
    ]
    require(len(dump_operations) == 128, "WATCH page count")
    rebuilt = []
    for index, operation in enumerate(dump_operations):
        require(
            operation["params"] == {"offset": index * 16, "count": 16},
            "WATCH page coverage",
        )
        entries = operation["reply"].get("d", "").split(",")
        require(len(entries) == 16, "WATCH page size")
        for entry in entries:
            parts = entry.split(":")
            require(len(parts) == 2, "WATCH page pair syntax")
            rebuilt.append([int(parts[0]), int(parts[1])])
    require(rebuilt == pairs, "WATCH raw dump/pairs mismatch")

    tpos = summary["tpos"]
    passive = int(statistics.median(pair[1] for pair in pairs[: tpos - 64]))
    baseline = int(statistics.median(pair[1] for pair in pairs[tpos + 32 : tpos + 128]))
    require(74 <= passive <= 77 and 124 <= baseline <= 128, "LINE baseline")
    chosen = [
        index
        for index in range(tpos + 128, 2048)
        if (
            baseline + 12 <= pairs[index][1] <= baseline + 35
            if direction == "up"
            else baseline - 35 <= pairs[index][1] <= baseline - 12
        )
    ]
    grouped: list[list[int]] = []
    for index in chosen:
        if not grouped or index > grouped[-1][-1] + 3:
            grouped.append([index])
        else:
            grouped[-1].append(index)
    spans = [(group[0], group[-1] + 1) for group in grouped if len(group) >= 70]
    require(len(spans) == 3, "three LINE plateaus required")

    def elapsed(first: int, last: int) -> float:
        return round(sum(pair[0] for pair in pairs[first:last]) / 170.0, 3)

    widths = [elapsed(first, last) for first, last in spans]
    gaps = [elapsed(spans[index][1], spans[index + 1][0]) for index in range(2)]
    action = [
        int(statistics.median(pair[1] for pair in pairs[first:last]))
        for first, last in spans
    ]
    tail = int(statistics.median(pair[1] for pair in pairs[spans[-1][1] + 16 :]))
    require(
        all(190 <= width <= 205 for width in widths)
        and all(140 <= gap <= 160 for gap in gaps)
        and all(
            17 <= (value - baseline if direction == "up" else baseline - value) <= 23
            for value in action
        )
        and 74 <= tail <= 77
        and spans[-1][1] <= 1968,
        "LINE pulse width/gap/duty/restore mismatch",
    )
    outliers = [
        {"index": index, "period_ticks": pair[0], "high_ticks": pair[1]}
        for index, pair in enumerate(pairs)
        if not 240 <= pair[0] <= 265
    ]
    require(
        len(outliers) <= 4
        and all(
            abs(item["index"] - tpos) <= 8
            or spans[-1][1] - 8 <= item["index"] <= spans[-1][1] + 24
            for item in outliers
        ),
        "unexpected carrier-period outlier",
    )
    published = report["b_watch_analysis"]
    require(
        published.get("direction") == direction
        and published.get("pulse_count") == 3
        and published.get("passive_high_ticks") == passive
        and published.get("board_a_baseline_high_ticks") == baseline
        and published.get("tail_high_ticks") == tail
        and published.get("gaps_us") == gaps
        and published.get("period_outliers") == outliers
        and published.get("anomalous_period_outliers") == []
        and [
            (
                pulse["first"],
                pulse["last_exclusive"],
                pulse["width_us"],
                pulse["median_high_ticks"],
            )
            for pulse in published["pulses"]
        ]
        == [
            (spans[index][0], spans[index][1], widths[index], action[index])
            for index in range(3)
        ],
        "published WATCH analysis differs from raw cycles",
    )
    return {
        "snapshot_pairs": 2048,
        "captured_periods_total": summary["n"],
        "timer_hz": 170000000,
        "passive_high_ticks": passive,
        "armed_baseline_high_ticks": baseline,
        "action_high_ticks": action,
        "pulse_widths_us": widths,
        "gaps_us": gaps,
        "carrier_period_outliers": outliers,
        "passive_restore_high_ticks": tail,
    }


def check_shot(report: dict[str, Any], direction: str) -> dict[str, Any]:
    identity(report)
    require(
        report.get("passed") is True
        and report.get("kind") == "physical_targetless_tim3_three_pulse_watch",
        "shot runner result",
    )
    require(
        report["board_a_candidate"]["sha256"]
        == PINNED["board-a-response-guard-tim3-candidate.bin"]
        and report["pico_candidate"]["sha256"]
        == PINNED["pico2-us-watch-candidate.uf2"],
        "shot candidate attribution",
    )
    require(
        report["shot_requested"]
        == {
            "ack_reduced_protection": 1,
            "baseline_code": 2048,
            "delta_code": 331 if direction == "up" else -331,
            "delay_us": 351,
            "offset_us": -60,
            "width_us": 198,
            "gap_us": 150,
            "count": 3,
            "lease_ms": 100,
        },
        "shot settings",
    )
    start = report["a_us_start"]
    end = report["a_us_final"]
    require(
        start.get("kind") == "OK"
        and start.get("active") == 1
        and start.get("terminal") == 0
        and start.get("applied") == 0
        and start.get("due_us") == 291
        and start.get("armed") == 1
        and start.get("out") == 1
        and start.get("unwired") == 1
        and end.get("kind") == "OK"
        and end.get("active") == 0
        and end.get("terminal") == 1
        and end.get("applied") == 6
        and end.get("armed") == 0
        and end.get("out") == 0
        and end.get("unwired") == 0,
        "TIM3 action state",
    )
    require(
        report["cleanup_a"]
        == {"kind": "OK", "armed": 0, "out": 0, "pa9": 1, "unwired": 0}
        and report["b_source_off"]
        == {"kind": "OK", "source_lease_ms": 0, "source_lease_active": 0},
        "explicit shot cleanup",
    )
    require(
        report["flash_before"]
        == report["flash_after"]
        == report["flash_final"]
        == FLASH,
        "shot journal status",
    )
    safe(report["final_a"], report["final_b"])
    return {"transport": shot_transport(report), "line": shot_watch(report, direction)}


def response_hash(nodes: list[list[int]]) -> int:
    words = [len(nodes), 0, 300, 500]
    for node in nodes:
        words.extend(node)
    value = 2166136261
    for word in words:
        value = ((value ^ (word & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return value


def summary_valid(fields: dict[str, Any], nodes: list[list[int]], valid: int) -> bool:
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
    return all(fields.get(key) == value for key, value in expected.items())


def guard_transport(
    section: dict[str, Any], expected_summary_error: bool
) -> tuple[list[tuple[dict[str, Any], dict[str, Any]]], dict[str, int]]:
    received = decode_frames(section["pico_raw_hex"])
    transmissions = section["pico_transmissions"]
    paired: list[tuple[dict[str, Any], dict[str, Any]]] = []
    cursor = 0
    extra = 0
    for transmission in transmissions:
        request = decode_request(transmission["request_hex"])
        op = request["payload"]["op"]
        if (
            cursor < len(received)
            and received[cursor]["payload"].get("error") == "unexpected_uart_line"
        ):
            unexpected = received[cursor]
            require(
                expected_summary_error
                and op == "close"
                and extra == 0
                and unexpected["type"] == ERROR
                and unexpected["session"] == request["session"]
                and unexpected["sequence"] == request["sequence"]
                and bytes.fromhex(unexpected["payload"]["uart_hex_prefix"]).startswith(
                    b"OK armed=0 out=0 pa9=1"
                ),
                "unexpected asynchronous Pico frame",
            )
            cursor += 1
            extra += 1
        require(cursor < len(received), "missing Pico response")
        reply = received[cursor]
        cursor += 1
        require(
            request["session"] == reply["session"] == transmission["session"]
            and request["sequence"] == reply["sequence"] == transmission["sequence"],
            "Pico guard request/reply mismatch",
        )
        if op == "a_campaign_response_readback" and expected_summary_error:
            require(
                reply["type"] == ERROR
                and reply["payload"].get("error") == "a_command_or_readback_failed",
                "guard readback was not rejected by Pico",
            )
        else:
            require(
                reply["type"] == 2 and reply["payload"].get("ok") is True,
                "Pico guard reply",
            )
        require(
            op not in ("run", "a_campaign_run", "a_campaign_start", "a_us_run_unwired"),
            "an output RUN command was sent",
        )
        paired.append((request, reply))
    require(cursor == len(received), "unaccounted Pico frames")
    require(
        extra == (1 if expected_summary_error else 0),
        "unexpected STOP side effect count",
    )

    operational = [
        (request, reply)
        for request, reply in paired
        if request["payload"]["op"] not in IGNORED
        and not (
            expected_summary_error
            and request["payload"]["op"] == "a_campaign_response_readback"
        )
    ]
    operations = section["operations"]
    require(len(operational) == len(operations), "guard UART operation count")
    for index, (operation, (request, reply)) in enumerate(zip(operations, operational)):
        uart = bytes.fromhex(operation["uart_hex"])
        require(
            request["payload"] == {"op": operation["operation"], **operation["params"]}
            and reply["payload"].get("uart_hex") == operation["uart_hex"]
            and reply["payload"].get("uart_len") == len(uart)
            and reply["payload"].get("device") == operation["device"]
            and reply["payload"].get("queue_dropped") == 0
            and uart_line(uart) == operation["reply"],
            "guard UART mismatch at " + str(index),
        )
    return paired, {
        "crc_valid_pico_frames": len(received),
        "uart_operations_checked": len(operations),
        "expected_extra_stop_frame": extra,
    }


def check_guard(report: dict[str, Any], case: str) -> dict[str, Any]:
    identity(report)
    nodes = EXPECTED_NODES[case]
    require(
        report.get("kind") == "physical_targetless_response_guard_admission"
        and report.get("case") == case
        and report.get("passed") is True
        and report.get("configuration_passed") is True
        and report.get("run_command_sent") is False
        and report.get("nodes") == nodes
        and report.get("events_before") == 0
        and report.get("flash_before") == FLASH,
        "guard case or preflight mismatch",
    )
    negative = case != "sense_and_elapsed"
    paired, primary = guard_transport(report, negative)
    readbacks = [
        reply
        for request, reply in paired
        if request["payload"]["op"] == "a_campaign_response_readback"
    ]
    require(len(readbacks) == 1, "one guard summary readback required")
    reply = readbacks[0]
    uart = bytes.fromhex(reply["payload"]["uart_hex"])
    require(reply["payload"]["uart_len"] == len(uart), "summary UART length")
    summary = uart_line(uart)
    require(summary_valid(summary, nodes, 0 if negative else 1), "guard summary fields")
    if negative:
        rejected = report["rejected"]
        require(
            rejected["board_a_summary"] == summary
            and rejected["pico_error"] == reply["payload"]
            and rejected["pico_frame_hex"] == reply["raw"].hex()
            and not any(
                request["payload"]["op"].startswith("a_campaign_commit")
                for request, _ in paired
            ),
            "ungrounded response rejection evidence",
        )
    else:
        committed = report["committed"]
        require(
            report["response_summary"] == summary
            and committed.get("state") == 0
            and committed.get("ready") == 1
            and committed.get("storage") == "ram"
            and committed.get("volatile") == 1
            and committed.get("log_used") == 0,
            "grounded RAM-only admission",
        )
    recovery = report["recovery"]
    identity(recovery, nested_recovery=True)
    _, recovered = guard_transport(recovery, False)
    require(
        recovery.get("passed") is True
        and recovery["campaign_before_clear"].get("state") == 0
        and recovery["campaign_before_clear"].get("log_used") == 0
        and recovery["campaign_before_clear"].get("events") == 0
        and recovery["flash_before_clear"] == recovery["flash"] == FLASH
        and recovery["cleared"].get("state") == 0
        and recovery["cleared"].get("ready") == 0
        and recovery["cleared"].get("log_used") == 0,
        "guard recovery/campaign/journal mismatch",
    )
    safe(recovery["status_a_before_clear"], recovery["status_b_before_clear"])
    safe(recovery["status_a"], recovery["status_b"])
    return {
        "externally_grounded": not negative,
        "board_a_valid": summary["valid"],
        "no_run_or_output_events": True,
        "primary_transport": primary,
        "recovery_transport": recovered,
        "final_a_off_b_passive": True,
        "journal_unchanged": True,
    }


def scan_journal(flash: bytes) -> dict[str, int]:
    require(len(flash) == 524288, "full flash length")
    journal = flash[0x70000:]
    require(len(journal) == 65536, "journal length")
    for index in range(2048):
        record = journal[index * 32 : (index + 1) * 32]
        if index >= 2028:
            require(record == b"\xff" * 32, "journal free slot not erased")
            continue
        magic, tag, sequence = struct.unpack_from("<III", record)
        checksum = struct.unpack_from("<I", record, 28)[0]
        require(
            magic == 0x46494C47
            and tag >> 24 == 1
            and 1 <= (tag >> 16) & 0xFF <= 6
            and sequence == index
            and (zlib.crc32(record[:28]) & 0xFFFFFFFF) == checksum,
            "journal CRC/sequence mismatch at " + str(index),
        )
    return {"crc_valid_records": 2028, "erased_slots": 20}


def check_full_flash() -> dict[str, Any]:
    candidate = pinned("board-a-response-guard-tim3-candidate.bin")
    before = pinned("board-a-after-response-guard-install-full-flash.bin")
    after = pinned("board-a-after-response-guard-regression-full-flash.bin")
    manifest = pinned_json("board-a-response-guard-candidate.manifest.json")
    require(
        len(candidate) == 82040
        and len(before) == len(after) == 524288
        and before == after
        and before[: len(candidate)] == candidate,
        "reviewed application/full-flash preservation",
    )
    require(
        manifest["artifacts"]["board-a-response-guard-tim3-candidate.bin"]["sha256"]
        == PINNED["board-a-response-guard-tim3-candidate.bin"],
        "candidate manifest attribution",
    )
    for name in (
        "board-a-after-response-guard-install-validation.json",
        "board-a-after-response-guard-regression-validation.json",
    ):
        validation = pinned_json(name)
        require(
            validation.get("application_bytes") == len(candidate)
            and validation.get("application_sha256")
            == PINNED["board-a-response-guard-tim3-candidate.bin"]
            and validation.get("readback_sha256")
            == PINNED["board-a-after-response-guard-install-full-flash.bin"]
            and validation.get("exact_journal_preserved") is True
            and validation.get("previous_journal_used") == 2028
            and validation.get("journal")
            == {"used": 2028, "free": 20, "last_sequence": 2027},
            "full-flash validator mismatch",
        )
    install = pinned("board-a-response-guard-tim3-install.log").decode("utf-8")
    require(
        "STLINK V2J37S7 (API v2) VID:PID 0483:3748" in install
        and "device idcode = 0x20036469" in install
        and "** Verified OK **" in install,
        "identified ST-LINK install record",
    )
    return {
        "application_bytes": len(candidate),
        "application_sha256": PINNED["board-a-response-guard-tim3-candidate.bin"],
        "full_readback_bytes": len(after),
        "identical_full_flash_after_regression": True,
        "journal": scan_journal(after),
    }


def check_stack() -> dict[str, int]:
    dump = pinned("board-a-after-response-guard-regression-stack.bin")
    require(len(dump) == 6668, "static stack gap length")
    words = struct.unpack("<1667I", dump)
    untouched = 0
    for value in words:
        if value != 0x5A5A5A5A:
            break
        untouched += 4
    require(untouched >= 2048, "observed stack headroom")
    return {
        "static_stack_gap_bytes": len(dump),
        "observed_untouched_prefix_bytes": untouched,
        "observed_written_suffix_bytes": len(dump) - untouched,
        "criterion_untouched_prefix_bytes": 2048,
    }


def supplemental_campaign(case: str) -> dict[str, Any]:
    report = pinned_json("physical-ram-campaign-" + case + "-response-guard.json")
    require(
        report.get("passed") is True
        and report.get("case") == case
        and report["campaign_final"].get("state") == (3 if case == "found" else 4)
        and report["campaign_final"].get("attempt") == (3 if case == "found" else 4)
        and report["campaign_final"].get("log_volatile") == 1
        and report["campaign_final"].get("log_used") == 30
        and report["campaign_final"].get("flash_used") == 2028
        and report["campaign_final"].get("flash_free") == 20,
        "supplemental campaign status",
    )
    safe(report["final_a"], report["final_b"])
    return {
        "runner_passed": True,
        "terminal_state": report["campaign_final"]["state"],
        "ram_records": 30,
        "safe_final": True,
        "validation_scope": "pinned runner result, status, RAM count, safe state only",
    }


def adjudicate() -> dict[str, Any]:
    up = check_shot(pinned_json("physical-us-three-pulse-up-response-guard.json"), "up")
    down = check_shot(
        pinned_json("physical-us-three-pulse-down-response-guard.json"), "down"
    )
    guards = {
        case: check_guard(
            pinned_json("physical-response-guard-" + case.replace("_", "-") + ".json"),
            case,
        )
        for case in EXPECTED_NODES
    }
    final = pinned_json("physical-after-response-guard-stack-safe-readback.json")
    require(
        final.get("passed") is True and final["flash"] == FLASH, "final safe readback"
    )
    safe(final["status_a"], final["status_b"])
    pinned("pico2-us-watch-candidate.uf2")
    pinned("board-b-c89-source-only-candidate.bin")
    return {
        "schema": "glitcharoo.targetless-response-guard-physical-adjudication/1",
        "inputs_sha256": PINNED,
        "qualified_disarmed_response_admission": True,
        "qualified_targetless_timer_three_pulses_both_directions": True,
        "positive_duty": up,
        "negative_duty": down,
        "response_guard": guards,
        "board_a_full_flash": check_full_flash(),
        "board_a_stack": check_stack(),
        "supplemental_campaigns": {
            case: supplemental_campaign(case) for case in ("found", "exhausted")
        },
        "final_a_off_b_passive": True,
        "limits": [
            "No target MCU, regulator rail or target-voltage measurement was connected.",
            "Board B measured LINE carrier cycles at its own 170 MHz timer; WATCH is not a common electrical trigger-to-output time origin.",
            "The response admission cases never sent RUN and do not prove an active target response.",
            "The campaign reports are pinned supplemental checks, not a reconstruction of every campaign Pico frame.",
            "The stack result is observed high water for these paths, not a worst-case stack proof.",
            "The RULE-to-TIM3 API remains unbound in this installed Board A image.",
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
                "qualified_disarmed_response_admission": result[
                    "qualified_disarmed_response_admission"
                ],
                "positive_widths_us": result["positive_duty"]["line"][
                    "pulse_widths_us"
                ],
                "negative_widths_us": result["negative_duty"]["line"][
                    "pulse_widths_us"
                ],
                "observed_stack_free_bytes": result["board_a_stack"][
                    "observed_untouched_prefix_bytes"
                ],
            },
            sort_keys=True,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
