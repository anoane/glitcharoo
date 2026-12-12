"""Exercise a bounded RAM-only PWM/SENSE trigger against Board B stimulus.

Board B supplies PWM-IN and SENSE, then independently captures LINE during a
delayed Board A action. Its synchronous CAP command can run while its source
lease is active; a 300 ms action delay puts the finite action inside the
600 ms capture window. With ``--watch``, Board B starts a trigger-centered
TIM2 snapshot after Board A reports an active RAM campaign, then resolves the
500 ms delayed action into individual carrier periods. No target MCU or rail
is present.
"""

from __future__ import annotations

import argparse
import json
import statistics
import time
from pathlib import Path
from typing import Any, Optional

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
RULE_HASH = 3896231542
CONFIG_RECORDS = 33
FLASH_FIELDS = ("status", "used", "free", "next_seq")


def parsed(payload: dict[str, Any], device: str) -> dict[str, Any]:
    if payload.get("device") != device:
        raise ValueError("unexpected UART device")
    fields = uart_line(unwrap_uart(payload))
    if fields.get("kind") != "OK":
        raise ValueError("UART command rejected: " + str(fields))
    return fields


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
        raise ValueError("Board A output not safely off: " + str(fields))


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
        raise ValueError("Board B not passive: " + str(fields))


def flash_same(before: dict[str, Any], after: dict[str, Any]) -> None:
    if any(after.get(key) != before.get(key) for key in FLASH_FIELDS):
        raise ValueError("Board A flash journal status changed")


def verify_records(records: list[dict[str, Any]], case: str) -> None:
    events = [1, 2, 3, 5] if case == "match" else [1, 5]
    if len(records) != CONFIG_RECORDS + len(events):
        raise ValueError("RAM rule log length mismatch")
    if any(record.get("seq") != index for index, record in enumerate(records)):
        raise ValueError("RAM rule log sequence gap")
    if any(
        record.get("event") != 6 or record.get("attempt") != 0
        for record in records[:CONFIG_RECORDS]
    ):
        raise ValueError("RAM rule configuration prefix incomplete")
    if [record.get("event") for record in records[CONFIG_RECORDS:]] != events:
        raise ValueError("RAM rule attempt/terminal order")
    terminal = records[-1]
    if terminal.get("flags") != (3 if case == "match" else 6):
        raise ValueError("RAM rule terminal state mismatch")
    if terminal.get("data0") != 0 or terminal.get("data1") != (
        0 if case == "match" else 7
    ):
        raise ValueError("RAM rule terminal payload mismatch")


