"""Adjudicate the pinned targetless unified-C89 Board A TIM3 captures.

The Pico transports commands and Board B times individual LINE carrier cycles.
Neither device measures the target MCU rail or a common electrical trigger.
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

HERE = Path(__file__).resolve().parent
PINNED = {
    "physical-us-three-pulse-up-unified-c89.json": "721dc113fc30dc1b3938dc7a47ff7ddbdc4f2e21dc7e44e1c4bebf1d68a4b473",
    "physical-us-three-pulse-down-unified-c89.json": "ef0895be8be2a203eca7fb59db28386b32eb3bebf50a8decdb834b919e64d488",
    "physical-us-three-pulse-up-both-unified-c89.json": "69e105020d3e52cf741481bca378be2f7d719a3c4cbe0f0a65148782478a9b1a",
    "board-a-after-unified-c89-install-full-flash.bin": "6fe726df7567465f7a5827d6c106b1a79fdf9af132cd9150db4507c8468781ab",
    "board-a-after-unified-c89-shots-full-flash.bin": "6fe726df7567465f7a5827d6c106b1a79fdf9af132cd9150db4507c8468781ab",
    "board-a-after-unified-c89-install-validation.json": "7cfab3d47d7065a0fe7b3f2b8a00e1128b832365cbcc034ff6700c7ccdab2bce",
    "board-a-after-unified-c89-shots-validation.json": "f99d314067f972a7058b292678e687a2e9348fc138707a9a431c1c76eba83c8a",
    "board-a-unified-c89-source-only-us-dev.bin": "63c12dea7694c79e8455e77ce4e7602578531c4e0d3aa8b1e7a4ca5e6a328599",
    "board-a-after-follower-extend-full-flash.bin": "7e4e45f923bb402d6bc11fef251552cfa96f8848f04b8441bd02cc7631e5d41a",
    "pico2-us-watch-candidate.uf2": "e44256e9758635c6140021a1a07b5c7ce0d64a85dedbd9f040a721d447356494",
    "physical-after-a-unified-c89-install-safe-readback.json": "d1eab4230900ba0c6ac94f9e4ed0b097755b4659e55e788d626893f0be836847",
    "physical-after-b-unified-c89-install-safe-readback.json": "574ba8cac0a21f04cc12b09fe255c7ef0968fc86ec8e659741005adc6d6c002f",
    "board-b-c89-source-only-candidate.bin": "171f55af24f18b80789a3962ab05133eb3de2aa6fded70d8b2ec2cc60166d310",
    "board-b-c89-install.json": "9fe23c44d8cbebd03131d608354ce9de2bd9356a9fd4910f7008cd82a55634f2",
    "board-a-after-both-unified-c89-regression-full-flash.bin": "6fe726df7567465f7a5827d6c106b1a79fdf9af132cd9150db4507c8468781ab",
    "board-a-after-both-unified-c89-regression-validation.json": "a8e68e4d8290f243b00009056f2f30ec01651ff07bf79b9b0a7853b640f697d0",
    "board-a-after-both-unified-c89-regression-stack.bin": "5700b79a89d2f181beb8e5b03ed3890acae2e1e6e9201c238e445c3ae609f35e",
    "physical-after-both-unified-c89-regression-safe-readback.json": "8032b9ecdded3f19a4ba6df71efce2537daccc9f6f011be1c57094c9df3a4019",
    "physical-after-both-unified-c89-stack-safe-readback.json": "8cb35338bc12f94baf87a294598cc6594bc6d03b461233871d44ad0014de35cd",
    "physical-ram-campaign-found-both-unified-c89.json": "403e049996700ea83a2e7c6ad7055e82f9509b18fbb7711d88d0108dbd2d17a1",
    "physical-ram-campaign-exhausted-both-unified-c89.json": "a10d89cc4974621e6611b511072cf58e58a744250403d8a797f8398e22b4a5f0",
    "physical-variable-duty-follower-both-unified-c89.json": "ea1fe6782e5fcae7b4ac662d5148d7b8cc72b56ceeed2e1ff54df683edf351be",
    "physical-variable-duty-extend-both-unified-c89.json": "55dc98443da9bf913755a1554f6341f0a580f8fedf695245b6dd7f6b77f3cc4a",
    "physical-active-diag-sense-both-unified-c89.json": "75694a365dab89b993c36495f98fcb0355e6023cfd4f8674ba6096dc9aef85ea",
}
PICO_SERIAL = "B182FB16D12053F4"
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
FLASH_STATUS = {"kind": "OK", "status": 0, "used": 2028, "free": 20, "next_seq": 2028}
IGNORED_OPERATIONS = {"hello", "open", "keepalive", "close", "pico_gpio"}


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
    a = report["identity_a"]
    b = report["identity_b"]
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
        "WeAct board identity mismatch",
    )
    require(
        report["board_a_candidate"]["sha256"]
        == PINNED["board-a-unified-c89-source-only-us-dev.bin"]
        and report["pico_candidate"]["sha256"]
        == PINNED["pico2-us-watch-candidate.uf2"],
        "candidate attribution mismatch",
    )


def decode_request(raw_hex: str) -> dict[str, Any]:
    decoder = Decoder()
    frames = decoder.feed(bytes.fromhex(raw_hex))
    decoder.finish()
    require(len(frames) == 1, "one Pico request frame required")
    return frames[0]


def transport(report: dict[str, Any]) -> dict[str, int]:
    decoder = Decoder()
    replies = decoder.feed(bytes.fromhex(report["pico_raw_hex"]))
    decoder.finish()
    sent = report["pico_transmissions"]
    require(len(replies) == len(sent) == 197, "Pico frame count mismatch")
    pairs = []
    for index, (entry, reply) in enumerate(zip(sent, replies)):
        request = decode_request(entry["request_hex"])
        require(request["type"] == 1 and reply["type"] == 2, "Pico frame type")
        require(
            request["session"] == reply["session"] == entry["session"]
            and request["sequence"] == reply["sequence"] == entry["sequence"]
            and reply["payload"].get("ok") is True,
            "Pico frame sequence or rejection at " + str(index),
        )
        pairs.append((request, reply))
    require(
        [
            index
            for index, (request, _) in enumerate(pairs)
            if request["payload"]["op"] == "stop"
        ]
        == [191],
        "STOP position mismatch",
    )
    operations = report["operations"]
    actual = [
        (request, reply)
        for request, reply in pairs[:191]
        if request["payload"]["op"] not in IGNORED_OPERATIONS
    ]
    require(len(operations) == len(actual) == 152, "UART operation count mismatch")
    for index, (record, (request, reply)) in enumerate(zip(operations, actual)):
        raw_uart = bytes.fromhex(record["uart_hex"])
        require(
            request["payload"] == {"op": record["operation"], **record["params"]}
            and reply["payload"].get("uart_hex") == record["uart_hex"]
            and reply["payload"].get("uart_len") == len(raw_uart)
            and reply["payload"].get("device") == record["device"]
            and reply["payload"].get("queue_dropped") == 0
            and uart_line(raw_uart) == record["reply"],
            "Pico/UART transcript mismatch at " + str(index),
        )
    require(
        [request["payload"] for request, _ in pairs[191:195]]
        == [
            {"op": "stop"},
            {"op": "query", "query": "status"},
            {"op": "query", "query": "status"},
            {"op": "a_flash_status"},
        ],
        "cleanup sequence mismatch",
    )
    require(
        [
            uart_line(bytes.fromhex(reply["payload"]["uart_hex"]))
            for _, reply in pairs[191:195]
        ]
        == [
            report["cleanup_a"],
            report["final_a"],
            report["final_b"],
            report["flash_final"],
        ],
        "cleanup transcript mismatch",
    )
    require(
        [request["payload"]["op"] for request, _ in pairs[195:]] == ["close", "close"],
        "Pico sessions not closed",
    )
    return {
        "crc_valid_pico_frames": len(replies),
        "uart_operations_checked": len(actual),
    }


def line_capture(report: dict[str, Any], direction: str) -> dict[str, Any]:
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
    pairs = report["b_watch_pairs"]
    require(
        len(pairs) == 2048
        and all(
            type(pair) is list
            and len(pair) == 2
            and all(type(value) is int for value in pair)
            and 0 < pair[1] < pair[0] < 1000
            for pair in pairs
        ),
        "Board B period/high pairs invalid",
    )
    dumps = [
        operation
        for operation in report["operations"]
        if operation["operation"] == "v2_capture_dump"
    ]
    require(len(dumps) == 128, "Board B dump page count")
    reconstructed: list[list[int]] = []
    for index, operation in enumerate(dumps):
        require(
            operation["params"] == {"offset": index * 16, "count": 16},
            "Board B dump page range",
        )
        entries = operation["reply"].get("d", "").split(",")
        require(len(entries) == 16, "Board B dump page length")
        for entry in entries:
            parts = entry.split(":")
            require(len(parts) == 2, "Board B dump syntax")
            reconstructed.append([int(parts[0]), int(parts[1])])
    require(reconstructed == pairs, "Board B dump differs from stored pairs")

    trigger = summary["tpos"]
    passive = int(statistics.median(pair[1] for pair in pairs[: trigger - 64]))
    baseline = int(
        statistics.median(pair[1] for pair in pairs[trigger + 32 : trigger + 128])
    )
    require(74 <= passive <= 77 and 124 <= baseline <= 128, "LINE baseline classes")
    active = [
        index
        for index in range(trigger + 128, 2048)
        if (
            baseline + 12 <= pairs[index][1] <= baseline + 35
            if direction == "up"
            else baseline - 35 <= pairs[index][1] <= baseline - 12
        )
    ]
    clusters: list[list[int]] = []
    for index in active:
        if not clusters or index - clusters[-1][-1] > 3:
            clusters.append([index])
        else:
            clusters[-1].append(index)
    clusters = [cluster for cluster in clusters if len(cluster) >= 70]
    require(len(clusters) == 3, "three LINE plateaus required")
    spans = [(cluster[0], cluster[-1] + 1) for cluster in clusters]
    ticks = [0]
    for period, _ in pairs:
        ticks.append(ticks[-1] + period)

    def elapsed(first: int, last: int) -> float:
        return round((ticks[last] - ticks[first]) / 170.0, 3)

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
        "LINE pulse width, gap, duty or restore mismatch",
    )
    outliers = [
        {"index": index, "period_ticks": period, "high_ticks": high}
        for index, (period, high) in enumerate(pairs)
        if not 240 <= period <= 265
    ]
    require(
        len(outliers) <= 4
        and all(
            abs(item["index"] - trigger) <= 8
            or spans[-1][1] - 8 <= item["index"] <= spans[-1][1] + 24
            for item in outliers
        ),
        "unexpected carrier-period outlier",
    )
    published = report["b_watch_analysis"]
    require(
        published.get("pulse_count") == 3
        and published.get("direction") == direction
        and published.get("passive_high_ticks") == passive
        and published.get("board_a_baseline_high_ticks") == baseline
        and published.get("gaps_us") == gaps
        and published.get("tail_high_ticks") == tail
        and published.get("period_outliers") == outliers
        and published.get("anomalous_period_outliers") == []
        and [
            (
                pulse["first"],
                pulse["last_exclusive"],
                pulse["width_us"],
                pulse["median_high_ticks"],
                pulse["start_after_handoff_us"],
            )
            for pulse in published["pulses"]
        ]
        == [
            (
                spans[index][0],
                spans[index][1],
                widths[index],
                action[index],
                elapsed(trigger, spans[index][0]),
            )
            for index in range(3)
        ],
        "published WATCH analysis differs from raw pairs",
    )
    return {
        "snapshot_pairs": len(pairs),
        "captured_periods_total": summary["n"],
        "timer_hz": 170000000,
        "passive_high_ticks": passive,
        "baseline_high_ticks": baseline,
        "action_high_ticks": action,
        "pulse_widths_us": widths,
        "gaps_us": gaps,
        "period_outliers": outliers,
        "restored_high_ticks": tail,
    }


def shot(report: dict[str, Any], direction: str) -> dict[str, Any]:
    require(report.get("passed") is True, "physical runner failed")
    require(
        report.get("kind") == "physical_targetless_tim3_three_pulse_watch",
        "physical report kind",
    )
    identity(report)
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
        "shot settings mismatch",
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
        "explicit cleanup mismatch",
    )
    safe(report["final_a"], report["final_b"])
    for name in ("flash_before", "flash_after", "flash_final"):
        require(report[name] == FLASH_STATUS, "Board A flash status changed")
    return {"transport": transport(report), "line": line_capture(report, direction)}


def full_flash() -> dict[str, Any]:
    old = pinned("board-a-after-follower-extend-full-flash.bin")
    installed = pinned("board-a-after-unified-c89-install-full-flash.bin")
    after = pinned("board-a-after-unified-c89-shots-full-flash.bin")
    final = pinned("board-a-after-both-unified-c89-regression-full-flash.bin")
    candidate = pinned("board-a-unified-c89-source-only-us-dev.bin")
    require(
        len(old) == len(installed) == len(after) == len(final) == 524288,
        "flash read length",
    )
    require(
        len(candidate) == 81668 and installed[: len(candidate)] == candidate,
        "app bytes",
    )
    require(installed == after == final, "flash changed during C89 physical runs")
    require(old[0x70000:] == installed[0x70000:], "pre-install journal changed")
    journal = installed[0x70000:]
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
            and zlib.crc32(record[:28]) == checksum,
            "journal CRC/sequence mismatch at " + str(index),
        )
    for name in (
        "board-a-after-unified-c89-install-validation.json",
        "board-a-after-unified-c89-shots-validation.json",
        "board-a-after-both-unified-c89-regression-validation.json",
    ):
        validation = pinned_json(name)
        require(
            validation.get("application_bytes") == len(candidate)
            and validation.get("application_sha256")
            == PINNED["board-a-unified-c89-source-only-us-dev.bin"]
            and validation.get("readback_sha256")
            == PINNED["board-a-after-unified-c89-install-full-flash.bin"]
            and validation.get("exact_journal_preserved") is True
            and validation.get("previous_journal_used") == 2028
            and validation.get("journal")
            == {"used": 2028, "free": 20, "last_sequence": 2027},
            "validator report mismatch: " + name,
        )
    return {
        "application_bytes": len(candidate),
        "application_sha256": PINNED["board-a-unified-c89-source-only-us-dev.bin"],
        "full_readback_bytes": len(final),
        "full_flash_identical_after_all_physical_runs": True,
        "journal_crc_valid_records": 2028,
        "journal_erased_slots": 20,
    }


def stack_high_water() -> dict[str, int]:
    dump = pinned("board-a-after-both-unified-c89-regression-stack.bin")
    require(len(dump) == 6668, "Board A static stack gap changed")
    words = struct.unpack(f"<{len(dump) // 4}I", dump)
    untouched = 0
    for word in words:
        if word != 0x5A5A5A5A:
            break
        untouched += 4
    require(untouched >= 2048, "observed stack headroom below criterion")
    return {
        "static_stack_gap_bytes": len(dump),
        "observed_untouched_prefix_bytes": untouched,
        "observed_written_suffix_bytes": len(dump) - untouched,
        "criterion_untouched_prefix_bytes": 2048,
    }


def supplemental_safety() -> dict[str, Any]:
    names = {
        "found": "physical-ram-campaign-found-both-unified-c89.json",
        "exhausted": "physical-ram-campaign-exhausted-both-unified-c89.json",
        "follower": "physical-variable-duty-follower-both-unified-c89.json",
        "extension": "physical-variable-duty-extend-both-unified-c89.json",
        "diagnostic": "physical-active-diag-sense-both-unified-c89.json",
    }
    result: dict[str, Any] = {}
    for kind, name in names.items():
        report = pinned_json(name)
        require(report.get("passed") is True, "supplemental runner failed: " + kind)
        safe(report["final_a"], report["final_b"])
        require(
            report["flash_before"] == report["flash_after"] == FLASH_STATUS,
            "supplemental journal status changed: " + kind,
        )
        if "flash_final" in report:
            require(
                report["flash_final"] == FLASH_STATUS,
                "supplemental final journal status changed: " + kind,
            )
        result[kind] = {
            "runner_passed": True,
            "safe_final": True,
            "flash_status_same": True,
        }
    found = pinned_json(names["found"])
    exhausted = pinned_json(names["exhausted"])
    require(
        found["campaign_final"].get("state") == 3
        and found["campaign_final"].get("attempt") == 3
        and found["target_final"].get("matched") == 1
        and exhausted["campaign_final"].get("state") == 4
        and exhausted["campaign_final"].get("attempt") == 4
        and exhausted["target_final"].get("matched") == 0
        and len(found["ram_records"]) == len(exhausted["ram_records"]) == 30,
        "supplemental campaign outcome mismatch",
    )
    result["scope"] = (
        "Saved runner outcomes and final safety/journal fields are checked; "
        "supplemental waveforms and all Pico frames are not independently re-adjudicated here."
    )
    return result


def board_b_install() -> dict[str, Any]:
    candidate = pinned("board-b-c89-source-only-candidate.bin")
    install = pinned_json("board-b-c89-install.json")
    require(
        install.get("passed") is True
        and install.get("image_bytes") == len(candidate) == 80584
        and install.get("image_sha256_actual")
        == install.get("image_sha256_expected")
        == PINNED["board-b-c89-source-only-candidate.bin"]
        and install.get("pico_serial_expected") == PICO_SERIAL
        and install.get("port") == "/dev/cu.usbmodem12401",
        "Board B C89 loader image attribution mismatch",
    )
    identity_b = install["running_identity"]
    require(
        identity_b.get("kind") == "OK"
        and identity_b.get("fw") == "tester"
        and identity_b.get("ver") == 3
        and identity_b.get("ext") == B_PROFILE
        and identity_b.get("profile") == "dual_mode"
        and identity_b.get("loader") == 1,
        "Board B post-loader identity mismatch",
    )
    progress = install["progress"]
    require(
        type(progress) is list
        and len(progress) >= 3
        and any(str(line).startswith("verified 80584 bytes in ") for line in progress)
        and str(progress[-1]).startswith("running: "),
        "Board B loader verification missing",
    )
    decoder = Decoder()
    replies = decoder.feed(bytes.fromhex(install["pico_raw_hex"]))
    decoder.finish()
    sent = install["pico_transmissions"]
    require(len(replies) == len(sent) == 2371, "Board B loader frame count")
    recovered = bytearray()
    writes = 0
    crc_checks = 0
    for index, (entry, reply) in enumerate(zip(sent, replies)):
        request = decode_request(entry["request_hex"])
        payload = request["payload"]
        response = reply["payload"]
        require(
            request["type"] == 1
            and reply["type"] == 2
            and request["session"] == reply["session"] == entry["session"]
            and request["sequence"] == reply["sequence"] == entry["sequence"]
            and response.get("ok") is True
            and response.get("queue_dropped", 0) == 0,
            "Board B loader transport failure at " + str(index),
        )
        operation = payload["op"]
        if operation == "hello":
            require(response == install["pico_hello"], "Pico loader hello mismatch")
        elif operation == "b_loader_erase":
            require(
                payload.get("size") == len(candidate)
                and uart_line(bytes.fromhex(response["uart_hex"]))
                == {"kind": "OK", "pages": 40},
                "Board B loader erase mismatch",
            )
        elif operation == "b_loader_write":
            chunk = bytes.fromhex(payload["data"])
            require(
                payload.get("offset") == len(recovered)
                and 0 < len(chunk) <= 48
                and uart_line(bytes.fromhex(response["uart_hex"]))
                == {"kind": "OK", "n": len(chunk)},
                "Board B loader write coverage mismatch at " + str(index),
            )
            recovered.extend(chunk)
            writes += 1
        elif operation == "b_loader_crc":
            require(
                payload.get("size") == len(candidate)
                and payload.get("crc") == zlib.crc32(candidate)
                and uart_line(bytes.fromhex(response["uart_hex"]))
                == {"kind": "OK", "crc": zlib.crc32(candidate)},
                "Board B loader full-image CRC mismatch",
            )
            crc_checks += 1
        elif operation == "b_loader_go":
            require(
                uart_line(bytes.fromhex(response["uart_hex"])) == identity_b,
                "Board B GO response differs from running identity",
            )
    require(
        writes == 1679 and crc_checks == 1 and bytes(recovered) == candidate,
        "Board B loader writes do not reconstruct reviewed image",
    )
    preflight = pinned_json("physical-after-b-unified-c89-install-safe-readback.json")
    require(preflight.get("passed") is True, "Board B post-install preflight failed")
    safe(preflight["status_a"], preflight["status_b"])
    require(preflight["flash"] == FLASH_STATUS, "journal changed during Board B update")
    return {
        "application_bytes": len(candidate),
        "application_sha256": PINNED["board-b-c89-source-only-candidate.bin"],
        "resident_loader_verified_full_image": True,
        "crc_valid_pico_frames": len(replies),
        "contiguous_verified_write_chunks": writes,
        "full_independent_board_b_flash_readback": False,
        "a_off_b_passive_post_install": True,
    }


def adjudicate() -> dict[str, Any]:
    preflight = pinned_json("physical-after-a-unified-c89-install-safe-readback.json")
    require(preflight.get("passed") is True, "physical preflight failed")
    safe(preflight["status_a"], preflight["status_b"])
    require(preflight["flash"] == FLASH_STATUS, "preflight journal status")
    up = pinned_json("physical-us-three-pulse-up-unified-c89.json")
    down = pinned_json("physical-us-three-pulse-down-unified-c89.json")
    both_up = pinned_json("physical-us-three-pulse-up-both-unified-c89.json")
    final_safe = pinned_json("physical-after-both-unified-c89-stack-safe-readback.json")
    require(final_safe.get("passed") is True, "post-stack-reset safe readback failed")
    safe(final_safe["status_a"], final_safe["status_b"])
    require(final_safe["flash"] == FLASH_STATUS, "final journal status changed")
    return {
        "schema": "glitcharoo.targetless-unified-c89-tim3-adjudication/1",
        "inputs_sha256": PINNED,
        "qualified_targetless_three_pulses_both_directions": True,
        "positive_duty": shot(up, "up"),
        "negative_duty": shot(down, "down"),
        "positive_duty_after_board_b_c89_install": shot(both_up, "up"),
        "board_a_full_flash": full_flash(),
        "board_a_stack": stack_high_water(),
        "board_b_loader_install": board_b_install(),
        "supplemental_runs": supplemental_safety(),
        "a_off_b_passive_after_each_shot": True,
        "a_off_b_passive_after_stack_reset": True,
        "limits": [
            "No target MCU, regulator rail or target-voltage measurement was connected.",
            "Board B measured LINE periods with its own 170 MHz TIM2 clock.",
            "WATCH starts at a passive-to-baseline handoff, not a common electrical trigger.",
            "Measured widths and gaps are rounded to complete carrier periods.",
            "This does not qualify trigger-to-LINE latency, rail voltage or a hardware cutoff.",
            "Stack high water is observed across exercised paths only, not a worst-case proof.",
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
            },
            sort_keys=True,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
