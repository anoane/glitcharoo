"""Measure bounded Board A LINE duty pulses with Board B TIM2 and ADC."""

import argparse
import json
import time
from pathlib import Path
from typing import Any

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"


def parsed(payload, device):
    if payload.get("device") != device:
        raise ValueError("unexpected UART device")
    fields = uart_line(unwrap_uart(payload))
    if fields.get("kind") != "OK":
        raise ValueError("UART command rejected: " + str(fields))
    return fields


def safe_a(fields):
    required = {
        "armed": 0,
        "out": 0,
        "dac_on": 0,
        "flt": 0,
        "pa9": 1,
        "pa10": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    if any(fields.get(key) != value for key, value in required.items()):
        raise ValueError("Board A not safely off: " + str(fields))


def safe_b(fields):
    required = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "passive": 1,
        "source_lease_active": 0,
    }
    if any(fields.get(key) != value for key, value in required.items()):
        raise ValueError("Board B not passive: " + str(fields))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--period-trigger", action="store_true")
    parser.add_argument("--sixteen-step", action="store_true")
    parser.add_argument("--sixteen-step-high-only", action="store_true")
    parser.add_argument("--eight-axis", action="store_true")
    parser.add_argument("--mixed-rule", action="store_true")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if (
        sum(
            (
                args.period_trigger,
                args.sixteen_step,
                args.sixteen_step_high_only,
                args.eight_axis,
                args.mixed_rule,
            )
        )
        > 1
    ):
        parser.error("select at most one special check")
    sixteen_step = args.sixteen_step or args.sixteen_step_high_only
    pattern_enabled = args.period_trigger or sixteen_step
    pattern_period = args.period_trigger or args.sixteen_step
    pattern_steps = 16 if sixteen_step else 3
    if args.sixteen_step_high_only:
        filename = "physical-sixteen-step-high-only-capture.json"
    elif args.sixteen_step:
        filename = "physical-sixteen-step-pattern-capture.json"
    elif args.mixed_rule:
        filename = "physical-mixed-rule-action-capture.json"
    elif args.eight_axis:
        filename = "physical-eight-axis-shape-capture.json"
    elif args.period_trigger:
        filename = "physical-pattern-action-capture.json"
    else:
        filename = "physical-line-waveform-capture.json"
    output = args.output or Path(__file__).with_name(filename)
    if output.exists():
        raise SystemExit("evidence file already exists: " + str(output))
    ports = [item for item in list_ports.comports() if item.device == PORT]
    if len(ports) != 1 or (
        ports[0].vid,
        ports[0].pid,
        ports[0].serial_number,
    ) != (0x2E8A, 0x000A, "B182FB16D12053F4"):
        raise SystemExit("identified Pico 2 is unavailable")

    report: dict[str, Any] = {
        "kind": "physical_line_waveform_capture",
        "period_trigger": args.period_trigger,
        "sixteen_step": args.sixteen_step,
        "sixteen_step_high_only": args.sixteen_step_high_only,
        "eight_axis": args.eight_axis,
        "mixed_rule": args.mixed_rule,
        "passed": False,
        "operations": [],
    }
    client = Client(PORT, timeout_s=5.0)
    sessions = {}
    source_active = False
    try:
        hello = client.discover()
        report["hello"] = hello
        if (
            hello.get("a_profile") != "weact_stm32g474ceu6_fi_dev"
            or hello.get("b_profile") != "weact_stm32g474ceu6_target_sim_dev"
        ):
            raise ValueError("unexpected Pico profile")
        for device in ("A", "B"):
            session, identity = client.open(device)
            sessions[device] = session
            report["identity_" + device.lower()] = parsed(identity, device)
        if (
            report["identity_a"].get("ext") != "weact_stm32g474ceu6_fi_dev"
            or report["identity_b"].get("ext") != "weact_stm32g474ceu6_target_sim_dev"
        ):
            raise ValueError("unexpected board identity")

        def call(device, operation, **params):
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

        def heartbeat():
            for device in ("A", "B"):
                reply = client.request(sessions[device], "keepalive")
                if reply.get("ok") is not True:
                    raise ValueError("Pico session keepalive failed: " + device)

        safe_a(call("A", "query", query="status"))
        safe_b(call("B", "query", query="status"))
        report["flash_before"] = call("A", "a_flash_status")
        if report["flash_before"].get("status") != 0 or report["flash_before"].get(
            "free", 0
        ) < (60 if args.sixteen_step else 44 if args.sixteen_step_high_only else 40):
            raise ValueError("Board A journal unavailable")
        call("A", "a_campaign_clear")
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
            delay_ms=150,
            width_ms=300,
            interval_ms=0,
            count=1,
            lease_ms=1000,
        )
        safe_a(call("A", "query", query="status"))
        if args.eight_axis:
            call("A", "a_campaign_point", at_ms=100, delta=400, direction="up")
            for field, first in (
                ("baseline_code", 2048),
                ("delta_code", 480),
                ("delay_ms", 150),
                ("width_ms", 300),
                ("interval_ms", 0),
                ("count", 1),
                ("lease_ms", 1000),
            ):
                call(
                    "A",
                    "a_campaign_axis",
                    field=field,
                    first=first,
                    first_direction="up",
                    step=0,
                    step_direction="up",
                    choices=1,
                )
            call(
                "A",
                "a_campaign_axis_point",
                index=1,
                field="at_ms",
                first=100,
                first_direction="up",
                step=0,
                step_direction="up",
                choices=1,
            )
            safe_a(call("A", "query", query="status"))
        if pattern_enabled:
            call(
                "A",
                "a_campaign_trigger_pwm_pattern",
                steps=pattern_steps,
                timeout_ms=900,
            )
            for index in range(pattern_steps):
                if sixteen_step:
                    heartbeat()
                    safe_a(call("A", "query", query="status"))
                call(
                    "A",
                    "a_campaign_trigger_pwm_step",
                    index=index,
                    minimum_ticks=70,
                    maximum_ticks=95,
                )
                if sixteen_step:
                    safe_a(call("A", "query", query="status"))
                if pattern_period:
                    call(
                        "A",
                        "a_campaign_trigger_pwm_period_step",
                        index=index,
                        minimum_period_ticks=240,
                        maximum_period_ticks=260,
                    )
            for index in range(pattern_steps):
                if sixteen_step:
                    heartbeat()
                    safe_a(call("A", "query", query="status"))
                verified = call(
                    "A", "a_campaign_trigger_pwm_step_readback", index=index
                )
                expected = {
                    "index": index,
                    "hi_min": 70,
                    "hi_max": 95,
                    "per_min": 240 if pattern_period else 0,
                    "per_max": 260 if pattern_period else 0,
                }
                if any(verified.get(key) != value for key, value in expected.items()):
                    raise ValueError("PWM trigger step readback mismatch")
            safe_a(call("A", "query", query="status"))
        if args.mixed_rule:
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
                expected = {
                    "index": index,
                    "node_kind": kind,
                    "lo": lo,
                    "hi": hi,
                    "aux_lo": aux_lo,
                    "aux_hi": aux_hi,
                    "age_ms": age_ms,
                }
                verified = call("A", "a_campaign_rule_node_readback", index=index)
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
                    "hash": 3896231542,
                    "valid": 1,
                    "sampled_pwm": 1,
                }.items()
            ):
                raise ValueError("rule summary readback mismatch")
            safe_a(call("A", "query", query="status"))
        call(
            "A",
            "a_campaign_predicate",
            minimum_mv=6500,
            maximum_mv=7000,
            cooldown_ms=0,
            timeout_ms=1000,
        )
        safe_a(call("A", "query", query="status"))
        ready = call("A", "a_campaign_commit")
        if (
            ready.get("ready") != 1
            or ready.get("total") != 1
            or (
                args.eight_axis and (ready.get("axes") != 8 or ready.get("points") != 2)
            )
            or (
                args.mixed_rule
                and (
                    ready.get("trig") != 8
                    or ready.get("rule_nodes") != 3
                    or ready.get("rule_stages") != 1
                )
            )
            or (
                pattern_enabled
                and (
                    ready.get("trig_steps") != pattern_steps
                    or ready.get("trig_period_steps")
                    != (pattern_steps if pattern_period else 0)
                )
            )
        ):
            raise ValueError("Board A campaign not ready")
        safe_a(call("A", "query", query="status"))
        lease = call("B", "source_lease", lease_ms=3000)
        if lease.get("source_lease_active") != 1:
            raise ValueError("Board B source lease rejected")
        source_active = True
        call("B", "gpu_period", period_counts=8059)
        call("B", "gpu_duty", compare_counts=2418)
        call("B", "gpu_out", mode="on")
        if args.mixed_rule:
            call("B", "dac_s", millivolts=1000)
        b_source = call("B", "query", query="status")
        if (
            b_source.get("out") != 1
            or b_source.get("per") != 8059
            or b_source.get("cmp") != 2418
        ):
            raise ValueError("Board B PWM source mismatch")
        safe_a(call("A", "query", query="status"))
        report["run_start"] = call(
            "A", "a_campaign_run_unwired", ack_reduced_protection=1
        )
        report["capture"] = call(
            "B", "v2_capture", source="LINE", selector=900, duration_ms=300
        )
        capture = report["capture"]
        if (
            capture.get("n", 0) < 10000
            or capture.get("snap", 0) < 16
            or any(capture.get(key) != 0 for key in ("miss", "extra", "ovf", "gaps"))
        ):
            raise ValueError("LINE capture incomplete or lossy")
        dump = call("B", "v2_capture_dump", offset=capture["snap"] - 16, count=16)
        pairs = []
        for entry in dump.get("d", "").split(","):
            period, high = entry.split(":")
            pairs.append((int(period), int(high)))
        if len(pairs) != 16 or not all(
            248 <= period <= 256 and (140 if args.eight_axis else 145) <= high <= 170
            for period, high in pairs
        ):
            raise ValueError(
                "raw LINE pulse ticks out of expected window: " + str(pairs)
            )
        report["last_16_period_high_ticks"] = pairs
        scope = call("B", "v2_scope", channel="LINE", samples=8192, sample_time=0)
        if scope.get("n") != 8192 or scope.get("dt_ps", 0) <= 0:
            raise ValueError("LINE scope incomplete")
        raw_scope = call("B", "v2_scope_dump", offset=0, count=32)
        data = raw_scope.get("d", "")
        if len(data) != 96:
            raise ValueError("LINE scope sample count mismatch")
        codes = [int(data[index : index + 3], 16) for index in range(0, 96, 3)]
        report["scope_first_32_codes"] = codes
        if min(codes) >= 1024 or max(codes) <= 1800:
            raise ValueError("LINE scope did not observe both logic levels")
        deadline = time.monotonic() + 2.0
        while time.monotonic() < deadline:
            final = call("A", "a_campaign_status")
            if final.get("state") in (3, 4, 5, 6):
                break
            time.sleep(0.02)
        else:
            raise TimeoutError("Board A campaign did not terminate")
        report["campaign_final"] = final
        if (
            final.get("state") != 4
            or final.get("attempt") != 1
            or final.get("error") != 0
            or final.get("events") != (3 if args.eight_axis else 2)
            or (
                args.mixed_rule
                and (
                    final.get("trig_n", 0) <= 0
                    or not 70 <= final.get("trig_hi", 0) <= 95
                    or not 240 <= final.get("trig_per", 0) <= 260
                    or final.get("trig_loss") != 0
                )
            )
            or (
                pattern_enabled
                and (
                    final.get("trig_n") != pattern_steps
                    or not 70 <= final.get("trig_hi", 0) <= 95
                    or not 240 <= final.get("trig_per", 0) <= 260
                    or final.get("trig_loss") != 0
                )
            )
        ):
            raise ValueError("Board A campaign result mismatch")
        report["flash_after"] = call("A", "a_flash_status")
        if (
            report["flash_after"].get("status") != 0
            or report["flash_after"].get("used", 0) <= report["flash_before"]["used"]
            or (
                sixteen_step
                and report["flash_after"].get("used")
                != report["flash_before"]["used"] + (57 if args.sixteen_step else 41)
            )
        ):
            raise ValueError("Board A campaign journal did not advance")
        report["passed"] = True
    except Exception as error:  # noqa: BLE001 - preserve failure in physical evidence
        report["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if "A" in sessions:
            try:
                report["cleanup_a"] = parsed(client.request(sessions["A"], "stop"), "A")
            except Exception as error:  # noqa: BLE001 - continue independent cleanup
                report["cleanup_a_error"] = str(error)
                report["passed"] = False
        if source_active and "B" in sessions:
            for label, operation, params in (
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
        client.close()
        output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
        print(
            json.dumps(
                {
                    key: report.get(key)
                    for key in (
                        "passed",
                        "error",
                        "capture",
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


if __name__ == "__main__":
    raise SystemExit(main())
