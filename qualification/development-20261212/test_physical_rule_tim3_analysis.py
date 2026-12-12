"""Offline regression oracles for the targetless RULE-to-TIM3 qualification."""

from __future__ import annotations

import copy
import importlib.util
import json
from pathlib import Path
from typing import Any

import pytest

from qualification.physical_rule_tim3_analysis import (
    ELAPSED_NODES,
    NO_MATCH_NODES,
    SWEEP_NODES,
    WATCH_NODES,
    analyze_watch,
    expected_config_words,
    expected_extra_records,
    response_hash,
    rule_hash,
    verify_elapsed_records,
    verify_no_match_records,
    verify_ram_records,
)

HERE = Path(__file__).resolve().parent


@pytest.mark.parametrize("direction,delta", (("up", 331), ("down", -331)))
def test_archived_watch_waveforms(direction: str, delta: int) -> None:
    """The independent oracle resolves real prior 170 MHz WATCH snapshots."""
    path = HERE / ("physical-us-three-pulse-" + direction + "-response-guard.json")
    evidence = json.loads(path.read_text())
    pairs = [tuple(row) for row in evidence["b_watch_pairs"]]
    result = analyze_watch(pairs, evidence["b_watch"]["tpos"], delta)
    assert len(result["pulse_runs"]) == 3
    assert result["passive_high_ticks"] == 76
    assert result["baseline_high_ticks"] == 126
    assert result["anomalous_period_outlier_indices"] == []
    assert all(190 <= width <= 205 for width in result["widths_us"])


def test_watch_rejects_missing_or_spurious_pulse() -> None:
    evidence = json.loads(
        (HERE / "physical-us-three-pulse-up-response-guard.json").read_text()
    )
    pairs = [tuple(row) for row in evidence["b_watch_pairs"]]
    position = evidence["b_watch"]["tpos"]
    missing = list(pairs)
    for index in range(1459, 1593):
        missing[index] = (252, 126)
    with pytest.raises(ValueError, match="exactly three"):
        analyze_watch(missing, position, 331)
    spurious = list(pairs)
    for index in range(1910, 1920):
        spurious[index] = (252, 146)
    with pytest.raises(ValueError, match="exactly three"):
        analyze_watch(spurious, position, 331)


def test_watch_rejects_period_loss() -> None:
    evidence = json.loads(
        (HERE / "physical-us-three-pulse-up-response-guard.json").read_text()
    )
    pairs = [tuple(row) for row in evidence["b_watch_pairs"]]
    pairs[1510] = (500, 146)
    with pytest.raises(ValueError, match="bounded LINE-pulse"):
        analyze_watch(pairs, evidence["b_watch"]["tpos"], 331)


def config_records(
    nodes: tuple[tuple[int, ...], ...],
    *,
    delta: int = 331,
    watch_shape: bool = False,
    no_match: bool = False,
    lower: int = 1200,
    upper: int = 1400,
) -> list[dict[str, Any]]:
    words = expected_config_words(watch=watch_shape, delta_code=delta)
    if no_match:
        words[2] = 1
        words[11] = 150000
        words[12] = 3
        words[17] = 0
        words[18:32] = [0] * 14
    rows = [
        {
            "seq": index,
            "event": 6,
            "flags": index,
            "attempt": 0,
            "data0": words[2 * index],
            "data1": words[2 * index + 1],
        }
        for index in range(20)
    ]
    rows[19]["data1"] = 3300  # measured VDDA is the only variable base word
    for flags, data0, data1 in expected_extra_records(nodes, lower, upper):
        rows.append(
            {
                "seq": len(rows),
                "event": 6,
                "flags": flags,
                "attempt": 0,
                "data0": data0,
                "data1": data1,
            }
        )
    return rows


def add_attempts(rows: list[dict[str, Any]], *, count: int, found: bool) -> None:
    rows.append(
        {
            "seq": len(rows),
            "event": 1,
            "flags": 0,
            "attempt": 0,
            "data0": count,
            "data1": 1,
        }
    )
    for index in range(count):
        matched = found and index == count - 1
        rows.append(
            {
                "seq": len(rows),
                "event": 2,
                "flags": 0,
                "attempt": index,
                "data0": index,
                "data1": 1,
            }
        )
        rows.append(
            {
                "seq": len(rows),
                "event": 3,
                "flags": 3 if matched else 2,
                "attempt": index,
                "data0": 5,
                "data1": 1000
                | ((1300 if matched else 1000) << 13)
                | (int(matched) << 26),
            }
        )
    terminal_attempt = count - 1 if found else count
    rows.append(
        {
            "seq": len(rows),
            "event": 5,
            "flags": 3 if found else 4,
            "attempt": terminal_attempt,
            "data0": terminal_attempt,
            "data1": 0,
        }
    )


