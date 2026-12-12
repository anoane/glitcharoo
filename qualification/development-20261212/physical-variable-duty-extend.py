"""Compare Board A's variable-duty identity and positive-extension modes.

This targetless run uses the identified Pico 2 and Board B stimulus/probes.
It observes aggregate GPU/LINE duty and paired edge delays. The programmed
HRTIM extension is not a calibrated regulator-voltage change or a per-cycle
guarantee under arbitrary later PWM-IN waveforms.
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
EXTEND_COUNTS = 400
HRTIM_HZ = 170_000_000 * 32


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
        span = falling_reference["hi_max"] - falling_reference["hi_min"]
        lower = falling_reference["per_min"] - span - 18_000
        upper = falling_reference["per_max"] + span + 18_000
        if (
            span <= 0
            or not lower <= period_min <= period_mean <= period_max <= upper
            or abs(period_mean - falling_reference["per_mean"]) > 15_000
        ):
            raise ValueError(label + " falling-edge periods outside PWM envelope")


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
        "kind": "physical_variable_duty_positive_extension",
        "passed": False,
        "pico_serial": PICO_ID[2],
        "extend_counts": EXTEND_COUNTS,
        "expected_extension_ps": (EXTEND_COUNTS * 1_000_000_000_000 + HRTIM_HZ // 2)
        // HRTIM_HZ,
        "operations": [],
        "limits": (
            "Separate 100/150 ms captures compare two Board A modes on a "
            "targetless Board B PWM source. They do not prove every carrier "
            "cycle, a target rail response, voltage mapping, watchdog reset, "
            "or live PWM-IN envelope enforcement."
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
        lease = call("B", "source_lease", lease_ms=10000)
        if lease.get("source_lease_active") != 1:
            raise ValueError("Board B source lease failed")
        call("B", "gpu_period", period_counts=8059)
        call("B", "gpu_duty", compare_counts=2418)
        call("B", "gpu_out", mode="on")
        source = call("B", "query", query="status")
        if (
            source.get("out") != 1
            or source.get("drive") != 1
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
            cycles=3000,
        )
        if modulation.get("mod") != "SQR":
            raise ValueError("Board B duty modulation rejected")
        report["modulation"] = modulation
        gpu = call("B", "v2_capture", source="GPU", selector=900, duration_ms=150)
        capture_ok(gpu, "GPU", 150)
        if (
            gpu.get("hi_max", 0) - gpu.get("hi_min", 0) < 120_000
            or gpu.get("hi_sd", 0) < 60_000
        ):
            raise ValueError("Board B input did not vary duty enough")
        report["gpu_capture"] = gpu

        def require_source() -> None:
            live = call("B", "query", query="status")
            if (
                live.get("out") != 1
                or live.get("mod") != 8
                or live.get("source_lease_active") != 1
            ):
                raise ValueError("Board B variable-duty source is not live")

        cases: list[dict[str, Any]] = []
        for mode, operation, extra in (
            ("identity", "clone_follow_unwired", {}),
            ("extend", "clone_follow_extend_unwired", {"extend_counts": EXTEND_COUNTS}),
        ):
            safe_a(call("A", "query", query="status"))
            require_source()
            started = call(
                "A",
                operation,
                capture_ms=3,
                period_min_ticks=248,
                period_max_ticks=256,
                high_min_ticks=50,
                high_max_ticks=140,
                lease_ms=1500,
                ack_reduced_protection=1,
                **extra,
            )
            expected_mode = "pwm_in_variable_duty_" + mode
            expected_counts = 0 if mode == "identity" else EXTEND_COUNTS
            if (
                started.get("mode") != expected_mode
                or started.get("extend_counts") != expected_counts
                or started.get("active") != 1
                or started.get("out") != 1
                or started.get("loss") != 0
                or started.get("input_hi_max", 0) - started.get("input_hi_min", 0) < 15
            ):
                raise ValueError("Board A " + mode + " follower did not start")
            item: dict[str, Any] = {"mode": mode, "start": started, "delays": {}}
            for edge in ("R", "F"):
                require_source()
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
                    mode + " GPU-to-LINE " + edge,
                    100,
                    gpu if edge == "F" else None,
                )
                if (
                    not 0
                    <= delay.get("dly_min", -1)
                    <= delay.get("dly_mean", -1)
                    <= delay.get("dly_max", -1)
                    <= 500_000
                ):
                    raise ValueError(mode + " edge delay outside bound")
                item["delays"][edge] = delay
            require_source()
            line = call("B", "v2_capture", source="LINE", selector=900, duration_ms=150)
            capture_ok(line, mode + " LINE", 150)
            if line.get("hi_max", 0) - line.get("hi_min", 0) < 120_000:
                raise ValueError(mode + " LINE did not follow variable duty")
            item["line_capture"] = line
            active = call("A", "clone_follow_status")
            if (
                active.get("active") != 1
                or active.get("out") != 1
                or active.get("loss") != 0
                or active.get("extend_counts") != expected_counts
                or active.get("source_edges", 0) < 1000
                or active.get("lease_left_ms", 0) == 0
            ):
                raise ValueError(mode + " follower ended during capture")
            item["active"] = active
            item["stop"] = call("A", "stop")
            stopped = call("A", "clone_follow_status")
            if (
                stopped.get("active") != 0
                or stopped.get("armed") != 0
                or stopped.get("out") != 0
                or stopped.get("unwired") != 0
                or stopped.get("cause") != 1
                or stopped.get("extend_counts") != expected_counts
            ):
                raise ValueError(mode + " follower did not stop")
            item["stopped"] = stopped
            safe_a(call("A", "query", query="status"))
            cases.append(item)
        report["cases"] = cases

        identity, extended = cases
        identity_r = identity["delays"]["R"]["dly_mean"]
        identity_f = identity["delays"]["F"]["dly_mean"]
        extended_r = extended["delays"]["R"]["dly_mean"]
        extended_f = extended["delays"]["F"]["dly_mean"]
        expected = report["expected_extension_ps"]
        observed_f = extended_f - identity_f
        observed_r = extended_r - identity_r
        report["comparison"] = {
            "expected_extension_ps": expected,
            "falling_mean_delta_ps": observed_f,
            "rising_mean_delta_ps": observed_r,
            "identity_high_bias_ps": identity_f - identity_r,
            "extended_high_bias_ps": extended_f - extended_r,
            "line_high_min_delta_ps": (
                extended["line_capture"]["hi_min"] - identity["line_capture"]["hi_min"]
            ),
            "line_high_max_delta_ps": (
                extended["line_capture"]["hi_max"] - identity["line_capture"]["hi_max"]
            ),
        }
        if (
            abs(observed_f - expected) > 25_000
            or abs(observed_r) > 25_000
            or not 20_000 <= report["comparison"]["line_high_min_delta_ps"] <= 130_000
            or not 20_000 <= report["comparison"]["line_high_max_delta_ps"] <= 130_000
        ):
            raise ValueError("positive extension did not match physical edge captures")
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve physical failure evidence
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
                except Exception as error:  # noqa: BLE001 - preserve safe readback failure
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
                    for key in ("passed", "error", "comparison", "final_a", "final_b")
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
