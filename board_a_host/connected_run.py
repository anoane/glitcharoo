"""Supervised connected HRTIM playlist with concurrent passive Board B evidence.

Only an explicit operator call can enter this path. The native Pico and Board A
firmware enforce their own identity, lease, status, and B-observation gates.
This module adds host-side checks and retains raw traffic for review. It does
not establish physical switch isolation or predict LINE voltage.
"""

from __future__ import annotations

import collections
import threading
import time
from typing import Any

from . import live, protocol
from .common import integer
from .connected_profile import connected_commands, duty_code_to_compare


def _uart(reply: dict[str, Any]) -> dict[str, Any]:
    line = protocol.uart_line(protocol.unwrap_uart(reply))
    if line.get("kind") != "OK":
        raise ValueError("connected device did not acknowledge command")
    return line


def _a_safe(reply: dict[str, Any]) -> dict[str, Any]:
    status = _uart(reply)
    if (
        status.get("armed") != 0
        or status.get("out") != 0
        or status.get("flt") != 0
        or status.get("pa9") != 1
        or status.get("pa10") != 1
        or status.get("prot_state") != 1
        or status.get("unwired") != 0
    ):
        raise ValueError("connected Board A is not disarmed and fault-free")
    return status


def _program_ready(reply: dict[str, Any], plan: dict[str, Any]) -> dict[str, Any]:
    state = _uart(reply)
    if any(
        state.get(key) != value
        for key, value in {
            "profile": "connected_hrtim",
            "output_unit": "duty_code_12bit",
            "ready": 1,
            "segments": plan["segments"],
            "duration_ms": plan["duration_ms"],
            "crc": plan["expected_program_crc"],
        }.items()
    ):
        raise ValueError("connected program readback differs from uploaded plan")
    running = state.get("running")
    if (
        running not in (0, 1)
        or state.get("armed") != running
        or state.get("out") != running
        or state.get("unwired") != running
        or state.get("cancelled") != 0
    ):
        raise ValueError("connected program arm/output state disagrees with playback")
    return state


def _manual_started(reply: dict[str, Any], settings: dict[str, int]) -> dict[str, Any]:
    state = _uart(reply)
    expected = {
        "profile": "connected_hrtim",
        "output_unit": "duty_code_12bit",
        "per": settings["carrier_period_counts"],
        "cmp": settings["compare_counts"],
        "code": settings["duty_code"],
        "lease_ms": settings["lease_ms"],
        "armed": 1,
        "out": 1,
        "unwired": 1,
    }
    if any(state.get(key) != value for key, value in expected.items()):
        raise ValueError("connected HRTIM start readback differs from requested duty")
    return state


def _manual_status(reply: dict[str, Any]) -> tuple[dict[str, Any], bool]:
    state = _uart(reply)
    if state.get("flt") != 0:
        raise ValueError("connected Board A faulted during manual HRTIM output")
    if (
        state.get("armed") == 1
        and state.get("out") == 1
        and state.get("pa9") == 0
        and state.get("pa10") == 1
        and state.get("prot_state") == 1
        and state.get("unwired") == 1
    ):
        return state, False
    return _a_safe(reply), True


def _pulse(client: Any, sessions: list[int], last: float) -> float:
    now = time.monotonic()
    if now - last >= 1.0:
        for sid in sessions:
            client.request(sid, "keepalive")
        return time.monotonic()
    return last


