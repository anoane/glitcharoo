"""Offline, deterministic regression proof for the 2026-12-12 physical rule runs.

This program reads retained evidence only. It never opens a serial port or probe.
Run with ``python -m qualification.fi_rule_extension_report`` from the repo root.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from collections.abc import Mapping, Sequence
from pathlib import Path
from typing import Any

from qualification.archive_board_a_journal import ARCHIVE_FILES, verify_archive

HERE = Path(__file__).resolve().parent
DEFAULT_BASE = HERE / "development-20261212"
ARCHIVE_NAME = "board-a-journal-epoch0-final-rule-run-archive"
ARCHIVE_ID = "fd22b0f9fab2dd2fecceb426898c14b99c6c658cc0a236673040ac4cf348a146"
APP_SHA256 = "84484847f282f720c04b50636c0dd62f2b1caaf36fc92254d0f12e62b5b5f726"
PICO_SHA256 = "9cea17367ce08dd621f105a7c8c96f6427e983235c1f2dd9568137453419c53e"
FLASH_SHA256 = "c5220df53c9f794b62d7173b9787dae51a7a9dfe64c4dfd509bbc5ac5c9a2eb9"
SAFE_READBACK_SHA256 = (
    "ba35cc26300c2a6b65f32d5cce9fc2be0e11375b9b657a2e165f76a759115abd"
)

# name, file digest, node words, journal before/after, state, attempt, error,
# events, samples, last sampled value. Values are pinned to this physical run.
CASE_SPECS: tuple[tuple[Any, ...], ...] = (
    (
        "sense-run-match",
        "49d61a245cb4b7ab7921d57a80ef0e8b5c24553bf152ba3c0c0d0966b61af31f",
        (11, 900, 1100, 3, 2, 0),
        1810,
        1841,
        4,
        1,
        0,
        2,
        3,
        ("trig_mv", 993),
    ),
    (
        "pwm-run-match",
        "a401a0e67114eacfa238946370d2049d2e64176d6e590472ae7e2813765fc4c5",
        (10, 70, 95, 3, 2, 0),
        1841,
        1872,
        4,
        1,
        0,
        2,
        3,
        ("trig_hi", 83),
    ),
    (
        "event-edge-match",
        "7e177000c586eb325de8684b839ac5a0e25ed4fee27012fa3c4cd592ab72c90d",
        (3, 4, 4, 0, 0, 0),
        1872,
        1903,
        4,
        1,
        0,
        2,
        1,
        ("trig_loss", 0),
    ),
    (
        "sense-run-reject",
        "48642c38debf5d75f62246cfc85df297c58f737b88c007f9decdbb6157949155",
        (11, 900, 1100, 3, 2, 0),
        1903,
        1932,
        6,
        0,
        7,
        0,
        877,
        ("trig_mv", 1503),
    ),
)


def sha256(data: bytes) -> str:
    """Return a lowercase SHA-256 digest."""
    return hashlib.sha256(data).hexdigest()


def require_fields(
    actual: Mapping[str, Any], expected: Mapping[str, Any], location: str
) -> None:
    """Require exact values for the listed fields while allowing extra telemetry."""
    for key, value in expected.items():
        if actual.get(key) != value:
            raise ValueError(
                f"{location}: {key} expected {value!r}, got {actual.get(key)!r}"
            )


def rule_hash(node: Sequence[int]) -> int:
    """Independently reproduce the firmware's 32-bit rule-config FNV hash."""
    result = 2166136261
    for word in (1, 1, 900, *node, 0, 1, 0, 900):
        result = ((result ^ word) * 16777619) & 0xFFFFFFFF
    return result


def operation(
    operations: Sequence[Mapping[str, Any]], name: str
) -> tuple[int, Mapping[str, Any]]:
    """Find one operation, rejecting missing or duplicate configuration steps."""
    matches = [
        (index, item)
        for index, item in enumerate(operations)
        if item.get("operation") == name
    ]
    if len(matches) != 1:
        raise ValueError(f"expected one operation {name!r}; found {len(matches)}")
    return matches[0]


def check_safe(data: Mapping[str, Any], location: str) -> None:
    """Require both devices to be electrically idle after the physical run."""
    require_fields(
        data["final_a"],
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
        location + ".final_a",
    )
    require_fields(
        data["final_b"],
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
        location + ".final_b",
    )


def check_identity(data: Mapping[str, Any], location: str) -> None:
    """Pin the endpoints and bridge session to the inspected physical run."""
    require_fields(
        data["identity_a"],
        {
            "kind": "OK",
            "fw": "dutbus",
            "ver": 3,
            "ext": "weact_stm32g474ceu6_fi_dev",
            "profile": "connected_hrtim",
        },
        location + ".identity_a",
    )
    require_fields(
        data["identity_b"],
        {
            "kind": "OK",
            "fw": "tester",
            "ver": 3,
            "ext": "weact_stm32g474ceu6_target_sim_dev",
            "profile": "dual_mode",
        },
        location + ".identity_b",
    )
    require_fields(
        data["hello"],
        {
            "ok": True,
            "firmware": "pico_v61",
            "version": 61,
            "boot_id": "8cc3b3294dd91af1",
            "a_profile": "weact_stm32g474ceu6_fi_dev",
            "b_profile": "weact_stm32g474ceu6_target_sim_dev",
        },
        location + ".hello",
    )


