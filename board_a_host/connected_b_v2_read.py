"""Bounded V2 Board B diagnostics through the native Pico dual profile.

This controller asks for typed measurements only. It requires the connected
fixture assertion, exact identities, and both boards' idle status before and
after the request. Scope and capture snapshots are fetched in the same Pico
session, where their buffers remain valid. Electrical accuracy is unverified.
"""

from __future__ import annotations

import time
from collections.abc import Set as AbstractSet
from typing import Any

from . import protocol
from .common import integer
from .connected_b_run import A_IDENTITY, B_IDENTITY, _a_safe, _b_off, _uart

ADC_CHANNELS = frozenset(
    ("LINE", "OUT", "DUMMY", "CTRL", "V18", "DACG", "DACS", "VREF")
)
HEALTH_OPS = frozenset(("v2_info", "v2_crc", "v2_temp", "v2_counters", "v2_selftest"))


class ConnectedBV2ReadError(RuntimeError):
    """A failed read with the complete received byte stream attached."""

    def __init__(self, message: str, evidence: dict[str, Any]) -> None:
        super().__init__(message)
        self.evidence = evidence


def _record(
    value: Any, required: set[str], optional: AbstractSet[str] = frozenset()
) -> dict[str, Any]:
    if (
        type(value) is not dict
        or not required <= set(value)
        or set(value) - required - optional
    ):
        raise ValueError("V2 diagnostic request fields")
    return value.copy()


def _selector(value: Any) -> int:
    if type(value) is not int or not (0 <= value <= 3 or 100 <= value <= 3200):
        raise ValueError("V2 measurement selector")
    return value


def validate(request: dict[str, Any]) -> dict[str, Any]:
    """Reject raw UART and requests outside the typed, non-driving subset."""
    if type(request) is not dict or type(request.get("op")) is not str:
        raise ValueError("typed V2 diagnostic request required")
    op = request["op"]
    if op in HEALTH_OPS:
        return _record(request, {"op"})
    if op == "v2_events":
        item = _record(request, {"op"}, {"first", "count"})
        if ("first" in item) != ("count" in item):
            raise ValueError("V2 event bounds must be supplied together")
        if "first" in item:
            integer(item["first"], 0, 2147483647, "event first")
            integer(item["count"], 1, 8, "event count")
        return item
    if op in ("v2_adc", "v2_scope"):
        item = _record(request, {"op", "channel", "samples"}, {"sample_time"})
        if type(item["channel"]) is not str or item["channel"] not in ADC_CHANNELS:
            raise ValueError("V2 ADC channel")
        integer(item["samples"], 1, 20000 if op == "v2_adc" else 8192, "samples")
        if "sample_time" in item:
            integer(item["sample_time"], 0, 7, "sample time")
        return item
    if op in ("v2_meter", "v2_capture"):
        item = _record(request, {"op", "source", "selector", "duration_ms"})
        allowed = ("LINE", "OUT") if op == "v2_meter" else ("GPU", "LINE", "OUT")
        if item["source"] not in allowed:
            raise ValueError("V2 meter/capture source")
        _selector(item["selector"])
        integer(item["duration_ms"], 1, 4000, "diagnostic duration")
        return item
    if op == "v2_delay":
        item = _record(
            request,
            {"op", "reference", "signal", "edge", "selector", "duration_ms"},
        )
        if (
            item["reference"] not in ("GPU", "LINE", "OUT")
            or item["signal"] not in ("LINE", "OUT")
            or item["reference"] == item["signal"]
            or item["edge"] not in ("R", "F")
        ):
            raise ValueError("V2 delay signal selection")
        _selector(item["selector"])
        integer(item["duration_ms"], 1, 4000, "diagnostic duration")
        return item
    raise ValueError("unsupported typed V2 diagnostic operation")


def _hex_samples(reply: dict[str, Any], count: int) -> list[int]:
    raw = protocol.unwrap_uart(reply)
    if not raw.startswith(b"OK d=") or not raw.endswith(b"\n"):
        raise ValueError("scope dump response framing")
    digits = raw[5:-1]
    if len(digits) != count * 3 or any(c not in b"0123456789ABCDEF" for c in digits):
        raise ValueError("scope dump length or digits")
    return [int(digits[index : index + 3], 16) for index in range(0, len(digits), 3)]


def _capture_samples(reply: dict[str, Any], count: int) -> list[tuple[int, int]]:
    raw = protocol.unwrap_uart(reply)
    if not raw.startswith(b"OK d=") or not raw.endswith(b"\n"):
        raise ValueError("capture dump response framing")
    values = raw[5:-1].decode("ascii").split(",")
    if len(values) != count:
        raise ValueError("capture dump count")
    samples = []
    for pair in values:
        parts = pair.split(":")
        if len(parts) != 2 or any(not part.isdecimal() for part in parts):
            raise ValueError("capture dump pair")
        samples.append((int(parts[0]), int(parts[1])))
    return samples


