"""Qualify bounded variable-duty PWM-IN to LINE identity following.

This targetless script uses only the identified Pico 2, Board A and Board B.
Board B supplies a repeating duty change and measures GPU/LINE edges with its
170 MHz timer. It checks aggregate duty following and paired edge delay; it
does not prove every individual carrier cycle or a target rail response.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
A_PROFILE = "weact_stm32g474ceu6_fi_dev"
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
LOSS_FIELDS = ("miss", "extra", "ovf", "gaps")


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


def capture_ok(
    fields: dict[str, Any],
    label: str,
    duration_ms: int,
    falling_reference: dict[str, Any] | None = None,
) -> None:
    if (
        fields.get("n", 0) < duration_ms * 300
        or fields.get("snap", 0) < 64
        or any(fields.get(key) != 0 for key in LOSS_FIELDS)
    ):
        raise ValueError(label + " capture incomplete or lossy")

    period_min = fields.get("per_min", 0)
    period_mean = fields.get("per_mean", 0)
    period_max = fields.get("per_max", 0)
    if falling_reference is None:
        if not 1_400_000 <= period_min <= period_mean <= period_max <= 1_600_000:
            raise ValueError(label + " capture off carrier")
    else:
        # A falling-to-falling interval is one carrier period plus the change
        # in high time between adjacent pulses. At each modulation boundary it
        # can therefore be shorter/longer than a rising-edge carrier period.
        high_span = falling_reference["hi_max"] - falling_reference["hi_min"]
        margin_ps = 18_000  # Slightly more than three 170 MHz timer ticks.
        lower = falling_reference["per_min"] - high_span - margin_ps
        upper = falling_reference["per_max"] + high_span + margin_ps
        if (
            high_span <= 0
            or not lower <= period_min <= period_mean <= period_max <= upper
            or abs(period_mean - falling_reference["per_mean"]) > 15_000
        ):
            raise ValueError(label + " falling-edge periods outside PWM envelope")


def raw_pairs(fields: dict[str, Any], label: str) -> list[tuple[int, int]]:
    pairs = []
    for entry in fields.get("d", "").split(","):
        columns = entry.split(":")
        if len(columns) != 2:
            raise ValueError(label + " malformed raw capture")
        period, high = (int(value) for value in columns)
        pairs.append((period, high))
    if len(pairs) != 16 or any(
        not 238 <= period <= 272 or not 10 <= high < period - 10
        for period, high in pairs
    ):
        raise ValueError(label + " raw TIM2 ticks out of range")
    return pairs


def run(output: Path) -> int:
    if output.exists():
        raise ValueError("evidence file already exists: " + str(output))
    ports = [port for port in list_ports.comports() if port.device == PORT]
    if (
        len(ports) != 1
        or (ports[0].vid, ports[0].pid, ports[0].serial_number) != PICO_ID
    ):
        raise ValueError("identified Pico 2 is unavailable")

    report: dict[str, Any] = {
        "kind": "physical_variable_duty_identity_follower",
        "passed": False,
        "pico_serial": PICO_ID[2],
        "operations": [],
        "limits": (
            "Board B supplies a simulated variable-duty PWM input and captures "
            "GPU/LINE edges with a 170 MHz TIM2; sequential aggregate captures "
            "and paired edge delays do not prove every cycle is identical, and "
            "no target rail or MCU outcome is measured"
        ),
    }
    client = Client(PORT, timeout_s=5.0)
    sessions: dict[str, Any] = {}
    b_source_started = False
    try:
        hello = client.discover()
        report["hello"] = hello
        if hello.get("a_profile") != A_PROFILE or hello.get("b_profile") != B_PROFILE:
            raise ValueError("unexpected Pico profile")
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

        safe_a(call("A", "query", query="status"))
        safe_b(call("B", "query", query="status"))
        before = call("A", "a_flash_status")
        report["flash_before"] = before
        if before.get("status") != 0:
            raise ValueError("Board A journal status is not clean")

        b_source_started = True
        lease = call("B", "source_lease", lease_ms=5000)
        if lease.get("source_lease_active") != 1:
            raise ValueError("Board B finite source lease failed")
        call("B", "gpu_period", period_counts=8059)
        call("B", "gpu_duty", compare_counts=2418)
        call("B", "gpu_out", mode="on")
        source = call("B", "query", query="status")
        if (
            source.get("out") != 1
            or source.get("drive") != 1
            or source.get("per") != 8059
            or source.get("cmp") != 2418
            or source.get("source_lease_active") != 1
        ):
            raise ValueError("Board B PWM source is not active")

        modulation = call(
            "B",
            "gpu_mod",
            shape="sqr",
            low_counts=1800,
            high_counts=3200,
            period_ms=2,
            cycles=1000,
        )
        report["modulation"] = modulation
        if modulation.get("mod") != "SQR":
            raise ValueError("Board B variable duty modulation rejected")

        captures = []

        def capture_source(source_name: str) -> None:
            capture = call(
                "B", "v2_capture", source=source_name, selector=900, duration_ms=150
            )
            capture_ok(capture, source_name, 150)
            if (
                not 100_000
                <= capture.get("hi_min", 0)
                < capture.get("hi_max", 0)
                <= 1_300_000
                or capture["hi_max"] - capture["hi_min"] < 120_000
                or capture.get("hi_sd", 0) < 60_000
            ):
                raise ValueError(source_name + " did not vary duty enough")
            item: dict[str, Any] = {"source": source_name, "summary": capture}
            captures.append(item)

        def sample_capture_windows(item: dict[str, Any]) -> None:
            source_name = item["source"]
            snap = item["summary"]["snap"]
            offsets = (0, snap // 2 - 8, snap - 16)
            windows = []
            highs: list[int] = []
            for offset in offsets:
                dump = call("B", "v2_capture_dump", offset=offset, count=16)
                pairs = raw_pairs(dump, source_name)
                windows.append({"offset": offset, "period_high_ticks": pairs})
                highs.extend(high for _, high in pairs)
            ordered = sorted(highs)
            low_quartile = ordered[len(ordered) // 4]
            high_quartile = ordered[3 * len(ordered) // 4]
            if high_quartile - low_quartile < 15:
                raise ValueError(
                    source_name + " did not show two separated high-time levels"
                )
            item["raw_windows"] = windows
            item["high_tick_quartiles"] = [low_quartile, high_quartile]

        # Pico admits a GPU capture only before A starts. It admits LINE and
        # guarded GPU-to-LINE R/F delay captures while A is active.
        capture_source("GPU")
        sample_capture_windows(captures[0])
        source = call("B", "query", query="status")
        if (
            source.get("out") != 1
            or source.get("mod") != 8
            or source.get("source_lease_active") != 1
        ):
            raise ValueError("Board B modulation ended before follower preflight")
        safe_a(call("A", "query", query="status"))
        started = call(
            "A",
            "clone_follow_unwired",
            capture_ms=3,
            period_min_ticks=248,
            period_max_ticks=256,
            high_min_ticks=50,
            high_max_ticks=140,
            lease_ms=2000,
            ack_reduced_protection=1,
        )
        report["follower_start"] = started
        if (
            started.get("active") != 1
            or started.get("out") != 1
            or started.get("loss") != 0
        ):
            raise ValueError("Board A identity follower did not start")
        if started.get("input_hi_max", 0) - started.get("input_hi_min", 0) < 15:
            raise ValueError("Board A preflight did not admit variable PWM-IN duty")
        active = call("A", "clone_follow_status")
        report["follower_initial"] = active
        if (
            active.get("active") != 1
            or active.get("out") != 1
            or active.get("loss") != 0
        ):
            raise ValueError("Board A identity follower not active")
        call("B", "query", query="status")
        delays = []
        for edge in ("R", "F"):
            call("B", "query", query="status")
            delay = call(
                "B",
                "v2_delay",
                reference="GPU",
                signal="LINE",
                edge=edge,
                selector=900,
                duration_ms=100,
            )
            capture_ok(
                delay,
                "GPU-to-LINE " + edge + " edge",
                100,
                falling_reference=captures[0]["summary"] if edge == "F" else None,
            )
            if (
                not 0
                <= delay.get("dly_min", -1)
                <= delay.get("dly_mean", -1)
                <= delay.get("dly_max", -1)
                <= 500_000
            ):
                raise ValueError("GPU-to-LINE " + edge + " edge delay outside bound")
            delays.append({"edge": edge, "summary": delay})
        report["edge_delays"] = delays
        call("B", "query", query="status")
        capture_source("LINE")
        report["captures"] = captures
        gpu = captures[0]["summary"]
        line = captures[1]["summary"]
        if (
            abs(gpu["per_mean"] - line["per_mean"]) > 15_000
            or abs(gpu["hi_min"] - line["hi_min"]) > 150_000
            or abs(gpu["hi_max"] - line["hi_max"]) > 150_000
        ):
            raise ValueError("LINE duty distribution does not follow GPU stimulus")
        active = call("A", "clone_follow_status")
        report["follower_final_active"] = active
        if (
            active.get("active") != 1
            or active.get("out") != 1
            or active.get("loss") != 0
        ):
            raise ValueError("Board A follower ended or lost input during capture")
        report["explicit_stop"] = call("A", "stop")
        stopped = call("A", "clone_follow_status")
        report["follower_stopped"] = stopped
        if any(
            stopped.get(key) != value
            for key, value in {
                "active": 0,
                "armed": 0,
                "out": 0,
                "unwired": 0,
                "loss": 0,
                "lease_left_ms": 0,
                "cause": 1,
            }.items()
        ):
            raise ValueError("Board A follower did not stop by explicit command")
        safe_a(call("A", "query", query="status"))
        sample_capture_windows(captures[1])
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - retain physical failure evidence
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if "A" in sessions:
            try:
                report["cleanup_a"] = parsed(client.request(sessions["A"], "stop"), "A")
            except Exception as error:  # noqa: BLE001 - continue independent cleanup
                report["cleanup_a_error"] = str(error)
                report["passed"] = False
        if b_source_started and "B" in sessions:
            for label, operation, params in (
                ("cleanup_b_mod", "gpu_mod", {"shape": "off"}),
                ("cleanup_b_gpu", "gpu_out", {"mode": "z"}),
                ("cleanup_b_lease", "source_lease", {"lease_ms": 0}),
            ):
                try:
                    report[label] = parsed(
                        client.request(sessions["B"], operation, **params), "B"
                    )
                except Exception as error:  # noqa: BLE001 - continue independent cleanup
                    report[label + "_error"] = str(error)
                    report["passed"] = False
        for device, checker in (("A", safe_a), ("B", safe_b)):
            if device in sessions:
                try:
                    fields = parsed(
                        client.request(sessions[device], "query", query="status"),
                        device,
                    )
                    checker(fields)
                    report["final_" + device.lower()] = fields
                except Exception as error:  # noqa: BLE001 - preserve missing safe readback
                    report["final_" + device.lower() + "_error"] = str(error)
                    report["passed"] = False
        if "A" in sessions:
            try:
                after = parsed(client.request(sessions["A"], "a_flash_status"), "A")
                report["flash_after"] = after
                prior = report.get("flash_before")
                if prior is None or any(
                    after.get(key) != prior.get(key)
                    for key in ("status", "used", "free", "next_seq")
                ):
                    raise ValueError("Board A journal changed during follower test")
            except Exception as error:  # noqa: BLE001 - preserve journal evidence
                report["flash_after_error"] = str(error)
                report["passed"] = False
        client.close()
        report["pico_raw_hex"] = bytes(client.rx).hex()
        report["pico_transmissions"] = client.tx
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in ("passed", "error", "final_a", "final_b", "flash_after")
                },
                indent=2,
                sort_keys=True,
            )
        )
    return 0 if report["passed"] else 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    return run(args.output)


if __name__ == "__main__":
    raise SystemExit(main())
