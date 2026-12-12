"""Run a bounded two-axis Board A sweep against Board B's response emulator.

The four-candidate grid changes baseline PWM code and pulse delta code. Board B
returns a simulated SENSE response on the selected second or fourth attempt.
This does not measure a target rail.
"""

import argparse
import datetime
import sys
import time
from pathlib import Path
from zoneinfo import ZoneInfo

from run_target_sim_campaign import (
    A_EXTENSION,
    B_EXTENSION,
    B_LEASE_MS,
    PROJECT,
    require_identity,
    require_pico_port,
    uart_fields,
    write_evidence,
)
from tester_update import verify_board_a_safe, verify_board_b_safe

CONFIG_RECORDS = 20
AXIS_BASELINE = (1, 0, 2, 2048, 0, 48, 0)
AXIS_DELTA = (9, 0, 2, 480, 0, 32, 0)
EXPECTED_CANDIDATES = (
    (2048, 480),
    (2096, 480),
    (2048, 512),
    (2096, 512),
)


def require_independent_candidate_waveforms(records, success_attempt):
    """Check TIM2 measured each selected action against its requested PWM code."""
    if len(records) != success_attempt:
        raise ValueError("Board B missing candidate waveform records")
    for index, record in enumerate(records):
        baseline, delta = EXPECTED_CANDIDATES[index]
        count = record.get("count")
        per_min = record.get("per_min")
        per_max = record.get("per_max")
        per_sum = record.get("per_sum")
        hi_min = record.get("hi_min")
        hi_max = record.get("hi_max")
        hi_sum = record.get("hi_sum")
        if (
            record.get("index") != index
            or count != 16
            or not isinstance(per_min, int)
            or not isinstance(per_max, int)
            or not isinstance(per_sum, int)
            or not isinstance(hi_min, int)
            or not isinstance(hi_max, int)
            or not isinstance(hi_sum, int)
            or not 248 <= per_min <= per_max <= 256
            or not 150 <= hi_min <= hi_max <= 162
            or not per_min * count <= per_sum <= per_max * count
            or not hi_min * count <= hi_sum <= hi_max * count
            or abs(hi_sum * 4095 - per_sum * (baseline + delta)) > count * 2 * 4095
        ):
            raise ValueError(
                "Board B candidate LINE waveform mismatch at index " + str(index)
            )
    if success_attempt == 4:
        for earlier, later in ((0, 1), (0, 2), (1, 3), (2, 3)):
            left = records[earlier]
            right = records[later]
            if left["hi_sum"] * right["per_sum"] >= right["hi_sum"] * left["per_sum"]:
                raise ValueError("Board B did not resolve both PWM sweep axes")


