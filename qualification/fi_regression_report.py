"""Summarize bounded Board A physical fault-injection regression evidence.

This checks recorded bench results and their identities. It cannot measure a
target rail or replace the independent full-flash readback validator.
"""

import argparse
import hashlib
import json
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent / "development-20261212"
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
PICO_SERIAL = "B182FB16D12053F4"
RULE_HASH = 3896231542

CASES = (
    (
        "pwm_high_match",
        "physical-pattern-high-only-new-rule-image.json",
        "earlier",
        4,
        0,
        1,
        2,
        5,
    ),
    (
        "pwm_period_match",
        "physical-pattern-period-match-rule-image.json",
        "earlier",
        4,
        0,
        1,
        2,
        5,
    ),
    (
        "pwm_period_reject",
        "physical-pattern-period-reject-rule-image.json",
        "earlier",
        6,
        7,
        0,
        0,
        5,
    ),
    ("mixed_match", "physical-mixed-rule-action-hash32.json", "final", 4, 0, 1, 2, 8),
    (
        "mixed_reject",
        "physical-mixed-rule-reject-hash32-repeat.json",
        "final",
        6,
        7,
        0,
        0,
        8,
    ),
    (
        "period_waveform",
        "physical-period-rule-image-capture.json",
        "final",
        4,
        0,
        1,
        2,
        5,
    ),
    (
        "eight_axis_shape",
        "physical-eight-axis-shape-hash32.json",
        "final",
        4,
        0,
        1,
        3,
        6,
    ),
    (
        "target_response_search",
        "physical-target-sim-campaign-hash32.json",
        "final",
        3,
        0,
        1,
        2,
        6,
    ),
)
TWO_AXIS_CASE = (
    "two_axis_target_response_search",
    "physical-two-axis-target-sim.json",
    "final",
    3,
    0,
    1,
    2,
    6,
)
FULL_GRID_CASE = (
    "full_grid_target_response_search",
    "physical-two-axis-full-grid-target-sim.json",
    "final",
    3,
    0,
    3,
    2,
    6,
)


def _unique_pairs(pairs: list[Any]) -> dict[str, Any]:
    result = {}  # type: dict[str, Any]
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate JSON key: " + key)
        result[key] = value
    return result


def _reject_constant(value: str) -> None:
    raise ValueError("nonfinite JSON value: " + value)


def _read(path: Path) -> dict[str, Any]:
    raw = path.read_bytes()
    value = json.loads(
        raw.decode("utf-8"),
        object_pairs_hook=_unique_pairs,
        parse_constant=_reject_constant,
    )
    if not isinstance(value, dict):
        raise TypeError("JSON root must be an object: " + path.name)
    return value


def _digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _mapping(value: Any, label: str) -> dict[str, Any]:
    if not isinstance(value, dict):
        raise TypeError(label + " is missing or not an object")
    return value


def _fields(value: Any, expected: dict[str, Any], label: str) -> dict[str, Any]:
    fields = _mapping(value, label)
    for key, wanted in expected.items():
        actual = fields.get(key)
        if type(actual) is not type(wanted) or actual != wanted:
            raise ValueError(label + "." + key + " differs from expected value")
    return fields


def _unsigned(value: Any, label: str) -> int:
    if type(value) is not int or value < 0:
        raise ValueError(label + " must be a nonnegative integer")
    return value


def _window(value: Any, lower: int, upper: int, label: str) -> int:
    number = _unsigned(value, label)
    if not lower <= number <= upper:
        raise ValueError(label + " is outside its expected window")
    return number


def _safe_state(data: dict[str, Any], label: str) -> None:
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
        label + ".final_a",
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
        },
        label + ".final_b",
    )