@pytest.mark.parametrize("found", (False, True))
def test_sweep_ram_records(found: bool) -> None:
    rows = config_records(SWEEP_NODES)
    add_attempts(rows, count=4, found=found)
    result = verify_ram_records(
        rows, config_count=33, matched=found, attempts=4, delta_code=331
    )
    assert result["attempts"] == 4
    assert result["responses"][-1]["matched"] == int(found)
    tampered = copy.deepcopy(rows)
    tampered[27]["data0"] = 99999  # exact RULE node configuration changed
    with pytest.raises(ValueError, match="metadata"):
        verify_ram_records(
            tampered, config_count=33, matched=found, attempts=4, delta_code=331
        )
    tampered = copy.deepcopy(rows)
    tampered[39]["data1"] ^= 1 << 26  # response bit disagrees with observation
    with pytest.raises(ValueError, match="SENSE response"):
        verify_ram_records(
            tampered, config_count=33, matched=found, attempts=4, delta_code=331
        )


def test_watch_ram_records() -> None:
    rows = config_records(WATCH_NODES, watch_shape=True, delta=-331)
    add_attempts(rows, count=1, found=False)
    result = verify_ram_records(
        rows, config_count=39, matched=False, attempts=1, delta_code=-331
    )
    assert result["config_records"] == 39
    assert result["responses"] == [
        {"attempt": 0, "baseline_mv": 1000, "response_mv": 1000, "matched": 0}
    ]


def test_no_match_timeout_has_no_attempt() -> None:
    rows = config_records(NO_MATCH_NODES, no_match=True)
    rows.append(
        {"seq": 42, "event": 1, "flags": 0, "attempt": 0, "data0": 1, "data1": 1}
    )
    rows.append(
        {"seq": 43, "event": 5, "flags": 6, "attempt": 0, "data0": 0, "data1": 7}
    )
    assert verify_no_match_records(rows)["attempts"] == 0
    bad = copy.deepcopy(rows)
    bad[-1]["data1"] = 0
    with pytest.raises(ValueError, match="timeout"):
        verify_no_match_records(bad)


def test_elapsed_action_and_unmet_sense_response() -> None:
    rows = config_records(ELAPSED_NODES, watch_shape=True, lower=7100, upper=7200)
    add_attempts(rows, count=1, found=False)
    assert verify_elapsed_records(rows)["attempts"] == 1
    bad = copy.deepcopy(rows)
    bad[35]["data1"] = 1000 | (7150 << 13)
    with pytest.raises(ValueError, match="unexpectedly matched"):
        verify_elapsed_records(bad)


def test_canonical_hashes() -> None:
    assert rule_hash(WATCH_NODES) == 1279026146
    assert rule_hash(NO_MATCH_NODES) == 828837096
    assert rule_hash(ELAPSED_NODES) == 3711932647
    assert response_hash() == 2071095457
    assert response_hash(7100, 7200) == 191710885


def test_runner_signed_uart_fields_are_local_and_strict() -> None:
    script = HERE / "physical_rule_tim3_campaign.py"
    spec = importlib.util.spec_from_file_location("physical_rule_tim3_campaign", script)
    assert spec is not None and spec.loader is not None
    runner = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(runner)

    def envelope(device: str, raw: bytes) -> dict[str, Any]:
        return {
            "device": device,
            "uart_hex": raw.hex(),
            "uart_len": len(raw),
            "pico_us": 1,
        }

    a = runner.parsed(
        envelope("A", b"OK delta_code=-331 offset_us=-60 first=-10 step=-20\n"), "A"
    )
    assert [a[key] for key in ("delta_code", "offset_us", "first", "step")] == [
        -331,
        -60,
        -10,
        -20,
    ]
    b = runner.parsed(envelope("B", b"OK dacs=-1 dacg=-1 offset_us=-60\n"), "B")
    assert b["dacs"] == "-1" and b["offset_us"] == "-60"
    with pytest.raises(ValueError, match="noncanonical"):
        runner.parsed(envelope("A", b"OK offset_us=-060\n"), "A")
    with pytest.raises(ValueError, match="out-of-range"):
        runner.parsed(envelope("A", b"OK offset_us=-58001\n"), "A")


