"""Native Pico V6.1 binary transport and passive Board B evidence decoding."""

import binascii
import statistics
import struct
from typing import Any

from .common import decode, encode, integer, number, sha

HEADER = struct.Struct("<4sBBHIIHH")
MAGIC = b"D61!"
VERSION = 1
MAX_PAYLOAD = 2048
REQUEST, RESPONSE, MEASUREMENT, ERROR = 1, 2, 3, 4
CHANNELS = ("LINE", "OUT", "SENSE")


def packet(kind, session, sequence, payload):
    integer(kind, 1, 4, "packet type")
    integer(session, 0, 0xFFFFFFFF, "session")
    integer(sequence, 0, 0xFFFFFFFF, "sequence")
    body = encode(payload)
    if len(body) > MAX_PAYLOAD:
        raise ValueError("packet payload limit")
    head = HEADER.pack(MAGIC, VERSION, kind, 0, session, sequence, len(body), 0)
    return head + body + struct.pack("<I", binascii.crc32(head + body) & 0xFFFFFFFF)


class Decoder:
    def __init__(self):
        self.pending = bytearray()
        self.frames = 0
        self.total_bytes = 0

    def feed(self, data):
        if type(data) is not bytes:
            raise ValueError("decoder requires bytes")
        self.pending.extend(data)
        self.total_bytes += len(data)
        out = []
        while len(self.pending) >= HEADER.size:
            magic, version, kind, flags, session, seq, n, reserved = HEADER.unpack_from(
                self.pending
            )
            if (
                magic != MAGIC
                or version != VERSION
                or kind not in (1, 2, 3, 4)
                or flags
                or reserved
                or n > MAX_PAYLOAD
            ):
                raise ValueError("invalid binary frame header")
            end = HEADER.size + n + 4
            if len(self.pending) < end:
                break
            raw = bytes(self.pending[:end])
            del self.pending[:end]
            if (
                binascii.crc32(raw[:-4]) & 0xFFFFFFFF
                != struct.unpack_from("<I", raw, end - 4)[0]
            ):
                raise ValueError("binary CRC mismatch")
            body = decode(raw[HEADER.size : -4])
            if type(body) is not dict:
                raise ValueError("packet JSON object required")
            out.append(
                {
                    "type": kind,
                    "session": session,
                    "sequence": seq,
                    "payload": body,
                    "raw": raw,
                }
            )
            self.frames += 1
        return out

    def finish(self):
        if self.pending:
            raise ValueError("truncated binary frame")


def uart_line(raw, verify_crc=False):
    if (
        not isinstance(raw, bytes)
        or not 1 <= len(raw) <= 768
        or not raw.endswith(b"\n")
        or b"\n" in raw[:-1]
    ):
        raise ValueError("UART framing")
    if any(c < 32 or c > 126 for c in raw[:-1]):
        raise ValueError("UART nonprintable byte")
    body = raw[:-1]
    if verify_crc:
        part, sep, crc = body.rpartition(b" crc=")
        if not sep or len(crc) != 8:
            raise ValueError("missing UART CRC")
        try:
            expected = int(crc, 16)
        except ValueError:
            raise ValueError("invalid UART CRC") from None
        if binascii.crc32(part) & 0xFFFFFFFF != expected:
            raise ValueError("UART CRC mismatch")
        body = part
    text = body.decode("ascii").split(" ")
    out: dict[str, Any] = {"kind": text[0]}
    for item in text[1:]:
        if "=" not in item:
            continue  # Literal status text is retained in raw bytes.
        k, v = item.split("=", 1)
        if not k or k in out:
            raise ValueError("duplicate UART field")
        if k in ("codes", "refs"):
            if not v or len(v) > 96:
                raise ValueError("ADC vector bounds")
            out[k] = [int(x) for x in v.split(",")]
        else:
            out[k] = int(v) if v.isdecimal() else v
    return out


def unwrap_uart(payload):
    if (
        payload.get("device") not in ("A", "B")
        or type(payload.get("uart_hex")) is not str
    ):
        raise ValueError("UART envelope")
    try:
        raw = bytes.fromhex(payload["uart_hex"])
    except ValueError:
        raise ValueError("bad UART hex") from None
    if payload.get("uart_len") != len(raw):
        raise ValueError("UART length mismatch")
    integer(payload.get("pico_us"), 0, (1 << 64) - 1, "Pico arrival timestamp")
    return raw


