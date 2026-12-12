"""Explicit supervised native Pico transport for passive and connected runs.

Recognition, analysis, and exploration do not open this transport. Connected
HRTIM runs use it only through the explicit supervised run controller.
Connection loss closes the session; reconnect is a fresh discovery, never replay.
"""

import collections
import secrets
import threading
import time
from typing import Any

from . import protocol
from .common import integer


class Client:
    def __init__(self, port, timeout_s=2.5, on_record=None):
        if isinstance(port, str):
            import serial

            self.port = serial.Serial(
                port, baudrate=115200, timeout=0.05, write_timeout=1
            )
        else:
            self.port = port
        self.timeout_s = timeout_s
        self.decoder = protocol.Decoder()
        self.queue: collections.deque[dict[str, Any]] = collections.deque()
        self.seq = {0: 0}
        self.sessions = {}
        self.rx = bytearray()
        self.tx = []
        self.on_record = on_record
        self.closed = False
        self.hello = None
        self.data_sequences = {}

    def poll(self):
        raw = self.port.read(4096)
        if raw:
            if len(self.rx) + len(raw) > 64 * 1024 * 1024:
                raise ValueError("recording byte budget exceeded")
            self.rx.extend(raw)
            for p in self.decoder.feed(raw):
                if p["type"] == protocol.MEASUREMENT:
                    expected = self.data_sequences.get(p["session"], 0)
                    p["sequence_gap"] = p["sequence"] != expected
                    self.data_sequences[p["session"]] = p["sequence"] + 1
                    if self.on_record:
                        self.on_record(p)
                self.queue.append(p)
        return bool(raw)

    def request(self, session, op, **params):
        if self.closed or session not in self.seq:
            raise ValueError("closed or unknown session")
        sequence = self.seq[session]
        self.seq[session] += 1
        raw = protocol.packet(
            protocol.REQUEST, session, sequence, dict(op=op, **params)
        )
        if self.port.write(raw) != len(raw):
            raise OSError("partial USB request write")
        self.tx.append(
            {
                "monotonic_s": time.monotonic(),
                "session": session,
                "sequence": sequence,
                "request_hex": raw.hex(),
            }
        )
        deadline = time.monotonic() + self.timeout_s
        while time.monotonic() < deadline:
            self.poll()
            for p in tuple(self.queue):
                if (
                    p["type"] in (protocol.RESPONSE, protocol.ERROR)
                    and p["session"] == session
                    and p["sequence"] == sequence
                ):
                    self.queue.remove(p)
                    if p["type"] == protocol.ERROR or p["payload"].get("ok") is False:
                        raise ValueError(
                            "device rejected " + op + ": " + str(p["payload"])
                        )
                    return p["payload"]
            if len(self.queue) > 50000:
                raise ValueError("host queue limit")
        raise TimeoutError("no bounded response to " + op)

    def discover(self):
        info = self.request(0, "hello")
        if (
            info.get("ok") is not True
            or info.get("firmware") != "pico_v61"
            or info.get("version") != 61
            or info.get("protocol") != 1
        ):
            raise ValueError("unexpected native Pico identity")
        profile = info.get("a_profile", "standalone")
        if profile in (
            "connected_v43_v61",
            "connected_v43_v62",
            "connected_v43_v63",
            "connected_v43_v64",
            "connected_v43_v65",
            "connected_v43_v66",
            "connected_v43_v67",
            "connected_v43_v68",
            "connected_v43_v69",
            "connected_v43_v70",
            "connected_v43_v71",
            "connected_v43_v72",
            "connected_v43_v73",
            "connected_v43_v74",
            "connected_v43_v74_measure",
            "connected_v43_v75_measure",
            "connected_v43_v76_measure",
            "connected_v43_v77_measure",
            "connected_v43_v78_measure",
            "weact_stm32g474ceu6_fi_dev",
        ):
            expected_extension = {
                "connected_v43_v61": "connected_a_v61",
                "connected_v43_v62": "connected_a_v62",
                "connected_v43_v63": "connected_a_v63",
                "connected_v43_v64": "connected_a_v64",
                "connected_v43_v65": "connected_a_v65",
                "connected_v43_v66": "connected_a_v66",
                "connected_v43_v67": "connected_a_v67",
                "connected_v43_v68": "connected_a_v68",
                "connected_v43_v69": "connected_a_v69",
                "connected_v43_v70": "connected_a_v70",
                "connected_v43_v71": "connected_a_v71",
                "connected_v43_v72": "connected_a_v72",
                "connected_v43_v73": "connected_a_v73",
                "connected_v43_v74": "connected_a_v74",
                "connected_v43_v74_measure": "connected_a_v74",
                "connected_v43_v75_measure": "connected_a_v75",
                "connected_v43_v76_measure": "connected_a_v76",
                "connected_v43_v77_measure": "connected_a_v77",
                "connected_v43_v78_measure": "connected_a_v78",
                "weact_stm32g474ceu6_fi_dev": "weact_stm32g474ceu6_fi_dev",
            }[profile]
            if (
                info.get("a_control") is not True
                or info.get("measurement_only") is not False
                or info.get("a_expected") != "dutbus"
                or info.get("a_version") != 3
                or info.get("a_baud") != 921600
                or info.get("a_identity_tokens")
                != f"fw=dutbus ver=3 ext={expected_extension} profile=connected_hrtim"
            ):
                raise ValueError("connected V4.3 Pico profile not verified")
        elif profile == "connected_v43_legacy":
            if (
                ("a_control" in info and info["a_control"] is not False)
                or info.get("measurement_only") is not True
                or info.get("a_expected") != "dutbus"
                or info.get("a_version") != 3
                or info.get("a_baud") != 921600
            ):
                raise ValueError("legacy connected Pico profile not verified")
        elif profile == "standalone":
            if (
                ("a_control" in info and info["a_control"] is not False)
                or info.get("measurement_only") is not True
                or info.get("a_expected", "lab_v61") != "lab_v61"
                or info.get("a_baud", 115200) != 115200
            ):
                raise ValueError("standalone Pico profile not verified")
        else:
            raise ValueError("unknown native Pico A profile")
        b_profile = info.get("b_profile", "monitor_v61")
        if profile == "weact_stm32g474ceu6_fi_dev":
            expected_b_tokens = {
                "connected_b_v61": (
                    "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
                ),
                "weact_stm32g474ceu6_target_sim_dev": (
                    "fw=tester ver=3 ext=weact_stm32g474ceu6_target_sim_dev "
                    "profile=dual_mode acq=1"
                ),
            }
            if b_profile not in expected_b_tokens or (
                info.get("b_expected") != "tester"
                or info.get("b_identity_tokens") != expected_b_tokens[b_profile]
            ):
                raise ValueError("development Board B Pico profile not verified")
        elif b_profile == "connected_b_v61":
            if (
                profile
                not in (
                    "connected_v43_v61",
                    "connected_v43_v62",
                    "connected_v43_v63",
                    "connected_v43_v64",
                    "connected_v43_v65",
                    "connected_v43_v66",
                    "connected_v43_v67",
                    "connected_v43_v68",
                    "connected_v43_v69",
                    "connected_v43_v70",
                    "connected_v43_v71",
                    "connected_v43_v72",
                    "connected_v43_v73",
                    "connected_v43_v74",
                    "connected_v43_v74_measure",
                    "connected_v43_v75_measure",
                    "connected_v43_v76_measure",
                    "connected_v43_v77_measure",
                    "connected_v43_v78_measure",
                )
                or info.get("b_expected") != "tester"
                or info.get("b_identity_tokens")
                != "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
            ):
                raise ValueError("connected Board B Pico profile not verified")
        elif b_profile != "monitor_v61":
            raise ValueError("unknown native Pico B profile")
        self.hello = info
        return info

    def open(self, device, *, loader=False):
        if device not in ("A", "B") or device in self.sessions:
            raise ValueError("device session")
        if self.hello is None:
            raise ValueError("native Pico profile has not been discovered")
        if loader and (
            device != "B"
            or self.hello.get("a_profile") != "weact_stm32g474ceu6_fi_dev"
            or self.hello.get("b_profile") != "weact_stm32g474ceu6_target_sim_dev"
        ):
            raise ValueError("development loader profile required")
        ident = secrets.randbelow(0xFFFFFFFE) + 1
        while ident in self.seq:
            ident = secrets.randbelow(0xFFFFFFFE) + 1
        self.seq[ident] = 0
        reply = self.request(ident, "open", device=device)
        line = protocol.uart_line(protocol.unwrap_uart(reply))
        profile = self.hello.get("a_profile", "standalone")
        if device == "B":
            if loader:
                app_identity = (
                    line.get("fw") == "tester"
                    and line.get("ver") == 3
                    and line.get("baud") == 921600
                    and line.get("ext")
                    in (
                        "connected_b_v61",
                        "weact_stm32g474ceu6_target_sim_dev",
                    )
                    and line.get("profile") == "dual_mode"
                    and line.get("acq") == 1
                )
                loader_identity = (
                    line.get("fw") == "tboot"
                    and line.get("ver") == 1
                    and line.get("app") in (0, 1)
                    and line.get("psz") in (2048, 4096)
                    and isinstance(line.get("len"), int)
                    and 0 <= line["len"] <= 0x0003C000 - 8
                )
                valid = app_identity or loader_identity
            elif self.hello.get("b_profile") in (
                "connected_b_v61",
                "weact_stm32g474ceu6_target_sim_dev",
            ):
                expected_extension = self.hello["b_profile"]
                valid = (
                    line.get("fw") == "tester"
                    and line.get("ver") == 3
                    and line.get("baud") == 921600
                    and line.get("ext") == expected_extension
                    and line.get("profile") == "dual_mode"
                    and line.get("acq") == 1
                )
            else:
                valid = line.get("fw") == "monitor_v61" and line.get("ver") == 61
        elif profile == "standalone":
            valid = line.get("fw") == "lab_v61" and line.get("ver") == 61
        else:
            valid = (
                line.get("fw") == "dutbus"
                and line.get("ver") == 3
                and line.get("baud") == 921600
            )
            if profile in (
                "connected_v43_v61",
                "connected_v43_v62",
                "connected_v43_v63",
                "connected_v43_v64",
                "connected_v43_v65",
                "connected_v43_v66",
                "connected_v43_v67",
                "connected_v43_v68",
                "connected_v43_v69",
                "connected_v43_v70",
                "connected_v43_v71",
                "connected_v43_v72",
                "connected_v43_v73",
                "connected_v43_v74",
                "connected_v43_v74_measure",
                "connected_v43_v75_measure",
                "connected_v43_v76_measure",
                "connected_v43_v77_measure",
                "connected_v43_v78_measure",
                "weact_stm32g474ceu6_fi_dev",
            ):
                expected_extension = {
                    "connected_v43_v61": "connected_a_v61",
                    "connected_v43_v62": "connected_a_v62",
                    "connected_v43_v63": "connected_a_v63",
                    "connected_v43_v64": "connected_a_v64",
                    "connected_v43_v65": "connected_a_v65",
                    "connected_v43_v66": "connected_a_v66",
                    "connected_v43_v67": "connected_a_v67",
                    "connected_v43_v68": "connected_a_v68",
                    "connected_v43_v69": "connected_a_v69",
                    "connected_v43_v70": "connected_a_v70",
                    "connected_v43_v71": "connected_a_v71",
                    "connected_v43_v72": "connected_a_v72",
                    "connected_v43_v73": "connected_a_v73",
                    "connected_v43_v74": "connected_a_v74",
                    "connected_v43_v74_measure": "connected_a_v74",
                    "connected_v43_v75_measure": "connected_a_v75",
                    "connected_v43_v76_measure": "connected_a_v76",
                    "connected_v43_v77_measure": "connected_a_v77",
                    "connected_v43_v78_measure": "connected_a_v78",
                    "weact_stm32g474ceu6_fi_dev": "weact_stm32g474ceu6_fi_dev",
                }[profile]
                valid = (
                    valid
                    and line.get("ext") == expected_extension
                    and line.get("profile") == "connected_hrtim"
                )
        if not valid:
            raise ValueError("wrong connected firmware")
        self.sessions[device] = ident
        return ident, reply

    def open_loader_b(self):
        return self.open("B", loader=True)

    def close_session(self, device):
        ident = self.sessions.get(device)
        if ident is not None:
            try:
                return self.request(ident, "close")
            finally:
                self.sessions.pop(device, None)

    def close(self):
        if self.closed:
            return
        try:
            for device in tuple(self.sessions):
                try:
                    self.close_session(device)
                except (OSError, ValueError, TimeoutError):
                    pass
        finally:
            self.closed = True
            self.port.close()


