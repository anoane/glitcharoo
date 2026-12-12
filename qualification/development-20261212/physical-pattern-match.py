"""Bounded Board A pattern-trigger checks using the Board B PWM source."""

import argparse
import json
import time
from pathlib import Path

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"  # Pico 2 serial B182FB16D12053F4 only
B_PROFILE = "weact_stm32g474ceu6_target_sim_dev"
CASES = {
    "one-step": (1, 1, 2046, True, None, B_PROFILE),
    "eight-step": (8, 70, 95, True, None, B_PROFILE),
    "reject": (3, 130, 150, False, None, B_PROFILE),
    "high-only-new": (
        3,
        70,
        95,
        True,
        None,
        B_PROFILE,
    ),
    "period-match": (
        3,
        70,
        95,
        True,
        (240, 260),
        B_PROFILE,
    ),
    "period-reject": (
        3,
        70,
        95,
        False,
        (300, 320),
        B_PROFILE,
    ),
}


def parsed(reply):
    return uart_line(unwrap_uart(reply))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--case", choices=sorted(CASES), default="one-step")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    steps, min_ticks, max_ticks, expect_match, period_bounds, b_profile = CASES[
        args.case
    ]
    output = args.output or Path(__file__).with_name(
        "physical-pattern-" + args.case + ".json"
    )
    if output.exists():
        raise SystemExit("evidence file already exists: " + str(output))
    ports = [item for item in list_ports.comports() if item.device == PORT]
    if len(ports) != 1 or (
        ports[0].vid,
        ports[0].pid,
        ports[0].serial_number,
    ) != (0x2E8A, 0x000A, "B182FB16D12053F4"):
        raise SystemExit("identified Pico 2 is unavailable")
    report = {"port": PORT, "case": args.case, "observations": [], "passed": False}
    client = Client(PORT, timeout_s=2.5)
    session_a = None
    session_b = None
    source_active = False
    try:
        hello = client.discover()
        report["hello"] = hello
        if (
            hello.get("a_profile") != "weact_stm32g474ceu6_fi_dev"
            or hello.get("b_profile") != b_profile
            or hello.get("b_identity_tokens")
            != "fw=tester ver=3 ext=" + b_profile + " profile=dual_mode acq=1"
        ):
            raise RuntimeError("unexpected Pico profile")
        session_a, identity_a = client.open("A")
        session_b, identity_b = client.open("B")
        report["identity_a"] = parsed(identity_a)
        report["identity_b"] = parsed(identity_b)
        if report["identity_a"].get("ext") != "weact_stm32g474ceu6_fi_dev":
            raise RuntimeError("wrong Board A")
        if report["identity_b"].get("ext") != b_profile:
            raise RuntimeError("wrong Board B")

        def request(session, op, **params):
            answer = parsed(client.request(session, op, **params))
            report["observations"].append({"op": op, "params": params, "reply": answer})
            if answer.get("kind") != "OK":
                raise RuntimeError("rejected " + op)
            return answer

        safe = request(session_a, "query", query="status")
        before_b = request(session_b, "query", query="status")
        if any(
            safe.get(k) != v
            for k, v in {"armed": 0, "out": 0, "dac_on": 0, "flt": 0}.items()
        ):
            raise RuntimeError("Board A not safe at start")
        if before_b.get("out") != "Z" or before_b.get("source_lease_active") != 0:
            raise RuntimeError("Board B source active at start")

        request(
            session_a,
            "a_campaign_plan",
            baseline_mv=1500,
            delta_mv=100,
            direction="up",
            delay_ms=0,
            width_ms=1,
            interval_ms=0,
            count=1,
            lease_ms=1000,
        )
        request(
            session_a, "a_campaign_trigger_pwm_pattern", steps=steps, timeout_ms=900
        )
        for index in range(steps):
            request(
                session_a,
                "a_campaign_trigger_pwm_step",
                index=index,
                minimum_ticks=min_ticks,
                maximum_ticks=max_ticks,
            )
            if period_bounds is not None:
                request(
                    session_a,
                    "a_campaign_trigger_pwm_period_step",
                    index=index,
                    minimum_period_ticks=period_bounds[0],
                    maximum_period_ticks=period_bounds[1],
                )
        for index in range(steps):
            verified = request(
                session_a, "a_campaign_trigger_pwm_step_readback", index=index
            )
            expected = {
                "index": index,
                "hi_min": min_ticks,
                "hi_max": max_ticks,
                "per_min": 0 if period_bounds is None else period_bounds[0],
                "per_max": 0 if period_bounds is None else period_bounds[1],
            }
            if any(verified.get(key) != value for key, value in expected.items()):
                raise RuntimeError("PWM trigger step readback mismatch")
        request(
            session_a,
            "a_campaign_predicate",
            minimum_mv=6500,
            maximum_mv=7000,
            cooldown_ms=0,
            timeout_ms=1000,
        )
        ready = request(session_a, "a_campaign_commit")
        if (
            ready.get("ready") != 1
            or ready.get("trig_steps") != steps
            or (period_bounds is not None and ready.get("trig_period_steps") != steps)
        ):
            raise RuntimeError("Board A pattern not ready")
        request(session_a, "query", query="status")

        lease = request(session_b, "source_lease", lease_ms=2500)
        if lease.get("source_lease_active") != 1:
            raise RuntimeError("Board B lease did not start")
        source_active = True
        request(session_b, "gpu_period", period_counts=8059)
        request(session_b, "gpu_duty", compare_counts=2418)
        request(session_b, "gpu_out", mode="on")
        source = request(session_b, "query", query="status")
        if (
            source.get("out") != 1
            or source.get("level") != "P"
            or source.get("per") != 8059
            or source.get("cmp") != 2418
        ):
            raise RuntimeError("Board B PWM source not active")
        request(session_a, "query", query="status")
        started = request(session_a, "a_campaign_run_unwired", ack_reduced_protection=1)
        report["run_start"] = started

        deadline = time.monotonic() + 1.8
        final = None
        while time.monotonic() < deadline:
            time.sleep(0.06)
            final = request(session_a, "a_campaign_status")
            if final.get("state") in (3, 4, 5, 6):
                break
        if final is None or final.get("state") not in (3, 4, 5, 6):
            raise RuntimeError("Board A campaign failed to terminate")
        report["campaign_final"] = final
        if expect_match:
            if (
                final.get("state") != 4
                or final.get("error") != 0
                or final.get("trig_n") != steps
                or final.get("events", 0) <= 0
            ):
                raise RuntimeError("PWM pattern did not trigger an action")
        elif (
            final.get("state") != 6
            or final.get("error") != 7
            or final.get("attempt") != 0
            or final.get("events") != 0
            or final.get("trig_n", 0) <= 0
            or (
                period_bounds is None
                and min_ticks <= final.get("trig_hi", 0) <= max_ticks
            )
            or (
                period_bounds is not None
                and period_bounds[0] <= final.get("trig_per", 0) <= period_bounds[1]
            )
        ):
            raise RuntimeError("nonmatching PWM pattern caused an action")
        report["passed"] = True
    except Exception as exc:  # noqa: BLE001 - record failure before mandatory cleanup
        report["error"] = type(exc).__name__ + ": " + str(exc)
    finally:
        if session_a is not None:
            try:
                answer = parsed(client.request(session_a, "a_campaign_status"))
                report["cleanup_campaign"] = answer
                if answer.get("state") in (1, 2):
                    report["cleanup_cancel"] = parsed(
                        client.request(session_a, "a_campaign_cancel")
                    )
            except Exception as exc:  # noqa: BLE001 - continue independent cleanup
                report["cleanup_a_error"] = str(exc)
        if source_active and session_b is not None:
            try:
                report["cleanup_source"] = parsed(
                    client.request(session_b, "source_lease", lease_ms=0)
                )
            except Exception as exc:  # noqa: BLE001 - preserve cleanup failure
                report["cleanup_b_error"] = str(exc)
                report["passed"] = False
        if session_a is not None:
            try:
                report["final_a"] = parsed(
                    client.request(session_a, "query", query="status")
                )
            except Exception as exc:  # noqa: BLE001 - preserve final readback failure
                report["final_a_error"] = str(exc)
                report["passed"] = False
        if session_b is not None:
            try:
                report["final_b"] = parsed(
                    client.request(session_b, "query", query="status")
                )
            except Exception as exc:  # noqa: BLE001 - preserve final readback failure
                report["final_b_error"] = str(exc)
                report["passed"] = False
        final_a = report.get("final_a", {})
        final_b = report.get("final_b", {})
        if any(
            final_a.get(key) != value
            for key, value in {
                "armed": 0,
                "out": 0,
                "dac_on": 0,
                "flt": 0,
                "pa9": 1,
                "pa10": 1,
                "prot_state": 1,
                "unwired": 0,
            }.items()
        ) or any(
            final_b.get(key) != value
            for key, value in {
                "out": "Z",
                "dacs": "-1",
                "dacg": "-1",
                "passive": 1,
                "source_lease_active": 0,
            }.items()
        ):
            report["final_safe_error"] = (
                "Board A or Board B did not return to safe state"
            )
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
                        "campaign_final",
                        "final_a",
                        "final_b",
                    )
                },
                indent=2,
                sort_keys=True,
            )
        )
        raise SystemExit(0 if report["passed"] else 1)


if __name__ == "__main__":
    main()
