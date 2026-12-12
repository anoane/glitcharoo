"""Capture one bounded Board A TIM3 development shot with Board B WATCH.

Pico 2 carries typed commands. Board B supplies a PWM-IN source and records
LINE at its TIM2 clock. No target MCU, regulator rail, or voltage is driven.
The WATCH change trigger observes Board A's passive-to-baseline handoff; it is
not a shared timestamp for the later TIM3 action schedule.
"""

from __future__ import annotations

import argparse
import hashlib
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
FLASH_FIELDS = ("status", "used", "free", "next_seq")
SHOT = {
    "ack_reduced_protection": 1,
    "baseline_code": 2048,
    "delta_code": 331,
    "delay_us": 351,
    "offset_us": -60,
    "width_us": 198,
    "gap_us": 150,
    "count": 3,
    "lease_ms": 100,
}
PICO_CANDIDATE = Path(__file__).with_name("pico2-us-watch-candidate.uf2")
BOARD_A_CANDIDATE = Path(__file__).with_name(
    "board-a-tim3-urs-ccm-uart-safe-candidate.bin"
)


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
        raise ValueError("Board A not safely off: " + str(fields))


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


def action_runs(
    pairs: list[tuple[int, int]], baseline: int, start: int, direction: str
) -> list[tuple[int, int]]:
    found: list[tuple[int, int]] = []
    active = -1
    for index in range(start, len(pairs)):
        high = pairs[index][1]
        selected = (
            baseline + 11 <= high <= baseline + 35
            if direction == "up"
            else baseline - 35 <= high <= baseline - 11
        )
        if selected:
            if active < 0:
                active = index
        elif active >= 0:
            found.append((active, index))
            active = -1
    if active >= 0:
        found.append((active, len(pairs)))
    merged: list[tuple[int, int]] = []
    for first, last in found:
        if merged and first - merged[-1][1] <= 2:
            merged[-1] = (merged[-1][0], last)
        else:
            merged.append((first, last))
    return [(first, last) for first, last in merged if last - first >= 70]


def analyze_watch(
    pairs: list[tuple[int, int]], tpos: int, direction: str = "up"
) -> dict[str, Any]:
    if direction not in ("up", "down"):
        raise ValueError("unsupported duty direction")
    if len(pairs) != 2048 or not 900 <= tpos <= 1100:
        raise ValueError("WATCH snapshot or handoff position incomplete")
    passive = int(statistics.median(high for _, high in pairs[tpos - 160 : tpos - 32]))
    baseline = int(statistics.median(high for _, high in pairs[tpos + 32 : tpos + 128]))
    runs = action_runs(pairs, baseline, tpos + 128, direction)
    period_prefix = [0]
    for period, high in pairs:
        if period <= 0 or high <= 0 or high >= period or period >= 1000:
            raise ValueError("invalid Board B period/high pair")
        period_prefix.append(period_prefix[-1] + period)

    def elapsed_us(first: int, last: int) -> float:
        return (period_prefix[last] - period_prefix[first]) / 170.0

    pulses = [
        {
            "first": first,
            "last_exclusive": last,
            "periods": last - first,
            "width_us": round(elapsed_us(first, last), 3),
            "start_after_handoff_us": round(elapsed_us(tpos, first), 3),
            "median_high_ticks": int(
                statistics.median(high for _, high in pairs[first:last])
            ),
        }
        for first, last in runs
    ]
    gaps = [
        round(elapsed_us(runs[index][1], runs[index + 1][0]), 3)
        for index in range(len(runs) - 1)
    ]
    tail_start = runs[-1][1] + 16 if runs else len(pairs)
    tail = (
        int(statistics.median(high for _, high in pairs[tail_start:]))
        if tail_start < len(pairs)
        else -1
    )
    outliers = [
        {"index": index, "period_ticks": period, "high_ticks": high}
        for index, (period, high) in enumerate(pairs)
        if not 240 <= period <= 265
    ]
    last_restore = runs[-1][1] if runs else -1
    anomalous_outliers = [
        item
        for item in outliers
        if not (
            abs(item["index"] - tpos) <= 8
            or last_restore - 8 <= item["index"] <= last_restore + 24
        )
    ]
    analysis = {
        "watch_trigger": "passive_to_board_a_baseline_handoff",
        "direction": direction,
        "timer_hz": 170000000,
        "passive_high_ticks": passive,
        "board_a_baseline_high_ticks": baseline,
        "pulse_count": len(pulses),
        "pulses": pulses,
        "gaps_us": gaps,
        "tail_high_ticks": tail,
        "period_outliers": outliers,
        "anomalous_period_outliers": anomalous_outliers,
        "limits": (
            "Pulse widths and gaps are rounded to complete carrier periods. "
            "The WATCH handoff is not Board A TIM3's time origin."
        ),
    }
    if (
        not 65 <= passive <= 90
        or not 110 <= baseline <= 140
        or len(pulses) != 3
        or any(not 183 <= pulse["width_us"] <= 213 for pulse in pulses)
        or any(
            pulse["median_high_ticks"] < baseline + 12
            if direction == "up"
            else pulse["median_high_ticks"] > baseline - 12
            for pulse in pulses
        )
        or any(not 135 <= gap <= 165 for gap in gaps)
        or runs[-1][1] > 2048 - 80
        or not 65 <= tail <= 100
        or len(outliers) > 4
        or anomalous_outliers
    ):
        raise ValueError(
            "Board B did not resolve three bounded LINE pulses: " + str(analysis)
        )
    return analysis