def _drain_b(client: Any, sid_b: int, state: dict[str, Any], progress: Any) -> None:
    retained: collections.deque[dict[str, Any]] = collections.deque()
    while client.queue:
        packet = client.queue.popleft()
        if packet["type"] == protocol.ERROR:
            raise ValueError(
                "asynchronous Pico transport error: " + str(packet["payload"])
            )
        if packet["type"] != protocol.MEASUREMENT or packet["session"] != sid_b:
            raise ValueError("unexpected packet outside Board B measurement stream")
        if packet.get("sequence_gap") or packet["payload"].get("queue_dropped", 0):
            raise ValueError("Board B measurement sequence or Pico queue loss")
        line = protocol.uart_line(protocol.unwrap_uart(packet["payload"]), True)
        if line.get("kind") == "R":
            record = protocol.validate_record(line)
            if (
                record["capture"] != state["capture"]
                or record["samples"] != state["samples"]
                or not state["mask"] & (1 << record["channel"])
            ):
                raise ValueError("Board B record disagrees with started acquisition")
            if record["seq"] != state["next_seq"]:
                raise ValueError("Board B record sequence loss")
            state["next_seq"] += 1
            state["records"] += 1
            state["record_pico_us"].append(packet["payload"]["pico_us"])
            if progress is not None:
                progress({"board_b_record": record, "records": state["records"]})
        elif line.get("kind") == "E":
            if state["terminal"] is not None:
                raise ValueError("duplicate Board B terminal report")
            if line.get("capture") != state["capture"]:
                raise ValueError("Board B terminal capture mismatch")
            state["terminal"] = line
        else:
            raise ValueError("unexpected Board B measurement line")
    client.queue = retained


def _upload(
    client: Any,
    sid: int,
    profile: dict[str, Any],
    plan: dict[str, Any],
    last_heartbeat: float,
) -> float:
    def request(op: str, **fields: Any) -> dict[str, Any]:
        nonlocal last_heartbeat
        response = client.request(sid, op, **fields)
        _uart(response)
        last_heartbeat = _pulse(client, [sid], last_heartbeat)
        return response

    request("set_period", period_counts=plan["carrier_period_counts"])
    request(
        "set_limits",
        min_counts=plan["compare_min_counts"],
        max_counts=plan["compare_max_counts"],
    )
    for table in profile["tables"]:
        bank = table["bank"]
        request("table_begin", bank=bank, length=len(table["values"]))
        for index, value in enumerate(table["values"]):
            request("table_set", bank=bank, index=index, value=value)
        request("table_commit", bank=bank, crc=plan["table_crcs"][str(bank)])
    request("program_begin", segments=len(profile["segments"]))
    modes = {"hold": 0, "linear": 1, "nearest": 2}
    for index, segment in enumerate(profile["segments"]):
        request(
            "program_segment",
            index=index,
            bank=segment["bank"],
            period_ms=segment["period_ms"],
            low_code=segment["low_code"],
            high_code=segment["high_code"],
            phase=segment["phase"],
            interpolation=modes[segment["interpolation"]],
            repetitions=segment["repetitions"],
            duration_ms=segment["duration_ms"],
        )
    _program_ready(client.request(sid, "program_commit"), plan)
    last_heartbeat = _pulse(client, [sid], last_heartbeat)
    _program_ready(client.request(sid, "program_status"), plan)
    return _pulse(client, [sid], last_heartbeat)


