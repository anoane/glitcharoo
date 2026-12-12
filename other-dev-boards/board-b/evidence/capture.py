"""Bounded, receive-only JSONL acquisition from an already-open host stream.

No serial port open, GPIO, USB control, network or transmit operation.
Partial and invalid input is retained; capture is not a hardware safety interlock.
"""

from __future__ import annotations

import csv
import json
import math
import os
import re
import selectors
import time
from pathlib import Path

from records import digest_file, progress, write_json

MAX_LINE = 4096
MAX_BYTES = 16 * 1024 * 1024
MAX_SAMPLES = 100_000
MAX_SECONDS = 3600
FIELDS = {
    "schema",
    "instrument",
    "channel",
    "seq",
    "time_ms",
    "raw_u16",
    "nominal_ref_v",
}
CSV_FIELDS = (
    "session",
    "instrument",
    "channel",
    "unit",
    "provenance",
    "time_s",
    "value",
)
IDENTIFIER = re.compile(r"[A-Za-z0-9_.-]{1,80}\Z")


def identifier(value):
    if not isinstance(value, str) or not IDENTIFIER.fullmatch(value):
        raise ValueError("invalid identifier")
    return value


def decode_record(line, previous):
    def unique(pairs):
        result = {}
        for k, v in pairs:
            if k in result:
                raise ValueError("duplicate JSON key")
            result[k] = v
        return result

    row = json.loads(line.decode("utf-8"), object_pairs_hook=unique)
    if not isinstance(row, dict) or set(row) != FIELDS:
        raise ValueError("record schema mismatch")
    if type(row["schema"]) is not int or row["schema"] != 1:
        raise ValueError("unsupported schema")
    for key in ("instrument", "channel"):
        identifier(row[key])
    for key in ("seq", "time_ms", "raw_u16"):
        if type(row[key]) is not int or row[key] < 0:
            raise ValueError(f"invalid {key}")
    if row["raw_u16"] > 65535 or row["time_ms"] >= 2**53:
        raise ValueError("counter out of range")
    ref = row["nominal_ref_v"]
    if type(ref) not in (int, float) or not math.isfinite(ref) or not 0 < ref <= 3.3:
        raise ValueError("invalid nominal ADC reference")
    if previous is None:
        if row["seq"] != 0:
            raise ValueError("capture must start at sequence 0")
    else:
        for key in ("instrument", "channel", "nominal_ref_v"):
            if row[key] != previous[key]:
                raise ValueError(f"changed {key} within session")
        if row["seq"] != previous["seq"] + 1:
            raise ValueError("missing, duplicate or restarted sequence")
        if row["time_ms"] <= previous["time_ms"]:
            raise ValueError("non-increasing device timestamps")
    return row


def seal(directory):
    manifest = {
        p.relative_to(directory).as_posix(): digest_file(p)
        for p in sorted(directory.rglob("*"))
        if p.is_file() and p.name != "manifest.json"
    }
    write_json(directory / "manifest.json", manifest)


def capture(directory, session, expected, seconds, fd=0, simulated=False):
    identifier(session)
    if type(expected) is not int or not 1 <= expected <= MAX_SAMPLES:
        raise ValueError("expected sample count outside recorder limits")
    if not math.isfinite(seconds) or not 0 < seconds <= MAX_SECONDS:
        raise ValueError("capture deadline outside recorder limits")
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=False)
    started = time.monotonic()
    deadline = started + seconds
    previous = None
    count = total = 0
    pending = b""
    failure = None
    provenance = "simulated" if simulated else "firmware_measured"
    progress(directory, "capture_started")
    with (
        (directory / "raw.jsonl").open("wb") as raw,
        (directory / "telemetry.csv").open("w", newline="", encoding="utf-8") as out,
    ):
        writer = csv.DictWriter(out, fieldnames=CSV_FIELDS)
        writer.writeheader()
        try:
            with selectors.SelectSelector() as selector:
                selector.register(fd, selectors.EVENT_READ)
                # Wait for EOF after expected samples, so extra rows cannot silently pass.
                while True:
                    remaining = deadline - time.monotonic()
                    if remaining <= 0 or not selector.select(remaining):
                        raise ValueError("capture deadline; EOF not observed")
                    block = os.read(fd, min(4096, MAX_BYTES - total + 1))
                    if not block:
                        if pending:
                            raise ValueError("unterminated final record")
                        if count != expected:
                            raise ValueError(f"incomplete capture: {count}/{expected}")
                        break
                    total += len(block)
                    raw.write(block)
                    raw.flush()
                    os.fsync(raw.fileno())
                    if total > MAX_BYTES:
                        raise ValueError("raw input size limit")
                    pending += block
                    while b"\n" in pending:
                        line, pending = pending.split(b"\n", 1)
                        if len(line) > MAX_LINE:
                            raise ValueError("record size limit")
                        if count >= expected:
                            raise ValueError("unexpected extra sample")
                        row = decode_record(line, previous)
                        writer.writerow(
                            {
                                "session": session,
                                "instrument": row["instrument"],
                                "channel": row["channel"],
                                "unit": "V",
                                "provenance": provenance,
                                "time_s": row["time_ms"] / 1000,
                                "value": row["raw_u16"] * row["nominal_ref_v"] / 65535,
                            }
                        )
                        previous = row
                        count += 1
                    if len(pending) > MAX_LINE:
                        raise ValueError("record size limit")
                    out.flush()
                    os.fsync(out.fileno())
        except KeyboardInterrupt:
            failure = "interrupted by operator"
        except (OSError, ValueError, UnicodeError, OverflowError) as exc:
            failure = str(exc)
        finally:
            out.flush()
            os.fsync(out.fileno())
    result = {
        "schema": 1,
        "session": session,
        "status": "COMPLETE" if failure is None else "INCOMPLETE",
        "expected": expected,
        "received_valid": count,
        "raw_bytes": total,
        "error": failure,
        "elapsed_s": time.monotonic() - started,
        "provenance": provenance,
        "voltage_conversion": "nominal reference; uncalibrated",
        "external_actuation": False,
        "qualification": "NOT ESTABLISHED",
    }
    write_json(directory / "capture.json", result)
    progress(directory, "capture_complete" if failure is None else "capture_incomplete")
    seal(directory)
    return result