def run(
    output: Path,
    delta_code: int = 331,
    board_a_candidate: Path = BOARD_A_CANDIDATE,
) -> int:
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    if delta_code not in (331, -331):
        raise ValueError("only the two reviewed targetless shot deltas are admitted")
    shot = dict(SHOT)
    shot["delta_code"] = delta_code
    report: dict[str, Any] = {
        "kind": "physical_targetless_tim3_three_pulse_watch",
        "pico_serial": PICO_ID[2],
        "shot_requested": shot,
        "passed": False,
        "operations": [],
        "pico_candidate": {
            "path": str(PICO_CANDIDATE),
            "sha256": (
                hashlib.sha256(PICO_CANDIDATE.read_bytes()).hexdigest()
                if PICO_CANDIDATE.exists()
                else None
            ),
            "attestation": "local candidate only; compare separate picotool install record",
        },
        "board_a_candidate": {
            "path": str(board_a_candidate),
            "sha256": (
                hashlib.sha256(board_a_candidate.read_bytes()).hexdigest()
                if board_a_candidate.exists()
                else None
            ),
            "attestation": "local candidate only; compare separate STLINK full readback",
        },
        "limits": (
            "Board A drives PWM duty on LINE only; Board B supplies PWM-IN and "
            "records LINE at nominal 170 MHz TIM2 resolution. This test has no "
            "target MCU, regulator rail, voltage measurement, or shared TIM3 "
            "time origin. The optional TIM3 development image is not the default build."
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

        def pico_gpio() -> dict[str, Any]:
            observed = client.request(0, "pico_gpio")
            if observed.get("ok") is not True or not isinstance(
                observed.get("line_edges"), int
            ):
                raise ValueError("Pico LINE GPIO diagnostic unavailable")
            return observed

        safe_a(call("A", "query", query="status"))
        safe_b(call("B", "query", query="status"))
        before = call("A", "a_flash_status")
        report["flash_before"] = before
        if before.get("status") != 0:
            raise ValueError("Board A flash journal not clean")
        preflight = call("A", "a_us_status")
        report["a_us_preflight"] = preflight
        if (
            preflight.get("mode") != "tim3_pwm_unwired_dev"
            or preflight.get("active") != 0
        ):
            raise ValueError("Board A TIM3 development mode unavailable or active")
        call("A", "set_period", period_counts=8059)
        safe_a(call("A", "query", query="status"))
        call("A", "set_limits", min_counts=96, max_counts=7963)
        safe_a(call("A", "query", query="status"))
        # PER and LIM invalidate Pico's cached A capability/readback state.
        # Re-probe FI_US? after the final output configuration change.
        idle = call("A", "a_us_status")
        report["a_us_idle"] = idle
        if idle.get("mode") != "tim3_pwm_unwired_dev" or idle.get("active") != 0:
            raise ValueError("Board A TIM3 development mode unavailable or active")

        lease = call("B", "source_lease", lease_ms=3000)
        if lease.get("source_lease_active") != 1:
            raise ValueError("Board B source lease rejected")
        source_active = True
        call("B", "gpu_period", period_counts=8059)
        call("B", "gpu_duty", compare_counts=2418)
        call("B", "gpu_out", mode="on")
        source = call("B", "query", query="status")
        if (
            source.get("out") != 1
            or source.get("per") != 8059
            or source.get("cmp") != 2418
        ):
            raise ValueError("Board B PWM source mismatch")
        baseline_capture = call(
            "B", "v2_capture", source="LINE", selector=900, duration_ms=20
        )
        report["line_passive_baseline"] = baseline_capture
        if (
            any(
                baseline_capture.get(key) != 0
                for key in ("miss", "extra", "ovf", "gaps")
            )
            or baseline_capture.get("n", 0) < 1000
            or not 400000 <= baseline_capture.get("hi_mean", 0) <= 500000
        ):
            raise ValueError("passive LINE baseline incomplete")
        safe_a(call("A", "query", query="status"))
        gpio_before_at = time.monotonic()
        gpio_before = pico_gpio()
        report["pico_gpio_before"] = gpio_before
        watch_started = call(
            "B", "v2_watch_line_start", selector=900, trigger_ns=90, timeout_ms=1000
        )
        report["b_watch_started"] = watch_started
        if watch_started.get("watch") != 1:
            raise ValueError("Board B WATCH not armed")
        watch_active = True
        started = call("A", "a_us_run_unwired", **shot)
        report["a_us_start"] = started
        started_live = (
            started.get("active") == 1
            and started.get("terminal") == 0
            and started.get("armed") == 1
            and started.get("out") == 1
            and started.get("unwired") == 1
        )
        started_done = (
            started.get("active") == 0
            and started.get("terminal") == 1
            and started.get("applied") == 6
            and started.get("armed") == 0
            and started.get("out") == 0
            and started.get("unwired") == 0
        )
        if started.get("mode") != "tim3_pwm_unwired_dev" or not (
            started_live or started_done
        ):
            raise ValueError("Board A TIM3 shot start mismatch")
        deadline = time.monotonic() + 0.3
        final = started
        while final.get("active") == 1 and time.monotonic() < deadline:
            time.sleep(0.005)
            final = call("A", "a_us_status")
        report["a_us_final"] = final
        if (
            final.get("active") != 0
            or final.get("terminal") != 1
            or final.get("applied") != 6
            or final.get("armed") != 0
            or final.get("out") != 0
            or final.get("unwired") != 0
        ):
            raise ValueError("Board A TIM3 shot did not finish safely")
        gpio_after_at = time.monotonic()
        gpio_after = pico_gpio()
        report["pico_gpio_after"] = gpio_after
        before_edges = gpio_before["line_edges"]
        after_edges = gpio_after["line_edges"]
        report["pico_gpio_line_delta"] = {
            "edges_mod32": (after_edges - before_edges) & 0xFFFFFFFF,
            "wrapped": after_edges < before_edges,
            "host_elapsed_ms": round(1000 * (gpio_after_at - gpio_before_at), 3),
            "qualification": "coarse GPIO IRQ diagnostic; missed edges possible",
        }
        time.sleep(0.005)
        watch = call("B", "v2_watch_line_finish")
        watch_active = False
        report["b_watch"] = watch
        if (
            any(watch.get(key) != 0 for key in ("miss", "extra", "ovf", "gaps"))
            or watch.get("snap") != 2048
            or not 900 <= watch.get("tpos", -1) <= 1100
            or watch.get("n", 0) < 3000
        ):
            raise ValueError("Board B WATCH snapshot incomplete")
        off = call("B", "source_lease", lease_ms=0)
        report["b_source_off"] = off
        source_active = False
        if off.get("source_lease_active") != 0:
            raise ValueError("Board B source did not stop")
        pairs: list[tuple[int, int]] = []
        for offset in range(0, 2048, 16):
            if offset % 128 == 0:
                heartbeat()
            dump = call("B", "v2_capture_dump", offset=offset, count=16)
            entries = dump.get("d", "").split(",")
            if len(entries) != 16:
                raise ValueError("incomplete Board B WATCH DUMP")
            for entry in entries:
                columns = entry.split(":")
                if len(columns) != 2:
                    raise ValueError("malformed Board B WATCH DUMP pair")
                pairs.append((int(columns[0]), int(columns[1])))
        report["b_watch_pairs"] = pairs
        report["b_watch_analysis"] = analyze_watch(
            pairs, watch["tpos"], "up" if delta_code > 0 else "down"
        )
        heartbeat()
        safe_a(call("A", "query", query="status"))
        safe_b(call("B", "query", query="status"))
        after = call("A", "a_flash_status")
        report["flash_after"] = after
        flash_same(before, after)
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve physical failure evidence
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            if "A" in sessions:
                try:
                    report["cleanup_a"] = parsed(
                        client.request(sessions["A"], "stop"), "A"
                    )
                except Exception as error:  # noqa: BLE001 - continue independent cleanup
                    report["cleanup_a_error"] = str(error)
                    report["passed"] = False
            if watch_active and "B" in sessions:
                try:
                    report["cleanup_b_watch"] = parsed(
                        client.request(sessions["B"], "v2_watch_line_stop"), "B"
                    )
                except Exception as error:  # noqa: BLE001 - continue independent cleanup
                    report["cleanup_b_watch_error"] = str(error)
                    report["passed"] = False
            if source_active and "B" in sessions:
                try:
                    report["cleanup_b_source"] = parsed(
                        client.request(sessions["B"], "source_lease", lease_ms=0), "B"
                    )
                except Exception as error:  # noqa: BLE001 - preserve cleanup failure
                    report["cleanup_b_source_error"] = str(error)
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
                    final_flash = parsed(
                        client.request(sessions["A"], "a_flash_status"), "A"
                    )
                    flash_same(report["flash_before"], final_flash)
                    report["flash_final"] = final_flash
                except Exception as error:  # noqa: BLE001 - preserve flash change
                    report["flash_final_error"] = str(error)
                    report["passed"] = False
            client.close()
            report["pico_raw_hex"] = bytes(client.rx).hex()
            report["pico_transmissions"] = client.tx
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in (
                        "passed",
                        "error",
                        "a_us_final",
                        "b_watch",
                        "b_watch_analysis",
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
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--delta-code", type=int, choices=(-331, 331), default=331)
    parser.add_argument("--board-a-candidate", type=Path, default=BOARD_A_CANDIDATE)
    args = parser.parse_args()
    return run(
        args.output,
        delta_code=args.delta_code,
        board_a_candidate=args.board_a_candidate,
    )


if __name__ == "__main__":
    raise SystemExit(main())