def _capture(data: dict[str, Any], case_id: str) -> int:
    capture = _fields(
        data.get("capture"),
        {"kind": "OK", "miss": 0, "extra": 0, "ovf": 0, "gaps": 0},
        case_id + ".capture",
    )
    count = _unsigned(capture.get("n"), case_id + ".capture.n")
    if count < 10000 or _unsigned(capture.get("snap"), case_id + ".capture.snap") < 16:
        raise ValueError(case_id + " capture is too short")
    pairs = data.get("last_16_period_high_ticks")
    if not isinstance(pairs, list) or len(pairs) != 16:
        raise ValueError(case_id + " is missing raw pulse pairs")
    for pair in pairs:
        if not isinstance(pair, list) or len(pair) != 2:
            raise ValueError(case_id + " has malformed pulse pair")
        _window(pair[0], 248, 256, case_id + ".period")
        _window(
            pair[1],
            140 if case_id == "eight_axis_shape" else 145,
            170,
            case_id + ".high",
        )
    codes = data.get("scope_first_32_codes")
    if (
        not isinstance(codes, list)
        or len(codes) != 32
        or any(type(x) is not int for x in codes)
    ):
        raise ValueError(case_id + " is missing scope codes")
    if min(codes) >= 1024 or max(codes) <= 1800:
        raise ValueError(case_id + " scope did not observe both logic levels")
    return count


def _rule_readback(data: dict[str, Any], case_id: str) -> None:
    operations = data.get("operations")
    if not isinstance(operations, list):
        raise TypeError(case_id + " has no operation evidence")
    summaries = [
        item.get("reply")
        for item in operations
        if isinstance(item, dict)
        and item.get("operation") == "a_campaign_rule_readback"
    ]
    if len(summaries) != 1:
        raise ValueError(case_id + " has no unique rule summary readback")
    _fields(
        summaries[0],
        {
            "kind": "OK",
            "nodes": 3,
            "stages": 1,
            "node_mask": 7,
            "stage_mask": 1,
            "timeout_ms": 900,
            "hash": RULE_HASH,
            "valid": 1,
            "sampled_pwm": 1,
        },
        case_id + ".rule_readback",
    )