def validate_record(r):
    required = {
        "kind",
        "capture",
        "seq",
        "frame",
        "channel",
        "tick_us",
        "raw",
        "ref",
        "cal",
        "vdda_mv",
        "mv",
        "bits",
        "samples",
        "codes",
        "refs",
        "late_us",
        "duration_us",
    }
    if set(r) != required or r["kind"] != "R":
        raise ValueError("measurement record fields")
    for key in ("capture", "seq", "frame", "tick_us", "late_us", "duration_us"):
        integer(r[key], 0, 0xFFFFFFFF, key)
    integer(r["channel"], 0, 2, "channel")
    n = integer(r["samples"], 1, 16, "samples")
    integer(r["cal"], 1, 4095, "calibration code")
    for name in ("codes", "refs"):
        if type(r[name]) is not list or len(r[name]) != n:
            raise ValueError("raw sample count")
        for value in r[name]:
            integer(value, 1 if name == "refs" else 0, 4095, name)
    mean = (sum(r["codes"]) + n // 2) // n
    ref = (sum(r["refs"]) + n // 2) // n
    supply = (3000 * r["cal"] + ref // 2) // ref
    mv = (mean * supply + 4095 // 2) // 4095
    if (r["raw"], r["ref"], r["vdda_mv"], r["mv"]) != (mean, ref, supply, mv):
        raise ValueError("derived ADC values disagree with raw codes")
    integer(supply, 3000, 3600, "VDDA")
    integer(mv, 0, 3300, "input mV")
    integer(r["bits"], 0, 2, "analog logic class")
    return r


def review(raw, classification="instrument-recorded-unverified"):
    if classification not in ("instrument-recorded-unverified", "simulated"):
        raise ValueError("raw transport classification")
    decoder = Decoder()
    packets = decoder.feed(raw)
    truncated = bool(decoder.pending)
    records: list[dict[str, Any]] = []
    terminal = None
    identities = {}
    errors = []
    data_seq: dict[int, int] = {}
    last_tick: dict[int, int] = {}
    unwrapped: dict[int, int] = {}
    last_frame: dict[int, int] = {}
    captured = None
    boot_id = None
    packet_drops = 0
    a_profile = "standalone"
    b_profile = "monitor_v61"
    for p in packets:
        body = p["payload"]
        kind = p["type"]
        if body.get("firmware") == "pico_v61":
            if boot_id is not None and boot_id != body.get("boot_id"):
                errors.append("Pico reboot in recording")
            boot_id = body.get("boot_id")
            identities["Pico"] = body
            a_profile = body.get("a_profile", "standalone")
            b_profile = body.get("b_profile", "monitor_v61")
            if body.get("simulation") is True:
                classification = "simulated"
            base_ok = body.get("version") == 61 and body.get("protocol") == 1
            if a_profile == "connected_v43_v61":
                profile_ok = (
                    body.get("measurement_only") is False
                    and body.get("a_control") is True
                    and body.get("a_expected") == "dutbus"
                    and body.get("a_version") == 3
                    and body.get("a_baud") == 921600
                    and body.get("a_identity_tokens")
                    == "fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim"
                )
            elif a_profile == "connected_v43_legacy":
                profile_ok = (
                    body.get("measurement_only") is True
                    and body.get("a_control") is not True
                    and body.get("a_expected") == "dutbus"
                    and body.get("a_version") == 3
                    and body.get("a_baud") == 921600
                )
            else:
                profile_ok = (
                    a_profile == "standalone"
                    and body.get("measurement_only") is True
                    and body.get("a_control") is not True
                    and body.get("a_expected", "lab_v61") == "lab_v61"
                    and body.get("a_baud", 115200) == 115200
                )
            if b_profile == "connected_b_v61":
                b_profile_ok = (
                    a_profile == "connected_v43_v61"
                    and body.get("b_expected") == "tester"
                    and body.get("b_identity_tokens")
                    == "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
                )
            else:
                b_profile_ok = b_profile == "monitor_v61"
            if not base_ok or not profile_ok or not b_profile_ok:
                errors.append("Pico identity/version mismatch")
        if kind == ERROR or body.get("ok") is False:
            errors.append(str(body.get("error", "device rejected request")))
        if "uart_hex" not in body:
            continue
        wire = unwrap_uart(body)
        line = uart_line(wire, kind == MEASUREMENT)
        if kind == MEASUREMENT:
            expected = data_seq.get(p["session"], 0)
            if p["sequence"] != expected:
                errors.append(
                    f"Pico measurement sequence gap: expected {expected}, got {p['sequence']}"
                )
            data_seq[p["session"]] = p["sequence"] + 1
            packet_drops = max(
                packet_drops,
                integer(body.get("queue_dropped", 0), 0, (1 << 64) - 1, "queue drops"),
            )
        if "fw" in line:
            device = body["device"]
            if device == "B":
                if b_profile == "connected_b_v61":
                    valid_identity = (
                        line.get("fw") == "tester"
                        and line.get("ver") == 3
                        and line.get("baud") == 921600
                        and line.get("ext") == "connected_b_v61"
                        and line.get("profile") == "dual_mode"
                        and line.get("acq") == 1
                    )
                else:
                    valid_identity = (
                        line.get("fw") == "monitor_v61" and line.get("ver") == 61
                    )
            elif a_profile == "connected_v43_v61":
                valid_identity = (
                    line.get("fw") == "dutbus"
                    and line.get("ver") == 3
                    and line.get("baud") == 921600
                    and line.get("ext") == "connected_a_v61"
                    and line.get("profile") == "connected_hrtim"
                )
            elif a_profile == "connected_v43_legacy":
                valid_identity = (
                    line.get("fw") == "dutbus"
                    and line.get("ver") == 3
                    and line.get("baud") == 921600
                )
            else:
                valid_identity = line.get("fw") == "lab_v61" and line.get("ver") == 61
            if not valid_identity:
                errors.append("device firmware identity mismatch")
            previous = identities.get(device)
            if previous and any(
                previous.get(k) != line.get(k)
                for k in ("fw", "ver", "uid0", "uid1", "uid2")
            ):
                errors.append("device identity changed during recording")
            identities[device] = line
        if body["device"] != "B" or kind != MEASUREMENT:
            continue
        if line["kind"] == "E":
            if terminal is not None:
                errors.append("multiple terminal records")
            terminal = line
            continue
        r = validate_record(line)
        if terminal is not None:
            errors.append("data follows terminal record")
        if captured is None:
            captured = r["capture"]
        if r["capture"] != captured:
            errors.append("mixed capture identifiers")
        if records and r["seq"] != records[-1]["seq"] + 1:
            errors.append("Board B record sequence gap")
        if not records and r["seq"] != 0:
            errors.append("capture begins after record zero")
        channel = r["channel"]
        native = r["tick_us"]
        if channel in last_tick:
            dt = (native - last_tick[channel]) & 0xFFFFFFFF
            if not 0 < dt < 0x80000000:
                raise ValueError("nonmonotonic native channel timestamps")
            unwrapped[channel] += dt
            if r["frame"] != last_frame[channel] + 1:
                errors.append("channel frame gap")
        else:
            unwrapped[channel] = native
        last_tick[channel] = native
        last_frame[channel] = r["frame"]
        records.append(
            dict(
                r, unwrapped_tick_us=unwrapped[channel], pico_arrival_us=body["pico_us"]
            )
        )
    if "Pico" not in identities or "B" not in identities:
        errors.append("required Pico and Board B identities missing")
    if truncated:
        errors.append("truncated final USB packet")
    if packet_drops:
        errors.append("Pico packet queue dropped data")
    if terminal is None:
        errors.append("no terminal completeness record")
    else:
        required = (
            "capture",
            "mask",
            "interval_ms",
            "samples",
            "frames",
            "goal",
            "attempted",
            "emitted",
            "dropped",
            "missed_frames",
            "occupancy",
            "high_water",
            "complete",
            "elapsed_us",
            "serial_errors",
            "state",
            "reason",
            "drive",
        )
        if any(k not in terminal for k in required):
            raise ValueError("terminal fields missing")
        for key in required:
            if key not in ("state", "reason"):
                integer(terminal[key], 0, 0xFFFFFFFF, "terminal " + key)
        integer(terminal["complete"], 0, 1, "terminal complete")
        integer(terminal["samples"], 1, 16, "terminal samples")
        integer(terminal["interval_ms"], 10, 10000, "terminal interval_ms")
        integer(terminal["high_water"], 0, 64, "ring high water")
        if terminal["drive"] != 0:
            errors.append("unexpected drive status")
        if terminal["reason"] == "count" and not (
            terminal["goal"] > 0 and terminal["frames"] == terminal["goal"]
        ):
            errors.append("finite frame goal mismatch")
        if terminal["reason"] == "duration" and terminal["goal"] != 0:
            errors.append("stream terminal has finite goal")
        if terminal["complete"] and terminal["reason"] not in ("count", "duration"):
            errors.append("invalid completion reason")
        mask = integer(terminal["mask"], 1, 7, "channel mask")
        wanted = [i for i in range(3) if mask & (1 << i)]
        if captured is not None and terminal["capture"] != captured:
            errors.append("terminal capture mismatch")
        if terminal["attempted"] != terminal["emitted"] + terminal["dropped"]:
            errors.append("inconsistent firmware accounting")
        if terminal["emitted"] != len(records):
            errors.append("received count differs from emitted records")
        if terminal["frames"] * len(wanted) != terminal["attempted"]:
            errors.append("missing channel records within frame")
        if terminal["complete"]:
            expected_pairs = [
                (f, c) for f in range(min(terminal["frames"], 100000)) for c in wanted
            ]
            actual_pairs = [(r["frame"], r["channel"]) for r in records]
            if actual_pairs != expected_pairs:
                errors.append("frame/channel coverage or ordering mismatch")
        if records and terminal["complete"]:
            if terminal.get("max_late_us") != max(r["late_us"] for r in records):
                errors.append("scheduling lateness summary mismatch")
            if terminal.get("max_aperture_us") != max(
                r["duration_us"] for r in records
            ):
                errors.append("sample aperture summary mismatch")
        for r in records:
            if r["duration_us"] >= terminal["interval_ms"] * 1000:
                errors.append("sample aperture exceeds configured interval")
            if r["channel"] not in wanted or r["samples"] != terminal["samples"]:
                errors.append("record/configuration mismatch")
                break
        if (
            terminal["state"] != "complete"
            or not terminal["complete"]
            or any(
                terminal[k]
                for k in ("dropped", "missed_frames", "occupancy", "serial_errors")
            )
        ):
            errors.append("capture not complete")
    summaries = []
    for i, name in enumerate(CHANNELS):
        rows = [r for r in records if r["channel"] == i]
        if not rows:
            continue
        steps = [
            (b["tick_us"] - a["tick_us"]) & 0xFFFFFFFF for a, b in zip(rows, rows[1:])
        ]
        summaries.append(
            {
                "channel": name,
                "records": len(rows),
                "raw_codes": sum(r["samples"] for r in rows),
                "native_tick_resolution_s": 1e-6,
                "timestamp_kind": "batch_begin",
                "sample_aperture_max_s": max(r["duration_us"] for r in rows) / 1e6,
                "observed_mean_interval_s": statistics.mean(steps) / 1e6
                if steps
                else None,
                "voltage_conversion": "factory VREFINT scaling; independently uncalibrated",
                "digital_kind": "inferred_analog_classifier",
                "minimum_v": min(r["mv"] for r in rows) / 1000,
                "maximum_v": max(r["mv"] for r in rows) / 1000,
            }
        )
    return {
        "schema": "demotest.recording/1",
        "classification": classification,
        "raw_sha256": sha(raw),
        "firmware_identities": identities,
        "complete": bool(records) and not errors,
        "errors": errors,
        "records": records,
        "channels": summaries,
        "terminal": terminal,
        "transport": {
            "packets": decoder.frames,
            "bytes": len(raw),
            "trailing_bytes": len(decoder.pending),
            "queue_dropped": packet_drops,
        },
        "physical_qualification": False,
        "independent_voltage_uncertainty_v": None,
        "independent_timebase_uncertainty_s": None,
    }


def recording_trace(document, step_s, voltage_u_v, max_gap_s):
    """Explicit linear reconstruction from irregular native samples, separate artifact."""
    import bisect

    number(step_s, 1e-6, 10, "step_s")
    number(voltage_u_v, 0, 3.3, "declared voltage uncertainty")
    number(max_gap_s, step_s, 120, "maximum interpolation gap")
    rows = document.get("records", [])
    if not rows:
        raise ValueError("no acquisition records")
    origin = rows[0]["tick_us"]
    channels = []
    for index, name in enumerate(CHANNELS):
        source = [
            (
                ((r["tick_us"] - origin) & 0xFFFFFFFF) / 1e6,
                r["mv"] / 1000,
                r["duration_us"] / 1e6,
            )
            for r in rows
            if r["channel"] == index
        ]
        if len(source) < 2:
            continue
        if any(b[0] - a[0] > max_gap_s for a, b in zip(source, source[1:])):
            raise ValueError(
                "interpolation would bridge a gap beyond the declared maximum"
            )
        times = [r[0] for r in source]
        n = int((times[-1] - times[0]) / step_s) + 1
        if not 2 <= n <= 16384:
            raise ValueError("reconstructed sample count outside 2..16384")
        samples = []
        for j in range(n):
            t = times[0] + j * step_s
            k = min(max(bisect.bisect_right(times, t) - 1, 0), len(times) - 2)
            a, b = source[k], source[k + 1]
            v = a[1] + (b[1] - a[1]) * (t - a[0]) / (b[0] - a[0])
            samples.append([j, t, v])
        channels.append(
            {
                "name": name,
                "unit": "V",
                "sample_interval_s": step_s,
                "time_tolerance_s": 1e-9,
                "voltage_u_v": voltage_u_v,
                "samples": samples,
            }
        )
    if not channels:
        raise ValueError("at least two records per channel required")
    return {
        "classification": "calculated",
        "instrument_id": "reconstructed-board-b-" + document["raw_sha256"][:16],
        "timebase_id": "board-b-native-" + document["raw_sha256"][:16],
        "description": "Linear reconstruction from native batch times. User-declared voltage uncertainty; ADC aperture and uncalibrated timebase remain in source recording.",
        "channels": channels,
    }
