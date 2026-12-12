"""Run one bounded Board A two-candidate search against Board B's SENSE emulator.

This is a development fixture for the existing WeAct STM32G474CEU6 boards and
Pico 2. It drives Board A LINE only through the installed Board A firmware;
Board B watches LINE and supplies a simulated response on SENSE. It does not
represent a measured target rail fault.
"""

import argparse
import datetime
import json
import os
import sys
import tempfile
import time
from pathlib import Path
from zoneinfo import ZoneInfo

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parents[2]
PICO_SERIAL = "B182FB16D12053F4"
PICO_VID = 0x2E8A
PICO_PID = 0x000A
A_EXTENSION = "weact_stm32g474ceu6_fi_dev"
B_EXTENSION = "weact_stm32g474ceu6_target_sim_dev"
B_LEASE_MS = 5000
CONFIG_RECORDS = 20


def require_pico_port(port):
    import serial.tools.list_ports

    for candidate in serial.tools.list_ports.comports():
        if candidate.device == port:
            if (
                candidate.vid == PICO_VID
                and candidate.pid == PICO_PID
                and candidate.serial_number == PICO_SERIAL
            ):
                return {
                    "device": candidate.device,
                    "vid": candidate.vid,
                    "pid": candidate.pid,
                    "serial_number": candidate.serial_number,
                    "description": candidate.description,
                }
            raise ValueError("port is not the identified Pico 2: " + port)
    raise ValueError("identified Pico 2 port is unavailable: " + port)


def uart_fields(payload, expected_device):
    from board_a_host import protocol

    if payload.get("device") != expected_device:
        raise ValueError("unexpected UART device: " + str(payload))
    fields = protocol.uart_line(protocol.unwrap_uart(payload))
    if fields.get("kind") != "OK":
        raise ValueError("UART command failed: " + str(fields))
    return fields


def require_identity(fields, device):
    if device == "A":
        required = {
            "fw": "dutbus",
            "ver": 3,
            "ext": A_EXTENSION,
            "profile": "connected_hrtim",
            "baud": 921600,
        }
    else:
        required = {
            "fw": "tester",
            "ver": 3,
            "ext": B_EXTENSION,
            "profile": "dual_mode",
            "acq": 1,
            "baud": 921600,
        }
    if any(fields.get(key) != value for key, value in required.items()):
        raise ValueError("wrong Board " + device + " identity: " + str(fields))


def require_campaign_ready(fields):
    if (
        fields.get("ready") != 1
        or fields.get("total") != 2
        or fields.get("mode") != 1
        or fields.get("state") != 0
        or fields.get("error") != 0
    ):
        raise ValueError("Board A two-candidate plan is not ready: " + str(fields))


def require_campaign_success(fields):
    if (
        fields.get("state") != 3
        or fields.get("error") != 0
        or fields.get("attempt") != 1
        or fields.get("total") != 2
        or fields.get("pwm_error") != 0
    ):
        raise ValueError(
            "Board A campaign did not stop on candidate two: " + str(fields)
        )


def require_target_success(fields):
    if (
        fields.get("mode") != "line_to_sense_target_emulator"
        or fields.get("result") != 2
        or fields.get("attempts") != 2
        or fields.get("matched") != 1
        or fields.get("loss") != 0
        or fields.get("dac_s_mv") != 1300
    ):
        raise ValueError("Board B simulated response did not match: " + str(fields))


def require_journal(records, flash_records, before, after):
    starts = [item for item in records if item.get("event") == 2]
    results = [item for item in records if item.get("event") == 3]
    terminals = [item for item in records if item.get("event") == 5]
    if (
        len(starts) != 2
        or len(results) != 2
        or len(terminals) != 1
        or starts[0].get("attempt") != 0
        or starts[1].get("attempt") != 1
        or results[0].get("attempt") != 0
        or results[0].get("flags") != 2
        or results[1].get("attempt") != 1
        or results[1].get("flags") != 3
        or terminals[0].get("flags") != 3
        or after.get("status") != 0
        or ((after.get("next_seq", 0) - before.get("next_seq", 0)) & 0xFFFFFFFF)
        != CONFIG_RECORDS + len(records)
        or after.get("used", 0) - before.get("used", 0) != CONFIG_RECORDS + len(records)
        or len(flash_records) != CONFIG_RECORDS + len(records)
        or any(item.get("event") != 6 for item in flash_records[:CONFIG_RECORDS])
    ):
        raise ValueError("Board A campaign journal mismatch")
    for in_ram, in_flash in zip(records, flash_records[CONFIG_RECORDS:]):
        for field in ("event", "flags", "attempt", "data0", "data1"):
            if in_ram.get(field) != in_flash.get(field):
                raise ValueError("Board A RAM and flash campaign records differ")