def _case(base: Path, spec: Any) -> dict[str, Any]:
    case_id, filename, image_group, state, error, attempt, events, trigger = spec
    path = base / filename
    data = _read(path)
    if data.get("passed") is not True:
        raise ValueError(case_id + " did not pass its physical script")
    _fields(
        data.get("hello"),
        {"a_profile": A_PROFILE, "b_profile": B_PROFILE},
        case_id + ".hello",
    )
    _fields(
        data.get("identity_a"),
        {"kind": "OK", "ext": A_PROFILE},
        case_id + ".identity_a",
    )
    _fields(
        data.get("identity_b"),
        {"kind": "OK", "ext": B_PROFILE},
        case_id + ".identity_b",
    )
    _safe_state(data, case_id)
    final = _fields(
        data.get("campaign_final"),
        {
            "kind": "OK",
            "state": state,
            "error": error,
            "attempt": attempt,
            "events": events,
            "trig": trigger,
            "trig_loss": 0,
            "flash_status": 0,
        },
        case_id + ".campaign_final",
    )
    result = {
        "id": case_id,
        "evidence": filename,
        "sha256": _digest(path),
        "image_group": image_group,
        "state": state,
        "attempt": attempt,
        "events": events,
        "trigger": trigger,
        "flash_used": _unsigned(final.get("flash_used"), case_id + ".flash_used"),
    }  # type: dict[str, Any]
    if case_id in (
        "pwm_high_match",
        "pwm_period_match",
        "pwm_period_reject",
        "period_waveform",
    ):
        _fields(final, {"trig_steps": 3}, case_id + ".campaign_final")
        _window(final.get("trig_hi"), 70, 95, case_id + ".trig_hi")
        _window(final.get("trig_per"), 240, 260, case_id + ".trig_per")
        if case_id != "pwm_high_match":
            _fields(final, {"trig_period_steps": 3}, case_id + ".campaign_final")
        if case_id == "pwm_period_reject":
            if _unsigned(final.get("trig_n"), case_id + ".trig_n") == 0:
                raise ValueError(case_id + " did not sample PWM input")
        else:
            _fields(final, {"trig_n": 3}, case_id + ".campaign_final")
    if case_id in ("mixed_match", "mixed_reject"):
        _fields(final, {"rule_nodes": 3, "rule_stages": 1}, case_id + ".campaign_final")
        _window(final.get("trig_hi"), 70, 95, case_id + ".trig_hi")
        _window(final.get("trig_per"), 240, 260, case_id + ".trig_per")
        if _unsigned(final.get("rule_samples"), case_id + ".rule_samples") == 0:
            raise ValueError(case_id + " has no rule samples")
        _window(
            final.get("trig_mv"),
            900 if case_id == "mixed_match" else 1300,
            1100 if case_id == "mixed_match" else 1700,
            case_id + ".trig_mv",
        )
        _rule_readback(data, case_id)
        result["rule_samples"] = final["rule_samples"]
        result["sense_mv"] = final["trig_mv"]
    if case_id == "eight_axis_shape":
        _fields(final, {"axes": 8, "points": 2}, case_id + ".campaign_final")
    if case_id in ("mixed_match", "period_waveform", "eight_axis_shape"):
        result["captured_line_periods"] = _capture(data, case_id)
    if case_id in (
        "target_response_search",
        "two_axis_target_response_search",
        "full_grid_target_response_search",
    ):
        if (
            data.get("simulation_only_response") is not True
            or data.get("cleanup_errors") != []
        ):
            raise ValueError(case_id + " is not a clean simulated-target run")
        _fields(
            final,
            {"total": 4, "axes": 2}
            if case_id != "target_response_search"
            else {"total": 2},
            case_id + ".campaign_final",
        )
        _fields(
            data.get("target_final"),
            {
                "kind": "OK",
                "attempts": 4 if case_id == "full_grid_target_response_search" else 2,
                "result": 2,
                "dac_s_mv": 1300,
                "loss": 0,
            },
            case_id + ".target_final",
        )
        if case_id != "target_response_search":
            order = data.get("candidate_order_from_config")
            if order != [
                {"index": 0, "baseline_code": 2048, "delta_code": 480},
                {"index": 1, "baseline_code": 2096, "delta_code": 480},
                {"index": 2, "baseline_code": 2048, "delta_code": 512},
                {"index": 3, "baseline_code": 2096, "delta_code": 512},
            ]:
                raise ValueError(case_id + " candidate configuration order differs")
            result["candidate_order_scope"] = (
                "decoded configuration; LINE duty per candidate not measured"
            )
        if case_id == "full_grid_target_response_search":
            _fields(data, {"success_attempt": 4}, case_id)
            campaign_log = data.get("campaign_log")
            flash_records = data.get("flash_new_records")
            if not isinstance(campaign_log, list) or not isinstance(
                flash_records, list
            ):
                raise TypeError(case_id + " is missing campaign or flash records")
            starts = [
                entry.get("attempt")
                for entry in campaign_log
                if isinstance(entry, dict) and entry.get("event") == 2
            ]
            if (
                starts != [0, 1, 2, 3]
                or len(campaign_log) != 10
                or len(flash_records) != 30
            ):
                raise ValueError(case_id + " did not record all four candidates")
            if any(
                not isinstance(entry, dict)
                or entry.get("event") != 6
                or entry.get("flags") != index
                for index, entry in enumerate(flash_records[:20])
            ):
                raise ValueError(case_id + " has incomplete configuration records")
            result["candidate_starts"] = starts
    if image_group == "final":
        before = _fields(
            data.get("flash_before"),
            {"kind": "OK", "status": 0},
            case_id + ".flash_before",
        )
        after = _fields(
            data.get("flash_after"),
            {"kind": "OK", "status": 0},
            case_id + ".flash_after",
        )
        first = _unsigned(before.get("used"), case_id + ".flash_before.used")
        last = _unsigned(after.get("used"), case_id + ".flash_after.used")
        if first >= last or last != result["flash_used"]:
            raise ValueError(case_id + " journal did not advance as reported")
        result["journal_before"] = first
        result["journal_after"] = last
    return result