def _run_connected(
    client: Any,
    profile: dict[str, Any] | None,
    acquisition: dict[str, Any],
    lease_ms: int,
    *,
    mode: str,
    settings: dict[str, int] | None = None,
    qualified_fixture: bool = False,
    ack_reduced_protection: bool = False,
    cancel: threading.Event | None = None,
    progress: Any = None,
) -> dict[str, Any]:
    """Run one bounded connected A output after Board B begins observation.

    The caller owns ``client`` and must close it. On any failure this function
    attempts STOP on both sessions; the Board A firmware lease is independent.
    """
    if qualified_fixture is not True:
        raise ValueError("connected fixture qualification required")
    if ack_reduced_protection is not True:
        raise ValueError("explicit reduced-protection acknowledgement required")
    if mode == "program" and profile is not None:
        plan, config, lease = validate_run(profile, acquisition, lease_ms)
    elif mode == "hrpwm" and settings is not None:
        settings, config, lease = validate_hrpwm(settings, acquisition, lease_ms)
        plan = {}
    else:
        raise ValueError("connected run mode and settings")
    if cancel is not None and cancel.is_set():
        raise ValueError("connected run cancelled before device access")

    sid_a: int | None = None
    sid_b: int | None = None
    b_state: dict[str, Any] = {
        "records": 0,
        "next_seq": 0,
        "terminal": None,
        "capture": None,
        "samples": config["oversample"],
        "mask": config["mask"],
        "record_pico_us": [],
    }
    last_heartbeat = time.monotonic()
    try:
        hello = client.discover()
        if (
            hello.get("a_profile") != "connected_v43_v61"
            or hello.get("a_control") is not True
            or hello.get("measurement_only") is not False
        ):
            raise ValueError("native Pico connected V6.1 control profile required")
        sid_a, a_identity = client.open("A")
        last_heartbeat = _pulse(client, [sid_a], last_heartbeat)
        a_line = _uart(a_identity)
        if (
            a_line.get("fw") != "dutbus"
            or a_line.get("ver") != 3
            or a_line.get("ext") != "connected_a_v61"
            or a_line.get("profile") != "connected_hrtim"
            or a_line.get("baud") != 921600
            or a_line.get("dll") != 1
        ):
            raise ValueError("connected Board A identity or DLL failed")
        a_caps = _uart(client.request(sid_a, "query", query="capabilities"))
        last_heartbeat = _pulse(client, [sid_a], last_heartbeat)
        if (
            a_caps.get("profile") != "connected_hrtim"
            or a_caps.get("output_unit") != "duty_code_12bit"
            or a_caps.get("unwired_commands")
            != "RUN_PROGRAM_UNWIRED,RUN_HRPWM_UNWIRED,PLAY_UNWIRED"
            or a_caps.get("unwired_ack") != 1
        ):
            raise ValueError("connected Board A unwired duty capability mismatch")
        _a_safe(client.request(sid_a, "query", query="status"))
        last_heartbeat = _pulse(client, [sid_a], last_heartbeat)
        if mode == "program":
            if profile is None:
                raise ValueError("missing connected program profile")
            last_heartbeat = _upload(client, sid_a, profile, plan, last_heartbeat)
        else:
            if settings is None:
                raise ValueError("missing connected HRTIM settings")
            _uart(
                client.request(
                    sid_a, "set_period", period_counts=settings["carrier_period_counts"]
                )
            )
            last_heartbeat = _pulse(client, [sid_a], last_heartbeat)
            _uart(
                client.request(
                    sid_a,
                    "set_limits",
                    min_counts=settings["compare_min_counts"],
                    max_counts=settings["compare_max_counts"],
                )
            )
            last_heartbeat = _pulse(client, [sid_a], last_heartbeat)

        sid_b, b_identity = client.open("B")
        last_heartbeat = _pulse(client, [sid_a, sid_b], last_heartbeat)
        b_line = _uart(b_identity)
        if hello.get("b_profile") == "connected_b_v61":
            b_valid = (
                hello.get("b_expected") == "tester"
                and hello.get("b_identity_tokens")
                == "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
                and b_line.get("fw") == "tester"
                and b_line.get("ver") == 3
                and b_line.get("ext") == "connected_b_v61"
                and b_line.get("profile") == "dual_mode"
                and b_line.get("acq") == 1
                and b_line.get("baud") == 921600
            )
        else:
            b_valid = (
                hello.get("b_profile", "monitor_v61") == "monitor_v61"
                and b_line.get("fw") == "monitor_v61"
                and b_line.get("ver") == 61
                and b_line.get("baud") == 921600
            )
        if not b_valid:
            raise ValueError("Board B passive monitor identity failed")

        def request_b(op: str, **fields: Any) -> dict[str, Any]:
            nonlocal last_heartbeat
            response = client.request(sid_b, op, **fields)
            last_heartbeat = _pulse(client, [sid_a, sid_b], last_heartbeat)
            return response

        b_caps = request_b("query", query="capabilities")
        b_health = request_b("query", query="health")
        caps = _uart(b_caps)
        health = _uart(b_health)
        if (
            caps.get("drive") != 0
            or caps.get("simultaneous") != 0
            or health.get("passive") != 1
            or health.get("adc_ok") != 1
            or health.get("watchdog_configured") != 1
            or health.get("drive") != 0
        ):
            raise ValueError("Board B passive acquisition readiness failed")
        configured = _uart(
            request_b(
                "configure",
                mask=config["mask"],
                interval_ms=config["interval_ms"],
                oversample=config["oversample"],
            )
        )
        if any(
            configured.get(key) != value
            for key, value in {
                "command": "CONFIG",
                "mask": config["mask"],
                "interval_ms": config["interval_ms"],
                "samples": config["oversample"],
            }.items()
        ):
            raise ValueError("Board B configuration readback mismatch")
        integer(
            configured.get("wire_bytes_frame"), 1, 65535, "Board B wire frame bytes"
        )
        for threshold in config["thresholds"]:
            _uart(request_b("channel", **threshold))
        snapshots = [
            request_b("channel_config", channel=index)
            for index in range(3)
            if config["mask"] & (1 << index)
        ]
        last_heartbeat = _pulse(client, [sid_a, sid_b], last_heartbeat)
        started = _uart(
            request_b(
                "start", mode="stream", frames=0, duration_ms=config["duration_ms"]
            )
        )
        if any(
            started.get(key) != value
            for key, value in {
                "command": "START",
                "mode": "stream",
                "goal": 0,
                "duration_ms": config["duration_ms"],
            }.items()
        ):
            raise ValueError("Board B start readback mismatch")
        b_state["capture"] = integer(
            started.get("capture"), 1, 0xFFFFFFFF, "Board B capture"
        )
        b_start_time = time.monotonic()
        warmup_deadline = b_start_time + min(
            5.0, 2.0 + 3 * config["interval_ms"] / 1000.0
        )
        while b_state["records"] == 0:
            if cancel is not None and cancel.is_set():
                raise ValueError("connected run cancelled during Board B warmup")
            client.poll()
            _drain_b(client, sid_b, b_state, progress)
            if b_state["terminal"] is not None:
                raise ValueError("Board B stopped before A output")
            last_heartbeat = _pulse(client, [sid_a, sid_b], last_heartbeat)
            if time.monotonic() >= warmup_deadline:
                raise TimeoutError("no valid Board B observation before A output")
        last_heartbeat = _pulse(client, [sid_a, sid_b], last_heartbeat)
        safe_payload = client.request(sid_a, "query", query="status")
        _a_safe(safe_payload)
        a_status_at = time.monotonic()
        a_status_pico_us = integer(
            safe_payload.get("pico_us"), 0, (1 << 64) - 1, "A safe Pico time"
        )
        _drain_b(client, sid_b, b_state, progress)
        if cancel is not None and cancel.is_set():
            raise ValueError("connected run cancelled before Board A output")
        if b_state["terminal"] is not None:
            raise ValueError("Board B stopped before A output")
        if (
            not b_state["record_pico_us"]
            or max(0, a_status_pico_us - b_state["record_pico_us"][-1])
            > (3 * config["interval_ms"] + 500) * 1000
        ):
            raise ValueError("Board B observation stale before Board A output")
        if time.monotonic() - a_status_at > 0.5:
            raise TimeoutError("Board A safe status exceeded 500 ms start window")
        if mode == "program":
            start_payload = client.request(
                sid_a,
                "run_program_unwired",
                lease_ms=lease,
                program_crc=plan["expected_program_crc"],
                ack_reduced_protection=1,
            )
            start_reply = _program_ready(start_payload, plan)
            if start_reply.get("running") != 1 and not (
                start_reply.get("running") == 0 and start_reply.get("complete") == 1
            ):
                raise ValueError("Board A did not start or complete its program")
        else:
            if settings is None:
                raise ValueError("missing connected HRTIM settings")
            start_payload = client.request(
                sid_a,
                "run_hrpwm_unwired",
                duty_code=settings["duty_code"],
                lease_ms=lease,
                ack_reduced_protection=1,
            )
            start_reply = _manual_started(start_payload, settings)
        start_pico_us = integer(
            start_payload.get("pico_us"), 0, (1 << 64) - 1, "A start Pico time"
        )
        a_start_time = time.monotonic()
        a_complete = mode == "program" and start_reply.get("complete") == 1
        stream_overlap_observed = False
        a_deadline = a_start_time + lease / 1000.0 + 2.0
        b_deadline = b_start_time + config["duration_ms"] / 1000.0 + 5.0
        next_status = 0.0
        a_final: dict[str, Any] = start_reply
        while time.monotonic() < b_deadline:
            if cancel is not None and cancel.is_set():
                raise ValueError("connected run cancelled")
            client.poll()
            _drain_b(client, sid_b, b_state, progress)
            now = time.monotonic()
            last_heartbeat = _pulse(client, [sid_a, sid_b], last_heartbeat)
            if not a_complete and now >= next_status:
                if mode == "program":
                    status_payload = client.request(sid_a, "program_status")
                    a_final = _program_ready(status_payload, plan)
                    a_complete = (
                        a_final.get("running") == 0 and a_final.get("complete") == 1
                    )
                    if a_final.get("running") == 0 and not a_complete:
                        raise ValueError("Board A program stopped before completion")
                else:
                    status_payload = client.request(sid_a, "query", query="status")
                    a_final, a_complete = _manual_status(status_payload)
                    if (
                        a_complete
                        and time.monotonic() < a_start_time + lease / 1000.0 - 0.1
                    ):
                        raise ValueError("Board A HRTIM output ended before its lease")
                status_pico_us = integer(
                    status_payload.get("pico_us"),
                    start_pico_us,
                    (1 << 64) - 1,
                    "A status Pico time",
                )
                if not a_complete and not stream_overlap_observed:
                    stream_overlap_observed = any(
                        start_pico_us < stamp <= status_pico_us
                        for stamp in b_state["record_pico_us"]
                    )
                next_status = time.monotonic() + 0.2
            if b_state["terminal"] is not None:
                if not a_complete:
                    raise ValueError("Board B ended before Board A completed")
                break
            if not a_complete and now >= a_deadline:
                raise TimeoutError("Board A output did not complete within its lease")
        else:
            raise TimeoutError("Board B terminal acquisition report not received")
        if b_state["records"] == 0:
            raise ValueError("Board B produced no observations")
        _a_safe(client.request(sid_a, "query", query="status"))
        stop = _uart(client.request(sid_a, "stop"))
        if (
            stop.get("armed") != 0
            or stop.get("out") != 0
            or stop.get("pa9") != 1
            or stop.get("unwired") != 0
        ):
            raise ValueError("Board A STOP acknowledgement incomplete")
        _a_safe(client.request(sid_a, "query", query="status"))
        report = protocol.review(bytes(client.rx))
        if not report["complete"]:
            raise ValueError(
                "Board B evidence incomplete: " + "; ".join(report["errors"])
            )
        result = {
            "report": report,
            "raw": bytes(client.rx),
            "transmissions": list(client.tx),
            "identities": {"Pico": hello, "A": a_identity, "B": b_identity},
            "a_capabilities": a_caps,
            "b_capabilities": b_caps,
            "b_health": b_health,
            "channel_snapshots": snapshots,
            "a_output": a_final,
            "a_stop": stop,
            "b_records": b_state["records"],
            "mode": mode,
            "reduced_protection_acknowledged": True,
            "protection_mode": "pa10_unwired_managed_lease",
            "stream_overlap_observed": stream_overlap_observed,
            "observation_basis": "Pico UART arrival overlap",
            "waveform_verified": False,
            "lease_ms": lease,
            "complete": True,
            "physical_qualification": False,
        }
        if mode == "program":
            result["program_crc"] = plan["expected_program_crc"]
            result["program_duration_ms"] = plan["duration_ms"]
        else:
            if settings is None:
                raise ValueError("missing connected HRTIM settings")
            result["duty_code"] = settings["duty_code"]
            result["compare_counts"] = settings["compare_counts"]
        return result
    except Exception as exc:
        abort_errors = []
        if sid_a is not None:
            try:
                client.request(sid_a, "stop")
            except (OSError, ValueError, TimeoutError) as stop_exc:
                abort_errors.append("Board A STOP unconfirmed: " + str(stop_exc))
        if sid_b is not None:
            try:
                client.request(sid_b, "stop")
            except (OSError, ValueError, TimeoutError) as stop_exc:
                abort_errors.append("Board B stop unconfirmed: " + str(stop_exc))
        if abort_errors:
            raise ValueError(str(exc) + "; " + "; ".join(abort_errors)) from exc
        raise