def run(client, evidence):
    from tester_update import verify_board_a_safe, verify_board_b_safe

    sessions = {}
    observations = evidence["observations"]
    evidence["hello"] = client.discover()
    if (
        evidence["hello"].get("a_profile") != A_EXTENSION
        or evidence["hello"].get("b_profile") != B_EXTENSION
    ):
        raise ValueError("Pico development A/B profile mismatch")
    try:
        for device in ("A", "B"):
            session, payload = client.open(device)
            sessions[device] = session
            fields = uart_fields(payload, device)
            require_identity(fields, device)
            evidence["identity_" + device.lower()] = fields
    except (OSError, ValueError, TimeoutError):
        for device in tuple(sessions):
            try:
                client.request(sessions[device], "keepalive")
                status = uart_fields(
                    client.request(sessions[device], "query", query="status"), device
                )
                if device == "A":
                    verify_board_a_safe(status)
                else:
                    verify_board_b_safe(status)
                evidence["open_failure_safe_" + device.lower()] = status
            except (OSError, ValueError, TimeoutError) as error:
                evidence["open_failure_readback_" + device.lower()] = str(error)
        raise

    def call(device, op, **params):
        payload = client.request(sessions[device], op, **params)
        fields = uart_fields(payload, device)
        observations.append(
            {
                "device": device,
                "operation": op,
                "params": params,
                "pico_us": payload["pico_us"],
                "uart_hex": payload["uart_hex"],
                "reply": fields,
            }
        )
        return fields

    def a_safe():
        client.request(sessions["A"], "keepalive")
        fields = call("A", "query", query="status")
        verify_board_a_safe(fields)
        return fields

    def b_safe():
        fields = call("B", "query", query="status")
        verify_board_b_safe(fields)
        return fields

    try:
        a_safe()
        b_safe()
        prior = call("A", "a_campaign_status")
        prior_used = prior.get("log_used")
        if not isinstance(prior_used, int) or not 0 <= prior_used <= 128:
            raise ValueError("invalid prior Board A campaign log length")
        evidence["prior_campaign_status"] = prior
        evidence["prior_campaign_log"] = []
        for index in range(prior_used):
            if index % 8 == 0:
                client.request(sessions["A"], "keepalive")
                client.request(sessions["B"], "keepalive")
            evidence["prior_campaign_log"].append(
                call("A", "a_campaign_log", index=index)
            )
        a_safe()
        call("A", "a_campaign_clear")
        a_safe()
        call("A", "set_period", period_counts=8059)
        a_safe()
        call("A", "set_limits", min_counts=96, max_counts=7963)
        a_safe()
        call(
            "A",
            "a_campaign_pwm_plan",
            baseline_code=2048,
            delta_code=480,
            direction="up",
            delay_ms=1,
            width_ms=1,
            interval_ms=0,
            count=1,
            lease_ms=1000,
        )
        a_safe()
        call(
            "A",
            "a_campaign_axis",
            field="delta_code",
            first=480,
            first_direction="up",
            step=32,
            step_direction="up",
            choices=2,
        )
        a_safe()
        call(
            "A",
            "a_campaign_predicate",
            minimum_mv=1200,
            maximum_mv=1400,
            cooldown_ms=1,
            timeout_ms=500,
        )
        a_safe()
        require_campaign_ready(call("A", "a_campaign_commit"))
        evidence["flash_before"] = call("A", "a_flash_status")
        if evidence["flash_before"].get("free", 0) < CONFIG_RECORDS + 6:
            raise ValueError("Board A flash journal lacks room for this campaign")
        b_safe()
        call(
            "B",
            "target_sim_config",
            period_min_ticks=248,
            period_max_ticks=256,
            high_min_ticks=150,
            high_max_ticks=162,
            match_periods=16,
            release_periods=8,
            success_attempt=2,
            baseline_mv=1000,
            response_mv=1300,
        )
        a_safe()
        b_safe()
        call("B", "target_sim_run", lease_ms=B_LEASE_MS)
        a_safe()
        call("A", "a_campaign_run_unwired", ack_reduced_protection=1)
        deadline = time.monotonic() + 2.0
        while time.monotonic() < deadline:
            final = call("A", "a_campaign_status")
            if final.get("state") in (3, 4, 5, 6):
                break
            time.sleep(0.01)
        else:
            raise TimeoutError("Board A campaign did not finish in two seconds")
        evidence["campaign_final"] = final
        evidence["target_final"] = call("B", "target_sim_status")
        require_campaign_success(final)
        require_target_success(evidence["target_final"])
        used = final.get("log_used")
        if not isinstance(used, int) or not 6 <= used <= 128:
            raise ValueError("invalid Board A campaign log length")
        evidence["campaign_log"] = []
        for index in range(used):
            if index % 8 == 0:
                client.request(sessions["A"], "keepalive")
                client.request(sessions["B"], "keepalive")
            evidence["campaign_log"].append(call("A", "a_campaign_log", index=index))
        evidence["flash_after"] = call("A", "a_flash_status")
        flash_first = evidence["flash_before"]["used"]
        flash_count = CONFIG_RECORDS + len(evidence["campaign_log"])
        evidence["flash_new_records"] = []
        for index in range(flash_count):
            if index % 8 == 0:
                client.request(sessions["A"], "keepalive")
                client.request(sessions["B"], "keepalive")
            evidence["flash_new_records"].append(
                call("A", "a_flash_log", index=flash_first + index)
            )
        require_journal(
            evidence["campaign_log"],
            evidence["flash_new_records"],
            evidence["flash_before"],
            evidence["flash_after"],
        )
        evidence["a_off_before_cleanup"] = a_safe()
        evidence["passed"] = True
    finally:
        cleanup_errors = []
        for device, op in (("B", "target_sim_stop"), ("A", "stop")):
            try:
                call(device, op)
            except (OSError, ValueError, TimeoutError) as error:
                cleanup_errors.append(device + " " + op + ": " + str(error))
        for device, checker in (("B", b_safe), ("A", a_safe)):
            try:
                evidence["final_" + device.lower()] = checker()
            except (OSError, ValueError, TimeoutError) as error:
                cleanup_errors.append(device + " final safe: " + str(error))
        evidence["cleanup_errors"] = cleanup_errors
        if cleanup_errors:
            evidence["passed"] = False


