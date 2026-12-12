"""Verify three connected new-feature cases against a final Board A flash readback.

This program reads retained files only. It does not contact any board. The
fixture uses a simulated SENSE response and does not measure a target rail or
electrical trigger-to-LINE latency.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent / "development-20261212"
FLASH_BYTES = 0x80000
JOURNAL_OFFSET = 0x70000
RECORD_BYTES = 32
JOURNAL_CAPACITY = 2048
PRIOR_USED = 1932
FINAL_USED = 2028
PRIOR_SHA256 = "c5220df53c9f794b62d7173b9787dae51a7a9dfe64c4dfd509bbc5ac5c9a2eb9"
PICO_SERIAL = "B182FB16D12053F4"
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
RESPONSE_HASH = 2379829834
OFFSET_KNOWN_RAW_SHA256 = (
    "91a10c7322a8d88609e0da77bc606d29fd9be084dcc51a1777ee925704e776db"
)
OFFSET_KNOWN_POSTCHECK_ERROR = (
    "ValueError: offset sweep configuration or event journal mismatch"
)
CASE_SPECS = (
    ("pattern16", "physical-sixteen-step-high-only-capture.json", 1932, 1973),
    ("offset", "physical-offset-predicate-smoke.json", 1973, 1999),
    ("response", "physical-response-rule-smoke.json", 1999, 2028),
)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def canonical_fingerprint(payload: dict[str, Any]) -> str:
    canonical = json.dumps(
        payload, sort_keys=True, separators=(",", ":"), ensure_ascii=True
    ).encode("ascii")
    return sha256(canonical)


def unique_pairs(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate JSON key: " + key)
        result[key] = value
    return result


def reject_constant(value: str) -> None:
    raise ValueError("nonfinite JSON value: " + value)


def read_json(path: Path) -> tuple[dict[str, Any], str]:
    raw = path.read_bytes()
    value = json.loads(
        raw.decode("utf-8"),
        object_pairs_hook=unique_pairs,
        parse_constant=reject_constant,
    )
    if not isinstance(value, dict):
        raise TypeError(path.name + ": JSON root must be an object")
    return value, sha256(raw)


def obj(value: Any, label: str) -> dict[str, Any]:
    if not isinstance(value, dict):
        raise TypeError(label + " must be an object")
    return value


def array(value: Any, label: str) -> list[Any]:
    if not isinstance(value, list):
        raise TypeError(label + " must be an array")
    return value


def number(value: Any, low: int, high: int, label: str) -> int:
    if type(value) is not int or not low <= value <= high:
        raise ValueError(label + " outside expected range")
    return value


def fields(value: Any, expected: dict[str, Any], label: str) -> dict[str, Any]:
    actual = obj(value, label)
    for key, wanted in expected.items():
        got = actual.get(key)
        if type(got) is not type(wanted) or got != wanted:
            raise ValueError(label + "." + key + " differs")
    return actual


def decode_record(slot: bytes, index: int) -> dict[str, int]:
    if len(slot) != RECORD_BYTES:
        raise ValueError("short journal slot")
    magic, tag, seq, attempt, uptime, data0, data1, crc = struct.unpack("<8I", slot)
    event = (tag >> 16) & 0xFF
    if (
        magic != 0x46494C47
        or tag >> 24 != 1
        or not 1 <= event <= 6
        or seq != index
        or (zlib.crc32(slot[:28]) & 0xFFFFFFFF) != crc
    ):
        raise ValueError("invalid journal slot " + str(index))
    return {
        "event": event,
        "flags": tag & 0xFFFF,
        "seq": seq,
        "attempt": attempt,
        "uptime_ms": uptime,
        "data0": data0,
        "data1": data1,
    }


def scan_flash(flash: bytes) -> list[dict[str, int]]:
    if len(flash) != FLASH_BYTES:
        raise ValueError("full readback must contain 512 KiB")
    journal = flash[JOURNAL_OFFSET:]
    records: list[dict[str, int]] = []
    empty = b"\xff" * RECORD_BYTES
    for index in range(JOURNAL_CAPACITY):
        slot = journal[index * RECORD_BYTES : (index + 1) * RECORD_BYTES]
        if slot == empty:
            if journal[index * RECORD_BYTES :] != empty * (JOURNAL_CAPACITY - index):
                raise ValueError("non-erased slot after first empty journal slot")
            return records
        records.append(decode_record(slot, index))
    return records


def check_safe(data: dict[str, Any], name: str) -> None:
    fields(data.get("cleanup_a"), {"kind": "OK"}, name + ".cleanup_a")
    fields(
        data.get("final_a"),
        {
            "kind": "OK",
            "armed": 0,
            "out": 0,
            "dac_on": 0,
            "flt": 0,
            "pa9": 1,
            "pa10": 1,
            "prot_state": 1,
            "unwired": 0,
        },
        name + ".final_a",
    )
    fields(
        data.get("final_b"),
        {
            "kind": "OK",
            "out": "Z",
            "dacs": "-1",
            "dacg": "-1",
            "passive": 1,
            "source_lease_active": 0,
            "target_sim": 0,
            "acq_busy": 0,
        },
        name + ".final_b",
    )
    if name == "pattern16":
        fields(data.get("cleanup_b_gpu"), {"kind": "OK"}, name + ".cleanup_b_gpu")
        fields(data.get("cleanup_b_lease"), {"kind": "OK"}, name + ".cleanup_b_lease")
    else:
        fields(
            data.get("cleanup_b_simulator"),
            {"kind": "OK"},
            name + ".cleanup_b_simulator",
        )


def check_flash_claims(
    data: dict[str, Any], actual: list[dict[str, int]], name: str
) -> None:
    claimed = data.get("flash_new_records")
    if claimed is None and name == "pattern16":
        return
    entries = array(claimed, name + ".flash_new_records")
    if len(entries) != len(actual):
        raise ValueError(name + ": flash record count differs")
    for index, (entry, record) in enumerate(zip(entries, actual)):
        fields(entry, {"kind": "OK", **record}, name + ".flash[" + str(index) + "]")


def check_ram(data: dict[str, Any], actual: list[dict[str, int]], name: str) -> None:
    if name == "pattern16":
        return
    ram = array(data.get("campaign_log"), name + ".campaign_log")
    count = 6 if name == "offset" else 4
    if len(ram) != count:
        raise ValueError(name + ": RAM campaign record count differs")
    for index, (entry, record) in enumerate(zip(ram, actual[-count:])):
        comparable = {
            key: record[key] for key in ("event", "flags", "attempt", "data0", "data1")
        }
        fields(
            entry,
            {"kind": "OK", "seq": index, **comparable},
            name + ".ram[" + str(index) + "]",
        )


def operation(data: dict[str, Any], name: str) -> dict[str, Any]:
    entries = array(data.get("operations"), "operations")
    matches = [
        obj(item, "operation")
        for item in entries
        if obj(item, "operation").get("operation") == name
    ]
    if len(matches) != 1:
        raise ValueError("expected one " + name + " operation")
    return matches[0]


def check_capture(value: Any, label: str) -> dict[str, Any]:
    capture = obj(value, label)
    number(capture.get("count"), 2, 0xFFFFFFFF, label + ".count")
    number(capture.get("per_min"), 248, 256, label + ".per_min")
    number(capture.get("per_max"), 248, 256, label + ".per_max")
    number(capture.get("hi_min"), 145, 170, label + ".hi_min")
    number(capture.get("hi_max"), 145, 170, label + ".hi_max")
    if capture["per_min"] > capture["per_max"] or capture["hi_min"] > capture["hi_max"]:
        raise ValueError(label + ": inverted capture extrema")
    return capture


def check_pattern(
    data: dict[str, Any], records: list[dict[str, int]]
) -> dict[str, Any]:
    fields(
        data,
        {
            "kind": "physical_line_waveform_capture",
            "sixteen_step_high_only": True,
            "sixteen_step": False,
            "period_trigger": False,
            "eight_axis": False,
            "mixed_rule": False,
        },
        "pattern16",
    )
    fields(
        data.get("campaign_final"),
        {
            "state": 4,
            "attempt": 1,
            "error": 0,
            "events": 2,
            "trig_n": 16,
            "trig_loss": 0,
        },
        "pattern16.campaign_final",
    )
    final = obj(data["campaign_final"], "pattern16.campaign_final")
    number(final.get("trig_hi"), 70, 95, "pattern16.trig_hi")
    number(final.get("trig_per"), 240, 260, "pattern16.trig_per")
    capture = fields(
        data.get("capture"),
        {"miss": 0, "extra": 0, "ovf": 0, "gaps": 0},
        "pattern16.capture",
    )
    number(capture.get("n"), 10000, 0xFFFFFFFF, "pattern16.capture.n")
    number(capture.get("snap"), 16, 0xFFFFFFFF, "pattern16.capture.snap")
    pairs = array(data.get("last_16_period_high_ticks"), "pattern16.pairs")
    if len(pairs) != 16:
        raise ValueError("pattern16: expected 16 captured pairs")
    for pair in pairs:
        values = array(pair, "pattern16.pair")
        if len(values) != 2:
            raise ValueError("pattern16: malformed captured pair")
        number(values[0], 248, 256, "pattern16.pair.period")
        number(values[1], 145, 170, "pattern16.pair.high")
    codes = array(data.get("scope_first_32_codes"), "pattern16.scope")
    if len(codes) != 32 or any(
        type(code) is not int or not 0 <= code <= 4095 for code in codes
    ):
        raise ValueError("pattern16: invalid scope sample codes")
    if min(codes) >= 1024 or max(codes) <= 1800:
        raise ValueError("pattern16: scope did not observe both logic levels")
    if len(records) != 41 or [r["event"] for r in records[:37]] != [6] * 37:
        raise ValueError("pattern16: configuration record count differs")
    if [r["flags"] for r in records[:20]] != list(range(20)):
        raise ValueError("pattern16: base configuration flags differ")
    if records[3]["data0"] != 5 or (records[20]["flags"], records[20]["data0"]) != (
        0xFFFC,
        16,
    ):
        raise ValueError("pattern16: trigger configuration differs")
    for index, record in enumerate(records[21:37]):
        if (record["flags"], record["data0"], record["data1"]) != (
            0xFFE0 + index,
            70 | (95 << 16),
            index,
        ):
            raise ValueError("pattern16: indexed step differs")
    if [r["event"] for r in records[-4:]] != [1, 2, 3, 5]:
        raise ValueError("pattern16: run event sequence differs")
    readbacks = [
        obj(item, "pattern16.operation")
        for item in array(data.get("operations"), "pattern16.operations")
        if obj(item, "pattern16.operation").get("operation")
        == "a_campaign_trigger_pwm_step_readback"
    ]
    if len(readbacks) != 16:
        raise ValueError("pattern16: indexed readback count differs")
    seen = set()
    for item in readbacks:
        reply = obj(item.get("reply"), "pattern16.step_readback")
        index = number(reply.get("index"), 0, 15, "pattern16.step_readback.index")
        fields(
            reply,
            {"hi_min": 70, "hi_max": 95, "per_min": 0, "per_max": 0},
            "pattern16.step_readback",
        )
        seen.add(index)
    if seen != set(range(16)):
        raise ValueError("pattern16: missing indexed readback")
    return {"line_periods": capture["n"], "trigger_steps": 16, "events": 2}


def check_offset(data: dict[str, Any], records: list[dict[str, int]]) -> dict[str, Any]:
    fields(
        data,
        {"kind": "physical_offset_predicate_smoke", "pico_serial": PICO_SERIAL},
        "offset",
    )
    fields(
        data.get("campaign_final"),
        {
            "state": 3,
            "attempt": 1,
            "error": 0,
            "events": 2,
            "offset_ms": 5,
            "trig_loss": 0,
            "total": 2,
            "axes": 1,
            "trig": 6,
        },
        "offset.campaign_final",
    )
    fields(
        data.get("target_final"),
        {"attempts": 2, "matched": 1, "loss": 0, "dac_s_mv": 1500},
        "offset.target_final",
    )
    captures = array(data.get("target_attempt_waveforms"), "offset.captures")
    if len(captures) != 2:
        raise ValueError("offset: two attempt captures required")
    for index, capture in enumerate(captures):
        fields(
            check_capture(capture, "offset.capture[" + str(index) + "]"),
            {"index": index, "mode": "line_to_sense_target_emulator"},
            "offset.capture[" + str(index) + "]",
        )
    fields(
        operation(data, "a_campaign_offset").get("params"),
        {"offset_ms": 5},
        "offset.command",
    )
    fields(
        operation(data, "a_campaign_axis").get("params"),
        {
            "field": "offset_ms",
            "first": 5,
            "first_direction": "up",
            "step": 1,
            "step_direction": "up",
            "choices": 2,
        },
        "offset.axis",
    )
    fields(
        obj(
            operation(data, "a_campaign_predicate_mode_readback").get("reply"),
            "offset.predicate",
        ),
        {
            "mode": 2,
            "min_mv": 900,
            "max_mv": 1100,
            "cooldown_ms": 100,
            "trigger_timeout_ms": 1000,
        },
        "offset.predicate",
    )
    if len(records) != 26 or [r["event"] for r in records[:20]] != [6] * 20:
        raise ValueError("offset: configuration record count differs")
    if [r["flags"] for r in records[:20]] != list(range(20)):
        raise ValueError("offset: base configuration flags differ")
    expected_config = (
        (1, 20261212),
        (2, 1),
        (1, 1),
        (6, 2048),
        (5_000_000, 2_000_000),
        (20_000_000, 0),
        (1, 1_000_000_000),
        (1, 0),
        (480, 1),
        (3, 0),
        (2, 5_000_000),
        (0, 1_000_000),
        (0, 0),
        (0, 0),
        (0, 0),
        (0, 0),
        (2, 2),
        (0, 900),
        (1100, 100),
    )
    if [(r["data0"], r["data1"]) for r in records[:19]] != list(expected_config):
        raise ValueError("offset: trigger, offset, axis or predicate differs")
    if records[19]["data0"] != 1000 or not 2700 <= records[19]["data1"] <= 3600:
        raise ValueError("offset: timeout or ADC reference differs")
    if [r["event"] for r in records[-6:]] != [1, 2, 3, 2, 3, 5]:
        raise ValueError("offset: run event sequence differs")
    if [r["flags"] for r in records[-6:]] != [0, 0, 2, 0, 3, 3]:
        raise ValueError("offset: result classification differs")
    if [r["attempt"] for r in records[-6:]] != [0, 0, 0, 1, 1, 1]:
        raise ValueError("offset: attempted candidates differ")
    if [
        (r["data0"], r["data1"])
        for r in (records[20], records[21], records[23], records[25])
    ] != [(2, 1), (0, 1), (1, 1), (1, 0)]:
        raise ValueError("offset: campaign, start or terminal payload differs")
    if records[22]["data0"] != 2 or not 900 <= records[22]["data1"] <= 1100:
        raise ValueError("offset: first measured SENSE result differs")
    if records[24]["data0"] != 2 or not 1400 <= records[24]["data1"] <= 1600:
        raise ValueError("offset: final measured SENSE result differs")
    return {"candidates_attempted": 2, "predicate_mode": 2, "base_offset_ms": 5}


def check_response(
    data: dict[str, Any], records: list[dict[str, int]]
) -> dict[str, Any]:
    fields(
        data,
        {"kind": "physical_response_rule_smoke", "pico_serial": PICO_SERIAL},
        "response",
    )
    fields(
        data.get("campaign_final"),
        {"state": 3, "attempt": 0, "error": 0, "events": 2},
        "response.campaign_final",
    )
    fields(
        data.get("target_final"),
        {"attempts": 1, "matched": 1, "loss": 0, "dac_s_mv": 1300},
        "response.target_final",
    )
    check_capture(data.get("target_attempt_waveform"), "response.capture")
    fields(
        data.get("response_rule"),
        {
            "nodes": 1,
            "node_mask": 1,
            "window_start_ms": 0,
            "window_end_ms": 300,
            "timeout_ms": 500,
            "cooldown_ms": 0,
            "active_watchdog_ms": 600,
            "hash": RESPONSE_HASH,
            "valid": 1,
        },
        "response.rule",
    )
    fields(
        obj(
            operation(data, "a_campaign_response_node_readback").get("reply"),
            "response.node",
        ),
        {
            "index": 0,
            "node_kind": 2,
            "lower": 200,
            "upper": 400,
            "run_length": 0,
            "maximum_gap_ms": 0,
        },
        "response.node",
    )
    if len(records) != 29 or [r["event"] for r in records[:25]] != [6] * 25:
        raise ValueError("response: configuration record count differs")
    if [r["flags"] for r in records[:20]] != list(range(20)):
        raise ValueError("response: base configuration flags differ")
    if [r["flags"] for r in records[20:25]] != [0xFE70, 0xFE71, 0xFE00, 0xFE01, 0xFE02]:
        raise ValueError("response: rule record flags differ")
    if [(r["data0"], r["data1"]) for r in records[20:25]] != [
        (1, 300 | (500 << 16)),
        (RESPONSE_HASH, 1),
        (2, 200),
        (400, 0),
        (0, 0),
    ]:
        raise ValueError("response: rule payload differs")
    if [r["event"] for r in records[-4:]] != [1, 2, 3, 5]:
        raise ValueError("response: run event sequence differs")
    result = records[-2]
    packed = result["data1"]
    baseline = packed & 0x1FFF
    final = (packed >> 13) & 0x1FFF
    if (
        result["flags"] != 3
        or result["data0"] != 5
        or packed & ~0x7FFFFFF
        or ((packed >> 26) & 1) != 1
        or not 900 <= baseline <= 1100
        or not 1200 <= final <= 1400
        or not 200 <= final - baseline <= 400
        or records[-1]["flags"] != 3
    ):
        raise ValueError("response: measured rule result differs")
    fields(
        data.get("response_measurement"),
        {
            "baseline_mv": baseline,
            "final_mv": final,
            "delta_mv": final - baseline,
            "rule_matched": 1,
        },
        "response.measurement",
    )
    return {
        "baseline_mv": baseline,
        "final_mv": final,
        "delta_mv": final - baseline,
        "rule_hash": RESPONSE_HASH,
    }


def verify_case(
    name: str,
    data: dict[str, Any],
    digest: str,
    first: int,
    last: int,
    flash_records: list[dict[str, int]],
) -> dict[str, Any]:
    runner_postcheck_error, revalidated = classify_runner_status(name, data, digest)
    fields(
        data.get("hello"),
        {"a_profile": A_PROFILE, "b_profile": B_PROFILE},
        name + ".hello",
    )
    fields(data.get("identity_a"), {"ext": A_PROFILE}, name + ".identity_a")
    fields(data.get("identity_b"), {"ext": B_PROFILE}, name + ".identity_b")
    for key, used in (("flash_before", first), ("flash_after", last)):
        fields(
            data.get(key),
            {
                "kind": "OK",
                "status": 0,
                "used": used,
                "free": JOURNAL_CAPACITY - used,
                "next_seq": used,
            },
            name + "." + key,
        )
    check_safe(data, name)
    records = flash_records[first:last]
    if len(records) != last - first:
        raise ValueError(name + ": missing records in final readback")
    check_flash_claims(data, records, name)
    check_ram(data, records, name)
    if name == "pattern16":
        details = check_pattern(data, records)
    elif name == "offset":
        details = check_offset(data, records)
    else:
        details = check_response(data, records)
    return {
        "name": name,
        "evidence_sha256": digest,
        "raw_passed": data["passed"],
        "runner_postcheck_error": runner_postcheck_error,
        "revalidated": revalidated,
        "journal_before": first,
        "journal_after": last,
        "records_added": last - first,
        "journal_slice_sha256": sha256(b"".join(encode_record(r) for r in records)),
        **details,
    }


def classify_runner_status(
    name: str, data: dict[str, Any], digest: str
) -> tuple[Any, bool]:
    """Admit only the pinned offset runner typo for independent revalidation."""
    if name == "offset" and data.get("passed") is False:
        fields(
            data,
            {"passed": False, "error": OFFSET_KNOWN_POSTCHECK_ERROR},
            name,
        )
        if digest != OFFSET_KNOWN_RAW_SHA256:
            raise ValueError("offset: failed runner evidence SHA-256 differs")
        return OFFSET_KNOWN_POSTCHECK_ERROR, True
    fields(data, {"passed": True}, name)
    if "error" in data:
        raise ValueError(name + ": evidence contains an error")
    return None, False


def encode_record(record: dict[str, int]) -> bytes:
    tag = (1 << 24) | (record["event"] << 16) | record["flags"]
    body = struct.pack(
        "<7I",
        0x46494C47,
        tag,
        record["seq"],
        record["attempt"],
        record["uptime_ms"],
        record["data0"],
        record["data1"],
    )
    return body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)


def verify(
    pattern: Path,
    offset: Path,
    response: Path,
    readback: Path,
    application: Path,
    previous: Path,
) -> dict[str, Any]:
    prior = previous.read_bytes()
    if sha256(prior) != PRIOR_SHA256:
        raise ValueError("previous 1,932-record readback SHA-256 differs")
    old_records = scan_flash(prior)
    if len(old_records) != PRIOR_USED:
        raise ValueError("previous journal count differs")
    flash = readback.read_bytes()
    app = application.read_bytes()
    if not app or len(app) > JOURNAL_OFFSET or flash[: len(app)] != app:
        raise ValueError("final application prefix differs from reviewed binary")
    records = scan_flash(flash)
    if len(records) != FINAL_USED:
        raise ValueError("final journal count differs")
    occupied = PRIOR_USED * RECORD_BYTES
    if (
        flash[JOURNAL_OFFSET : JOURNAL_OFFSET + occupied]
        != prior[JOURNAL_OFFSET : JOURNAL_OFFSET + occupied]
    ):
        raise ValueError("previous 1,932 journal records changed")
    cases = []
    for name, _, first, last in CASE_SPECS:
        path = {"pattern16": pattern, "offset": offset, "response": response}[name]
        data, digest = read_json(path)
        cases.append(verify_case(name, data, digest, first, last, records))
    payload: dict[str, Any] = {
        "kind": "fi_new_feature_regression",
        "passed": True,
        "cases": cases,
        "previous_flash_sha256": PRIOR_SHA256,
        "application_bytes": len(app),
        "application_sha256": sha256(app),
        "final_flash_sha256": sha256(flash),
        "journal_used": FINAL_USED,
        "journal_free": JOURNAL_CAPACITY - FINAL_USED,
        "prior_journal_records_preserved": PRIOR_USED,
        "limits": "Board B simulated SENSE; no target rail or electrical trigger-to-LINE timing measurement",
    }
    payload["fingerprint_sha256"] = canonical_fingerprint(payload)
    return payload


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pattern", type=Path, default=HERE / CASE_SPECS[0][1])
    parser.add_argument("--offset", type=Path, default=HERE / CASE_SPECS[1][1])
    parser.add_argument("--response", type=Path, default=HERE / CASE_SPECS[2][1])
    parser.add_argument(
        "--readback",
        type=Path,
        default=HERE / "board-a-post-new-features-full-flash.bin",
    )
    parser.add_argument(
        "--application", type=Path, default=HERE / "board-a-new-features-reviewed.bin"
    )
    parser.add_argument(
        "--previous", type=Path, default=HERE / "board-a-post-rule-run-read-a.bin"
    )
    parser.add_argument(
        "--output", type=Path, default=HERE / "regression-new-features.json"
    )
    args = parser.parse_args()
    report = verify(
        args.pattern,
        args.offset,
        args.response,
        args.readback,
        args.application,
        args.previous,
    )
    rendered = json.dumps(report, indent=2, sort_keys=True, ensure_ascii=True) + "\n"
    if args.output.exists() and args.output.read_text(encoding="utf-8") != rendered:
        parser.error("existing regression report differs: " + str(args.output))
    args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")


if __name__ == "__main__":
    main()
