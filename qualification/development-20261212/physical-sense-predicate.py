"""Bounded Board A PWM-IN sweep against a fixed Board B SENSE stimulus."""

import argparse
import json
import time
from pathlib import Path

from board_a_host.live import Client
from board_a_host.protocol import uart_line, unwrap_uart

PORT = "/dev/cu.usbmodem12401"
SERIAL = "B182FB16D12053F4"
CASES = {
    "inside-found": ("inside", 900, 1100, 2, 1, 1),
    "outside-exhaust": ("outside", 900, 1100, 3, 2, 0),
    "at-least-found": ("at_least", 900, 900, 2, 1, 1),
    "at-most-exhaust": ("at_most", 0, 900, 3, 2, 0),
}


def parsed(reply):
    return uart_line(unwrap_uart(reply))


def main():
    from serial.tools.list_ports import comports

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=sorted(CASES))
    args = parser.parse_args()
    mode, low, high, expected_result, expected_attempts, expected_found = CASES[
        args.case
    ]
    expected_mode = {"inside": 1, "outside": 2, "at_least": 3, "at_most": 4}[mode]
    port = next((p for p in comports() if p.device == PORT), None)
    if (
        port is None
        or port.serial_number != SERIAL
        or port.vid != 0x2E8A
        or port.pid != 0x000A
    ):
        raise RuntimeError("identified Pico 2 port is unavailable")

    output = Path(__file__).with_name("physical-sense-" + args.case + ".json")
    report = {
        "case": args.case,
        "port": PORT,
        "pico_serial": SERIAL,
        "observations": [],
        "passed": False,
    }
    client = Client(PORT)
    session_a = None
    session_b = None
    source_active = False
    try:
        hello = client.discover()
        report["hello"] = hello
        if (
            hello.get("a_profile") != "weact_stm32g474ceu6_fi_dev"
            or hello.get("b_profile") != "connected_b_v61"
        ):
            raise RuntimeError("unexpected Pico profile")
        session_a, identity_a = client.open("A")
        session_b, identity_b = client.open("B")
        report["identity_a"] = parsed(identity_a)
        report["identity_b"] = parsed(identity_b)
        if (
            report["identity_a"].get("ext") != "weact_stm32g474ceu6_fi_dev"
            or report["identity_b"].get("ext") != "connected_b_v61"
        ):
            raise RuntimeError("wrong board identity")

        def request(session, op, **params):
            answer = parsed(client.request(session, op, **params))
            report["observations"].append({"op": op, "params": params, "reply": answer})
            if answer.get("kind") != "OK":
                raise RuntimeError("rejected " + op)
            return answer

        safe = request(session_a, "query", query="status")
        b_safe = request(session_b, "query", query="status")
        flash_before = request(session_a, "a_flash_status")
        report["flash_before"] = flash_before
        if (
            any(
                safe.get(k) != v
                for k, v in {
                    "armed": 0,
                    "out": 0,
                    "dac_on": 0,
                    "flt": 0,
                    "pa9": 1,
                    "pa10": 1,
                }.items()
            )
            or b_safe.get("out") != "Z"
            or b_safe.get("source_lease_active") != 0
            or flash_before.get("status") != 0
            or flash_before.get("free", 0) < 21
        ):
            raise RuntimeError("fixture not idle or journal unavailable")

        request(
            session_a,
            "clone_sweep_base_unwired",
            duration_ms=2,
            delta_counts=400,
            direction="up",
            delay_ms=150,
            width_ms=100,
            interval_ms=0,
            count=1,
            lease_ms=400,
            ack_reduced_protection=1,
        )
        predicate = request(
            session_a,
            "clone_sweep_predicate_mode",
            mode=mode,
            sense_min_mv=low,
            sense_max_mv=high,
            cooldown_ms=100,
        )
        if predicate.get("predicate_mode") != expected_mode:
            raise RuntimeError("predicate mode mismatch")
        request(
            session_a,
            "clone_sweep_axis",
            field=1,
            first=400,
            step=800,
            choices=2,
            first_direction="down",
            step_direction="up",
        )
        committed = request(session_a, "clone_sweep_commit")
        if committed.get("committed") != 1 or committed.get("total") != 2:
            raise RuntimeError("sweep did not commit")
        request(session_a, "query", query="status")
        source_active = True
        lease = request(session_b, "source_lease", lease_ms=6000)
        if lease.get("source_lease_active") != 1:
            raise RuntimeError("Board B lease did not start")
        request(session_b, "gpu_period", period_counts=8059)
        request(session_b, "gpu_duty", compare_counts=2418)
        request(session_b, "gpu_out", mode="on")
        request(session_b, "dac_s", millivolts=1000)
        b_live = request(session_b, "query", query="status")
        request(session_a, "query", query="status")
        if b_live.get("out") != 1 or b_live.get("dacs") != 1000:
            raise RuntimeError("Board B stimulus not active")
        guard = client.request(0, "clone_guard")
        report["clone_guard"] = guard
        if guard.get("ok") is not True:
            raise RuntimeError("Pico clone guard rejected")

        started = request(
            session_a, "clone_sweep_run_unwired", ack_reduced_protection=1
        )
        if started.get("active") != 1:
            raise RuntimeError("Board A sweep did not start")
        deadline = time.monotonic() + 3.0
        final = None
        while time.monotonic() < deadline:
            time.sleep(0.03)
            final = request(session_a, "clone_sweep_status")
            if final.get("active") == 0:
                break
        report["sweep_final"] = final
        if (
            final is None
            or final.get("active") != 0
            or final.get("result") != expected_result
            or final.get("attempted") != expected_attempts
            or final.get("found") != expected_found
            or final.get("predicate_mode") != expected_mode
            or final.get("error") != 0
            or final.get("armed") != 0
            or final.get("out") != 0
            or not 900 <= final.get("sense_mv", -1) <= 1100
        ):
            raise RuntimeError("unexpected autonomous sweep result")
        flash_after = request(session_a, "a_flash_status")
        report["flash_after"] = flash_after
        if (
            flash_after.get("used") != flash_before["used"] + 9 + 6 * expected_attempts
            or flash_after.get("status") != 0
        ):
            raise RuntimeError("journal record count mismatch")
        report["passed"] = True
    except Exception as exc:  # noqa: BLE001 - record failure before mandatory cleanup
        report["error"] = type(exc).__name__ + ": " + str(exc)
    finally:
        if session_a is not None:
            try:
                report["cleanup_stop"] = parsed(client.request(session_a, "stop"))
            except Exception as exc:  # noqa: BLE001 - continue independent cleanup
                report["cleanup_a_error"] = str(exc)
                report["passed"] = False
        if source_active and session_b is not None:
            for label, op, params in (
                ("cleanup_gpu", "gpu_out", {"mode": "z"}),
                ("cleanup_dac", "dac_s", {"mode": "off"}),
                ("cleanup_lease", "source_lease", {"lease_ms": 0}),
            ):
                try:
                    report[label] = parsed(client.request(session_b, op, **params))
                except Exception as exc:  # noqa: BLE001 - continue independent cleanup
                    report[label + "_error"] = str(exc)
                    report["passed"] = False
        for label, session in (("final_a", session_a), ("final_b", session_b)):
            if session is not None:
                try:
                    report[label] = parsed(
                        client.request(session, "query", query="status")
                    )
                except Exception as exc:  # noqa: BLE001 - preserve final readback failure
                    report[label + "_error"] = str(exc)
                    report["passed"] = False
        client.close()
        report["pico_raw_hex"] = bytes(client.rx).hex()
        report["pico_transmissions"] = client.tx
        report["passed"] = bool(
            report["passed"]
            and report.get("final_a", {}).get("armed") == 0
            and report.get("final_a", {}).get("out") == 0
            and report.get("final_a", {}).get("dac_on") == 0
            and report.get("final_b", {}).get("out") == "Z"
            and report.get("final_b", {}).get("source_lease_active") == 0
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
                        "sweep_final",
                        "final_a",
                        "final_b",
                    )
                },
                indent=2,
                sort_keys=True,
            )
        )


if __name__ == "__main__":
    main()