def ports():
    import serial.tools.list_ports

    return [
        {
            "port": p.device,
            "description": p.description,
            "serial_number": p.serial_number,
            "vid": p.vid,
            "pid": p.pid,
        }
        for p in serial.tools.list_ports.comports()
    ]


def validate_acquisition(config):
    allowed = {
        "mask",
        "interval_ms",
        "oversample",
        "mode",
        "frames",
        "duration_ms",
        "thresholds",
    }
    if type(config) is not dict or set(config) - allowed:
        raise ValueError("unknown acquisition fields")
    out = {
        "mask": 1,
        "interval_ms": 100,
        "oversample": 4,
        "mode": "finite",
        "frames": 20,
        "duration_ms": 2500,
        "thresholds": [],
    }
    out.update(config)
    mask = integer(out["mask"], 1, 7, "mask")
    interval = integer(out["interval_ms"], 10, 10000, "interval_ms")
    samples = integer(out["oversample"], 1, 16, "oversample")
    duration = integer(out["duration_ms"], interval, 120000, "duration_ms")
    if out["mode"] not in ("finite", "stream"):
        raise ValueError("acquisition mode")
    frames = integer(out["frames"], 0, 100000, "frames")
    if (out["mode"] == "stream" and frames != 0) or (
        out["mode"] == "finite" and not 1 <= frames <= duration // interval
    ):
        raise ValueError("frame count does not fit acquisition window")
    if bin(mask).count("1") * (320 + 10 * samples) * 1000 > 55296 * interval:
        raise ValueError("requested configuration exceeds conservative UART budget")
    if type(out["thresholds"]) is not list or len(out["thresholds"]) > 3:
        raise ValueError("threshold list")
    seen = set()
    for t in out["thresholds"]:
        if type(t) is not dict or set(t) != {"channel", "low_mv", "high_mv"}:
            raise ValueError("threshold fields")
        channel = integer(t["channel"], 0, 2, "channel")
        low = integer(t["low_mv"], 0, 3299, "low_mv")
        integer(t["high_mv"], low + 1, 3300, "high_mv")
        if channel in seen:
            raise ValueError("duplicate threshold channel")
        seen.add(channel)
    return out