def run_program(
    client: Any,
    profile: dict[str, Any],
    acquisition: dict[str, Any],
    lease_ms: int,
    *,
    qualified_fixture: bool = False,
    ack_reduced_protection: bool = False,
    cancel: threading.Event | None = None,
    progress: Any = None,
) -> dict[str, Any]:
    """Supervise one uploaded playlist and retain concurrent Board B evidence."""
    return _run_connected(
        client,
        profile,
        acquisition,
        lease_ms,
        mode="program",
        qualified_fixture=qualified_fixture,
        ack_reduced_protection=ack_reduced_protection,
        cancel=cancel,
        progress=progress,
    )


def run_hrpwm(
    client: Any,
    settings: dict[str, int],
    acquisition: dict[str, Any],
    lease_ms: int,
    *,
    qualified_fixture: bool = False,
    ack_reduced_protection: bool = False,
    cancel: threading.Event | None = None,
    progress: Any = None,
) -> dict[str, Any]:
    """Supervise one constant HRTIM duty lease and retain Board B evidence."""
    return _run_connected(
        client,
        None,
        acquisition,
        lease_ms,
        mode="hrpwm",
        settings=settings,
        qualified_fixture=qualified_fixture,
        ack_reduced_protection=ack_reduced_protection,
        cancel=cancel,
        progress=progress,
    )


