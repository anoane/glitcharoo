"""Bounded manual configuration of the V6.1 isolated conventional DAC fixture.

This path uses its own explicit UART port, never the measurement-only Pico
bridge. No imported recognition result or numerical search can call playback.
"""

import binascii
import struct
import time

from .common import integer


def normalize(profile):
    if (
        profile.get("firmware") != "lab_v61"
        or profile.get("classification") != "calculated"
    ):
        raise ValueError("compile a V6.1 standalone profile first")
    if "tables" in profile:
        tables = profile["tables"]
        segments = profile["segments"]
    else:
        tables = [{"bank": 0, "values": profile["table_values"]}]
        segments = [
            {
                "bank": 0,
                "period_ms": profile["period_ms"],
                "low_code": profile["low_code"],
                "high_code": profile["high_code"],
                "phase": profile.get("phase", 0),
                "interpolation": profile.get("interpolation", "linear"),
                "repetitions": profile["repetitions"],
                "duration_ms": profile["duration_ms"],
            }
        ]
    if not 1 <= len(tables) <= 4 or not 1 <= len(segments) <= 8:
        raise ValueError("playlist resource count")
    banks = set()
    total = 0
    for t in tables:
        bank = integer(t["bank"], 0, 3, "bank")
        if bank in banks:
            raise ValueError("duplicate table bank")
        banks.add(bank)
        if not 2 <= len(t["values"]) <= 64:
            raise ValueError("table size")
        for v in t["values"]:
            integer(v, 0, 4095, "table value")
    for s in segments:
        if s["bank"] not in banks:
            raise ValueError("missing waveform bank")
        period = integer(s["period_ms"], 20, 10000, "period_ms")
        reps = integer(s["repetitions"], 1, 1500, "repetitions")
        duration = integer(s["duration_ms"], 1, 30000, "duration_ms")
        if duration > period * reps:
            raise ValueError("duration exceeds repeats")
        low = integer(s["low_code"], 128, 3967, "low_code")
        integer(s["high_code"], low, 3967, "high_code")
        integer(s.get("phase", 0), 0, 65535, "phase")
        if s.get("interpolation", "linear") not in ("hold", "linear", "nearest"):
            raise ValueError("interpolation mode")
        total += duration
    if total > 30000:
        raise ValueError("playlist exceeds 30 second lease")
    return tables, segments, total


def commands(profile):
    tables, segments, total = normalize(profile)
    out = []
    checksums = {}
    for t in tables:
        bank = t["bank"]
        values = t["values"]
        out.append(f"WAVE_TABLE_BEGIN {bank} {len(values)}")
        out.extend(f"WAVE_TABLE_SET {bank} {i} {v}" for i, v in enumerate(values))
        raw = struct.pack("<I", len(values)) + b"".join(
            struct.pack("<H", v) for v in values
        )
        crc = binascii.crc32(raw) & 0xFFFFFFFF
        checksums[bank] = crc
        out.append(f"WAVE_TABLE_COMMIT {bank} {crc}")
    program_raw = struct.pack("<I", len(segments))
    out.append("PROGRAM_BEGIN " + str(len(segments)))
    for i, s in enumerate(segments):
        mode = {"hold": 0, "linear": 1, "nearest": 2}[s.get("interpolation", "linear")]
        fields = (
            i,
            s["bank"],
            s["period_ms"],
            s["low_code"],
            s["high_code"],
            s.get("phase", 0),
            mode,
            s["repetitions"],
            s["duration_ms"],
        )
        out.append("PROGRAM_SEG " + " ".join(str(v) for v in fields))
        program_raw += struct.pack("<9I", *fields[1:], checksums[s["bank"]])
    out.append("PROGRAM_COMMIT")
    out.append("PROGRAM?")
    return {
        "commands": out,
        "expected_program_crc": binascii.crc32(program_raw) & 0xFFFFFFFF,
        "segments": len(segments),
        "duration_ms": total,
        "transmission": "none",
        "starts_output": False,
        "target": "isolated lab_v61 UART2 PA2/PA3 115200 baud",
    }