def write_evidence(path, evidence):
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.exists():
        raise FileExistsError("evidence file already exists: " + str(path))
    with tempfile.NamedTemporaryFile(
        "w", encoding="utf-8", dir=path.parent, delete=False
    ) as stream:
        temp_name = stream.name
        json.dump(evidence, stream, indent=2, sort_keys=True)
        stream.write("\n")
    os.replace(temp_name, path)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/cu.usbmodem12401")
    timestamp = datetime.datetime.now(ZoneInfo("Europe/Rome")).strftime("%Y%m%d-%H%M%S")
    parser.add_argument(
        "--out",
        type=Path,
        default=PROJECT
        / "qualification"
        / ("target-sim-campaign-" + timestamp + ".json"),
    )
    args = parser.parse_args(argv)
    if args.out.exists():
        print("FAILED: evidence file already exists: " + str(args.out), file=sys.stderr)
        return 1
    if str(PROJECT) not in sys.path:
        sys.path.insert(0, str(PROJECT))
    from board_a_host.live import Client

    evidence = {
        "kind": "physical_target_sim_campaign",
        "simulation_only_response": True,
        "started_at_rome": datetime.datetime.now(ZoneInfo("Europe/Rome")).isoformat(),
        "observations": [],
        "passed": False,
    }
    client = None
    failed = None
    try:
        evidence["pico_port"] = require_pico_port(args.port)
        client = Client(args.port, timeout_s=5.0)
        run(client, evidence)
        if not evidence["passed"]:
            raise RuntimeError("cleanup readback failed")
    except (OSError, ValueError, TimeoutError, RuntimeError) as error:
        failed = error
        evidence["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            try:
                client.close()
            except (OSError, ValueError, TimeoutError) as error:
                evidence["close_error"] = type(error).__name__ + ": " + str(error)
                failed = error
        evidence["finished_at_rome"] = datetime.datetime.now(
            ZoneInfo("Europe/Rome")
        ).isoformat()
        write_evidence(args.out, evidence)
    print("evidence:", args.out, flush=True)
    if failed is not None:
        print("FAILED:", failed, file=sys.stderr, flush=True)
        return 1
    print("PASS: Board A stopped on the second simulated SENSE response", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