def require_grid_and_result(records, flash_records, before, after, success_attempt):
    """Check canonical flash configuration and all executed attempt indices."""
    starts = [item for item in records if item.get("event") == 2]
    results = [item for item in records if item.get("event") == 3]
    terminals = [item for item in records if item.get("event") == 5]
    expected_attempts = list(range(success_attempt))
    if (
        [item.get("attempt") for item in starts] != expected_attempts
        or [item.get("attempt") for item in results] != expected_attempts
        or [item.get("flags") for item in results] != [2] * (success_attempt - 1) + [3]
        or len(terminals) != 1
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
        if any(
            in_ram.get(field) != in_flash.get(field)
            for field in ("event", "flags", "attempt", "data0", "data1")
        ):
            raise ValueError("Board A RAM and flash campaign records differ")
    config = flash_records[:CONFIG_RECORDS]
    if any(record.get("flags") != index for index, record in enumerate(config)):
        raise ValueError("Board A configuration record order mismatch")
    words: list[int] = []
    for record in config:
        words.extend((record.get("data0"), record.get("data1")))
    if (
        words[0] != 1
        or words[2] != 4
        or words[7] != 2048
        or words[16] != 480
        or words[17] != 2
        or tuple(words[18:25]) != AXIS_BASELINE
        or tuple(words[25:32]) != AXIS_DELTA
    ):
        raise ValueError("Board A flash did not encode the requested 2x2 grid")
    if [
        (item.get("attempt"), item.get("data0"), item.get("data1")) for item in starts
    ] != [(index, index, 1) for index in expected_attempts]:
        raise ValueError("Board A did not start all expected candidate indices")
    return words


def run(client, evidence, success_attempt):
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
                fields = uart_fields(
                    client.request(sessions[device], "query", query="status"), device
                )
                if device == "A":
                    verify_board_a_safe(fields)
                else:
                    verify_board_b_safe(fields)
                evidence["open_failure_safe_" + device.lower()] = fields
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
        if fields.get("target_sim") != 0:
            raise ValueError("Board B target simulator remains active")
        return fields

    try:
        a_safe()
        b_safe()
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
        for field, first, step in (
            ("baseline_code", 2048, 48),
            ("delta_code", 480, 32),
        ):
            call(
                "A",
                "a_campaign_axis",
                field=field,
                first=first,
                first_direction="up",
                step=step,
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
        ready = call("A", "a_campaign_commit")
        if (
            ready.get("ready") != 1
            or ready.get("state") != 0
            or ready.get("error") != 0
            or ready.get("mode") != 1
            or ready.get("axes") != 2
            or ready.get("total") != 4
        ):
            raise ValueError("Board A 2x2 sweep was not committed")
        evidence["candidate_order_from_config"] = [
            {"index": index, "baseline_code": baseline, "delta_code": delta}
            for index, (baseline, delta) in enumerate(EXPECTED_CANDIDATES)
        ]
        evidence["flash_before"] = call("A", "a_flash_status")
        if (
            evidence["flash_before"].get("status") != 0
            or evidence["flash_before"].get("free", 0) < CONFIG_RECORDS + 10
        ):
            raise ValueError("Board A flash journal lacks room for four candidates")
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
            success_attempt=success_attempt,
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
            raise TimeoutError("Board A 2x2 campaign did not finish in two seconds")
        evidence["campaign_final"] = final
        evidence["target_final"] = call("B", "target_sim_status")
        if (
            final.get("state") != 3
            or final.get("error") != 0
            or final.get("attempt") != success_attempt - 1
            or final.get("total") != 4
            or final.get("axes") != 2
            or final.get("pwm_error") != 0
        ):
            raise ValueError("Board A did not stop on the selected candidate")
        target = evidence["target_final"]
        if (
            target.get("mode") != "line_to_sense_target_emulator"
            or target.get("result") != 2
            or target.get("attempts") != success_attempt
            or target.get("matched") != 1
            or target.get("loss") != 0
            or target.get("dac_s_mv") != 1300
        ):
            raise ValueError("Board B simulated response did not match")
        evidence["target_attempt_waveforms"] = [
            call("B", "target_sim_attempt", index=index)
            for index in range(success_attempt)
        ]
        require_independent_candidate_waveforms(
            evidence["target_attempt_waveforms"], success_attempt
        )
        used = final.get("log_used")
        if not isinstance(used, int) or not 2 * success_attempt + 2 <= used <= 128:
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
        evidence["config_words_readback"] = require_grid_and_result(
            evidence["campaign_log"],
            evidence["flash_new_records"],
            evidence["flash_before"],
            evidence["flash_after"],
            success_attempt,
        )
        evidence["candidate_order_evidence_limit"] = (
            "Board B TIM2 measures 16 selected LINE periods per candidate; it does not "
            "measure target rail voltage or Board A trigger-to-output latency."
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


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", default="/dev/cu.usbmodem12401")
    parser.add_argument("--success-attempt", type=int, choices=(2, 4), default=2)
    stamp = datetime.datetime.now(ZoneInfo("Europe/Rome")).strftime("%Y%m%d-%H%M%S")
    parser.add_argument(
        "--out",
        type=Path,
        default=PROJECT / "qualification" / ("two-axis-" + stamp + ".json"),
    )
    args = parser.parse_args(argv)
    if args.out.exists():
        parser.error("evidence file already exists: " + str(args.out))
    if str(PROJECT) not in sys.path:
        sys.path.insert(0, str(PROJECT))
    from board_a_host.live import Client

    evidence = {
        "kind": "physical_two_axis_target_sim_campaign",
        "simulation_only_response": True,
        "started_at_rome": datetime.datetime.now(ZoneInfo("Europe/Rome")).isoformat(),
        "observations": [],
        "passed": False,
    }
    client = None
    failure = None
    try:
        evidence["pico_port"] = require_pico_port(args.port)
        client = Client(args.port, timeout_s=5.0)
        evidence["success_attempt"] = args.success_attempt
        run(client, evidence, args.success_attempt)
        if not evidence["passed"]:
            raise RuntimeError("cleanup readback failed")
    except (OSError, ValueError, TimeoutError, RuntimeError) as error:
        failure = error
        evidence["error"] = type(error).__name__ + ": " + str(error)
    finally:
        if client is not None:
            try:
                client.close()
            except (OSError, ValueError, TimeoutError) as error:
                evidence["close_error"] = type(error).__name__ + ": " + str(error)
                failure = error
        evidence["finished_at_rome"] = datetime.datetime.now(
            ZoneInfo("Europe/Rome")
        ).isoformat()
        write_evidence(args.out, evidence)
    print("evidence:", args.out, flush=True)
    if failure is not None:
        print("FAILED:", failure, file=sys.stderr, flush=True)
        return 1
    print(
        "PASS: Board A 2x2 search stopped after candidate " + str(args.success_attempt),
        flush=True,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