def capture(client, config, cancel=None, progress=None, include_a=False):
    config = validate_acquisition(config)
    cancel = cancel or threading.Event()
    terminal = False
    cancelled = False
    identities = {"Pico": client.discover()}
    if include_a:
        _, reply = client.open("A")
        identities["A"] = reply
    sid, reply = client.open("B")
    identities["B"] = reply
    capabilities = client.request(sid, "query", query="capabilities")
    health = client.request(sid, "query", query="health")
    caps = protocol.uart_line(protocol.unwrap_uart(capabilities))
    healthy = protocol.uart_line(protocol.unwrap_uart(health))
    if (
        caps.get("drive") != 0
        or caps.get("simultaneous") != 0
        or healthy.get("passive") != 1
        or healthy.get("adc_ok") != 1
        or healthy.get("watchdog_configured") != 1
    ):
        raise ValueError("passive acquisition readiness failed")
    client.request(
        sid,
        "configure",
        mask=config["mask"],
        interval_ms=config["interval_ms"],
        oversample=config["oversample"],
    )
    for t in config["thresholds"]:
        client.request(sid, "channel", **t)
    channel_snapshots = [
        client.request(sid, "channel_config", channel=i)
        for i in range(3)
        if config["mask"] & (1 << i)
    ]
    client.request(
        sid,
        "start",
        mode=config["mode"],
        frames=config["frames"],
        duration_ms=config["duration_ms"],
    )
    deadline = time.monotonic() + config["duration_ms"] / 1000 + 5
    heartbeat = time.monotonic()
    n = 0
    last_status = heartbeat
    while time.monotonic() < deadline and not terminal:
        if cancel.is_set() and not cancelled:
            client.request(sid, "stop")
            cancelled = True
            deadline = min(deadline, time.monotonic() + 5)
        client.poll()
        retained: collections.deque[dict[str, Any]] = collections.deque()
        while client.queue:
            p = client.queue.popleft()
            if p["type"] == protocol.ERROR:
                raise ValueError("asynchronous transport failure: " + str(p["payload"]))
            if p["type"] == protocol.MEASUREMENT and p["session"] == sid:
                body = p["payload"]
                wire = protocol.unwrap_uart(body)
                line = protocol.uart_line(wire, True)
                if line["kind"] == "E":
                    terminal = True
                if line["kind"] == "R":
                    n += 1
                if progress:
                    progress(
                        {
                            "records": n,
                            "line": line,
                            "pico": body,
                            "sequence_gap": p.get("sequence_gap", False),
                        }
                    )
            else:
                retained.append(p)
        client.queue = retained
        now = time.monotonic()
        if now - heartbeat >= 1:
            client.request(sid, "keepalive")
            if include_a:
                client.request(client.sessions["A"], "keepalive")
            heartbeat = now
        if now - last_status >= 2:
            status = client.request(sid, "query", query="acq_status")
            if progress:
                progress(
                    {
                        "records": n,
                        "status": protocol.uart_line(protocol.unwrap_uart(status)),
                    }
                )
            last_status = now
    if not terminal:
        try:
            client.request(sid, "stop")
        finally:
            raise TimeoutError("terminal acquisition report not received")
    client.close_session("B")
    if include_a:
        client.close_session("A")
    result = protocol.review(
        bytes(client.rx),
        "simulated"
        if client.hello and client.hello.get("simulation") is True
        else "instrument-recorded-unverified",
    )
    return {
        "report": result,
        "raw": bytes(client.rx),
        "transmissions": list(client.tx),
        "identities": identities,
        "capabilities": capabilities,
        "health": health,
        "channel_snapshots": channel_snapshots,
        "cancelled": cancelled,
    }
