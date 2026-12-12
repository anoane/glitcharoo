"""Finite dual-mode Board B source run on the typed native Pico profile.

The caller owns the transport. This module never retries a request, infers an
electrical waveform from a command acknowledgement, or opens a device before
the caller explicitly marks the fixture qualified.
"""

from __future__ import annotations

import time
from typing import Any

from . import connected_b_plan, protocol

A_IDENTITY = "fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim"
B_IDENTITY = "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"


class ConnectedBRunError(RuntimeError):
    """A failed run with all raw bytes and transmitted requests still attached."""

    def __init__(self, message: str, evidence: dict[str, Any]) -> None:
        super().__init__(message)
        self.evidence = evidence


def _uart(reply: dict[str, Any], device: str) -> dict[str, Any]:
    if reply.get("ok") is not True or reply.get("device") != device:
        raise ValueError("unexpected " + device + " UART envelope")
    line = protocol.uart_line(protocol.unwrap_uart(reply))
    if line.get("kind") != "OK":
        raise ValueError(device + " did not acknowledge command")
    return line


def _a_safe(reply: dict[str, Any]) -> dict[str, Any]:
    state = _uart(reply, "A")
    expected = {
        "armed": 0,
        "out": 0,
        "flt": 0,
        "pa9": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    if any(state.get(key) != value for key, value in expected.items()):
        raise ValueError("Board A is not disarmed, fault-free, and protected")
    if state.get("pa10") not in (0, 1):
        raise ValueError("Board A PA10 state is not definite")
    return state


def _b_off(reply: dict[str, Any], *, require_enforced: bool) -> dict[str, Any]:
    state = _uart(reply, "B")
    if (
        state.get("out") != "Z"
        or state.get("dacs") not in ("-1", -1)
        or state.get("dacg") not in ("-1", -1)
        or state.get("drive") != 0
        or state.get("passive") != 1
        or state.get("source_lease_enforced")
        not in ((1,) if require_enforced else (0, 1))
        or state.get("source_lease_active") != 0
        or state.get("source_lease_left_ms") != 0
        or state.get("acq_busy") != 0
        or state.get("acq_state") not in ("idle", "complete", "cancelled")
    ):
        raise ValueError("Board B output or acquisition is not safely idle")
    return state


def _b_leased(reply: dict[str, Any]) -> dict[str, Any]:
    state = _uart(reply, "B")
    if (
        state.get("source_lease_enforced") != 1
        or state.get("source_lease_active") != 1
        or type(state.get("source_lease_left_ms")) is not int
        or state["source_lease_left_ms"] <= 0
        or state.get("acq_busy") != 0
        or state.get("acq_state") not in ("idle", "complete", "cancelled")
    ):
        raise ValueError("Board B source lease or acquisition state changed")
    return state


def _action_state(action: dict[str, Any], state: dict[str, Any]) -> None:
    op = action["op"]
    if op == "gpu_out":
        expected = {"z": "Z", "low": 0, "on": 1}[action["mode"]]
        if state.get("out") != expected:
            raise ValueError("GPU output readback mismatch")
    elif op == "gpu_period" and state.get("per") != action["period_counts"]:
        raise ValueError("GPU period readback mismatch")
    elif op == "gpu_duty" and state.get("cmp") != action["compare_counts"]:
        raise ValueError("GPU compare readback mismatch")
    elif op in ("dac_s", "dac_g"):
        key = "dacs" if op == "dac_s" else "dacg"
        expected = "-1" if action.get("mode") == "off" else action["millivolts"]
        if state.get(key) != expected:
            raise ValueError("Board B DAC readback mismatch")


def _evidence(
    client: Any, plan: dict[str, Any], observations: list[dict[str, Any]]
) -> dict[str, Any]:
    return {
        "plan": plan,
        "raw": bytes(getattr(client, "rx", b"")),
        "transmissions": list(getattr(client, "tx", [])),
        "observations": list(observations),
        "waveform_verified": False,
        "physical_qualification": False,
    }


def _request_action(
    client: Any, session: int, action: dict[str, Any]
) -> dict[str, Any]:
    fields = {key: value for key, value in action.items() if key != "op"}
    if action["op"] != "gpu_gap" or not hasattr(client, "timeout_s"):
        return client.request(session, action["op"], **fields)
    previous_timeout = client.timeout_s
    client.timeout_s = max(previous_timeout, 3.0 + action["duration_us"] / 1000000.0)
    try:
        return client.request(session, action["op"], **fields)
    finally:
        client.timeout_s = previous_timeout


def run(
    client: Any,
    profile: dict[str, Any],
    *,
    qualified_fixture: bool = False,
    cancel: Any | None = None,
) -> dict[str, Any]:
    """Execute a planned B source window, proving command and safe-state readback.

    A qualified_fixture flag is required before the first transport request.
    The result is command evidence; it does not verify a waveform on any wire.
    """
    if qualified_fixture is not True:
        raise ValueError("connected fixture qualification required")
    plan = connected_b_plan.plan(profile)
    if plan["duration_ms"] + 100 > plan["lease_ms"]:
        raise ValueError("source lease needs at least 100 ms cleanup margin")
    if (
        sum(
            action.get("duration_us", 0)
            for action in plan["requests"][1:-1]
            if action["op"] == "gpu_gap"
        )
        > plan["duration_ms"] * 1000
    ):
        raise ValueError("GPU gaps exceed planned source window")
    if cancel is not None and cancel.is_set():
        raise ValueError("source run cancelled before device access")

    session_a: int | None = None
    session_b: int | None = None
    observations: list[dict[str, Any]] = []
    identities: dict[str, Any] = {}
    primary_error: Exception | None = None
    cleanup_errors: list[str] = []
    source_off_verified = False
    elapsed_ms = 0
    started_at = 0.0
    heartbeat_at = time.monotonic()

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

    def b_status(leased: bool, *, require_enforced: bool = True) -> dict[str, Any]:
        if session_b is None:
            raise ValueError("Board B session not open")
        reply = client.request(session_b, "query", query="status")
        state = (
            _b_leased(reply)
            if leased
            else _b_off(reply, require_enforced=require_enforced)
        )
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
        if (
            hello.get("ok") is not True
            or hello.get("firmware") != "pico_v61"
            or hello.get("version") != 61
            or hello.get("protocol") != 1
            or hello.get("a_profile") != "connected_v43_v61"
            or hello.get("a_control") is not True
            or hello.get("measurement_only") is not False
            or hello.get("a_identity_tokens") != A_IDENTITY
            or hello.get("b_profile") != "connected_b_v61"
            or hello.get("b_expected") != "tester"
            or hello.get("b_identity_tokens") != B_IDENTITY
        ):
            raise ValueError("exact connected dual-mode Pico profile required")

        session_a, a_identity = client.open("A")
        identities["A"] = a_identity
        a_line = observed("A", "identity", a_identity)
        if any(
            a_line.get(key) != value
            for key, value in {
                "fw": "dutbus",
                "ver": 3,
                "ext": "connected_a_v61",
                "profile": "connected_hrtim",
                "baud": 921600,
                "dll": 1,
            }.items()
        ):
            raise ValueError("Board A connected identity or DLL mismatch")
        a_status()

        session_b, b_identity = client.open("B")
        identities["B"] = b_identity
        b_line = observed("B", "identity", b_identity)
        if any(
            b_line.get(key) != value
            for key, value in {
                "fw": "tester",
                "ver": 3,
                "ext": "connected_b_v61",
                "profile": "dual_mode",
                "acq": 1,
                "baud": 921600,
            }.items()
        ):
            raise ValueError("Board B connected identity mismatch")
        caps = observed(
            "B",
            "capabilities",
            client.request(session_b, "query", query="capabilities"),
        )
        if any(
            caps.get(key) != value
            for key, value in {
                "firmware": "connected_b_v61",
                "drive_capable": 1,
                "simultaneous": 0,
                "source_lease_supported": 1,
                "source_lease_ms_min": 100,
                "source_lease_ms_max": 30000,
            }.items()
        ):
            raise ValueError("Board B source capabilities mismatch")
        health = observed(
            "B", "health", client.request(session_b, "query", query="health")
        )
        if any(
            health.get(key) != value
            for key, value in {
                "passive": 1,
                "drive": 0,
                "adc_ok": 1,
                "watchdog_configured": 1,
            }.items()
        ):
            raise ValueError("Board B passive health mismatch")
        b_status(False, require_enforced=False)
        a_status()

        lease_reply = client.request(
            session_b, "source_lease", lease_ms=plan["lease_ms"]
        )
        lease = observed("B", "lease_start", lease_reply)
        if (
            lease.get("source_lease_ms") != plan["lease_ms"]
            or lease.get("source_lease_active") != 1
        ):
            raise ValueError("Board B source lease readback mismatch")
        started_at = time.monotonic()
        initially_leased = b_status(True)
        if (
            initially_leased.get("out") != "Z"
            or initially_leased.get("dacs") not in ("-1", -1)
            or initially_leased.get("dacg") not in ("-1", -1)
            or initially_leased.get("drive") != 0
            or initially_leased.get("passive") != 1
        ):
            raise ValueError(
                "Board B drove an output when only its lease was requested"
            )
        a_status()

        for action in plan["requests"][1:-1]:
            if cancel is not None and cancel.is_set():
                raise ValueError("connected Board B source run cancelled")
            if time.monotonic() >= started_at + plan["duration_ms"] / 1000.0:
                raise TimeoutError("source actions exceeded planned duration")
            pulse()
            response = _request_action(client, session_b, action)
            observed("B", action["op"], response)
            state = b_status(True)
            _action_state(action, state)
            a_status()

        deadline = started_at + plan["duration_ms"] / 1000.0
        while time.monotonic() < deadline:
            if cancel is not None and cancel.is_set():
                raise ValueError("connected Board B source run cancelled")
            pulse()
            a_status()
            b_status(True)
            remaining = deadline - time.monotonic()
            if remaining > 0:
                time.sleep(min(0.05, remaining))
        elapsed_ms = max(0, int((time.monotonic() - started_at) * 1000))
        b_status(True)
        a_status()
    except Exception as exc:  # noqa: BLE001 - retain failures for safe cleanup
        primary_error = exc
    finally:
        if started_at:
            elapsed_ms = max(elapsed_ms, int((time.monotonic() - started_at) * 1000))
        if session_b is not None:
            try:
                off_reply = client.request(session_b, "source_lease", lease_ms=0)
                off = observed("B", "lease_stop", off_reply)
                if (
                    off.get("source_lease_ms") != 0
                    or off.get("source_lease_active") != 0
                ):
                    raise ValueError("Board B source-off acknowledgement mismatch")
                b_status(False)
                source_off_verified = True
            except Exception as exc:  # noqa: BLE001 - source-off verification is mandatory
                cleanup_errors.append("Board B source-off unconfirmed: " + str(exc))
        if session_a is not None:
            try:
                a_status()
            except Exception as exc:  # noqa: BLE001 - preserve final A readback failure
                cleanup_errors.append(
                    "Board A final safe status unconfirmed: " + str(exc)
                )
        for device in ("B", "A"):
            if device in getattr(client, "sessions", {}):
                try:
                    client.close_session(device)
                except Exception as exc:  # noqa: BLE001 - record session-close failure
                    cleanup_errors.append(device + " session close failed: " + str(exc))

    evidence = _evidence(client, plan, observations)
    evidence["identities"] = identities
    evidence["source_off_verified"] = source_off_verified
    evidence["cleanup_errors"] = cleanup_errors
    evidence["elapsed_ms"] = elapsed_ms
    if primary_error is not None or cleanup_errors or not source_off_verified:
        message = (
            str(primary_error)
            if primary_error is not None
            else "source cleanup incomplete"
        )
        if cleanup_errors:
            message += "; " + "; ".join(cleanup_errors)
        raise ConnectedBRunError(message, evidence) from primary_error
    return {
        **evidence,
        "complete": True,
        "lease_ms": plan["lease_ms"],
        "duration_ms": plan["duration_ms"],
    }