def verify_case_data(data: Mapping[str, Any], spec: tuple[Any, ...]) -> dict[str, Any]:
    """Validate one retained physical run independently of its file digest."""
    (
        name,
        _digest,
        node,
        before,
        after,
        state,
        attempt,
        error,
        events,
        samples,
        sample,
    ) = spec
    require_fields(
        data,
        {"case": name, "kind": "physical_observation_run_rule", "passed": True},
        name,
    )
    check_identity(data, name)
    check_safe(data, name)
    for key, expected in (
        ("cleanup_a", {"kind": "OK", "armed": 0, "out": 0, "unwired": 0}),
        ("cleanup_b_gpu", {"kind": "OK", "out": "Z"}),
        ("cleanup_b_dac_s", {"kind": "OK", "dac": "S", "mv": "OFF"}),
        ("cleanup_b_lease", {"kind": "OK", "source_lease_active": 0}),
    ):
        require_fields(data[key], expected, name + "." + key)
    require_fields(
        data["flash_before"],
        {
            "kind": "OK",
            "used": before,
            "next_seq": before,
            "free": 2048 - before,
            "status": 0,
        },
        name + ".flash_before",
    )
    require_fields(
        data["flash_after"],
        {
            "kind": "OK",
            "used": after,
            "next_seq": after,
            "free": 2048 - after,
            "status": 0,
        },
        name + ".flash_after",
    )
    require_fields(
        data["campaign_final"],
        {
            "kind": "OK",
            "mode": 1,
            "state": state,
            "attempt": attempt,
            "error": error,
            "events": events,
            "rule_nodes": 1,
            "rule_stages": 1,
            "rule_samples": samples,
            "total": 1,
            "flash_used": after,
            "flash_free": 2048 - after,
            "flash_status": 0,
            "trig": 8,
            "trig_loss": 0,
            sample[0]: sample[1],
        },
        name + ".campaign_final",
    )
    operations = data["operations"]
    ordered = [
        operation(operations, step)
        for step in (
            "a_campaign_clear",
            "a_campaign_pwm_plan",
            "a_campaign_rule_begin",
            "a_campaign_rule_node",
            "a_campaign_rule_node_readback",
            "a_campaign_rule_stage",
            "a_campaign_rule_stage_readback",
            "a_campaign_rule_readback",
            "a_campaign_predicate",
            "a_campaign_commit",
            "a_campaign_run_unwired",
        )
    ]
    if [index for index, _item in ordered] != sorted(index for index, _item in ordered):
        raise ValueError(name + ": rule configuration, commit, run order changed")
    plan = ordered[1][1]
    require_fields(
        plan["params"],
        {
            "baseline_code": 2048,
            "delta_code": 480,
            "direction": "up",
            "count": 1,
            "delay_ms": 0,
            "interval_ms": 0,
            "width_ms": 1,
            "lease_ms": 1000,
        },
        name + ".plan",
    )
    require_fields(
        ordered[2][1]["params"],
        {
            "nodes": 1,
            "stages": 1,
            "timeout_ms": 900,
        },
        name + ".rule_begin",
    )
    node_fields = dict(zip(("kind", "lo", "hi", "aux_lo", "aux_hi", "age_ms"), node))
    require_fields(ordered[3][1]["params"], {"index": 0, **node_fields}, name + ".node")
    readback_fields = dict(node_fields)
    readback_fields["node_kind"] = readback_fields.pop("kind")
    require_fields(
        ordered[4][1]["reply"],
        {
            "kind": "OK",
            "index": 0,
            **readback_fields,
        },
        name + ".node_readback",
    )
    stage_fields = {"index": 0, "first": 0, "count": 1, "min_ms": 0, "max_ms": 900}
    require_fields(ordered[5][1]["params"], stage_fields, name + ".stage")
    require_fields(
        ordered[6][1]["reply"], {"kind": "OK", **stage_fields}, name + ".stage_readback"
    )
    expected_hash = rule_hash(node)
    require_fields(
        ordered[7][1]["reply"],
        {
            "kind": "OK",
            "valid": 1,
            "nodes": 1,
            "stages": 1,
            "node_mask": 1,
            "stage_mask": 1,
            "sampled_pwm": 1,
            "timeout_ms": 900,
            "hash": expected_hash,
        },
        name + ".rule_readback",
    )
    require_fields(
        ordered[8][1]["params"],
        {
            "minimum_mv": 6500,
            "maximum_mv": 7000,
            "timeout_ms": 1000,
            "cooldown_ms": 0,
        },
        name + ".predicate",
    )
    require_fields(ordered[9][1]["reply"], {"kind": "OK", "ready": 1}, name + ".commit")
    require_fields(
        ordered[10][1]["params"], {"ack_reduced_protection": 1}, name + ".run"
    )
    require_fields(
        data["run_start"], {"kind": "OK", "state": 1, "attempt": 0}, name + ".run_start"
    )
    if name == "pwm-run-match":
        require_fields(
            data["campaign_final"],
            {"trig_per": 252, "trig_n": 3584},
            name + ".pwm_sample",
        )
    return {
        "case": name,
        "journal_before": before,
        "journal_after": after,
        "journal_records_added": after - before,
        "rule_hash": expected_hash,
        "rule_node": list(node),
        "outcome_state": state,
        "attempts": attempt,
        "error": error,
        "events": events,
        "rule_samples": samples,
        "last_sample": {sample[0]: sample[1]},
        "final_devices_safe": True,
    }