def run(case: str, output: Path, watch: bool = False) -> int:
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    if watch and case != "match":
        raise ValueError("transition WATCH is defined only for the matching case")
    report: dict[str, Any] = {
        "kind": (
            "physical_ram_only_mixed_rule_transition_watch"
            if watch
            else "physical_ram_only_mixed_pwm_sense_rule"
        ),
        "case": case,
        "pico_serial": PICO_ID[2],
        "passed": False,
        "operations": [],
        "limits": (
            "Board B stimulates PWM-IN and SENSE and captures LINE with its TIM2. "
            "The action delay is 500 ms with WATCH, or 300 ms with a finite "
            "600 ms capture. The trigger-to-output latency itself is not measured. "
            "No target MCU or rail is connected; RAM evidence is volatile."
        ),
    }
    client: Optional[Client] = None  # noqa: UP045 - Python 3.9 syntax
    sessions: dict[str, Any] = {}
    source_active = False
    watch_active = False
    try:
        ports = [port for port in list_ports.comports() if port.device == PORT]
        if (
            len(ports) != 1
            or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
        ):
            raise ValueError("identified Pico 2 is unavailable")
        client = Client(PORT, timeout_s=5.0)
        hello = client.discover()
        report["hello"] = hello
        if hello.get("a_profile") != A_PROFILE or hello.get("b_profile") != B_PROFILE:
            raise ValueError("unexpected Pico target profiles")
        for device, profile in (("A", A_PROFILE), ("B", B_PROFILE)):
            session, identity = client.open(device)
            sessions[device] = session
            fields = parsed(identity, device)
            report["identity_" + device.lower()] = fields
            if fields.get("ext") != profile:
                raise ValueError("unexpected " + device + " identity")

        def call(device: str, operation: str, **params: Any) -> dict[str, Any]:
            payload = client.request(sessions[device], operation, **params)
            fields = parsed(payload, device)
            report["operations"].append(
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

        def heartbeat() -> None:
            for device in ("A", "B"):
                reply = client.request(sessions[device], "keepalive")
                if reply.get("ok") is not True or reply.get("lease_ms") != 5000:
                    raise ValueError("Pico session keepalive failed: " + device)
                report.setdefault("heartbeats", []).append(device)

        safe_a(call("A", "query", query="status"))
        safe_b(call("B", "query", query="status"))
        before = call("A", "a_flash_status")
        report["flash_before"] = before
        if before.get("status") != 0:
            raise ValueError("Board A journal status is not clean")

        cleared = call("A", "a_campaign_clear")
        if (
            cleared.get("storage") != "flash"
            or cleared.get("volatile") != 0
            or cleared.get("log_volatile") != 0
            or cleared.get("log_used") != 0
        ):
            raise ValueError("campaign clear did not reset RAM provenance")
        safe_a(call("A", "query", query="status"))
        call("A", "set_period", period_counts=8059)
        safe_a(call("A", "query", query="status"))
        call("A", "set_limits", min_counts=96, max_counts=7963)
        safe_a(call("A", "query", query="status"))
        call(
            "A",
            "a_campaign_pwm_plan",
            baseline_code=2048,
            delta_code=480,
            direction="up",
            delay_ms=500 if watch else 300,
            width_ms=1,
            interval_ms=0,
            count=1,
            lease_ms=1200 if watch else 1000,
        )
        safe_a(call("A", "query", query="status"))
        call("A", "a_campaign_rule_begin", nodes=3, stages=1, timeout_ms=900)
        for index, kind, lo, hi, aux_lo, aux_hi, age_ms in (
            (0, 1, 70, 95, 240, 260, 0),
            (1, 2, 900, 1100, 0, 0, 1),
            (2, 5, 0, 0, 0, 0, 0),
        ):
            call(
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
            verified = call("A", "a_campaign_rule_node_readback", index=index)
            expected = {
                "index": index,
                "node_kind": kind,
                "lo": lo,
                "hi": hi,
                "aux_lo": aux_lo,
                "aux_hi": aux_hi,
                "age_ms": age_ms,
            }
            if any(verified.get(key) != value for key, value in expected.items()):
                raise ValueError("rule node readback mismatch")
        call(
            "A",
            "a_campaign_rule_stage",
            index=0,
            first=0,
            count=3,
            min_ms=0,
            max_ms=900,
        )
        stage = call("A", "a_campaign_rule_stage_readback", index=0)
        if any(
            stage.get(key) != value
            for key, value in {
                "index": 0,
                "first": 0,
                "count": 3,
                "min_ms": 0,
                "max_ms": 900,
            }.items()
        ):
            raise ValueError("rule stage readback mismatch")
        summary = call("A", "a_campaign_rule_readback")
        if any(
            summary.get(key) != value
            for key, value in {
                "nodes": 3,
                "stages": 1,
                "node_mask": 7,
                "stage_mask": 1,
                "timeout_ms": 900,
                "hash": RULE_HASH,
                "valid": 1,
                "sampled_pwm": 1,
            }.items()
        ):
            raise ValueError("rule summary readback mismatch")
        call(
            "A",
            "a_campaign_predicate",
            minimum_mv=900,
            maximum_mv=1100,
            cooldown_ms=0,
            timeout_ms=1000,
        )
        safe_a(call("A", "query", query="status"))
        committed = call("A", "a_campaign_commit_ram_unwired", ack_reduced_protection=1)
        report["committed"] = committed
        if (
            committed.get("ready") != 1
            or committed.get("total") != 1
            or committed.get("trig") != 8
            or committed.get("storage") != "ram"
            or committed.get("volatile") != 1
            or committed.get("log_volatile") != 0
            or committed.get("log_used") != 0
        ):
            raise ValueError("RAM mixed-rule campaign commit mismatch")
        flash_same(before, call("A", "a_flash_status"))
        safe_a(call("A", "query", query="status"))

        lease = call("B", "source_lease", lease_ms=20000 if watch else 3000)
        if lease.get("source_lease_active") != 1:
            raise ValueError("Board B source lease rejected")
        source_active = True
        call("B", "gpu_period", period_counts=8059)
        call("B", "gpu_duty", compare_counts=2418)
        call("B", "gpu_out", mode="on")
        call("B", "dac_s", millivolts=1000 if case == "match" else 1500)
        source = call("B", "query", query="status")
        if (
            source.get("out") != 1
            or source.get("per") != 8059
            or source.get("cmp") != 2418
            or source.get("dacs") != (1000 if case == "match" else 1500)
        ):
            raise ValueError("Board B mixed trigger stimulus mismatch")
        baseline_capture = call(
            "B", "v2_capture", source="LINE", selector=900, duration_ms=30
        )
        report["line_baseline"] = baseline_capture
        if (
            any(
                baseline_capture.get(key) != 0
                for key in ("miss", "extra", "ovf", "gaps")
            )
            or baseline_capture.get("n", 0) < 1000
            or not 400000 <= baseline_capture.get("hi_max", 0) <= 500000
            or not 1450000
            <= baseline_capture.get("per_min", 0)
            <= baseline_capture.get("per_max", 0)
            <= 1520000
        ):
            raise ValueError("Board B passive LINE baseline was incomplete")
        safe_a(call("A", "query", query="status"))

        started = call("A", "a_campaign_run_ram_unwired", ack_reduced_protection=1)
        report["run_start"] = started
        if (
            started.get("state") != 1
            or started.get("storage") != "ram"
            or started.get("volatile") != 1
            or started.get("log_volatile") != 1
            or started.get("log_used") != CONFIG_RECORDS + 1
        ):
            raise ValueError("RAM mixed-rule campaign did not start")
        if watch:
            active = call("A", "a_campaign_status")
            report["campaign_active_before_watch"] = active
            if (
                active.get("state") != 2
                or active.get("storage") != "ram"
                or active.get("log_volatile") != 1
            ):
                raise ValueError("Board A was not in the active RAM trigger state")
            watch_started = call(
                "B",
                "v2_watch_line_start",
                selector=900,
                trigger_ns=90,
                timeout_ms=1200,
            )
            report["watch_started"] = watch_started
            if watch_started.get("watch") != 1:
                raise ValueError("Board B WATCH was not armed")
            watch_active = True
            time.sleep(0.75)
            line_capture = call("B", "v2_watch_line_finish")
            watch_active = False
            report["line_transition_watch"] = line_capture
            if (
                any(
                    line_capture.get(key) != 0
                    for key in ("miss", "extra", "ovf", "gaps")
                )
                or line_capture.get("n", 0) < 100000
                or line_capture.get("snap") != 2048
                or not 900 <= line_capture.get("tpos", -1) <= 1100
                or not 1400000 <= line_capture.get("per_mean", 0) <= 1550000
            ):
                raise ValueError("Board B transition WATCH was incomplete")
        else:
            line_capture = call(
                "B", "v2_capture", source="LINE", selector=900, duration_ms=600
            )
            report["line_action_window"] = line_capture
            if (
                any(
                    line_capture.get(key) != 0
                    for key in ("miss", "extra", "ovf", "gaps")
                )
                or line_capture.get("n", 0) < 10000
                or not 1450000 <= line_capture.get("per_mean", 0) <= 1520000
                or not 1450000
                <= line_capture.get("per_max", 0)
                <= (2000000 if case == "match" else 1520000)
                or not (700000 if case == "match" else 1450000)
                <= line_capture.get("per_min", 0)
                <= 1520000
            ):
                raise ValueError("Board B LINE action capture lost edges")
        heartbeat()
        # Board B reports these extrema in picoseconds; one TIM2 tick is
        # approximately 5,882 ps at its 170 MHz capture clock.
        baseline_high = baseline_capture.get("hi_max", 0)
        action_high = line_capture.get("hi_max", 0)
        if case == "match":
            if (
                not 850000 <= action_high <= 1000000
                or action_high < baseline_high + 117000
            ):
                raise ValueError("Board B did not independently see the LINE action")
        elif action_high > baseline_high + 59000:
            raise ValueError("Board B saw a LINE high-time excursion on nonmatch")
        if watch:
            pairs: list[tuple[int, int]] = []
            watch_offset = max(0, line_capture["tpos"] - 128)
            report["watch_offset"] = watch_offset
            for block_index, offset in enumerate(
                range(watch_offset, line_capture["snap"], 16)
            ):
                if block_index % 8 == 0:
                    heartbeat()
                count = min(16, line_capture["snap"] - offset)
                dump = call("B", "v2_capture_dump", offset=offset, count=count)
                entries = dump.get("d", "").split(",")
                if len(entries) != count:
                    raise ValueError("incomplete Board B WATCH snapshot block")
                for entry in entries:
                    columns = entry.split(":")
                    if len(columns) != 2:
                        raise ValueError("malformed Board B WATCH period/high pair")
                    period, high = (int(value) for value in columns)
                    if not 0 < high < period < 1000:
                        raise ValueError("invalid Board B WATCH period/high pair")
                    pairs.append((period, high))
            report["watch_period_high_ticks"] = pairs
            before_high = int(statistics.median(high for _, high in pairs[:128]))
            after_high = int(statistics.median(high for _, high in pairs[-128:]))
            bypass_high = (baseline_capture["hi_mean"] + 2941) // 5882
            action_indices = [
                index
                for index, (_, high) in enumerate(pairs)
                if high >= before_high + 18
            ]
            report["watch_analysis"] = {
                "baseline_high_ticks": before_high,
                "passive_bypass_high_ticks": bypass_high,
                "restored_high_ticks": after_high,
                "action_periods": len(action_indices),
                "action_first": (
                    watch_offset + action_indices[0] if action_indices else -1
                ),
                "action_last": (
                    watch_offset + action_indices[-1] if action_indices else -1
                ),
                "period_outliers": [
                    {
                        "index": watch_offset + index,
                        "period_ticks": period,
                        "high_ticks": high,
                    }
                    for index, (period, high) in enumerate(pairs)
                    if not 240 <= period <= 265
                ],
            }
            if (
                not 100 <= before_high <= 140
                or abs(after_high - bypass_high) > 5
                or not 400 <= len(action_indices) <= 850
                or abs(watch_offset + action_indices[0] - line_capture["tpos"]) > 8
                or action_indices[-1] >= len(pairs) - 128
            ):
                raise ValueError("Board B WATCH did not resolve a bounded duty pulse")
        final = None
        deadline = time.monotonic() + 1.8
        while time.monotonic() < deadline:
            final = call("A", "a_campaign_status")
            if final.get("state") in (3, 4, 5, 6):
                break
            time.sleep(0.06)
        report["campaign_final"] = final
        if (
            final is None
            or final.get("state") != (3 if case == "match" else 6)
            or final.get("error") != (0 if case == "match" else 7)
            or final.get("attempt") != 0
            or final.get("events") != (2 if case == "match" else 0)
            or final.get("trig") != 8
            or final.get("trig_loss") != 0
            or final.get("trig_n", 0) <= 0
            or final.get("rule_samples", 0) <= 0
            or not 70 <= final.get("trig_hi", 0) <= 95
            or not 240 <= final.get("trig_per", 0) <= 260
            or not (900 if case == "match" else 1300)
            <= final.get("trig_mv", 0)
            <= (1100 if case == "match" else 1700)
            or final.get("storage") != "ram"
            or final.get("log_volatile") != 1
            or final.get("log_used") != CONFIG_RECORDS + (4 if case == "match" else 2)
        ):
            raise ValueError("RAM mixed-rule campaign terminal mismatch")
        safe_a(call("A", "query", query="status"))
        heartbeat()
        records = []
        for index in range(final["log_used"]):
            if index % 8 == 0:
                heartbeat()
            records.append(call("A", "a_campaign_log", index=index))
        report["ram_records"] = records
        verify_records(records, case)
        heartbeat()
        after = call("A", "a_flash_status")
        report["flash_after"] = after
        flash_same(before, after)
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve physical failure evidence
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            if watch_active and "B" in sessions:
                try:
                    report["cleanup_b_watch"] = parsed(
                        client.request(sessions["B"], "v2_watch_line_stop"), "B"
                    )
                    watch_active = False
                except Exception as error:  # noqa: BLE001 - attempt other cleanup
                    report["cleanup_b_watch_error"] = str(error)
                    report["passed"] = False
            if "A" in sessions:
                try:
                    report["cleanup_a"] = parsed(
                        client.request(sessions["A"], "stop"), "A"
                    )
                except Exception as error:  # noqa: BLE001 - continue independent cleanup
                    report["cleanup_a_error"] = str(error)
                    report["passed"] = False
            if source_active and "B" in sessions:
                for label, operation, params in (
                    ("cleanup_b_gpu", "gpu_out", {"mode": "z"}),
                    ("cleanup_b_dac_s", "dac_s", {"mode": "off"}),
                    ("cleanup_b_lease", "source_lease", {"lease_ms": 0}),
                ):
                    try:
                        report[label] = parsed(
                            client.request(sessions["B"], operation, **params), "B"
                        )
                    except Exception as error:  # noqa: BLE001 - preserve cleanup failure
                        report[label + "_error"] = str(error)
                        report["passed"] = False
            for device, checker in (("A", safe_a), ("B", safe_b)):
                if device in sessions:
                    try:
                        status = parsed(
                            client.request(sessions[device], "query", query="status"),
                            device,
                        )
                        checker(status)
                        report["final_" + device.lower()] = status
                    except Exception as error:  # noqa: BLE001 - preserve cleanup failure
                        report["final_" + device.lower() + "_error"] = str(error)
                        report["passed"] = False
            if "A" in sessions and "flash_before" in report:
                try:
                    report["flash_final"] = parsed(
                        client.request(sessions["A"], "a_flash_status"), "A"
                    )
                    flash_same(report["flash_before"], report["flash_final"])
                except Exception as error:  # noqa: BLE001 - preserve flash change
                    report["flash_final_error"] = str(error)
                    report["passed"] = False
            client.close()
            report["pico_raw_hex"] = bytes(client.rx).hex()
            report["pico_transmissions"] = client.tx
            if "final_a" not in report or "final_b" not in report:
                try:
                    # A rejected reply can invalidate a Pico session. Closing
                    # USB first invokes STOP; a new session checks both boards.
                    recovery = Client(PORT, timeout_s=5.0)
                    try:
                        recovery.discover()
                        for device, checker in (("A", safe_a), ("B", safe_b)):
                            try:
                                session, _identity = recovery.open(device)
                                if device == "A":
                                    report["recovery_stop_a"] = parsed(
                                        recovery.request(session, "stop"), device
                                    )
                                elif source_active:
                                    for operation, params in (
                                        ("gpu_out", {"mode": "z"}),
                                        ("dac_s", {"mode": "off"}),
                                        ("source_lease", {"lease_ms": 0}),
                                    ):
                                        recovery.request(session, operation, **params)
                                status = parsed(
                                    recovery.request(session, "query", query="status"),
                                    device,
                                )
                                checker(status)
                                report["recovery_final_" + device.lower()] = status
                            except Exception as error:  # noqa: BLE001 - attempt both boards
                                report["recovery_" + device.lower() + "_error"] = (
                                    type(error).__name__ + ": " + str(error)
                                )
                    finally:
                        recovery.close()
                except Exception as error:  # noqa: BLE001 - retain initial failure
                    report["recovery_error"] = type(error).__name__ + ": " + str(error)
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in (
                        "case",
                        "passed",
                        "error",
                        "line_baseline",
                        "line_action_window",
                        "line_transition_watch",
                        "watch_analysis",
                        "campaign_final",
                        "final_a",
                        "final_b",
                    )
                },
                indent=2,
                sort_keys=True,
            )
        )
    return 0 if report["passed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=("match", "reject"))
    parser.add_argument("--watch", action="store_true")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    return run(args.case, args.output, watch=args.watch)


if __name__ == "__main__":
    raise SystemExit(main())