def _validate_b_acquisition(acquisition: dict[str, Any], lease: int) -> dict[str, Any]:
    config = live.validate_acquisition(acquisition)
    if (
        config["mode"] != "stream"
        or config["frames"] != 0
        or config["mask"] != 7
        or config["interval_ms"] > 1000
        or config["duration_ms"] < lease + max(5000, 5 * config["interval_ms"])
    ):
        raise ValueError(
            "Board B stream must use all three channels and cover A lease plus margin"
        )
    return config


def validate_run(
    profile: dict[str, Any], acquisition: dict[str, Any], lease_ms: int
) -> tuple[dict[str, Any], dict[str, Any], int]:
    """Reject unsupported plans before a live serial port is constructed."""
    plan = connected_commands(profile)
    lease = integer(lease_ms, 100, 30000, "connected A lease")
    if lease < plan["duration_ms"]:
        raise ValueError("connected A lease shorter than program")
    config = _validate_b_acquisition(acquisition, lease)
    return plan, config, lease


def validate_hrpwm(
    settings: dict[str, int], acquisition: dict[str, Any], lease_ms: int
) -> tuple[dict[str, int], dict[str, Any], int]:
    """Check constant duty settings and B evidence budget before opening USB."""
    required = {
        "carrier_period_counts",
        "compare_min_counts",
        "compare_max_counts",
        "duty_code",
    }
    if type(settings) is not dict or set(settings) != required:
        raise ValueError("connected HRTIM settings fields")
    lease = integer(lease_ms, 100, 30000, "connected A lease")
    period = integer(settings["carrier_period_counts"], 256, 0xFFDF, "HRTIM period")
    minimum = integer(
        settings["compare_min_counts"], 96, period - 96, "compare minimum"
    )
    maximum = integer(
        settings["compare_max_counts"], minimum, period - 96, "compare maximum"
    )
    code = integer(settings["duty_code"], 0, 4095, "HRTIM duty code")
    compare = duty_code_to_compare(code, period)
    if not minimum <= compare <= maximum:
        raise ValueError("HRTIM duty compare outside explicit limits")
    config = _validate_b_acquisition(acquisition, lease)
    return (
        {
            "carrier_period_counts": period,
            "compare_min_counts": minimum,
            "compare_max_counts": maximum,
            "duty_code": code,
            "compare_counts": compare,
            "lease_ms": lease,
        },
        config,
        lease,
    )
