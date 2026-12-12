"""Independently adjudicate the pinned Board A-only false-RULE physical report.

This program reads saved evidence and local candidate bytes; it never opens a
serial port or operates any board. Board B was UART-silent during this run.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
from pathlib import Path
from typing import Any

from board_a_host.protocol import REQUEST, RESPONSE, Decoder, uart_line

HERE = Path(__file__).resolve().parent
REPORT_NAME = "physical-rule-tim3-no-match-a-only-final.json"
REPORT_SHA256 = "c5d5f3279d90d21d40ba43e608f52f6f81ae0de6af5597b97151b6d0b10957dd"
CANDIDATES: dict[str, tuple[str, str, int]] = {
    "board_a": (
        "board-a-rule-tim3-campaign-candidate.bin",
        "285d7f17a10738c412f116be83936125eaad34d9ef5c1adaad1200839a476523",
        86844,
    ),
    "pico2": (
        "pico2-us-campaign-bridge-candidate.uf2",
        "f278c4041fc6743697d74042dbbd0ba725d8568b4ca7994a2c4f620ab32659c3",
        286720,
    ),
}
FLASH = {"kind": "OK", "status": 0, "used": 2028, "free": 20, "next_seq": 2028}
FULL_FLASH_SHA256 = "4556f656f37372c9a82709a4685cc388cb97029bc2859a00b81e1a81c0e58af8"
JOURNAL_SHA256 = "99dbb6b2dc652c5908ab19ce602ca275e27651ed419abde19c793560962faf11"
FLASH_BEFORE_NAME = "board-a-after-rule-campaign-full-512k.bin"
FLASH_AFTER_NAME = "board-a-after-rule-no-match-full-512k.bin"
PROFILES: dict[str, dict[str, Any]] = {
    "original": {
        "report_name": REPORT_NAME,
        "report_sha256": REPORT_SHA256,
        "candidates": CANDIDATES,
        "full_flash_sha256": FULL_FLASH_SHA256,
        "flash_before_name": FLASH_BEFORE_NAME,
        "flash_after_name": FLASH_AFTER_NAME,
        "frames": 120,
        "operations": 111,
    },
    "offset_admission": {
        "report_name": "physical-rule-tim3-no-match-offset-admission.json",
        "report_sha256": "d04b94142b492b5ede147e95bd203698e828532a19d9d6c4af36c5e4f3d45804",
        "candidates": {
            "board_a": (
                "board-a-rule-tim3-offset-admission-candidate.bin",
                "bc66e16f3fb58cb4643c36c5cdfc7dde6692e8b35d172fa9e12954387a8bd23e",
                86856,
            ),
            "pico2": CANDIDATES["pico2"],
        },
        "full_flash_sha256": "6cb943bffb07d9086f9c99778f520db64475e23e4db73828e229cf9043164b20",
        "flash_before_name": "board-a-after-offset-admission-full-512k.bin",
        "flash_after_name": "board-a-after-offset-no-match-full-512k.bin",
        "frames": 119,
        "operations": 110,
    },
}
BASE_WORDS = [
    1,
    20261212,
    1,
    1,
    1,
    1,
    8,
    2048,
    4294907296,
    351000,
    198000,
    150000,
    3,
    100000000,
    1,
    0,
    331,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    5,
    67108864,
    67108864,
    0,
    0,
    1,
    500,
]
EXTRA = [
    (0xFD00, 1000, 1),
    (0xFE70, 1, 6553650),
    (0xFE71, 2071095457, 1),
    (0xFE00, 1, 1200),
    (0xFE01, 1400, 0),
    (0xFE02, 0, 0),
    (0xFF70, 65540, 900),
    (0xFF71, 828837096, 1),
    (0xFF00, 2, 0),
    (0xFF01, 7200, 0),
    (0xFF02, 0, 0),
    (0xFF03, 7, 0),
    (0xFF04, 0, 0),
    (0xFF05, 0, 0),
    (0xFF06, 2, 0),
    (0xFF07, 7200, 0),
    (0xFF08, 0, 0),
    (0xFF09, 5, 0),
    (0xFF0A, 0, 0),
    (0xFF0B, 0, 0),
    (0xFF60, 0, 4),
    (0xFF61, 0, 800),
]
SIGNED_A = {"offset_us": 58000, "delta_code": 4093, "first": 58000, "step": 116000}
SAFE_A = {
    "armed": 0,
    "out": 0,
    "dac_on": 0,
    "flt": 0,
    "pa9": 1,
    "pa10": 1,
    "prot_state": 1,
    "unwired": 0,
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def decode_one(raw_hex: str) -> dict[str, Any]:
    parser = Decoder()
    frames = parser.feed(bytes.fromhex(raw_hex))
    parser.finish()
    require(len(frames) == 1, "one request frame required")
    return frames[0]


def normalize_a(raw: bytes) -> dict[str, Any]:
    fields = uart_line(raw)
    require(fields.get("kind") == "OK", "Board A UART rejected")
    for key, maximum in SIGNED_A.items():
        value = fields.get(key)
        if isinstance(value, str):
            require(
                re.fullmatch(r"-[1-9][0-9]*", value) is not None,
                "noncanonical signed UART field",
            )
            number = int(value)
            require(-maximum <= number < 0, "signed UART range")
            fields[key] = number
    return fields


def check_transport(
    report: dict[str, Any],
    *,
    expected_frames: int = 120,
    expected_operations: int = 111,
) -> dict[str, int]:
    parser = Decoder()
    replies = parser.feed(bytes.fromhex(report["pico_raw_hex"]))
    parser.finish()
    sent = report["pico_transmissions"]
    require(len(sent) == len(replies) == expected_frames, "Pico frame count")
    operations: list[tuple[dict[str, Any], dict[str, Any]]] = []
    excluded = {"hello", "open", "keepalive", "close"}
    op_names: list[str] = []
    for index, (entry, reply) in enumerate(zip(sent, replies)):
        request = decode_one(entry["request_hex"])
        require(
            request["type"] == REQUEST and reply["type"] == RESPONSE,
            "Pico frame type at " + str(index),
        )
        require(
            request["session"] == reply["session"] == entry["session"]
            and request["sequence"] == reply["sequence"] == entry["sequence"]
            and reply["payload"].get("ok") is True,
            "Pico sequence/rejection at " + str(index),
        )
        op = request["payload"].get("op")
        require(type(op) is str, "Pico request operation")
        op_names.append(op)
        if op not in excluded:
            operations.append((request, reply))
    require(
        op_names[0:2] == ["hello", "open"] and op_names[-1] == "close", "Pico lifecycle"
    )
    require(replies[0]["payload"] == report["hello"], "Pico hello transcript")
    require(
        decode_one(sent[1]["request_hex"])["payload"] == {"op": "open", "device": "A"},
        "Board A-only UART session",
    )
    open_uart = bytes.fromhex(replies[1]["payload"]["uart_hex"])
    require(
        normalize_a(open_uart) == report["identity_a"], "Board A identity transcript"
    )
    require(
        "B"
        not in [
            decode_one(item["request_hex"])["payload"].get("device") for item in sent
        ],
        "Board B session unexpectedly opened",
    )
    recorded = report["operations"]
    require(
        len(operations) == len(recorded) == expected_operations,
        "recorded UART operation count",
    )
    for index, (stored, (request, reply)) in enumerate(zip(recorded, operations)):
        payload = reply["payload"]
        raw_uart = bytes.fromhex(stored["uart_hex"])
        require(
            request["payload"] == {"op": stored["operation"], **stored["params"]}
            and stored["device"] == payload.get("device") == "A"
            and payload.get("uart_hex") == stored["uart_hex"]
            and payload.get("uart_len") == len(raw_uart)
            and payload.get("pico_us") == stored["pico_us"]
            and payload.get("queue_dropped") == 0
            and normalize_a(raw_uart) == stored["reply"],
            "Pico/UART transcript mismatch at " + str(index),
        )
    require(
        [item["operation"] for item in recorded[-4:]]
        == ["stop", "query", "query", "a_flash_status"],
        "safe cleanup order",
    )
    require(
        recorded[-3]["reply"] == report["final_a"]
        or recorded[-2]["reply"] == report["final_a"],
        "final Board A status absent from transcript",
    )
    for key, operation in (
        ("committed", "a_campaign_commit_ram_unwired"),
        ("run_start", "a_campaign_run_ram_unwired"),
        ("campaign_final", "a_campaign_status"),
        ("us_before", "a_us_status"),
    ):
        require(
            any(
                item["operation"] == operation and item["reply"] == report[key]
                for item in recorded
            ),
            key + " not present in UART transcript",
        )
    return {
        "crc_valid_pico_frames": len(replies),
        "uart_operations_checked": len(recorded),
    }


def check_ram(report: dict[str, Any]) -> dict[str, Any]:
    records = report["ram_records"]
    require(
        len(BASE_WORDS) == 39 and len(EXTRA) == 22 and len(records) == 44,
        "RAM record geometry",
    )
    require(
        all(row.get("seq") == index for index, row in enumerate(records)),
        "RAM sequence gap",
    )
    for index, row in enumerate(records[:20]):
        require(
            row.get("event") == 6
            and row.get("flags") == index
            and row.get("attempt") == 0
            and row.get("data0") == BASE_WORDS[2 * index],
            "base configuration mismatch at " + str(index),
        )
        if index == 19:
            require(1800 <= row.get("data1", -1) <= 3600, "VDDA record range")
        else:
            require(
                row.get("data1") == BASE_WORDS[2 * index + 1],
                "base configuration word mismatch at " + str(index),
            )
    for index, (row, (flags, data0, data1)) in enumerate(zip(records[20:42], EXTRA)):
        require(
            (
                row.get("event"),
                row.get("flags"),
                row.get("attempt"),
                row.get("data0"),
                row.get("data1"),
            )
            == (6, flags, 0, data0, data1),
            "US/RULE/response metadata mismatch at " + str(index),
        )
    require(
        [
            (
                row.get("event"),
                row.get("flags"),
                row.get("attempt"),
                row.get("data0"),
                row.get("data1"),
            )
            for row in records[42:]
        ]
        == [(1, 0, 0, 1, 1), (5, 6, 0, 0, 7)],
        "no-action timeout terminal",
    )
    log_reads = [
        item for item in report["operations"] if item["operation"] == "a_campaign_log"
    ]
    require(
        len(log_reads) == 44
        and [item["params"] for item in log_reads]
        == [{"index": index} for index in range(44)]
        and [item["reply"] for item in log_reads] == records,
        "RAM pages differ from UART operations",
    )
    require(
        report["ram_analysis"]
        == {"config_records": 42, "attempts": 0, "timeout_error": 7},
        "published RAM analysis",
    )
    return {
        "config_records": 42,
        "campaign_records": 2,
        "vdda_mv": records[19]["data1"],
    }


def check_state(report: dict[str, Any]) -> dict[str, Any]:
    require(
        report.get("kind") == "physical_targetless_rule_tim3_ram_campaign"
        and report.get("case") == "no_match"
        and report.get("passed") is True
        and report.get("experiment_passed") is True
        and report.get("cleanup_passed") is True
        and report.get("board_b_required") is False
        and report.get("board_b_power_verified") is False,
        "case/result state",
    )
    require(report.get("pico_serial") == "B182FB16D12053F4", "Pico serial claim")
    hello = report["hello"]
    require(
        hello.get("ok") is True
        and hello.get("firmware") == "pico_v61"
        and hello.get("version") == 61
        and hello.get("protocol") == 1
        and hello.get("a_profile") == "weact_stm32g474ceu6_fi_dev"
        and hello.get("b_profile") == "weact_stm32g474ceu6_target_sim_dev",
        "Pico firmware/profile",
    )
    identity = report["identity_a"]
    require(
        identity.get("fw") == "dutbus"
        and identity.get("ver") == 3
        and identity.get("ext") == "weact_stm32g474ceu6_fi_dev"
        and identity.get("profile") == "connected_hrtim"
        and identity.get("hclk") == 170000000,
        "Board A identity",
    )
    for name in ("flash_before", "flash_after", "flash_final"):
        require(report[name] == FLASH, "Board A flash changed: " + name)
    for name in ("final_a",):
        require(
            all(report[name].get(field) == value for field, value in SAFE_A.items()),
            "Board A final output/interlock unsafe",
        )
    prior = report["us_before"]
    require(
        prior.get("active") == 0
        and prior.get("applied") == 0
        and prior.get("terminal") == 0
        and prior.get("armed") == 0
        and prior.get("out") == 0,
        "TIM3 pre-run state",
    )
    committed = report["committed"]
    require(
        committed.get("state") == 0
        and committed.get("ready") == 1
        and committed.get("storage") == "ram"
        and committed.get("log_used") == 0,
        "RAM commit status",
    )
    started = report["run_start"]
    require(
        started.get("state") == 1
        and started.get("log_used") == 43
        and started.get("events") == 0
        and started.get("trig_wait") == 1,
        "RAM start status",
    )
    final = report["campaign_final"]
    require(
        final.get("state") == 6
        and final.get("error") == 7
        and final.get("attempt") == 0
        and final.get("total") == 1
        and final.get("log_used") == 44
        and final.get("log_volatile") == 1
        and final.get("events") == 0
        and final.get("us_terminal") == 0
        and final.get("us_fault") == 0
        and final.get("us_detail") == 0
        and final.get("trig_loss") == 0
        and final.get("trig_n") == 0
        and final.get("rule_nodes") == 4
        and final.get("rule_stages") == 1
        and 700 <= final.get("rule_samples", -1) <= 900,
        "false RULE did not time out without output",
    )
    return {
        "rule_samples": final["rule_samples"],
        "tim3_events": final["events"],
        "terminal_state": final["state"],
        "terminal_error": final["error"],
    }


def check_candidates(
    report: dict[str, Any],
    candidates: dict[str, tuple[str, str, int]] = CANDIDATES,
) -> dict[str, str]:
    output: dict[str, str] = {}
    for name, (filename, expected_hash, expected_size) in candidates.items():
        raw = (HERE / filename).read_bytes()
        require(
            len(raw) == expected_size and sha256(raw) == expected_hash,
            "candidate bytes changed: " + name,
        )
        recorded = report["local_candidates"][name]
        require(
            recorded.get("sha256") == expected_hash
            and recorded.get("bytes") == expected_size
            and Path(recorded.get("path", "")).name == filename,
            "candidate attribution changed: " + name,
        )
        output[name] = expected_hash
    return output


def check_flash_images(profile: dict[str, Any]) -> dict[str, Any]:
    before = (HERE / profile["flash_before_name"]).read_bytes()
    after = (HERE / profile["flash_after_name"]).read_bytes()
    candidate = (HERE / profile["candidates"]["board_a"][0]).read_bytes()
    require(len(before) == len(after) == 524288, "full Board A readback size")
    expected_hash = profile["full_flash_sha256"]
    require(
        sha256(before) == sha256(after) == expected_hash and before == after,
        "Board A full-flash readback changed",
    )
    require(
        before[: len(candidate)] == candidate and after[: len(candidate)] == candidate,
        "candidate application prefix differs from readback",
    )
    require(
        all(value == 0xFF for value in before[len(candidate) : 0x70000]),
        "unexpected non-erased application tail",
    )
    journal_before = before[0x70000:0x80000]
    journal_after = after[0x70000:0x80000]
    require(
        len(journal_before) == 65536
        and journal_before == journal_after
        and sha256(journal_before) == JOURNAL_SHA256,
        "Board A flash-journal region changed",
    )
    return {
        "full_flash_sha256": expected_hash,
        "journal_sha256": JOURNAL_SHA256,
        "candidate_prefix_bytes": len(candidate),
        "application_tail_erased": True,
        "journal_region": "0x70000..0x80000",
    }


def adjudicate(
    report: dict[str, Any], *, profile_name: str = "original"
) -> dict[str, Any]:
    if profile_name not in PROFILES:
        raise ValueError("unreviewed physical evidence profile")
    profile = PROFILES[profile_name]
    candidates = check_candidates(report, profile["candidates"])
    full_flash = check_flash_images(profile)
    transport = check_transport(
        report,
        expected_frames=profile["frames"],
        expected_operations=profile["operations"],
    )
    ram = check_ram(report)
    state = check_state(report)
    semantic = {
        "case": "no_match",
        "candidates": candidates,
        "full_flash": full_flash,
        "flash": [FLASH[key] for key in ("status", "used", "free", "next_seq")],
        "ram": [
            [row[key] for key in ("event", "flags", "attempt", "data0", "data1")]
            for row in report["ram_records"]
        ],
        "terminal": [
            state[key] for key in ("terminal_state", "terminal_error", "tim3_events")
        ],
        "transport": transport,
    }
    fingerprint = sha256(
        json.dumps(semantic, sort_keys=True, separators=(",", ":")).encode("ascii")
    )
    return {
        "passed": True,
        "report_sha256": profile["report_sha256"],
        "fingerprint_sha256": fingerprint,
        "transport": transport,
        "ram": ram,
        "state": state,
        "full_flash": full_flash,
        "limits": "Board A-only no-output timeout; no Board B or LINE waveform evidence",
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--profile", choices=tuple(PROFILES), default="original")
    args = parser.parse_args()
    profile = PROFILES[args.profile]
    raw = (HERE / profile["report_name"]).read_bytes()
    require(sha256(raw) == profile["report_sha256"], "physical report SHA-256 changed")
    report = json.loads(raw)
    result = adjudicate(report, profile_name=args.profile)
    rendered = json.dumps(result, indent=2, sort_keys=True) + "\n"
    if args.output is None:
        print(rendered, end="")
    else:
        args.output.write_text(rendered)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
