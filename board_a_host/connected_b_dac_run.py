"""Finite, typed Board B DAC S playlist run with command-level evidence only.

The output is Board B PA4, routed to Board A SENSE on the qualified fixture.
No command acknowledgement is treated as an electrical waveform measurement.
"""

from __future__ import annotations

import time
from typing import Any, Optional

from . import connected_b_dac
from .connected_b_run import A_IDENTITY, B_IDENTITY, _a_safe, _b_off, _uart


class ConnectedBDacRunError(RuntimeError):
    """A failed DAC run with partial transport and cleanup evidence attached."""

    def __init__(self, message: str, evidence: dict[str, Any]) -> None:
        super().__init__(message)
        self.evidence = evidence


def _matches(state: dict[str, Any], expected: dict[str, Any], label: str) -> None:
    if any(state.get(key) != value for key, value in expected.items()):
        raise ValueError(label + " readback mismatch")


def _program_readback(state: dict[str, Any], plan: dict[str, Any]) -> None:
    _matches(
        state,
        {
            "ready": 1,
            "profile": "connected_b_dac_s",
            "output_unit": "dac_code_12bit",
            "crc": plan["expected_program_crc"],
            "segments": plan["segments"],
            "duration_ms": plan["duration_ms"],
        },
        "DAC S program",
    )
    for key in ("running", "complete", "cancelled", "out", "source_lease_active"):
        if state.get(key) not in (0, 1):
            raise ValueError("DAC S program " + key + " is not definite")
    for key in ("segment", "elapsed_ms", "sample_index", "updates"):
        if type(state.get(key)) is not int or state[key] < 0:
            raise ValueError("DAC S program " + key + " is not a counter")


def _idle_program(state: dict[str, Any], plan: dict[str, Any]) -> None:
    _program_readback(state, plan)
    _matches(
        state,
        {"running": 0, "out": 0, "source_lease_active": 0, "source_lease_left_ms": 0},
        "idle DAC S program",
    )
    if state.get("dac_s_mv") not in ("-1", -1):
        raise ValueError("DAC S remained enabled before playback")


def _playback_state(state: dict[str, Any], plan: dict[str, Any]) -> bool:
    """Return true only for confirmed natural completion."""
    _program_readback(state, plan)
    if state["running"] == 1:
        _matches(
            state,
            {"complete": 0, "cancelled": 0, "out": 1, "source_lease_active": 1},
            "running DAC S program",
        )
        if (
            type(state.get("source_lease_left_ms")) is not int
            or state["source_lease_left_ms"] <= 0
        ):
            raise ValueError("DAC S source lease is not live")
        if type(state.get("dac_s_mv")) is not int or state["dac_s_mv"] < 0:
            raise ValueError("DAC S output is not enabled")
        return False
    _matches(
        state,
        {
            "running": 0,
            "complete": 1,
            "cancelled": 0,
            "out": 0,
            "source_lease_active": 0,
            "source_lease_left_ms": 0,
        },
        "completed DAC S program",
    )
    if state.get("dac_s_mv") not in ("-1", -1):
        raise ValueError("DAC S output remained enabled after completion")
    if state["elapsed_ms"] < plan["duration_ms"]:
        raise ValueError("DAC S program completed before its duration")
    return True


def _upload_readback(
    action: dict[str, Any], state: dict[str, Any], plan: dict[str, Any]
) -> None:
    op = action["op"]
    if op == "dac_s_table_begin":
        expected = {
            "dac_s_table": "begin",
            "bank": action["bank"],
            "points": action["length"],
        }
    elif op == "dac_s_table_set":
        expected = {
            "dac_s_table": "set",
            "bank": action["bank"],
            "index": action["index"],
            "code": action["value"],
        }
    elif op == "dac_s_table_commit":
        expected = {
            "dac_s_table": "committed",
            "bank": action["bank"],
            "crc": action["crc"],
        }
    elif op == "dac_s_program_begin":
        expected = {"dac_s_program": "begin", "count": action["segments"]}
    elif op == "dac_s_program_segment":
        expected = {"dac_s_program": "segment", "index": action["index"]}
    elif op in ("dac_s_program_commit", "dac_s_program_status"):
        _idle_program(state, plan)
        return
    else:
        raise ValueError("unplanned DAC S upload operation")
    _matches(state, expected, op)


