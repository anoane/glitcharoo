"""Deterministic software-only three-device fixtures; never opens a device.

The native binary and Board B record serializers are exercised end-to-end. Every
fixture marks its provenance simulated; elapsed timestamps are synthetic counters,
not time spent executing this model or electrical timing measurements.
"""

import binascii

from . import protocol
from .live import validate_acquisition


def crc_line(text):
    body = text.encode("ascii")
    return (
        body
        + b" crc="
        + f"{binascii.crc32(body) & 0xFFFFFFFF:08x}".encode("ascii")
        + b"\n"
    )


def _identity(device):
    name = "lab_v61" if device == "A" else "monitor_v61"
    return f"OK fw={name} ver=61 baud=921600 clk=SIMULATED rst=SIMULATED uid0=0 uid1=0 uid2=0\n".encode()


def _threshold(config, channel):
    return next(
        (t for t in config["thresholds"] if t["channel"] == channel),
        {"low_mv": 500, "high_mv": 2500},
    )


def record_line(config, frame, channel, sequence, capture=1, start_tick_us=1000000):
    """Use the firmware's integer mean, VDDA, voltage and classifier rules."""
    n = config["oversample"]
    threshold = _threshold(config, channel)
    triangle = (frame % 32) if frame % 32 < 16 else 31 - frame % 32
    base = 300 + channel * 700 + triangle * 40
    codes = [base + (i % 5) for i in range(n)]
    refs = [1500] * n
    raw = (sum(codes) + n // 2) // n
    reference = (sum(refs) + n // 2) // n
    supply = (3000 * 1500 + reference // 2) // reference
    mv = (raw * supply + 4095 // 2) // 4095
    logic = 0 if mv < threshold["low_mv"] else 1 if mv > threshold["high_mv"] else 2
    enabled = [i for i in range(3) if config["mask"] & (1 << i)]
    aperture = 50 + 20 * n
    offset = enabled.index(channel) * aperture
    fields = {
        "capture": capture,
        "seq": sequence,
        "frame": frame,
        "channel": channel,
        "tick_us": (start_tick_us + frame * config["interval_ms"] * 1000 + offset)
        & 0xFFFFFFFF,
        "raw": raw,
        "ref": reference,
        "cal": 1500,
        "vdda_mv": supply,
        "mv": mv,
        "bits": logic,
        "samples": n,
        "codes": ",".join(map(str, codes)),
        "refs": ",".join(map(str, refs)),
        "late_us": offset,
        "duration_us": aperture,
    }
    return crc_line("R " + " ".join(f"{key}={value}" for key, value in fields.items()))


def _terminal(config, frames, records, reason="count", capture=1):
    channels = bin(config["mask"]).count("1")
    aperture = 50 + 20 * config["oversample"]
    complete = reason in ("count", "duration") and frames > 0
    elapsed = max(0, frames - 1) * config["interval_ms"] * 1000 + channels * aperture
    if reason == "duration":
        elapsed = config["duration_ms"] * 1000
    fields = {
        "state": "complete" if complete else "cancelled",
        "reason": reason,
        "capture": capture,
        "mask": config["mask"],
        "interval_ms": config["interval_ms"],
        "samples": config["oversample"],
        "frames": frames,
        "goal": config["frames"],
        "duration_ms": config["duration_ms"],
        "attempted": records,
        "emitted": records,
        "dropped": 0,
        "missed_frames": 0,
        "occupancy": 0,
        "high_water": channels if records else 0,
        "complete": int(complete),
        "elapsed_us": elapsed,
        "max_late_us": (channels - 1) * aperture if records else 0,
        "max_aperture_us": aperture if records else 0,
        "tx_pending": 0,
        "tx_bytes": 0,
        "records_per_s": records * 1000000 // max(1, elapsed),
        "bytes_per_s": 0,
        "serial_errors": 0,
        "drive": 0,
    }
    return crc_line("E " + " ".join(f"{key}={value}" for key, value in fields.items()))


def _envelope(device, line, pico_us):
    return {
        "device": device,
        "uart_hex": line.hex(),
        "uart_len": len(line),
        "pico_us": pico_us,
        "queue_dropped": 0,
        "simulation": True,
    }


def hello():
    return {
        "ok": True,
        "firmware": "pico_v61",
        "version": 61,
        "protocol": 1,
        "measurement_only": True,
        "boot_id": 0x61000001,
        "simulation": True,
        "classification": "simulated",
        "session_lease_ms": 5000,
    }


def make_recording(config=None, *, start_tick_us=1000000, cancel_after_frames=None):
    """Return a complete .d61 binary fixture (or explicitly cancelled fixture)."""
    cfg = validate_acquisition(
        config
        or {
            "mask": 7,
            "interval_ms": 100,
            "oversample": 4,
            "mode": "finite",
            "frames": 4,
            "duration_ms": 1000,
        }
    )
    if type(start_tick_us) is not int or not 0 <= start_tick_us <= 0xFFFFFFFF:
        raise ValueError("native start tick")
    target = (
        cfg["frames"]
        if cfg["mode"] == "finite"
        else (cfg["duration_ms"] + cfg["interval_ms"] - 1) // cfg["interval_ms"]
    )
    if cancel_after_frames is not None:
        if (
            type(cancel_after_frames) is not int
            or not 0 <= cancel_after_frames <= target
        ):
            raise ValueError("cancel frame count")
        target = cancel_after_frames
    out = bytearray(protocol.packet(protocol.RESPONSE, 0, 0, hello()))
    out.extend(
        protocol.packet(
            protocol.RESPONSE, 1, 0, dict(ok=True, **_envelope("B", _identity("B"), 10))
        )
    )
    sequence = 0
    pico = 100
    for frame in range(target):
        for channel in range(3):
            if cfg["mask"] & (1 << channel):
                line = record_line(
                    cfg, frame, channel, sequence, start_tick_us=start_tick_us
                )
                pico += cfg["interval_ms"] * 1000 // bin(cfg["mask"]).count("1")
                out.extend(
                    protocol.packet(
                        protocol.MEASUREMENT, 1, sequence, _envelope("B", line, pico)
                    )
                )
                sequence += 1
    reason = (
        "cancel"
        if cancel_after_frames is not None
        else "count"
        if cfg["mode"] == "finite"
        else "duration"
    )
    line = _terminal(cfg, target, sequence, reason)
    out.extend(
        protocol.packet(
            protocol.MEASUREMENT, 1, sequence, _envelope("B", line, pico + 10)
        )
    )
    return bytes(out)


class MockSerial:
    """Serial-like, deliberately fragmented, native-protocol simulation.

    Supports the same fixed measurement operation names as the native bridge.
    No wall-clock, USB, ADC, GPIO, peripheral timing or hardware recovery is modeled.
    A read advances the synthetic capture by at most one channel record when no
    earlier reply is pending, allowing cancellation between acquisition frames.
    """

    def __init__(self, read_chunk=157, start_tick_us=1000000):
        if type(read_chunk) is not int or not 1 <= read_chunk <= 4096:
            raise ValueError("read chunk")
        self.decoder = protocol.Decoder()
        self.buffer = bytearray()
        self.sequence = {0: 0}
        self.sessions = {}
        self.read_chunk = read_chunk
        self.start_tick_us = start_tick_us
        self.closed = False
        self.writes = []
        self.config = validate_acquisition(
            {
                "mask": 7,
                "interval_ms": 100,
                "oversample": 4,
                "mode": "finite",
                "frames": 4,
                "duration_ms": 1000,
            }
        )
        self.active = None
        self.pico_us = 0
        self.capture_id = 0
        self.measurement_sequence = {}
        self.last_terminal = None

    def _time(self):
        self.pico_us += 100
        return self.pico_us

    def _response(self, frame, body, kind=protocol.RESPONSE):
        self.buffer.extend(
            protocol.packet(kind, frame["session"], frame["sequence"], body)
        )

    def _wire_response(self, frame, line):
        self._response(
            frame,
            dict(
                ok=True,
                **_envelope(self.sessions[frame["session"]], line, self._time()),
            ),
        )

    def _emit(self, session, line):
        seq = self.measurement_sequence.get(session, 0)
        self.measurement_sequence[session] = seq + 1
        self.buffer.extend(
            protocol.packet(
                protocol.MEASUREMENT, session, seq, _envelope("B", line, self._time())
            )
        )

    def write(self, data):
        if self.closed:
            raise OSError("simulated port closed")
        self.writes.append(bytes(data))
        for frame in self.decoder.feed(bytes(data)):
            if frame["type"] != protocol.REQUEST:
                raise ValueError("request frame required")
            sid = frame["session"]
            op = frame["payload"].get("op")
            if op == "open" and sid and sid not in self.sequence:
                self.sequence[sid] = 0
            if sid not in self.sequence or frame["sequence"] != self.sequence[sid]:
                self._response(
                    frame, {"ok": False, "error": "sequence"}, protocol.ERROR
                )
                continue
            self.sequence[sid] += 1
            try:
                self._command(frame)
            except (ValueError, KeyError, TypeError) as exc:
                self._response(frame, {"ok": False, "error": str(exc)}, protocol.ERROR)
        return len(data)

    def _command(self, frame):
        body = frame["payload"]
        op = body["op"]
        sid = frame["session"]
        if sid == 0:
            if op == "hello":
                self._response(frame, hello())
                return
            if op == "diagnostics":
                self._response(
                    frame,
                    {
                        "ok": True,
                        "simulation": True,
                        "queue_occupancy": 0,
                        "queue_capacity": 32,
                        "dropped_packets": 0,
                        "uart_errors": 0,
                        "crc_errors": 0,
                        "elapsed_us": self._time(),
                    },
                )
                return
            raise ValueError("global operation")
        if op == "open":
            device = body.get("device")
            if device not in ("A", "B") or device in self.sessions.values():
                raise ValueError("device occupied")
            self.sessions[sid] = device
            self.measurement_sequence[sid] = 0
            self._wire_response(frame, _identity(device))
            return
        if sid not in self.sessions:
            raise ValueError("session not open")
        device = self.sessions[sid]
        if op == "keepalive":
            self._response(frame, {"ok": True, "lease_ms": 5000, "simulation": True})
            return
        if op == "close":
            if self.active and self.active["session"] == sid:
                self.active["cancelled"] = True
            self._response(frame, {"ok": True, "closed": True, "simulation": True})
            self.sessions.pop(sid)
            return
        if op == "query":
            query = body.get("query")
            if query == "identity":
                line = _identity(device)
            elif query == "capabilities":
                line = b"OK channels=LINE,OUT,SENSE drive=0 simultaneous=0 interval_ms_min=10 interval_ms_max=10000 samples_min=1 samples_max=16 duration_ms_max=120000 ring_records=64 adc_bits=12 timestamp_hz=1000000 digital=inferred_analog_classifier aperture=software_sequential\n"
            elif query == "health":
                if device != "B":
                    raise ValueError("unsupported query")
                line = b"OK passive=1 adc_ok=1 watchdog_configured=1 serial_errors=0 drive=0 calibration=SIMULATED\n"
            elif query in ("status", "acq_status"):
                state = "running" if self.active else "idle"
                line = f"OK state={state} capture={self.capture_id} occupancy=0 dropped=0 drive=0\n".encode()
            else:
                raise ValueError("unsupported query")
            self._wire_response(frame, line)
            return
        if device != "B":
            raise ValueError("A diagnostics only")
        if op == "channel_config":
            channel = body.get("channel")
            if type(channel) is not int or not 0 <= channel <= 2:
                raise ValueError("channel range")
            threshold = _threshold(self.config, channel)
            adc = 1 if channel == 1 else 2
            mux = (4, 2, 17)[channel]
            self._wire_response(
                frame,
                f"OK command=CHANNEL? channel={channel} low_mv={threshold['low_mv']} high_mv={threshold['high_mv']} samples={self.config['oversample']} enabled={(self.config['mask'] >> channel) & 1} adc={adc} mux={mux}\n".encode(),
            )
            return
        if op == "configure":
            if self.active:
                raise ValueError("capture running")
            cfg = dict(
                self.config,
                mask=body["mask"],
                interval_ms=body["interval_ms"],
                oversample=body["oversample"],
            )
            self.config = validate_acquisition(cfg)
            self._wire_response(frame, b"OK command=CONFIG\n")
            return
        if op == "channel":
            if self.active:
                raise ValueError("capture running")
            item = {k: body[k] for k in ("channel", "low_mv", "high_mv")}
            cfg = dict(
                self.config,
                thresholds=[
                    t
                    for t in self.config["thresholds"]
                    if t["channel"] != item["channel"]
                ]
                + [item],
            )
            self.config = validate_acquisition(cfg)
            self._wire_response(frame, b"OK command=CHANNEL\n")
            return
        if op == "start":
            if self.active:
                raise ValueError("capture running")
            self.config = validate_acquisition(
                dict(
                    self.config,
                    mode=body["mode"],
                    frames=body["frames"],
                    duration_ms=body["duration_ms"],
                )
            )
            self.capture_id += 1
            target = (
                self.config["frames"]
                if self.config["mode"] == "finite"
                else (self.config["duration_ms"] + self.config["interval_ms"] - 1)
                // self.config["interval_ms"]
            )
            self.active = {
                "session": sid,
                "frame": 0,
                "channel_position": 0,
                "records": 0,
                "target": target,
                "cancelled": False,
            }
            self._wire_response(
                frame,
                f"OK command=START capture={self.capture_id} mode={self.config['mode']}\n".encode(),
            )
            return
        if op == "stop":
            if self.active:
                self.active["cancelled"] = True
            self._wire_response(
                frame,
                f"OK command=STOP capture={self.capture_id} state=cancelled\n".encode(),
            )
            return
        raise ValueError("unsupported operation")

    def _advance(self):
        a = self.active
        if not a:
            return
        channels = [i for i in range(3) if self.config["mask"] & (1 << i)]
        # Complete a partially emitted synthetic frame before acknowledging terminal cancellation.
        if (a["cancelled"] and not a["channel_position"]) or a["frame"] >= a["target"]:
            reason = (
                "cancel"
                if a["cancelled"]
                else "count"
                if self.config["mode"] == "finite"
                else "duration"
            )
            line = _terminal(
                self.config, a["frame"], a["records"], reason, self.capture_id
            )
            self.last_terminal = line
            self._emit(a["session"], line)
            self.active = None
            return
        channel = channels[a["channel_position"]]
        line = record_line(
            self.config,
            a["frame"],
            channel,
            a["records"],
            self.capture_id,
            self.start_tick_us,
        )
        self._emit(a["session"], line)
        a["records"] += 1
        a["channel_position"] += 1
        if a["channel_position"] == len(channels):
            a["channel_position"] = 0
            a["frame"] += 1

    def read(self, size=1):
        if self.closed:
            raise OSError("simulated port closed")
        if not self.buffer:
            self._advance()
        count = min(size, self.read_chunk, len(self.buffer))
        result = bytes(self.buffer[:count])
        del self.buffer[:count]
        return result

    def close(self):
        self.closed = True
        self.active = None


def main(argv=None):
    import argparse
    import json
    import pathlib

    parser = argparse.ArgumentParser(
        description="Generate synthetic V6.1 measurement packets; never accesses hardware."
    )
    parser.add_argument(
        "--config", type=pathlib.Path, help="Optional acquisition JSON configuration"
    )
    parser.add_argument(
        "--out", type=pathlib.Path, required=True, help="Output .d61 binary path"
    )
    parser.add_argument(
        "--start-tick-us",
        type=int,
        default=1000000,
        help="Synthetic modulo-2^32 native counter origin",
    )
    parser.add_argument(
        "--cancel-after-frames",
        type=int,
        help="Produce an explicitly cancelled fixture",
    )
    args = parser.parse_args(argv)
    config = json.loads(args.config.read_text()) if args.config else None
    raw = make_recording(
        config,
        start_tick_us=args.start_tick_us,
        cancel_after_frames=args.cancel_after_frames,
    )
    args.out.write_bytes(raw)
    report = protocol.review(raw, "simulated")
    print(
        json.dumps(
            {
                "classification": "simulated",
                "path": str(args.out),
                "bytes": len(raw),
                "records": len(report["records"]),
                "complete": report["complete"],
                "errors": report["errors"],
                "sha256": report["raw_sha256"],
            },
            sort_keys=True,
            indent=2,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
