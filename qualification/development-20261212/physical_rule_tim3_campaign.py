"""Qualify Board A's RULE-to-TIM3 RAM campaign on the targetless three-board rig.

This command is intentionally a physical experiment. It requires the exact
identified Pico 2 W and previously reviewed Board A/Pico candidate images.
Board B supplies PWM-IN/SENSE or emulates a target response; no target MCU or
regulator rail is connected. Run one bounded case per invocation.

Current bench gate: Board B UART is silent and its power state is unknown.
Only ``no_match`` may be physically run in that state. ``elapsed_a_only`` is
source-complete but requires explicit confirmation of Board B power before it
may energize LINE, even though its UART session is not needed for this case.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import time
from pathlib import Path
from typing import Any, Optional

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart
from qualification.physical_rule_tim3_analysis import (
    ELAPSED_NODES,
    NO_MATCH_NODES,
    SWEEP_NODES,
    WATCH_NODES,
    analyze_watch,
    response_hash,
    rule_hash,
    verify_elapsed_records,
    verify_no_match_records,
    verify_ram_records,
)

HERE = Path(__file__).resolve().parent
PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
PROFILES = {
    "A": "weact_stm32g474ceu6_fi_dev",
    "B": "weact_stm32g474ceu6_target_sim_dev",
}
IMAGES: dict[str, tuple[Path, str]] = {
    "board_a": (
        HERE / "board-a-rule-tim3-offset-admission-candidate.bin",
        "bc66e16f3fb58cb4643c36c5cdfc7dde6692e8b35d172fa9e12954387a8bd23e",
    ),
    "pico2": (
        HERE / "pico2-us-campaign-bridge-candidate.uf2",
        "f278c4041fc6743697d74042dbbd0ba725d8568b4ca7994a2c4f620ab32659c3",
    ),
}
FLASH_FIELDS = ("status", "used", "free", "next_seq")
RESPONSE = {
    "nodes": 1,
    "window_start_ms": 0,
    "window_end_ms": 50,
    "timeout_ms": 100,
    "cooldown_ms": 1,
    "active_watchdog_ms": 500,
}
CASES = (
    "no_match",
    "elapsed_a_only",
    "watch_up",
    "watch_down",
    "sweep_found",
    "sweep_exhausted",
)
SIGNED_A_LIMITS = {
    "offset_us": 58000,
    "delta_code": 4093,
    "first": 58000,
    "step": 116000,
}


def require_images() -> dict[str, Any]:
    """Pin local candidate bytes; installation is attested separately."""
    found: dict[str, Any] = {}
    for name, image in IMAGES.items():
        path = Path(image[0])
        expected = image[1]
        actual = hashlib.sha256(path.read_bytes()).hexdigest()
        if actual != expected:
            raise ValueError(name + " reviewed candidate hash changed")
        found[name] = {
            "path": str(path),
            "sha256": actual,
            "bytes": path.stat().st_size,
        }
    return found


def require_pico() -> None:
    ports = [port for port in list_ports.comports() if port.device == PORT]
    if (
        len(ports) != 1
        or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
    ):
        raise ValueError("exact Pico 2 W is unavailable")


def parsed(payload: dict[str, Any], device: str) -> dict[str, Any]:
    if payload.get("device") != device:
        raise ValueError("unexpected UART device")
    fields = uart_line(unwrap_uart(payload))
    if fields.get("kind") != "OK":
        raise ValueError(device + " UART command rejected: " + str(fields))
    if device == "A":
        normalize_signed_a_fields(fields)
    return fields


def normalize_signed_a_fields(fields: dict[str, Any]) -> None:
    """Normalize only A's bounded signed decimals; leave B's sentinel strings."""
    for key, maximum in SIGNED_A_LIMITS.items():
        value = fields.get(key)
        if isinstance(value, str):
            if re.fullmatch(r"-[1-9][0-9]*", value) is None:
                raise ValueError("noncanonical signed Board A UART field " + key)
            number = int(value)
            if number < -maximum:
                raise ValueError("out-of-range signed Board A UART field " + key)
            fields[key] = number


def safe_a(fields: dict[str, Any]) -> None:
    expected = {
        "armed": 0,
        "out": 0,
        "dac_on": 0,
        "flt": 0,
        "pa9": 1,
        "pa10": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    if any(fields.get(key) != value for key, value in expected.items()):
        raise ValueError("Board A output/interlock is not safe: " + str(fields))


def safe_b(fields: dict[str, Any]) -> None:
    expected = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "passive": 1,
        "source_lease_active": 0,
        "target_sim": 0,
        "acq_busy": 0,
    }
    if any(fields.get(key) != value for key, value in expected.items()):
        raise ValueError("Board B is not passive: " + str(fields))


def equal_fields(fields: dict[str, Any], expected: dict[str, Any], label: str) -> None:
    if any(fields.get(key) != value for key, value in expected.items()):
        raise ValueError(label + " readback mismatch: " + str(fields))


def flash_same(before: dict[str, Any], after: dict[str, Any]) -> None:
    if any(after.get(key) != before.get(key) for key in FLASH_FIELDS):
        raise ValueError("Board A flash journal changed")


class Rig:
    """Verified Pico sessions and raw operation recording for one experiment."""

    def __init__(self, client: Client, report: dict[str, Any]) -> None:
        self.client = client
        self.report = report
        self.sessions: dict[str, int] = {}

    def open(self, *, board_b: bool) -> None:
        hello = self.client.discover()
        equal_fields(
            hello,
            {"a_profile": PROFILES["A"], "b_profile": PROFILES["B"]},
            "Pico profile",
        )
        self.report["hello"] = hello
        for device in ("A", "B") if board_b else ("A",):
            self.open_device(device)

    def open_device(self, device: str) -> None:
        session, identity = self.client.open(device)
        self.sessions[device] = session
        fields = parsed(identity, device)
        expected = (
            {"fw": "dutbus", "ver": 3, "hclk": 170000000, "profile": "connected_hrtim"}
            if device == "A"
            else {"fw": "tester", "ver": 3, "hclk": 170000000, "profile": "dual_mode"}
        )
        expected["ext"] = PROFILES[device]
        equal_fields(fields, expected, device + " identity")
        self.report["identity_" + device.lower()] = fields

    def call(self, device: str, operation: str, **params: Any) -> dict[str, Any]:
        payload = self.client.request(self.sessions[device], operation, **params)
        fields = parsed(payload, device)
        self.report["operations"].append(
            {
                "device": device,
                "operation": operation,
                "params": params,
                "pico_us": payload["pico_us"],
                "uart_hex": payload["uart_hex"],
                "reply": fields,
            }
        )
        return fields

    def heartbeat(self) -> None:
        for device in self.sessions:
            payload = self.client.request(self.sessions[device], "keepalive")
            equal_fields(payload, {"ok": True, "lease_ms": 5000}, "Pico keepalive")
        self.report["heartbeats"] = self.report.get("heartbeats", 0) + 1

    def safe_status(self) -> None:
        safe_a(self.call("A", "query", query="status"))
        if "B" in self.sessions:
            safe_b(self.call("B", "query", query="status"))


def configure(rig: Rig, case: str) -> int:
    """Stage and read back every plan, rule and response field before commit."""
    watch = case.startswith("watch_")
    three_pulse = watch or case in ("no_match", "elapsed_a_only")
    delta = -331 if case == "watch_down" else 331
    nodes = (
        WATCH_NODES
        if watch
        else NO_MATCH_NODES
        if case == "no_match"
        else ELAPSED_NODES
        if case == "elapsed_a_only"
        else SWEEP_NODES
    )
    response_lower, response_upper = (
        (7100, 7200) if case == "elapsed_a_only" else (1200, 1400)
    )
    rig.safe_status()
    cleared = rig.call("A", "a_campaign_clear")
    equal_fields(cleared, {"state": 0, "ready": 0, "log_used": 0}, "campaign clear")
    safe_a(rig.call("A", "query", query="status"))
    rig.call("A", "set_period", period_counts=8059)
    safe_a(rig.call("A", "query", query="status"))
    rig.call("A", "set_limits", min_counts=96, max_counts=7963)
    safe_a(rig.call("A", "query", query="status"))
    us = rig.call("A", "a_us_status")
    equal_fields(us, {"mode": "tim3_pwm_unwired_dev", "active": 0}, "TIM3 preflight")
    plan = {
        "baseline_code": 2048,
        "delta_code": delta,
        "delay_us": 351,
        "width_us": 198,
        "gap_us": 150 if three_pulse else 0,
        "count": 3 if three_pulse else 1,
        "lease_ms": 100,
    }
    expected_plan = {
        "unit": "us",
        **plan,
        "offset_us": -60,
        "points": 1,
        "trig": 8,
    }
    initial = rig.call("A", "a_campaign_pwm_plan_us", **plan)
    equal_fields(initial, {**expected_plan, "offset_us": 0}, "US plan")
    safe_a(rig.call("A", "query", query="status"))
    offset = rig.call("A", "a_campaign_offset_us", offset_us=-60)
    equal_fields(offset, expected_plan, "US offset")
    safe_a(rig.call("A", "query", query="status"))
    readback = rig.call("A", "a_campaign_us_plan_readback")
    equal_fields(readback, expected_plan, "US plan readback")
    if case.startswith("sweep_"):
        axes = (("delay_us", 351, 10), ("width_us", 198, 10))
        for index, (field, first, step) in enumerate(axes):
            rig.call(
                "A",
                "a_campaign_axis",
                field=field,
                first=first,
                first_direction="up",
                step=step,
                step_direction="up",
                choices=2,
            )
            safe_a(rig.call("A", "query", query="status"))
            axis = rig.call("A", "a_campaign_us_axis_readback", index=index)
            equal_fields(
                axis,
                {
                    "index": index,
                    "field": field,
                    "first": first,
                    "step": step,
                    "choices": 2,
                },
                "US axis",
            )
    rig.call("A", "a_campaign_rule_begin", nodes=len(nodes), stages=1, timeout_ms=900)
    safe_a(rig.call("A", "query", query="status"))
    for index, (kind, lo, hi, aux_lo, aux_hi, age_ms) in enumerate(nodes):
        rig.call(
            "A",
            "a_campaign_rule_node",
            index=index,
            kind=kind,
            lo=lo,
            hi=hi,
            aux_lo=aux_lo,
            aux_hi=aux_hi,
            age_ms=age_ms,
        )
        safe_a(rig.call("A", "query", query="status"))
        node = rig.call("A", "a_campaign_rule_node_readback", index=index)
        equal_fields(
            node,
            {
                "index": index,
                "node_kind": kind,
                "lo": lo,
                "hi": hi,
                "aux_lo": aux_lo,
                "aux_hi": aux_hi,
                "age_ms": age_ms,
            },
            "RULE node",
        )
    rig.call(
        "A",
        "a_campaign_rule_stage",
        index=0,
        first=0,
        count=len(nodes),
        min_ms=0,
        max_ms=800,
    )
    safe_a(rig.call("A", "query", query="status"))
    stage = rig.call("A", "a_campaign_rule_stage_readback", index=0)
    equal_fields(
        stage,
        {"index": 0, "first": 0, "count": len(nodes), "min_ms": 0, "max_ms": 800},
        "RULE stage",
    )
    summary = rig.call("A", "a_campaign_rule_readback")
    equal_fields(
        summary,
        {
            "nodes": len(nodes),
            "stages": 1,
            "node_mask": (1 << len(nodes)) - 1,
            "stage_mask": 1,
            "timeout_ms": 900,
            "hash": rule_hash(nodes),
            "valid": 1,
            "sampled_pwm": 1,
        },
        "RULE summary",
    )
    rig.call("A", "a_campaign_response_begin", **RESPONSE)
    safe_a(rig.call("A", "query", query="status"))
    rig.call(
        "A",
        "a_campaign_response_node",
        index=0,
        kind=1,
        lower=response_lower,
        upper=response_upper,
        run_length=0,
        maximum_gap_ms=0,
    )
    safe_a(rig.call("A", "query", query="status"))
    response_node = rig.call("A", "a_campaign_response_node_readback", index=0)
    equal_fields(
        response_node,
        {
            "index": 0,
            "node_kind": 1,
            "lower": response_lower,
            "upper": response_upper,
            "run_length": 0,
            "maximum_gap_ms": 0,
        },
        "response node",
    )
    response = rig.call("A", "a_campaign_response_readback")
    equal_fields(
        response,
        {
            "node_mask": 1,
            "hash": response_hash(response_lower, response_upper),
            "valid": 1,
            **RESPONSE,
        },
        "response summary",
    )
    safe_a(rig.call("A", "query", query="status"))
    return 39 if watch else 42 if case == "no_match" else 33


def dump_watch(rig: Rig, trigger_position: int, delta_code: int) -> dict[str, Any]:
    pairs: list[tuple[int, int]] = []
    for offset in range(0, 2048, 16):
        if offset % 128 == 0:
            rig.heartbeat()
        fields = rig.call("B", "v2_capture_dump", offset=offset, count=16)
        entries = fields.get("d", "").split(",")
        if len(entries) != 16:
            raise ValueError("incomplete Board B WATCH DUMP")
        for entry in entries:
            columns = entry.split(":")
            if len(columns) != 2:
                raise ValueError("malformed Board B WATCH pair")
            try:
                pairs.append((int(columns[0]), int(columns[1])))
            except ValueError:
                raise ValueError("nonnumeric Board B WATCH pair") from None
    analysis = analyze_watch(pairs, trigger_position, delta_code)
    return {"pairs": pairs, "analysis": analysis}


def run_watch(rig: Rig, report: dict[str, Any], case: str) -> None:
    delta = -331 if case == "watch_down" else 331
    lease = rig.call("B", "source_lease", lease_ms=3000)
    equal_fields(lease, {"source_lease_active": 1}, "Board B source lease")
    report["source_active"] = True
    rig.call("B", "gpu_period", period_counts=8059)
    rig.call("B", "gpu_duty", compare_counts=2418)
    rig.call("B", "gpu_out", mode="on")
    rig.call("B", "dac_s", millivolts=1000)
    source = rig.call("B", "query", query="status")
    equal_fields(
        source, {"out": 1, "per": 8059, "cmp": 2418, "dacs": 1000}, "Board B source"
    )
    baseline = rig.call("B", "v2_capture", source="LINE", selector=900, duration_ms=20)
    if (
        any(baseline.get(key) != 0 for key in ("miss", "extra", "ovf", "gaps"))
        or baseline.get("n", 0) < 1000
        or not 400000 <= baseline.get("hi_mean", 0) <= 500000
    ):
        raise ValueError("passive LINE baseline capture incomplete")
    report["line_passive_baseline"] = baseline
    safe_a(rig.call("A", "query", query="status"))
    watch = rig.call(
        "B", "v2_watch_line_start", selector=900, trigger_ns=90, timeout_ms=1000
    )
    equal_fields(watch, {"watch": 1}, "Board B WATCH arm")
    report["watch_active"] = True
    start = rig.call("A", "a_campaign_run_ram_unwired", ack_reduced_protection=1)
    report["run_start"] = start
    equal_fields(
        start,
        {"state": 1, "storage": "ram", "volatile": 1, "log_volatile": 1},
        "US run",
    )
    final = wait_campaign(rig, timeout_s=1.5)
    report["campaign_final"] = final
    equal_fields(
        final,
        {
            "state": 4,
            "attempt": 1,
            "error": 0,
            "total": 1,
            "storage": "ram",
            "volatile": 1,
            "us_mode": 1,
            "us_terminal": 1,
            "us_fault": 0,
            "us_detail": 0,
            "events": 6,
            "trig": 8,
            "trig_loss": 0,
        },
        "US exhausted terminal",
    )
    finished = rig.call("B", "v2_watch_line_finish")
    report["watch_active"] = False
    report["watch_final"] = finished
    if (
        any(finished.get(key) != 0 for key in ("miss", "extra", "ovf", "gaps"))
        or finished.get("snap") != 2048
        or finished.get("n", 0) < 3000
        or not 900 <= finished.get("tpos", -1) <= 1100
    ):
        raise ValueError("Board B WATCH snapshot incomplete")
    off = rig.call("B", "source_lease", lease_ms=0)
    report["source_active"] = False
    equal_fields(off, {"source_lease_active": 0}, "Board B source stop")
    report["watch_data"] = dump_watch(rig, finished["tpos"], delta)
    rig.heartbeat()


def run_sweep(rig: Rig, report: dict[str, Any], case: str) -> None:
    found = case == "sweep_found"
    safe_b(rig.call("B", "query", query="status"))
    configured = rig.call(
        "B",
        "target_sim_config",
        period_min_ticks=248,
        period_max_ticks=256,
        high_min_ticks=140,
        high_max_ticks=153,
        match_periods=16,
        release_periods=8,
        success_attempt=4 if found else 64,
        baseline_mv=1000,
        response_mv=1300,
    )
    equal_fields(configured, {"configured": 1}, "Board B target emulator configuration")
    safe_b(rig.call("B", "query", query="status"))
    safe_a(rig.call("A", "query", query="status"))
    simulator = rig.call("B", "target_sim_run", lease_ms=10000)
    equal_fields(
        simulator, {"active": 1, "dac_s_mv": 1000}, "Board B target emulator start"
    )
    report["simulator_active"] = True
    safe_a(rig.call("A", "query", query="status"))
    start = rig.call("A", "a_campaign_run_ram_unwired", ack_reduced_protection=1)
    report["run_start"] = start
    equal_fields(
        start,
        {"state": 1, "storage": "ram", "volatile": 1, "log_volatile": 1},
        "US sweep run",
    )
    final = wait_campaign(rig, timeout_s=3.0)
    report["campaign_final"] = final
    equal_fields(
        final,
        {
            "state": 3 if found else 4,
            "attempt": 3 if found else 4,
            "error": 0,
            "total": 4,
            "storage": "ram",
            "volatile": 1,
            "us_mode": 1,
            "us_terminal": 1,
            "us_fault": 0,
            "us_detail": 0,
            "events": 2,
            "trig": 8,
        },
        "US sweep terminal",
    )
    target = rig.call("B", "target_sim_status")
    report["target_final"] = target
    equal_fields(
        target,
        {
            "attempts": 4,
            "matched": int(found),
            "loss": 0,
            "dac_s_mv": 1300 if found else 1000,
        },
        "Board B target emulator",
    )
    attempts = [rig.call("B", "target_sim_attempt", index=index) for index in range(4)]
    report["target_attempt_waveforms"] = attempts
    for index, entry in enumerate(attempts):
        count = entry.get("count", 0)
        per_min = entry.get("per_min", 0)
        per_max = entry.get("per_max", 0)
        hi_min = entry.get("hi_min", 0)
        hi_max = entry.get("hi_max", 0)
        if (
            entry.get("index") != index
            or count < 16
            or not 248 <= per_min <= per_max <= 256
            or not 140 <= hi_min <= hi_max <= 153
            or not count * per_min <= entry.get("per_sum", 0) <= count * per_max
            or not count * hi_min <= entry.get("hi_sum", 0) <= count * hi_max
        ):
            raise ValueError("Board B target-emulator LINE capture incomplete")


def run_no_match(rig: Rig, report: dict[str, Any]) -> None:
    """Use SENSE AND NOT SENSE: the 1 ms RULE can never authorize output."""
    prior_us = rig.call("A", "a_us_status")
    equal_fields(
        prior_us,
        {
            "mode": "tim3_pwm_unwired_dev",
            "active": 0,
            "armed": 0,
            "out": 0,
            "unwired": 0,
        },
        "no-match TIM3 preflight",
    )
    report["us_before"] = prior_us
    safe_a(rig.call("A", "query", query="status"))
    start = rig.call("A", "a_campaign_run_ram_unwired", ack_reduced_protection=1)
    report["run_start"] = start
    equal_fields(
        start,
        {
            "state": 1,
            "storage": "ram",
            "volatile": 1,
            "log_volatile": 1,
            "log_used": 43,
        },
        "no-match RAM start",
    )
    final = wait_campaign(rig, timeout_s=1.6)
    report["campaign_final"] = final
    equal_fields(
        final,
        {
            "state": 6,
            "attempt": 0,
            "error": 7,
            "total": 1,
            "storage": "ram",
            "volatile": 1,
            "log_volatile": 1,
            "log_used": 44,
            "us_mode": 1,
            "us_terminal": prior_us["terminal"],
            "events": prior_us["applied"],
            "trig": 8,
            "trig_loss": 0,
        },
        "no-match bounded RULE timeout",
    )
    if final.get("rule_samples", 0) < 100:
        raise ValueError("Board A did not sample the false RULE")
    safe_a(rig.call("A", "query", query="status"))


def run_elapsed_a_only(rig: Rig, report: dict[str, Any]) -> None:
    """Qualify the finite Board A action without waveform observation."""
    safe_a(rig.call("A", "query", query="status"))
    start = rig.call("A", "a_campaign_run_ram_unwired", ack_reduced_protection=1)
    report["run_start"] = start
    equal_fields(
        start,
        {
            "state": 1,
            "storage": "ram",
            "volatile": 1,
            "log_volatile": 1,
            "log_used": 34,
        },
        "elapsed RAM start",
    )
    final = wait_campaign(rig, timeout_s=1.5)
    report["campaign_final"] = final
    equal_fields(
        final,
        {
            "state": 4,
            "attempt": 1,
            "error": 0,
            "total": 1,
            "storage": "ram",
            "volatile": 1,
            "log_volatile": 1,
            "log_used": 37,
            "us_mode": 1,
            "us_terminal": 1,
            "us_fault": 0,
            "us_detail": 0,
            "events": 6,
            "trig": 8,
            "trig_loss": 0,
        },
        "elapsed bounded action terminal",
    )
    if final.get("rule_samples", 0) < 5:
        raise ValueError("Board A did not sample the elapsed RULE")
    safe_a(rig.call("A", "query", query="status"))


def wait_campaign(rig: Rig, timeout_s: float) -> dict[str, Any]:
    deadline = time.monotonic() + timeout_s
    final: dict[str, Any] = {}
    while time.monotonic() < deadline:
        final = rig.call("A", "a_campaign_status")
        if final.get("state") in (3, 4, 5, 6):
            return final
        time.sleep(0.01)
    raise TimeoutError("Board A campaign failed to terminate: " + str(final))


def finish_records(
    rig: Rig, report: dict[str, Any], case: str, config_count: int
) -> None:
    final = report["campaign_final"]
    records: list[dict[str, Any]] = []
    for index in range(final["log_used"]):
        if index % 8 == 0:
            rig.heartbeat()
        records.append(rig.call("A", "a_campaign_log", index=index))
    report["ram_records"] = records
    if case == "no_match":
        report["ram_analysis"] = verify_no_match_records(records)
    elif case == "elapsed_a_only":
        report["ram_analysis"] = verify_elapsed_records(records)
    else:
        report["ram_analysis"] = verify_ram_records(
            records,
            config_count=config_count,
            matched=case == "sweep_found",
            attempts=1 if case.startswith("watch_") else 4,
            delta_code=-331 if case == "watch_down" else 331,
        )
    safe_a(rig.call("A", "query", query="status"))
    flash = rig.call("A", "a_flash_status")
    flash_same(report["flash_before"], flash)
    report["flash_after"] = flash


def recover(report: dict[str, Any], *, board_b: bool) -> None:
    """Reopen exact-Pico sessions if an earlier protocol error invalidated them."""
    require_pico()
    client = Client(PORT, timeout_s=5.0)
    recovery: dict[str, Any] = {"operations": []}
    report["recovery"] = recovery
    rig = Rig(client, recovery)
    try:
        rig.open(board_b=False)
        rig.call("A", "stop")
        recovery["status_a"] = rig.call("A", "query", query="status")
        safe_a(recovery["status_a"])
        recovery["flash"] = rig.call("A", "a_flash_status")
        if "flash_before" in report:
            flash_same(report["flash_before"], recovery["flash"])
        if board_b:
            rig.open_device("B")
            status_b = rig.call("B", "query", query="status")
            if status_b.get("target_sim") == 1:
                rig.call("B", "target_sim_stop")
            if status_b.get("watch") == 1:
                rig.call("B", "v2_watch_line_stop")
            if status_b.get("source_lease_active") == 1:
                rig.call("B", "source_lease", lease_ms=0)
        rig.safe_status()
        recovery["passed"] = True
    finally:
        client.close()
        recovery["pico_raw_hex"] = bytes(client.rx).hex()
        recovery["pico_transmissions"] = client.tx


def run(case: str, output: Path, *, board_b_power_verified: bool = False) -> int:
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    if case not in CASES:
        raise ValueError("unreviewed targetless case")
    if case == "elapsed_a_only" and not board_b_power_verified:
        raise ValueError(
            "Board B power/status must be verified before an A-only LINE action"
        )
    report: dict[str, Any] = {
        "kind": "physical_targetless_rule_tim3_ram_campaign",
        "case": case,
        "passed": False,
        "operations": [],
        "source_active": False,
        "watch_active": False,
        "simulator_active": False,
        "pico_serial": PICO_ID[2],
        "board_b_required": case not in ("no_match", "elapsed_a_only"),
        "board_b_power_verified": board_b_power_verified,
        "limits": (
            "Board A owns trigger, TIM3 action and SENSE stop decision. "
            "Board B supplies development inputs and observes LINE or emulates "
            "SENSE response. No target MCU, regulator rail, calibrated voltage, "
            "or shared electrical trigger-to-LINE timestamp is present. "
            "Local candidate hashes require separate install attestation."
        ),
    }
    client: Optional[Client] = None  # noqa: UP045 - Python 3.9 syntax
    rig: Optional[Rig] = None  # noqa: UP045 - Python 3.9 syntax
    try:
        report["local_candidates"] = require_images()
        require_pico()
        client = Client(PORT, timeout_s=5.0)
        rig = Rig(client, report)
        rig.open(board_b=report["board_b_required"])
        rig.safe_status()
        before = rig.call("A", "a_flash_status")
        if before.get("status") != 0:
            raise ValueError("Board A flash journal status is not clean")
        report["flash_before"] = before
        config_count = configure(rig, case)
        safe_a(rig.call("A", "query", query="status"))
        committed = rig.call(
            "A", "a_campaign_commit_ram_unwired", ack_reduced_protection=1
        )
        report["committed"] = committed
        equal_fields(
            committed,
            {
                "ready": 1,
                "state": 0,
                "total": 4 if case.startswith("sweep_") else 1,
                "storage": "ram",
                "volatile": 1,
                "log_volatile": 0,
                "log_used": 0,
                "us_mode": 1,
                "trig": 8,
            },
            "RAM US commit",
        )
        flash_same(before, rig.call("A", "a_flash_status"))
        safe_a(rig.call("A", "query", query="status"))
        if case == "no_match":
            run_no_match(rig, report)
        elif case == "elapsed_a_only":
            run_elapsed_a_only(rig, report)
        elif case.startswith("watch_"):
            run_watch(rig, report, case)
        else:
            run_sweep(rig, report, case)
        finish_records(rig, report, case, config_count)
        report["experiment_passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve physical failure evidence
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            if rig is not None and "A" in rig.sessions:
                try:
                    report["cleanup_a"] = rig.call("A", "stop")
                except Exception as error:  # noqa: BLE001 - attempt independent cleanup
                    report["cleanup_a_error"] = str(error)
            if rig is not None and "A" in rig.sessions:
                for name, active, operation, params in (
                    ("watch", report["watch_active"], "v2_watch_line_stop", {}),
                    ("simulator", report["simulator_active"], "target_sim_stop", {}),
                    (
                        "source",
                        report["source_active"],
                        "source_lease",
                        {"lease_ms": 0},
                    ),
                ):
                    if active and "B" in rig.sessions:
                        try:
                            report["cleanup_b_" + name] = rig.call(
                                "B", operation, **params
                            )
                            report[name + "_active"] = False
                        except Exception as error:  # noqa: BLE001 - continue cleanup
                            report["cleanup_b_" + name + "_error"] = str(error)
                try:
                    rig.safe_status()
                    report["final_a"] = rig.call("A", "query", query="status")
                    if "B" in rig.sessions:
                        report["final_b"] = rig.call("B", "query", query="status")
                    report["flash_final"] = rig.call("A", "a_flash_status")
                    if "flash_before" in report:
                        flash_same(report["flash_before"], report["flash_final"])
                    if report["board_b_required"] and "B" not in rig.sessions:
                        raise ValueError("Board B safe status was not verified")
                    report["cleanup_passed"] = True
                except Exception as error:  # noqa: BLE001 - retain cleanup failure
                    report["cleanup_error"] = type(error).__name__ + ": " + str(error)
            client.close()
            report["pico_raw_hex"] = bytes(client.rx).hex()
            report["pico_transmissions"] = client.tx
        if client is not None and report.get("cleanup_passed") is not True:
            try:
                recover(report, board_b=report["board_b_required"])
                report["cleanup_passed"] = report["recovery"].get("passed") is True
            except Exception as error:  # noqa: BLE001 - preserve recovery failure
                report["recovery_error"] = type(error).__name__ + ": " + str(error)
        report["passed"] = (
            report.get("experiment_passed") is True
            and report.get("cleanup_passed") is True
        )
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in (
                        "case",
                        "passed",
                        "error",
                        "cleanup_error",
                        "recovery_error",
                    )
                },
                sort_keys=True,
            ),
            flush=True,
        )
    return 0 if report["passed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=CASES)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument(
        "--board-b-power-verified",
        action="store_true",
        help="required before elapsed_a_only may drive LINE; verify Board B power/status first",
    )
    args = parser.parse_args()
    return run(
        args.case, args.output, board_b_power_verified=args.board_b_power_verified
    )


if __name__ == "__main__":
    raise SystemExit(main())
