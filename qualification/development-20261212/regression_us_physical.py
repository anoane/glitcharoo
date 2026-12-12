"""Independently adjudicate two pinned targetless TIM3 PWM captures.

Board B measures LINE carrier periods at 170 MHz. This does not measure a
target rail, regulator response, or electrical trigger-to-output latency.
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

from board_a_host.protocol import Decoder, uart_line

ROOT = Path(__file__).resolve().parent
PINNED = {
    "physical-us-three-pulse-up-urs.json": "5b5e9818744c8c86110dd8c18ee79bee54861c115420eff394868699728c8e82",
    "physical-us-three-pulse-down-urs.json": "48b260e7d6147d2b7af8878d15ceb6b91634fe92740944708d596423e05aa317",
    "board-a-after-tim3-urs-install-full-flash.bin": "7e4e45f923bb402d6bc11fef251552cfa96f8848f04b8441bd02cc7631e5d41a",
    "board-a-after-tim3-urs-shots-full-flash.bin": "7e4e45f923bb402d6bc11fef251552cfa96f8848f04b8441bd02cc7631e5d41a",
    "board-a-after-tim3-urs-shots-validation.json": "4b5c369a0552710ac9146751a21ef038d2d51f618cd8fdcf4f106b07ad4cdbe8",
    "board-a-after-tim3-urs-shots-stack.bin": "35cec4f29b3c75248d801f9bee885f4092fb61b8a987a2508807f4ea27d9df2d",
    "board-a-tim3-urs-ccm-uart-safe-candidate.bin": "e220b7866693f410ddd21951734fc764324317017474a63e57f1a425b75ae996",
    "pico2-us-watch-candidate.uf2": "e44256e9758635c6140021a1a07b5c7ce0d64a85dedbd9f040a721d447356494",
    "physical-us-urs-after-shots-safe-readback.json": "543028a6f1c850794981c702f13d8ad2f9872efcfa76e0fcd28a8a9a4b72ca0d",
}
PICO_SERIAL = "B182FB16D12053F4"
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
FLASH = {"kind": "OK", "status": 0, "used": 2028, "free": 20, "next_seq": 2028}
SKIP_OPERATIONS = {"hello", "open", "keepalive", "close", "pico_gpio"}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def pinned(name: str) -> bytes:
    data = (ROOT / name).read_bytes()
    require(
        hashlib.sha256(data).hexdigest() == PINNED[name], "SHA-256 mismatch: " + name
    )
    return data


def pinned_json(name: str) -> dict[str, Any]:
    value = json.loads(pinned(name))
    require(type(value) is dict, "JSON object required: " + name)
    return value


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
        "drive": 0,
        "passive": 1,
        "source_lease_active": 0,
        "target_sim": 0,
        "acq_busy": 0,
        "watch": 0,
    }
    require(
        all(a.get(key) == value for key, value in expected_a.items()), "Board A not off"
    )
    require(
        all(b.get(key) == value for key, value in expected_b.items()),
        "Board B not passive",
    )


def identity(report: dict[str, Any]) -> None:
    hello = report["hello"]
    require(
        report.get("pico_serial") == PICO_SERIAL
        and hello.get("ok") is True
        and hello.get("firmware") == "pico_v61"
        and hello.get("version") == 61
        and hello.get("protocol") == 1
        and hello.get("a_profile") == A_PROFILE
        and hello.get("b_profile") == B_PROFILE,
        "Pico identity mismatch",
    )
    a = report["identity_a"]
    b = report["identity_b"]
    require(
        a.get("fw") == "dutbus"
        and a.get("ver") == 3
        and a.get("ext") == A_PROFILE
        and a.get("profile") == "connected_hrtim"
        and a.get("hclk") == 170000000
        and b.get("fw") == "tester"
        and b.get("ver") == 3
        and b.get("ext") == B_PROFILE
        and b.get("profile") == "dual_mode"
        and b.get("hclk") == 170000000
        and b.get("acq") == 1,
        "WeAct identity mismatch",
    )
    require(
        report["board_a_candidate"]["sha256"]
        == PINNED["board-a-tim3-urs-ccm-uart-safe-candidate.bin"]
        and report["pico_candidate"]["sha256"]
        == PINNED["pico2-us-watch-candidate.uf2"],
        "candidate attribution mismatch",
    )


def decode_one(raw_hex: str) -> dict[str, Any]:
    decoder = Decoder()
    frames = decoder.feed(bytes.fromhex(raw_hex))
    decoder.finish()
    require(len(frames) == 1, "one Pico request frame required")
    return frames[0]


def transport(report: dict[str, Any]) -> dict[str, int]:
    decoder = Decoder()
    received = decoder.feed(bytes.fromhex(report["pico_raw_hex"]))
    decoder.finish()
    transmissions = report["pico_transmissions"]
    require(len(received) == len(transmissions) == 197, "Pico frame count")
    paired = []
    for index, (sent, reply) in enumerate(zip(transmissions, received)):
        request = decode_one(sent["request_hex"])
        require(request["type"] == 1 and reply["type"] == 2, "Pico frame type")
        require(
            request["session"] == reply["session"] == sent["session"]
            and request["sequence"] == reply["sequence"] == sent["sequence"],
            "Pico sequence mismatch at " + str(index),
        )
        require(reply["payload"].get("ok") is True, "Pico rejected frame")
        paired.append((request, reply))
    stop_positions = [
        index
        for index, (request, _) in enumerate(paired)
        if request["payload"]["op"] == "stop"
    ]
    require(stop_positions == [191], "Pico STOP position")
    operational = [
        (request, reply)
        for request, reply in paired[:191]
        if request["payload"]["op"] not in SKIP_OPERATIONS
    ]
    operations = report["operations"]
    require(len(operations) == len(operational) == 152, "UART operation count")
    for index, (operation, (request, reply)) in enumerate(zip(operations, operational)):
        payload = request["payload"]
        uart = bytes.fromhex(operation["uart_hex"])
        require(
            payload == {"op": operation["operation"], **operation["params"]}
            and operation["uart_hex"] == reply["payload"].get("uart_hex")
            and operation["reply"] == uart_line(uart)
            and reply["payload"].get("uart_len") == len(uart)
            and reply["payload"].get("device") == operation["device"]
            and reply["payload"].get("queue_dropped") == 0,
            "Pico/UART mismatch at operation " + str(index),
        )
    require(
        [request["payload"] for request, _ in paired[191:195]]
        == [
            {"op": "stop"},
            {"op": "query", "query": "status"},
            {"op": "query", "query": "status"},
            {"op": "a_flash_status"},
        ],
        "cleanup sequence mismatch",
    )
    cleanup = [
        uart_line(bytes.fromhex(reply["payload"]["uart_hex"]))
        for _, reply in paired[191:195]
    ]
    require(
        cleanup
        == [
            report["cleanup_a"],
            report["final_a"],
            report["final_b"],
            report["flash_final"],
        ],
        "cleanup UART mismatch",
    )
    require(
        [request["payload"]["op"] for request, _ in paired[195:]] == ["close", "close"],
        "Pico sessions not closed",
    )
    return {"crc_valid_pico_frames": 197, "uart_operations_checked": 152}


def check_watch(report: dict[str, Any], direction: str) -> dict[str, Any]:
    require(report["b_watch_started"] == {"kind": "OK", "watch": 1}, "WATCH start")
    summary = report["b_watch"]
    require(
        summary.get("kind") == "OK"
        and summary.get("snap") == 2048
        and summary.get("tpos") == 1023
        and summary.get("n", 0) >= 100000
        and all(summary.get(key) == 0 for key in ("miss", "extra", "ovf", "gaps")),
        "Board B WATCH summary",
    )
    require(
        report["line_passive_baseline"].get("n", 0) >= 10000
        and all(
            report["line_passive_baseline"].get(key) == 0
            for key in ("miss", "extra", "ovf", "gaps")
        ),
        "Board B passive baseline",
    )
    pairs = report["b_watch_pairs"]
    require(len(pairs) == 2048, "Board B WATCH pair count")
    require(
        all(
            type(pair) is list
            and len(pair) == 2
            and all(type(value) is int for value in pair)
            and 0 < pair[1] < pair[0] < 1000
            for pair in pairs
        ),
        "Board B WATCH pair range",
    )
    dumps = [
        operation
        for operation in report["operations"]
        if operation["operation"] == "v2_capture_dump"
    ]
    require(len(dumps) == 128, "Board B DUMP count")
    recovered = []
    for index, operation in enumerate(dumps):
        require(
            operation["params"] == {"offset": index * 16, "count": 16},
            "Board B DUMP coverage",
        )
        entries = operation["reply"].get("d", "").split(",")
        require(len(entries) == 16, "Board B DUMP block size")
        for entry in entries:
            parts = entry.split(":")
            require(len(parts) == 2, "Board B DUMP syntax")
            recovered.append([int(parts[0]), int(parts[1])])
    require(recovered == pairs, "Board B DUMP/pair disagreement")
    tpos = summary["tpos"]
    passive = int(statistics.median(pair[1] for pair in pairs[: tpos - 64]))
    baseline = int(statistics.median(pair[1] for pair in pairs[tpos + 32 : tpos + 128]))
    require(74 <= passive <= 77 and 124 <= baseline <= 128, "LINE level classes")
    selected = [
        index
        for index in range(tpos + 128, len(pairs))
        if (
            baseline + 12 <= pairs[index][1] <= baseline + 35
            if direction == "up"
            else baseline - 35 <= pairs[index][1] <= baseline - 12
        )
    ]
    runs: list[list[int]] = []
    for index in selected:
        if not runs or index > runs[-1][-1] + 3:
            runs.append([index])
        else:
            runs[-1].append(index)
    runs = [run for run in runs if len(run) >= 70]
    require(len(runs) == 3, "three LINE action plateaus required")
    spans = [(run[0], run[-1] + 1) for run in runs]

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
        and spans[-1][1] <= 2048 - 80,
        "LINE pulse width, gap, duty or restore mismatch",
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
        "unexpected carrier period outlier",
    )
    published = report["b_watch_analysis"]
    require(
        published.get("pulse_count") == 3
        and published.get("direction") == direction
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
        "published WATCH analysis differs from raw pairs",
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
    require(report.get("passed") is True, "physical runner did not pass")
    require(
        report.get("kind") == "physical_targetless_tim3_three_pulse_watch",
        "runner kind",
    )
    identity(report)
    shot = report["shot_requested"]
    require(
        shot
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
        "requested shot changed",
    )
    start = report["a_us_start"]
    final = report["a_us_final"]
    require(
        start.get("kind") == "OK"
        and start.get("active") == 1
        and start.get("terminal") == 0
        and start.get("applied") == 0
        and start.get("due_us") == 291
        and start.get("armed") == 1
        and start.get("out") == 1
        and start.get("unwired") == 1,
        "Board A TIM3 start mismatch",
    )
    require(
        final.get("kind") == "OK"
        and final.get("active") == 0
        and final.get("terminal") == 1
        and final.get("applied") == 6
        and final.get("armed") == 0
        and final.get("out") == 0
        and final.get("unwired") == 0,
        "Board A TIM3 completion mismatch",
    )
    require(
        report["cleanup_a"]
        == {"kind": "OK", "armed": 0, "out": 0, "pa9": 1, "unwired": 0}
        and report["b_source_off"]
        == {"kind": "OK", "source_lease_ms": 0, "source_lease_active": 0},
        "explicit cleanup failed",
    )
    safe(report["final_a"], report["final_b"])
    for field in ("flash_before", "flash_after", "flash_final"):
        require(report[field] == FLASH, "Board A journal status changed")
    return {"transport": transport(report), "line": check_watch(report, direction)}


def check_full_flash() -> dict[str, Any]:
    before = pinned("board-a-after-tim3-urs-install-full-flash.bin")
    after = pinned("board-a-after-tim3-urs-shots-full-flash.bin")
    application = pinned("board-a-tim3-urs-ccm-uart-safe-candidate.bin")
    validation = pinned_json("board-a-after-tim3-urs-shots-validation.json")
    require(len(before) == len(after) == 524288, "full ST-LINK read length")
    require(after == before, "Board A full flash changed during the two shots")
    require(
        len(application) == 81652 and after[: len(application)] == application,
        "application mismatch",
    )
    journal = after[0x70000:]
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
            "journal CRC or sequence mismatch at " + str(index),
        )
    require(
        validation.get("application_bytes") == len(application)
        and validation.get("application_sha256")
        == PINNED["board-a-tim3-urs-ccm-uart-safe-candidate.bin"]
        and validation.get("readback_sha256")
        == PINNED["board-a-after-tim3-urs-shots-full-flash.bin"]
        and validation.get("exact_journal_preserved") is True
        and validation.get("previous_journal_used") == 2028
        and validation.get("journal")
        == {"used": 2028, "free": 20, "last_sequence": 2027},
        "full-flash validator disagrees",
    )
    return {
        "application_bytes": len(application),
        "application_sha256": PINNED["board-a-tim3-urs-ccm-uart-safe-candidate.bin"],
        "full_readback_bytes": len(after),
        "full_flash_identical_after_both_shots": True,
        "journal_crc_valid_records": 2028,
        "journal_erased_slots": 20,
    }


def check_stack() -> dict[str, Any]:
    dump = pinned("board-a-after-tim3-urs-shots-stack.bin")
    require(len(dump) == 6668, "SRAM stack dump length")
    words = struct.unpack(f"<{len(dump) // 4}I", dump)
    untouched = 0
    for value in words:
        if value != 0x5A5A5A5A:
            break
        untouched += 4
    require(untouched >= 2048, "observed stack headroom below criterion")
    return {
        "static_stack_gap_bytes": len(dump),
        "observed_untouched_prefix_bytes": untouched,
        "observed_written_suffix_bytes": len(dump) - untouched,
        "criterion_untouched_prefix_bytes": 2048,
    }


def adjudicate() -> dict[str, Any]:
    up = pinned_json("physical-us-three-pulse-up-urs.json")
    down = pinned_json("physical-us-three-pulse-down-urs.json")
    safe_readback = pinned_json("physical-us-urs-after-shots-safe-readback.json")
    require(safe_readback.get("passed") is True, "final safe readback failed")
    safe(safe_readback["status_a"], safe_readback["status_b"])
    require(safe_readback["flash"] == FLASH, "final flash status changed")
    return {
        "schema": "glitcharoo.targetless-tim3-physical-adjudication/1",
        "inputs_sha256": PINNED,
        "qualified_targetless_three_pulses_both_directions": True,
        "positive_duty": check_shot(up, "up"),
        "negative_duty": check_shot(down, "down"),
        "board_a_full_flash": check_full_flash(),
        "board_a_stack": check_stack(),
        "final_a_off_b_passive": True,
        "limits": [
            "No target MCU, regulator rail or target-voltage measurement was connected.",
            "Board B supplied PWM-IN and measured LINE at its own 170 MHz TIM2 clock.",
            "WATCH is referenced to the passive-to-baseline handoff, not Board A TIM3 start or an external trigger.",
            "Carrier periods round the measured pulse widths and gaps; no common electrical trigger-to-LINE latency was measured.",
            "The painted-stack result is observed high water for these paths only, not a worst-case stack proof.",
            "Pico's coarse GPIO edge counter did not resolve these brief pulses; Board B's retained period/high pairs provide the waveform evidence.",
            "Full-flash equality confirms application and journal preservation; it does not prove target-connected timing or independent hardware cutoff.",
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
                "qualified_targetless_three_pulses_both_directions": result[
                    "qualified_targetless_three_pulses_both_directions"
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