class Standalone:
    def __init__(self, port, qualified=False):
        if qualified is not True:
            raise ValueError("explicit qualified isolated fixture required")
        import serial

        self.port = serial.Serial(port, baudrate=115200, timeout=0.1, write_timeout=1)
        self.journal = []
        reply = self.request("ID?")
        fields = dict(x.split("=", 1) for x in reply.split() if "=" in x)
        if fields.get("fw") != "lab_v61" or fields.get("ver") != "61":
            self.port.close()
            raise ValueError("standalone V6.1 identity not verified")

    def request(self, command):
        request = (command + "\n").encode("ascii")
        if self.port.write(request) != len(request):
            raise OSError("partial standalone UART write")
        deadline = time.monotonic() + 2
        line = bytearray()
        while time.monotonic() < deadline:
            b = self.port.read(1)
            if not b:
                continue
            line.extend(b)
            if len(line) > 2048:
                raise ValueError("standalone reply size")
            if b == b"\n":
                text = line.decode("ascii").rstrip("\r\n")
                self.journal.append(
                    {
                        "command": command,
                        "reply_hex": bytes(line).hex(),
                        "time_monotonic_s": time.monotonic(),
                    }
                )
                if text.startswith("ERR"):
                    raise ValueError(text)
                if not text.startswith("OK"):
                    raise ValueError("unexpected standalone reply")
                return text
        raise TimeoutError("standalone reply timeout")

    def configure(self, profile):
        plan = commands(profile)
        reply = None
        for line in plan["commands"]:
            reply = self.request(line)
        if reply is None:
            raise ValueError("standalone command plan is empty")
        fields = dict(x.split("=", 1) for x in reply.split() if "=" in x)
        expected = {
            "ready": 1,
            "crc": plan["expected_program_crc"],
            "segments": plan["segments"],
            "duration_ms": plan["duration_ms"],
            "running": 0,
        }
        if any(fields.get(k) != str(v) for k, v in expected.items()):
            raise ValueError("program readback does not match uploaded configuration")
        return {
            "configured": True,
            "output_started": False,
            "duration_ms": plan["duration_ms"],
            "journal": self.journal,
        }

    def _monitor_ready(self, low_code, high_code):
        # Only explicit manual starts; fixed conservative firmware envelope.
        integer(low_code, 0, 4079, "monitor low")
        integer(high_code, low_code + 16, 4095, "monitor high")
        self.request(f"LIMITS {low_code} {high_code}")
        # Confirm actual fresh monitor health; no blind retry or auto-clearing faults.
        deadline = time.monotonic() + 1
        ready = False
        while time.monotonic() < deadline:
            status = self.request("ST?")
            fields = dict(x.split("=", 1) for x in status.split() if "=" in x)
            if int(fields.get("fault", "1")) != 0:
                raise ValueError("standalone fault requires explicit investigation")
            if int(fields.get("good", "0")) >= 8:
                ready = True
                break
            time.sleep(0.025)
        if not ready:
            raise ValueError("monitor not fresh/within bounds")

    def play(self, lease_ms, low_code, high_code):
        integer(lease_ms, 100, 30000, "lease_ms")
        self._monitor_ready(low_code, high_code)
        try:
            reply = self.request(f"RUN_PROGRAM {lease_ms}")
        except Exception:
            self.request("STOP")
            raise
        return {
            "reply": reply,
            "journal": self.journal,
            "lease_ms": lease_ms,
            "physical_validation": False,
        }

    def pwm(self, frequency_hz, duty_permille, lease_ms, low_code, high_code):
        integer(frequency_hz, 2, 1000, "PWM frequency")
        integer(duty_permille, 100, 900, "PWM duty")
        integer(lease_ms, 100, 30000, "lease")
        self._monitor_ready(low_code, high_code)
        try:
            reply = self.request(f"RUN_PWM {frequency_hz} {duty_permille} {lease_ms}")
        except Exception:
            self.request("STOP")
            raise
        return {
            "reply": reply,
            "journal": self.journal,
            "requested_frequency_hz": frequency_hz,
            "requested_duty_permille": duty_permille,
            "physical_validation": False,
        }

    def stop(self):
        return self.request("STOP")

    def close(self):
        self.port.close()