def run(
    client: Any,
    profile: dict[str, Any],
    *,
    lease_ms: Optional[int] = None,  # noqa: UP045 - Python 3.9 typing compatibility
    qualified_fixture: bool = False,
    cancel: Optional[Any] = None,  # noqa: UP045 - Python 3.9 typing compatibility
) -> dict[str, Any]:
    """Upload and play a finite DAC S program on a qualified connected fixture.

    The caller owns the transport. Every request is sent once; a failed request
    is followed only by a best-effort DAC S STOP and safe-state readback.
    """
    if qualified_fixture is not True:
        raise ValueError("connected fixture qualification required")
    plan = connected_b_dac.plan(profile)
    if lease_ms is None:
        lease_ms = max(100, plan["duration_ms"])
    if (
        type(lease_ms) is not int
        or not max(100, plan["duration_ms"]) <= lease_ms <= 30000
    ):
        raise ValueError(
            "DAC S lease must cover the finite program and be at most 30 seconds"
        )
    if cancel is not None and cancel.is_set():
        raise ValueError("DAC S run cancelled before device access")

    session_a: Optional[int] = None  # noqa: UP045 - Python 3.9 typing compatibility
    session_b: Optional[int] = None  # noqa: UP045 - Python 3.9 typing compatibility
    b_identity_confirmed = False
    observations: list[dict[str, Any]] = []
    identities: dict[str, Any] = {}
    cleanup_errors: list[str] = []
    primary_error: Optional[Exception] = None  # noqa: UP045 - Python 3.9 typing compatibility
    off_verified = False
    stop_attempted = False
    playback_complete = False
    started_at = 0.0
    heartbeat_at = time.monotonic()
    last_progress = -1

    def observed(device: str, label: str, reply: dict[str, Any]) -> dict[str, Any]:
        state = _uart(reply, device)
        observations.append(
            {"device": device, "label": label, "reply": reply, "parsed": state}
        )
        return state

    def a_status() -> dict[str, Any]:
        if session_a is None:
            raise ValueError("Board A session not open")
        reply = client.request(session_a, "query", query="status")
        state = _a_safe(reply)
        observations.append(
            {"device": "A", "label": "status", "reply": reply, "parsed": state}
        )
        return state

    def b_status(*, enforced: bool) -> dict[str, Any]:
        if session_b is None:
            raise ValueError("Board B session not open")
        reply = client.request(session_b, "query", query="status")
        state = _b_off(reply, require_enforced=enforced)
        observations.append(
            {"device": "B", "label": "status", "reply": reply, "parsed": state}
        )
        return state

    def pulse() -> None:
        nonlocal heartbeat_at
        if time.monotonic() - heartbeat_at >= 1.0:
            for session in (session_a, session_b):
                if session is not None:
                    client.request(session, "keepalive")
            heartbeat_at = time.monotonic()

    try:
        hello = client.discover()
        identities["Pico"] = hello
        _matches(
            hello,
            {
                "ok": True,
                "firmware": "pico_v61",
                "version": 61,
                "protocol": 1,
                "a_profile": "connected_v43_v61",
                "a_control": True,
                "measurement_only": False,
                "a_expected": "dutbus",
                "a_version": 3,
                "a_identity_tokens": A_IDENTITY,
                "b_profile": "connected_b_v61",
                "b_expected": "tester",
                "b_identity_tokens": B_IDENTITY,
            },
            "Pico identity",
        )
        session_a, a_identity = client.open("A")
        identities["A"] = a_identity
        _matches(
            observed("A", "identity", a_identity),
            {
                "fw": "dutbus",
                "ver": 3,
                "ext": "connected_a_v61",
                "profile": "connected_hrtim",
                "baud": 921600,
                "dll": 1,
            },
            "Board A identity",
        )
        a_status()

        session_b, b_identity = client.open("B")
        identities["B"] = b_identity
        _matches(
            observed("B", "identity", b_identity),
            {
                "fw": "tester",
                "ver": 3,
                "ext": "connected_b_v61",
                "profile": "dual_mode",
                "acq": 1,
                "baud": 921600,
            },
            "Board B identity",
        )
        b_identity_confirmed = True
        caps = observed(
            "B",
            "capabilities",
            client.request(session_b, "query", query="capabilities"),
        )
        _matches(
            caps,
            {
                "firmware": "connected_b_v61",
                "drive_capable": 1,
                "simultaneous": 0,
                "source_lease_supported": 1,
                "dac_s_program": 1,
                "dac_s_output_unit": "dac_code_12bit",
            },
            "Board B DAC S capabilities",
        )
        if (
            caps.get("source_lease_ms_min") != 100
            or caps.get("source_lease_ms_max") != 30000
        ):
            raise ValueError("Board B source lease bounds mismatch")
        health = observed(
            "B", "health", client.request(session_b, "query", query="health")
        )
        _matches(
            health,
            {"passive": 1, "drive": 0, "adc_ok": 1, "watchdog_configured": 1},
            "Board B passive health",
        )
        b_status(enforced=False)
        a_status()

        for action in plan["requests"]:
            if cancel is not None and cancel.is_set():
                raise ValueError("DAC S upload cancelled")
            pulse()
            fields = {key: value for key, value in action.items() if key != "op"}
            state = observed(
                "B", action["op"], client.request(session_b, action["op"], **fields)
            )
            _upload_readback(action, state, plan)
            if action["op"] in ("dac_s_table_commit", "dac_s_program_commit"):
                b_status(enforced=False)
                a_status()
        a_status()
        b_status(enforced=False)  # Fresh B source-off readback immediately before RUN.
        response = client.request(
            session_b,
            "dac_s_run_program",
            lease_ms=lease_ms,
            program_crc=plan["expected_program_crc"],
        )
        started_at = time.monotonic()
        state = observed("B", "run", response)
        _matches(state, {"source_lease_ms": lease_ms}, "DAC S lease")
        playback_complete = _playback_state(state, plan)
        last_progress = state["elapsed_ms"]
        deadline = started_at + lease_ms / 1000.0 + 2.5

        while not playback_complete:
            if cancel is not None and cancel.is_set():
                raise ValueError("DAC S playback cancelled")
            if time.monotonic() >= deadline:
                raise TimeoutError("finite DAC S playback did not complete")
            pulse()
            a_status()
            state = observed(
                "B", "progress", client.request(session_b, "dac_s_program_status")
            )
            playback_complete = _playback_state(state, plan)
            if state["elapsed_ms"] < last_progress:
                raise ValueError("DAC S progress moved backwards")
            last_progress = state["elapsed_ms"]
            if not playback_complete:
                time.sleep(0.1)
        a_status()
    except Exception as exc:  # noqa: BLE001 - preserve any transport failure evidence
        primary_error = exc
    finally:
        if session_b is not None and b_identity_confirmed:
            try:
                stop_attempted = True
                stop = observed("B", "stop", client.request(session_b, "dac_s_stop"))
                _matches(
                    stop,
                    {
                        "dac_s_program": "stopped",
                        "running": 0,
                        "out": 0,
                        "dac_s_mv": "-1",
                        "source_lease_active": 0,
                    },
                    "DAC S stop",
                )
                b_status(enforced=True)
                off_verified = True
            except Exception as exc:  # noqa: BLE001 - cleanup must continue after failure
                cleanup_errors.append("Board B DAC S off unconfirmed: " + str(exc))
        if session_a is not None:
            try:
                a_status()
            except Exception as exc:  # noqa: BLE001 - cleanup must continue after failure
                cleanup_errors.append(
                    "Board A final safe status unconfirmed: " + str(exc)
                )
        for device, session in (("B", session_b), ("A", session_a)):
            if session is not None:
                try:
                    client.close_session(device)
                except Exception as exc:  # noqa: BLE001 - retain close failure evidence
                    cleanup_errors.append(device + " session close failed: " + str(exc))

    evidence = {
        "plan": plan,
        "identities": identities,
        "observations": observations,
        "raw": bytes(getattr(client, "rx", b"")),
        "transmissions": list(getattr(client, "tx", [])),
        "stop_attempted": stop_attempted,
        "dac_s_off_verified": off_verified,
        "cleanup_errors": cleanup_errors,
        "playback_complete": playback_complete,
        "lease_ms": lease_ms,
        "output_unit": "dac_code_12bit",
        "output_pin": "Board_B_PA4",
        "output_route": "Board_A_SENSE",
        "waveform_verified": False,
        "line_waveform_verified": False,
        "physical_qualification": False,
    }
    if (
        primary_error is not None
        or cleanup_errors
        or not off_verified
        or not playback_complete
    ):
        message = (
            str(primary_error)
            if primary_error is not None
            else "DAC S run or cleanup incomplete"
        )
        if cleanup_errors:
            message += "; " + "; ".join(cleanup_errors)
        raise ConnectedBDacRunError(message, evidence) from primary_error
    return {**evidence, "complete": True, "duration_ms": plan["duration_ms"]}
