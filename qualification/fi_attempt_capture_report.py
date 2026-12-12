"""Verify independent Board B LINE captures for the four-candidate search.

This report anchors the before-run flash state to a double-read ST-LINK archive.
The after-run journal evidence is Board A UART and has no later ST-LINK readback.
"""

import argparse
import hashlib
import json
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent / "development-20261212"
EVIDENCE = "physical-two-axis-full-grid-attempt-capture.json"
CANDIDATES = ((2048, 480), (2096, 480), (2048, 512), (2096, 512))
BOARD_A_PROFILE = "weact_stm32g474ceu6_fi_dev"
BOARD_B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
BOARD_B_SHA256 = "421861e2fac425b6a1dd313f4d56483bb062e6fed5175bf95a4cfc3e1d707ea5"
PICO_SHA256 = "e9d13d04a36d93b0f61fb4dd8e24c123f036fbc7124335082951f28c122ef3e9"


def _unique_pairs(pairs: list[Any]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate key: " + key)
        result[key] = value
    return result


def _reject_constant(value: str) -> None:
    raise ValueError("nonfinite JSON value: " + value)


def _read(path: Path) -> dict[str, Any]:
    data = json.loads(
        path.read_text(encoding="utf-8"),
        object_pairs_hook=_unique_pairs,
        parse_constant=_reject_constant,
    )
    if not isinstance(data, dict):
        raise TypeError("expected JSON object: " + path.name)
    return data


def _sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _fields(value: Any, expected: dict[str, Any], label: str) -> dict[str, Any]:
    if not isinstance(value, dict):
        raise TypeError(label + " is not an object")
    for key, wanted in expected.items():
        actual = value.get(key)
        if type(actual) is not type(wanted) or actual != wanted:
            raise ValueError(label + "." + key + " differs")
    return value


def _number(value: Any, minimum: int, maximum: int, label: str) -> int:
    if type(value) is not int or not minimum <= value <= maximum:
        raise ValueError(label + " outside allowed range")
    return value


def _safe(data: dict[str, Any]) -> None:
    _fields(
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
        "final_a",
    )
    _fields(
        data.get("final_b"),
        {
            "kind": "OK",
            "out": "Z",
            "dacs": "-1",
            "dacg": "-1",
            "passive": 1,
            "source_lease_active": 0,
            "target_sim": 0,
        },
        "final_b",
    )


def _journal(data: dict[str, Any]) -> None:
    before = _fields(
        data.get("flash_before"),
        {"kind": "OK", "status": 0, "used": 1780, "free": 268, "next_seq": 1780},
        "flash_before",
    )
    after = _fields(
        data.get("flash_after"),
        {"kind": "OK", "status": 0, "used": 1810, "free": 238, "next_seq": 1810},
        "flash_after",
    )
    if after["used"] - before["used"] != 30:
        raise ValueError("unexpected journal growth")
    ram = data.get("campaign_log")
    flash = data.get("flash_new_records")
    if not isinstance(ram, list) or not isinstance(flash, list):
        raise TypeError("missing campaign journal records")
    if len(ram) != 10 or len(flash) != 30:
        raise ValueError("campaign journal record count differs")
    words: list[int] = []
    for index, value in enumerate(flash[:20]):
        record = _fields(
            value, {"event": 6, "flags": index, "seq": 1780 + index}, "config record"
        )
        words.extend(
            (
                _number(record.get("data0"), 0, 0xFFFFFFFF, "config.data0"),
                _number(record.get("data1"), 0, 0xFFFFFFFF, "config.data1"),
            )
        )
    if (
        words[0] != 1
        or words[2] != 4
        or tuple(words[18:25]) != (1, 0, 2, 2048, 0, 48, 0)
        or tuple(words[25:32]) != (9, 0, 2, 480, 0, 32, 0)
    ):
        raise ValueError("sweep configuration words differ")
    if data.get("config_words_readback") != words:
        raise ValueError("host configuration readback differs from flash")
    starts = []
    results = []
    for index, (volatile, persisted) in enumerate(zip(ram, flash[20:])):
        first = _fields(volatile, {"kind": "OK", "seq": index}, "ram record")
        second = _fields(persisted, {"kind": "OK", "seq": 1800 + index}, "flash record")
        for field in ("event", "flags", "attempt", "data0", "data1"):
            if first.get(field) != second.get(field):
                raise ValueError("RAM/flash journal mismatch at " + str(index))
        if first.get("event") == 2:
            starts.append(first.get("attempt"))
        if first.get("event") == 3:
            results.append((first.get("attempt"), first.get("flags")))
    if starts != [0, 1, 2, 3] or results != [(0, 2), (1, 2), (2, 2), (3, 3)]:
        raise ValueError("campaign attempt or result order differs")
    _fields(ram[-1], {"event": 5, "flags": 3, "attempt": 3}, "terminal record")


def _waveforms(data: dict[str, Any]) -> list[dict[str, int]]:
    source = data.get("target_attempt_waveforms")
    if not isinstance(source, list) or len(source) != 4:
        raise ValueError("missing four independent Board B captures")
    result: list[dict[str, int]] = []
    for index, value in enumerate(source):
        record = _fields(
            value,
            {
                "kind": "OK",
                "mode": "line_to_sense_target_emulator",
                "index": index,
                "count": 16,
            },
            "target_attempt_waveforms",
        )
        per_min = _number(record.get("per_min"), 248, 256, "per_min")
        per_max = _number(record.get("per_max"), per_min, 256, "per_max")
        per_sum = _number(record.get("per_sum"), 16 * per_min, 16 * per_max, "per_sum")
        hi_min = _number(record.get("hi_min"), 150, 162, "hi_min")
        hi_max = _number(record.get("hi_max"), hi_min, 162, "hi_max")
        hi_sum = _number(record.get("hi_sum"), 16 * hi_min, 16 * hi_max, "hi_sum")
        code = sum(CANDIDATES[index])
        if abs(hi_sum * 4095 - per_sum * code) > 16 * 2 * 4095:
            raise ValueError(
                "Board B captured wrong PWM duty at candidate " + str(index)
            )
        result.append(
            {
                "index": index,
                "requested_code": code,
                "period_sum_ticks": per_sum,
                "high_sum_ticks": hi_sum,
                "count": 16,
                "high_min_ticks": hi_min,
                "high_max_ticks": hi_max,
            }
        )
    for earlier, later in ((0, 1), (0, 2), (1, 3), (2, 3)):
        left, right = result[earlier], result[later]
        if (
            left["high_sum_ticks"] * right["period_sum_ticks"]
            >= right["high_sum_ticks"] * left["period_sum_ticks"]
        ):
            raise ValueError("Board B did not resolve both sweep axes")
    return result


def build_report(base: Path) -> dict[str, Any]:
    """Validate the bench record and return a deterministic summary."""
    evidence_path = base / EVIDENCE
    data = _read(evidence_path)
    if data.get("passed") is not True or data.get("cleanup_errors") != []:
        raise ValueError("physical run did not pass and clean up")
    _fields(
        data,
        {
            "kind": "physical_two_axis_target_sim_campaign",
            "simulation_only_response": True,
            "success_attempt": 4,
        },
        "evidence",
    )
    _fields(
        data.get("pico_port"),
        {"vid": 0x2E8A, "pid": 0x000A, "serial_number": "B182FB16D12053F4"},
        "pico_port",
    )
    _fields(
        data.get("hello"),
        {"a_profile": BOARD_A_PROFILE, "b_profile": BOARD_B_PROFILE},
        "hello",
    )
    _fields(
        data.get("identity_a"), {"kind": "OK", "ext": BOARD_A_PROFILE}, "identity_a"
    )
    _fields(
        data.get("identity_b"), {"kind": "OK", "ext": BOARD_B_PROFILE}, "identity_b"
    )
    _fields(
        data.get("campaign_final"),
        {
            "kind": "OK",
            "state": 3,
            "error": 0,
            "attempt": 3,
            "axes": 2,
            "total": 4,
            "events": 2,
            "pwm_error": 0,
            "flash_status": 0,
            "flash_used": 1810,
        },
        "campaign_final",
    )
    _fields(
        data.get("target_final"),
        {"kind": "OK", "attempts": 4, "result": 2, "loss": 0, "dac_s_mv": 1300},
        "target_final",
    )
    _safe(data)
    _journal(data)
    captures = _waveforms(data)
    archive_path = base / "board-a-journal-epoch0-archive" / "manifest.json"
    archive = _read(archive_path)
    _fields(archive.get("journal"), {"used": 1780, "free": 268}, "archive.journal")
    full_flash = base / "board-a-journal-epoch0-archive" / "full-flash.bin"
    if _sha256(full_flash) != archive.get("full_flash_sha256"):
        raise ValueError("before-run full flash differs from ST-LINK archive")
    b_image = base / "board-b-attempt-capture-reviewed-app.bin"
    pico_image = base / "pico-attempt-capture-reviewed.uf2"
    if _sha256(b_image) != BOARD_B_SHA256 or _sha256(pico_image) != PICO_SHA256:
        raise ValueError("reviewed development image differs")
    return {
        "kind": "board_a_independent_candidate_capture_regression",
        "schema": 1,
        "passed": True,
        "evidence": EVIDENCE,
        "evidence_sha256": _sha256(evidence_path),
        "before_run_archive_sha256": _sha256(archive_path),
        "board_b_image_sha256": BOARD_B_SHA256,
        "pico_image_sha256": PICO_SHA256,
        "candidate_count": 4,
        "captures": captures,
        "journal_before": 1780,
        "journal_after_uart": 1810,
        "journal_free_after_uart": 238,
        "full_flash_after_run_verified": False,
        "limits": [
            "Board B supplied a simulated SENSE target response.",
            "The LINE waveform was measured through Board B TIM2; no target rail was measured.",
            "The after-run journal was checked over UART; no later ST-LINK readback is included.",
        ],
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence-dir", type=Path, default=HERE)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    report = build_report(args.evidence_dir)
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output is not None:
        if args.output.exists():
            parser.error("output already exists: " + str(args.output))
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")


if __name__ == "__main__":
    main()