def build_report(base: Path) -> dict[str, Any]:
    """Verify all immutable evidence and return a reproducible report object."""
    cases: list[dict[str, Any]] = []
    for spec in CASE_SPECS:
        name, expected_digest = spec[:2]
        filename = "physical-{}.json".format(
            "sense-run-match-fixed" if name == "sense-run-match" else name
        )
        raw = (base / filename).read_bytes()
        actual_digest = sha256(raw)
        if actual_digest != expected_digest:
            raise ValueError(
                filename + ": SHA-256 differs from inspected physical evidence"
            )
        result = verify_case_data(json.loads(raw), spec)
        result["evidence_file"] = filename
        result["sha256"] = actual_digest
        cases.append(result)
    chain = [cases[0]["journal_before"]] + [item["journal_after"] for item in cases]
    if chain != [1810, 1841, 1872, 1903, 1932]:
        raise ValueError("journal sequence differs from physical run")
    if any(
        left["journal_after"] != right["journal_before"]
        for left, right in zip(cases, cases[1:])
    ):
        raise ValueError("journal sequence has a gap")

    safe_raw = (base / "post-rule-run-safe-readback.json").read_bytes()
    if sha256(safe_raw) != SAFE_READBACK_SHA256:
        raise ValueError("post-rule-run-safe-readback.json: SHA-256 differs")
    safe_data = json.loads(safe_raw)
    require_fields(safe_data, {"passed": True}, "post-rule-run-safe-readback")
    check_identity(safe_data, "post-rule-run-safe-readback")
    check_safe(safe_data, "post-rule-run-safe-readback")
    require_fields(
        safe_data["flash"],
        {
            "kind": "OK",
            "used": 1932,
            "free": 116,
            "next_seq": 1932,
            "status": 0,
        },
        "post-rule-run-safe-readback.flash",
    )

    app = (base / "board-a-rule-run-adc-reviewed.bin").read_bytes()
    pico = (base / "pico-event-rule-reviewed.uf2").read_bytes()
    if sha256(app) != APP_SHA256 or len(app) != 62064:
        raise ValueError("Board A application image differs")
    if sha256(pico) != PICO_SHA256 or len(pico) != 231424:
        raise ValueError("Pico bridge image differs")
    archive = base / ARCHIVE_NAME
    manifest = verify_archive(archive, ARCHIVE_ID)
    require_fields(
        manifest,
        {
            "application_sha256": APP_SHA256,
            "application_bytes": 62064,
            "full_flash_sha256": FLASH_SHA256,
            "flash_bytes": 524288,
        },
        "archive manifest",
    )
    require_fields(manifest["journal"], {"used": 1932, "free": 116}, "archive journal")
    if app != (archive / ARCHIVE_FILES[1]).read_bytes():
        raise ValueError("current Board A image differs from archived application")
    flash = (archive / ARCHIVE_FILES[0]).read_bytes()
    for name in (
        "board-a-post-rule-run-read-a.bin",
        "board-a-post-rule-run-read-b.bin",
    ):
        readback = (base / name).read_bytes()
        if len(readback) != 524288 or readback != flash:
            raise ValueError(name + ": double-read differs from archive")
    return {
        "schema": 1,
        "result": "pass",
        "scope": "offline verification of retained physical evidence",
        "cases": cases,
        "journal_chain": chain,
        "post_run_safe_readback": {
            "file": "post-rule-run-safe-readback.json",
            "sha256": SAFE_READBACK_SHA256,
            "safe": True,
        },
        "images": {
            "board_a": {
                "file": "board-a-rule-run-adc-reviewed.bin",
                "bytes": len(app),
                "sha256": APP_SHA256,
            },
            "pico_2": {
                "file": "pico-event-rule-reviewed.uf2",
                "bytes": len(pico),
                "sha256": PICO_SHA256,
            },
        },
        "archive": {
            "directory": ARCHIVE_NAME,
            "archive_id": ARCHIVE_ID,
            "full_flash_sha256": FLASH_SHA256,
            "double_read_match": True,
            "journal_used": 1932,
            "journal_free": 116,
        },
    }


def main(argv: Sequence[str] | None = None) -> int:
    """Write the stable JSON report after every evidence check passes."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", type=Path, default=DEFAULT_BASE)
    parser.add_argument("--output", type=Path, default=None)
    args = parser.parse_args(argv)
    report = build_report(args.base)
    output = args.output or args.base / "regression-rule-extensions.json"
    output.write_text(
        json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    print(
        "rule extension regression: pass; {} cases; archive {}".format(
            len(report["cases"]), ARCHIVE_ID
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