def test_pinned_no_match_adjudicator_rejects_tampering() -> None:
    script = HERE / "adjudicate_rule_tim3_no_match.py"
    spec = importlib.util.spec_from_file_location(
        "adjudicate_rule_tim3_no_match", script
    )
    assert spec is not None and spec.loader is not None
    adjudicator = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(adjudicator)
    report = json.loads((HERE / adjudicator.REPORT_NAME).read_text())
    result = adjudicator.adjudicate(report)
    assert result["fingerprint_sha256"] == (
        "0da6309f016fdbbc9153dd247ffba00c0393ec4871198ccc08edcf61c242410e"
    )
    assert result["transport"]["crc_valid_pico_frames"] == 120
    bad_ram = copy.deepcopy(report)
    bad_ram["ram_records"][27]["data0"] ^= 1
    with pytest.raises(ValueError, match="metadata"):
        adjudicator.adjudicate(bad_ram)
    bad_transport = copy.deepcopy(report)
    raw = bytearray.fromhex(bad_transport["pico_raw_hex"])
    raw[21] ^= 1
    bad_transport["pico_raw_hex"] = raw.hex()
    with pytest.raises(ValueError):
        adjudicator.adjudicate(bad_transport)
    bad_state = copy.deepcopy(report)
    bad_state["campaign_final"]["events"] = 1
    with pytest.raises(ValueError, match="transcript"):
        adjudicator.adjudicate(bad_state)
    offset_report = json.loads(
        (HERE / adjudicator.PROFILES["offset_admission"]["report_name"]).read_text()
    )
    offset_result = adjudicator.adjudicate(
        offset_report, profile_name="offset_admission"
    )
    assert offset_result["fingerprint_sha256"] == (
        "d42aa16f5ba764839bbef1bd27d22e1bb555a453c694e5f6d91f0891301b72a7"
    )
    assert offset_result["full_flash"]["candidate_prefix_bytes"] == 86856


def test_unattended_orchestrator_is_bounded_and_stops_on_bad_case() -> None:
    script = HERE / "unattended_rule_tim3_campaign.py"
    spec = importlib.util.spec_from_file_location(
        "unattended_rule_tim3_campaign", script
    )
    assert spec is not None and spec.loader is not None
    orchestrator = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(orchestrator)
    assert orchestrator.CASES == (
        "watch_up",
        "watch_down",
        "sweep_found",
        "sweep_exhausted",
    )
    assert orchestrator.transient_b_silence(TimeoutError("B silent")) is True
    assert (
        orchestrator.transient_b_silence(
            ValueError("device rejected open: uart_timeout")
        )
        is True
    )
    assert (
        orchestrator.transient_b_silence(ValueError("wrong connected firmware"))
        is False
    )
    runner = orchestrator.load_runner()
    with pytest.raises(ValueError, match="bounded"):
        orchestrator.execute(runner, HERE, 0, 180)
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
    }
    report: dict[str, Any] = {
        "case": "watch_up",
        "passed": True,
        "cleanup_passed": True,
        "experiment_passed": True,
        "final_a": safe_a,
        "final_b": safe_b,
        "flash_before": {"status": 0, "used": 2028},
        "flash_final": {"status": 0, "used": 2028},
        "campaign_final": {"storage": "ram"},
    }
    orchestrator.check_case_report(runner, "watch_up", report)
    report["final_a"]["out"] = 1
    with pytest.raises(ValueError, match="safe"):
        orchestrator.check_case_report(runner, "watch_up", report)