def build_report(
    base: Path, *, include_two_axis: bool = False, include_full_grid: bool = False
) -> dict[str, Any]:
    """Validate the named physical cases and return deterministic JSON data."""
    specs: tuple[tuple[str, str, str, int, int, int, int, int], ...] = (
        CASES + (TWO_AXIS_CASE,) if include_two_axis or include_full_grid else CASES
    )
    if include_full_grid:
        specs += (FULL_GRID_CASE,)
    results = [_case(base, spec) for spec in specs]
    earlier = [item for item in results if item["image_group"] == "earlier"]
    final = [item for item in results if item["image_group"] == "final"]
    if any(
        left["flash_used"] >= right["flash_used"]
        for left, right in zip(earlier, earlier[1:])
    ):
        raise ValueError("earlier candidate journal indices did not increase")
    if any(
        left["journal_after"] != right["journal_before"]
        for left, right in zip(final, final[1:])
    ):
        raise ValueError("final-image journal chain has a gap or overlap")
    final_validation_path = base / (
        "board-a-final-full-grid-validation.json"
        if include_full_grid
        else (
            "board-a-final-two-axis-validation.json"
            if include_two_axis
            else "board-a-final-rule-validation.json"
        )
    )
    validation = _read(final_validation_path)
    journal = _fields(
        validation.get("journal"),
        {"used": 1780, "free": 268}
        if include_full_grid
        else (
            {"used": 1750, "free": 298}
            if include_two_axis
            else {"used": 1724, "free": 324}
        ),
        "final_flash.journal",
    )
    _fields(
        validation,
        {
            "application_bytes": 60684,
            "application_sha256": "66b72f57a21b48589d4afb2a58ed9c789e51e9ab7cf682de1e7bdcc63d381903",
        },
        "final_flash",
    )
    if include_full_grid:
        _fields(
            validation,
            {
                "readback_sha256": "2df7359ddc61b15ae868436e8038b8695062c0c401e69760263cb206fc613307",
                "previous_journal_used": 1750,
            },
            "final_flash",
        )
    elif include_two_axis:
        _fields(
            validation,
            {
                "readback_sha256": "678062b55b14328c5fb138a7a10b6fa214bea876eec4f4f03ef5e397331bcb9c",
                "previous_journal_used": 1724,
            },
            "final_flash",
        )
    if final[-1]["journal_after"] != journal["used"]:
        raise ValueError("final flash readback differs from final case journal")
    safe_path = base / (
        "final-full-grid-safe-readback.json"
        if include_full_grid
        else (
            "final-two-axis-safe-readback.json"
            if include_two_axis
            else "final-rule-safe-readback.json"
        )
    )
    safe = _read(safe_path)
    if safe.get("passed") is not True:
        raise ValueError("final safe readback did not pass")
    _safe_state(
        {"final_a": safe.get("a_status"), "final_b": safe.get("b_status")}, "final_safe"
    )
    _fields(
        safe.get("a_flash"),
        {"status": 0, "used": journal["used"], "free": journal["free"]},
        "final_safe.a_flash",
    )
    gap = final[0]["journal_before"] - earlier[-1]["flash_used"]
    if gap < 0:
        raise ValueError("journal indices went backward across image groups")
    return {
        "kind": "board_a_physical_fi_regression",
        "schema": 1,
        "passed": True,
        "case_count": len(results),
        "cases": results,
        "journal": {
            "earlier_candidate_last_used": earlier[-1]["flash_used"],
            "final_image_first_used": final[0]["journal_before"],
            "uncompared_intermediate_records": gap,
            "final_image_last_used": final[-1]["journal_after"],
            "final_flash_used": journal["used"],
            "final_flash_free": journal["free"],
            "final_flash_validation_sha256": _digest(final_validation_path),
        },
        "final_safe_readback_sha256": _digest(safe_path),
        "limits": [
            "Board B target response is simulated on SENSE.",
            "No target rail voltage or electrical trigger-to-LINE latency was measured.",
            "Mixed PWM/SENSE rules use one-millisecond sampled snapshots.",
        ],
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--evidence-dir", type=Path, default=HERE)
    parser.add_argument("--output", type=Path)
    parser.add_argument("--include-two-axis", action="store_true")
    parser.add_argument("--include-full-grid", action="store_true")
    args = parser.parse_args()
    report = build_report(
        args.evidence_dir,
        include_two_axis=args.include_two_axis,
        include_full_grid=args.include_full_grid,
    )
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output is not None:
        if args.output.exists():
            parser.error("output already exists: " + str(args.output))
        args.output.write_text(rendered, encoding="utf-8")
    print(rendered, end="")


if __name__ == "__main__":
    main()