def run(
    client: Any,
    request: dict[str, Any],
    *,
    qualified_fixture: bool = False,
    cancel: Any | None = None,
) -> dict[str, Any]:
    """Run one bounded diagnostic and retrieve its associated snapshot data."""
    if qualified_fixture is not True:
        raise ValueError("connected fixture qualification required")
    checked = validate(request)
    if cancel is not None and cancel.is_set():
        raise ValueError("V2 diagnostic cancelled before device access")

    session_a: int | None = None
    session_b: int | None = None
    identities: dict[str, Any] = {}
    observations: list[dict[str, Any]] = []
    cleanup_errors: list[str] = []
    primary_error: Exception | None = None
    summary: dict[str, Any] = {}
    samples: list[Any] = []
    heartbeat_at = time.monotonic()

    def observed(device: str, label: str, reply: dict[str, Any]) -> dict[str, Any]:
        parsed = _uart(reply, device)
        observations.append(
            {"device": device, "label": label, "reply": reply, "parsed": parsed}
        )
        return parsed

    def a_status() -> dict[str, Any]:
        if session_a is None:
            raise ValueError("Board A session not open")
        reply = client.request(session_a, "query", query="status")
        state = _a_safe(reply)
        observations.append(
            {"device": "A", "label": "status", "reply": reply, "parsed": state}
        )
        return state

    def b_status() -> dict[str, Any]:
        if session_b is None:
            raise ValueError("Board B session not open")
        reply = client.request(session_b, "query", query="status")
        state = _b_off(reply, require_enforced=False)
        observations.append(
            {"device": "B", "label": "status", "reply": reply, "parsed": state}
        )
        if state.get("watch") != 0:
            raise ValueError("Board B edge capture remains active")
        return state

    def pulse() -> None:
        nonlocal heartbeat_at
        if time.monotonic() - heartbeat_at >= 1.0:
            for session in (session_a, session_b):
                if session is not None:
                    client.request(session, "keepalive")
            heartbeat_at = time.monotonic()

    def refresh_before_measurement() -> None:
        nonlocal heartbeat_at
        for session in (session_a, session_b):
            if session is not None:
                client.request(session, "keepalive")
        heartbeat_at = time.monotonic()

    try:
        hello = client.discover()
        identities["Pico"] = hello
        expected_hello = {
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
        }
        if any(hello.get(key) != value for key, value in expected_hello.items()):
            raise ValueError("exact connected dual-mode Pico required")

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
            raise ValueError("Board A connected identity mismatch")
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
        b_status()
        a_status()

        if cancel is not None and cancel.is_set():
            raise ValueError("V2 diagnostic cancelled")
        refresh_before_measurement()
        fields = {key: value for key, value in checked.items() if key != "op"}
        previous_timeout = getattr(client, "timeout_s", None)
        if previous_timeout is not None and "duration_ms" in checked:
            client.timeout_s = max(previous_timeout, checked["duration_ms"] / 1000 + 3)
        try:
            summary = observed(
                "B",
                checked["op"],
                client.request(session_b, checked["op"], **fields),
            )
        finally:
            if previous_timeout is not None:
                client.timeout_s = previous_timeout
        pulse()

        if checked["op"] == "v2_scope":
            count = integer(summary.get("n"), 1, checked["samples"], "scope count")
            for offset in range(0, count, 32):
                if cancel is not None and cancel.is_set():
                    raise ValueError("V2 scope dump cancelled")
                pulse()
                length = min(32, count - offset)
                reply = client.request(
                    session_b, "v2_scope_dump", offset=offset, count=length
                )
                observed("B", "v2_scope_dump", reply)
                samples.extend(_hex_samples(reply, length))
        elif checked["op"] in ("v2_capture", "v2_delay"):
            count = integer(summary.get("snap"), 0, 2048, "capture snapshots")
            for offset in range(0, count, 16):
                if cancel is not None and cancel.is_set():
                    raise ValueError("V2 capture dump cancelled")
                pulse()
                length = min(16, count - offset)
                reply = client.request(
                    session_b, "v2_capture_dump", offset=offset, count=length
                )
                observed("B", "v2_capture_dump", reply)
                samples.extend(_capture_samples(reply, length))
        a_status()
        b_status()
    except Exception as exc:  # noqa: BLE001 - preserve partial transport evidence
        primary_error = exc
    finally:
        for device, session in (("B", session_b), ("A", session_a)):
            if session is not None:
                try:
                    client.close_session(device)
                except Exception as exc:  # noqa: BLE001 - retain cleanup failure evidence
                    cleanup_errors.append(device + " session close failed: " + str(exc))

    evidence = {
        "request": checked,
        "identities": identities,
        "observations": observations,
        "raw": bytes(getattr(client, "rx", b"")),
        "transmissions": list(getattr(client, "tx", [])),
        "cleanup_errors": cleanup_errors,
        "summary": summary,
        "samples": samples,
        "sample_count": len(samples),
        "sample_format": (
            "adc_code_12bit"
            if checked["op"] == "v2_scope"
            else "raw_capture_pair"
            if checked["op"] in ("v2_capture", "v2_delay")
            else None
        ),
        "diagnostic_passed": (
            summary.get("pass") == 1
            if checked["op"] == "v2_selftest"
            else summary.get("same") == 1
            if checked["op"] == "v2_crc"
            else None
        ),
        "waveform_verified": False,
        "physical_qualification": False,
    }
    if primary_error is not None or cleanup_errors:
        message = (
            str(primary_error)
            if primary_error is not None
            else "V2 read cleanup incomplete"
        )
        if cleanup_errors:
            message += "; " + "; ".join(cleanup_errors)
        raise ConnectedBV2ReadError(message, evidence) from primary_error
    return {**evidence, "complete": True}