def test_unattended_b_readonly_probe_requires_health_and_full_preflight(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    script = HERE / "unattended_rule_tim3_campaign.py"
    spec = importlib.util.spec_from_file_location(
        "unattended_rule_tim3_campaign", script
    )
    assert spec is not None and spec.loader is not None
    orchestrator = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(orchestrator)
    runner = orchestrator.load_runner()
    monkeypatch.setattr(runner, "require_pico", lambda: None)

    uart = {
        "A_identity": (
            "OK fw=dutbus ver=3 hclk=170000000 profile=connected_hrtim "
            "ext=weact_stm32g474ceu6_fi_dev\n"
        ),
        "B_identity": (
            "OK fw=tester ver=3 hclk=170000000 profile=dual_mode "
            "ext=weact_stm32g474ceu6_target_sim_dev\n"
        ),
        "A_status": (
            "OK armed=0 out=0 dac_on=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0\n"
        ),
        "B_status": (
            "OK out=Z dacs=-1 dacg=-1 passive=1 drive=0 "
            "source_lease_active=0 target_sim=0 acq_busy=0 vdda=3296\n"
        ),
        "B_health": (
            "OK passive=1 drive=0 adc_ok=1 watchdog_configured=1 "
            "clock_nominal_hz=170000000 up=1234\n"
        ),
        "A_flash": "OK status=0 used=2028\n",
    }
    calls: list[tuple[str, str]] = []

    def packet(device: str, line: str) -> dict[str, Any]:
        raw = line.encode("ascii")
        return {
            "device": device,
            "uart_hex": raw.hex(),
            "uart_len": len(raw),
            "pico_us": 1,
        }

    class FakeClient:
        def __init__(self, _port: str, timeout_s: float) -> None:
            assert timeout_s == 5.0

        def discover(self) -> dict[str, Any]:
            return {
                "a_profile": runner.PROFILES["A"],
                "b_profile": runner.PROFILES["B"],
            }

        def open(self, device: str) -> tuple[int, dict[str, Any]]:
            calls.append((device, "identity"))
            return (1 if device == "A" else 2), packet(
                device, uart[device + "_identity"]
            )

        def request(
            self, session: int, operation: str, **params: Any
        ) -> dict[str, Any]:
            device = "A" if session == 1 else "B"
            query = params.get("query")
            calls.append((device, str(query or operation)))
            if operation == "a_flash_status":
                return packet("A", uart["A_flash"])
            return packet(device, uart[device + "_" + str(query)])

        def close(self) -> None:
            pass

    monkeypatch.setattr(orchestrator, "Client", FakeClient)
    probe = orchestrator.probe_b(runner)
    assert probe["health_b"]["adc_ok"] == 1
    assert calls == [("B", "identity"), ("B", "status"), ("B", "health")]
    preflight = orchestrator.full_preflight(runner)
    assert preflight["health_b"]["watchdog_configured"] == 1
    assert preflight["safe_a"]["out"] == 0
    assert preflight["flash"]["status"] == 0
    assert calls[-6:] == [
        ("A", "identity"),
        ("B", "identity"),
        ("A", "status"),
        ("B", "status"),
        ("B", "health"),
        ("A", "a_flash_status"),
    ]
    uart["B_health"] = uart["B_health"].replace("adc_ok=1", "adc_ok=0")
    with pytest.raises(ValueError, match="HEALTH is not ready"):
        orchestrator.probe_b(runner)
    with pytest.raises(ValueError, match="HEALTH is not ready"):
        orchestrator.full_preflight(runner)
    uart["B_health"] = uart["B_health"].replace("adc_ok=0", "adc_ok=1")
    uart["B_status"] = uart["B_status"].replace("drive=0", "drive=1")
    with pytest.raises(ValueError, match="status/HEALTH disagreement"):
        orchestrator.probe_b(runner)
    uart["B_status"] = uart["B_status"].replace("drive=1", "drive=0")
    uart["B_status"] = uart["B_status"].replace("vdda=3296", "vdda=2700")
    with pytest.raises(ValueError, match="VDDA is not in the powered range"):
        orchestrator.probe_b(runner)


def test_unattended_b_silence_or_failed_preflight_never_runs_output(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    script = HERE / "unattended_rule_tim3_campaign.py"
    spec = importlib.util.spec_from_file_location(
        "unattended_rule_tim3_campaign", script
    )
    assert spec is not None and spec.loader is not None
    orchestrator = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(orchestrator)
    runner = orchestrator.load_runner()
    monkeypatch.setattr(runner, "require_images", lambda: {"A": {"sha256": "pin"}})
    monkeypatch.setattr(
        runner,
        "run",
        lambda *_args, **_kwargs: pytest.fail("output case ran before B readiness"),
    )
    monkeypatch.setattr(orchestrator, "MAX_PROBES", 2)
    monkeypatch.setattr(orchestrator.time, "sleep", lambda _seconds: None)
    monkeypatch.setattr(
        orchestrator,
        "probe_b",
        lambda _runner: (_ for _ in ()).throw(TimeoutError("B silent")),
    )
    monkeypatch.setattr(
        orchestrator,
        "full_preflight",
        lambda _runner: pytest.fail("preflight ran while B silent"),
    )
    silent = orchestrator.execute(runner, tmp_path, 60, 180)
    assert silent["passed"] is False and silent["completed"] == 0
    summary = json.loads(Path(silent["summary"]).read_text())
    assert len(summary["polls"]) == 2
    assert "board_b_power_established" not in summary

    monkeypatch.setattr(orchestrator, "probe_b", lambda _runner: {"ready": True})
    monkeypatch.setattr(
        orchestrator,
        "full_preflight",
        lambda _runner: (_ for _ in ()).throw(ValueError("unsafe Board A")),
    )
    rejected = orchestrator.execute(runner, tmp_path, 60, 180)
    assert rejected["passed"] is False and rejected["completed"] == 0
    summary = json.loads(Path(rejected["summary"]).read_text())
    assert summary["board_b_ready"] == {"ready": True}
    assert "board_b_power_established" not in summary
    assert "unsafe Board A" in summary["error"]
