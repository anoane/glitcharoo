"""Passive adapters for Board A diagnostic exports and Pico arrival timing.

No command execution or device I/O. Native counters, derived timestamps,
transport processing times and independent physical accuracy stay distinct.
"""

from __future__ import annotations

import csv
import io
import math
import re
import statistics

from .common import integer, label, number, sha
from .waveform import fields, validate_trace

READ_MAX = 64
ADC_MAX = 4095
ADC_RECORD_MAX = 4096
EDGE_RECORD_MAX = 512
COUNTER_MODULUS = 1 << 32
SOURCE_CLASSES = ("simulated", "firmware-measured", "instrument-recorded-unverified")


def _classification(value):
    if value not in SOURCE_CLASSES:
        raise ValueError("raw diagnostic classification must be explicit")
    return value


def _uint(text, maximum, name):
    if not text or not text.isascii() or not text.isdecimal():
        raise ValueError(name + " requires unsigned decimal text")
    return integer(int(text), 0, maximum, name)


def _diagnostic(raw, kind, expected_header, max_records):
    if type(raw) is not bytes or not 1 <= len(raw) <= 16384 or not raw.endswith(b"\n"):
        raise ValueError("bounded complete diagnostic byte export required")
    normalized = raw.replace(b"\r\n", b"\n")
    if any(value != 10 and not 32 <= value <= 126 for value in normalized):
        raise ValueError("diagnostic contains invalid framing/control bytes")
    lines = normalized.decode("ascii").split("\n")[:-1]
    if len(lines) < 2 or lines[-1] != "END" or any(not line for line in lines):
        raise ValueError("missing END or empty diagnostic line")
    header = lines[0].split(" ")
    if header[:2] != ["OK", kind]:
        raise ValueError("diagnostic header kind")
    parsed = {}
    for item in header[2:]:
        key, sep, value = item.partition("=")
        if not sep or not key or key in parsed:
            raise ValueError("missing or duplicate diagnostic header field")
        parsed[key] = _uint(value, 0xFFFFFFFF, key)
    if set(parsed) != set(expected_header):
        raise ValueError("diagnostic header fields")
    count = integer(parsed["count"], 0, READ_MAX, "export count")
    integer(parsed["complete"], 0, 1, "completion flag")
    if len(lines) != count + 2:
        raise ValueError("diagnostic count differs from exported records")
    records = []
    pattern = re.compile(rf"{kind} ([0-9]+) ([0-9]+)\Z")
    previous = None
    for line in lines[1:-1]:
        match = pattern.fullmatch(line)
        if match is None:
            raise ValueError("malformed diagnostic record")
        index = _uint(match[1], max_records - 1, "record index")
        value = _uint(
            match[2], ADC_MAX if kind == "ADC" else 0xFFFFFFFF, "record value"
        )
        if previous is not None and index != previous + 1:
            raise ValueError("missing, duplicate or reordered diagnostic record")
        records.append((index, value))
        previous = index
    return parsed, records


def _completeness(header, records, acquisition_total, maximum):
    total = (
        None
        if acquisition_total is None
        else integer(acquisition_total, 0, maximum, "acquisition_total")
    )
    offset = records[0][0] if records else None
    if total is not None and records and records[-1][0] >= total:
        raise ValueError("export index exceeds declared whole acquisition count")
    whole = (
        None
        if total is None
        else (total == 0 and not records) or (offset == 0 and len(records) == total)
    )
    return {
        "export_slice_complete": True,
        "export_offset": offset,
        "export_count": len(records),
        "declared_acquisition_total": total,
        "firmware_acquisition_complete": bool(header["complete"]),
        "exported_whole_acquisition": whole,
        "acquisition_evidence_complete": None
        if whole is None
        else bool(whole and header["complete"]),
    }


def _base_metadata(raw, config, header, records, maximum):
    u = config.get("time_uncertainty_s")
    if u is not None:
        number(u, 0, 3600, "declared timing uncertainty")
    return {
        "source_sha256": sha(raw),
        "raw_hex": raw.hex(),
        "source_classification": _classification(config["classification"]),
        "instrument_id": label(config["instrument_id"]),
        "firmware_header": dict(header),
        "physical_qualification": False,
        "independent_time_uncertainty_s": u,
        "timing_uncertainty_provenance": "user-declared"
        if u is not None
        else "unavailable",
        **_completeness(header, records, config.get("acquisition_total"), maximum),
    }


def board_a_adc(rawbytes, config):
    """Convert one actual READ_ADC slice; preserve original codes separately.

    ``first`` is an ADC sample counter, not a wall clock or captured edge. The
    derived grid uses (first + exported index) * configured sample period. Its
    epoch and independent frequency accuracy are unknown.
    """
    fields(
        config,
        ("instrument_id", "reference_v", "voltage_u_v", "classification"),
        ("channel_name", "timebase_id", "acquisition_total", "time_uncertainty_s"),
    )
    reference = number(
        config["reference_v"], 0.001, 3.3, "declared ADC reference voltage"
    )
    uncertainty = number(
        config["voltage_u_v"], 0, 3.3, "declared combined voltage uncertainty"
    )
    header, records = _diagnostic(
        rawbytes, "ADC", ("period_us", "complete", "first", "count"), ADC_RECORD_MAX
    )
    if len(records) < 2:
        raise ValueError("at least two ADC records are required for a waveform trace")
    period = integer(header["period_us"], 1000, 100000, "firmware ADC period_us")
    first = integer(header["first"], 0, 0xFFFFFFFF, "first sample counter")
    metadata = _base_metadata(rawbytes, config, header, records, ADC_RECORD_MAX)
    name = label(config.get("channel_name", "ADC_PA0"))
    timebase = label(
        config.get("timebase_id", "board-a-adc-" + metadata["source_sha256"][:16])
    )
    dt = period / 1e6
    samples = [
        [i, (first + index) * period / 1e6, code * reference / ADC_MAX]
        for i, (index, code) in enumerate(records)
    ]
    trace = {
        "classification": "calculated",
        "instrument_id": metadata["instrument_id"],
        "timebase_id": timebase,
        "description": "ADC codes scaled by a declared reference; nominal sample-counter time grid, unknown epoch",
        "channels": [
            {
                "name": name,
                "unit": "V",
                "sample_interval_s": dt,
                "time_tolerance_s": 0.0,
                "voltage_u_v": uncertainty,
                "samples": samples,
            }
        ],
    }
    validate_trace(trace)
    metadata.update(
        {
            "source_records": [
                {
                    "index": index,
                    "code": code,
                    "unwrapped_sample_counter": first + index,
                    "counter_mod32": (first + index) & 0xFFFFFFFF,
                }
                for index, code in records
            ],
            "voltage_conversion": "code * user_declared_reference_v / 4095",
            "reference_v": reference,
            "voltage_resolution_v": reference / ADC_MAX,
            "declared_combined_voltage_uncertainty_v": uncertainty,
            "voltage_uncertainty_provenance": "user-declared; not inferred from code width",
            "time_representation": "derived_from_sample_counter_and_nominal_period",
            "timestamp_epoch_known": False,
            "nominal_timer_tick_s": 1e-6,
            "sample_interval_s": dt,
            "electrical_sample_instant_measured": False,
            "limitations": [
                "Raw samples do not independently calibrate the ADC reference or clock.",
                "ADC first/index counters are not per-sample electrical timestamps.",
                "A complete exported slice may be only part of a complete acquisition.",
                "The ADC conversion aperture and initial trigger-to-conversion delay are not supplied in this export.",
            ],
        }
    )
    return {
        "schema": "demotest.board-a-adc/1",
        "classification": "calculated",
        "trace": trace,
        "metadata": metadata,
    }


def _stats(values):
    values = list(values)
    if not values:
        return {
            "count": 0,
            "minimum": None,
            "maximum": None,
            "mean": None,
            "median": None,
            "std_population": None,
            "p05": None,
            "p95": None,
        }
    values.sort()

    def percentile(p):
        pos = (len(values) - 1) * p
        lo = math.floor(pos)
        hi = math.ceil(pos)
        return values[lo] + (values[hi] - values[lo]) * (pos - lo)

    return {
        "count": len(values),
        "minimum": values[0],
        "maximum": values[-1],
        "mean": statistics.fmean(values),
        "median": statistics.median(values),
        "std_population": statistics.pstdev(values),
        "p05": percentile(0.05),
        "p95": percentile(0.95),
    }


def board_a_edges(rawbytes, config):
    """Read same-polarity TIM4 captures; no interpolated edge accuracy claim."""
    fields(
        config,
        ("instrument_id", "classification", "edge_polarity"),
        ("timebase_id", "acquisition_total", "time_uncertainty_s"),
    )
    if config["edge_polarity"] not in ("rising", "falling"):
        raise ValueError("edge polarity must match the acquisition configuration")
    header, records = _diagnostic(
        rawbytes, "EDGE", ("tick_hz", "complete", "count"), EDGE_RECORD_MAX
    )
    hz = integer(header["tick_hz"], 1000000, 1000000, "supported nominal capture clock")
    metadata = _base_metadata(rawbytes, config, header, records, EDGE_RECORD_MAX)
    annotations = []
    deltas = []
    unwrapped = None
    last = None
    for index, counter in records:
        if last is None:
            unwrapped = counter
        else:
            delta = (counter - last) & 0xFFFFFFFF
            if not 0 < delta < 0x80000000:
                raise ValueError("ambiguous, duplicate or backward capture timestamp")
            unwrapped += delta
            deltas.append(delta / hz)
        annotations.append(
            {
                "kind": "hardware_counter_edge",
                "edge": config["edge_polarity"],
                "source_index": index,
                "native_counter": counter,
                "unwrapped_counter": unwrapped,
                "time_s": unwrapped / hz,
                "nominal_quantization_s": 1 / hz,
                "independent_time_uncertainty_s": metadata[
                    "independent_time_uncertainty_s"
                ],
            }
        )
        last = counter
    metadata.update(
        {
            "timebase_id": label(
                config.get(
                    "timebase_id", "board-a-tim4-" + metadata["source_sha256"][:16]
                )
            ),
            "timestamp_epoch_known": False,
            "timestamp_kind": "hardware_timer_capture",
            "nominal_tick_hz": hz,
            "counter_quantization_s": 1 / hz,
            "physical_timing_accuracy_verified": False,
            "input_filter_delay_s": None,
            "clock_calibration": None,
            "limitations": [
                "Same-polarity differences estimate periods, not high time, low time or duty cycle.",
                "A 1 MHz counter gives a 1 us nominal count increment, not a 1 us calibrated accuracy.",
                "Input synchronization/filter delay, edge quality, missing edges and independent clock calibration remain unresolved.",
                "Modulo unwrapping requires adjacent true intervals shorter than half the 32-bit counter range.",
            ],
        }
    )
    periods = _stats(deltas)
    return {
        "schema": "demotest.board-a-edges/1",
        "classification": "calculated",
        "metadata": metadata,
        "annotations": annotations,
        "period_s": periods,
        "instantaneous_frequency_hz": _stats(1 / dt for dt in deltas),
        "reciprocal_mean_period_hz": 1 / periods["mean"] if deltas else None,
        "nominal_period_quantization_bound_s": 1 / hz,
        "measurement_status": "counter-derived" if deltas else "not_enough_edges",
        "absolute_latency_s": None,
    }


def pico_timing(recording_review):
    """Compare transport and native intervals after removing arbitrary origins.

    A relative-rate fit includes oscillator differences *and* transport buffering.
    Without a common timing reference it is not calibrated clock drift/latency.
    """
    if (
        type(recording_review) is not dict
        or recording_review.get("schema") != "demotest.recording/1"
    ):
        raise ValueError("validated V6.1 recording review required")
    if recording_review.get("classification") not in (
        "simulated",
        "instrument-recorded-unverified",
    ):
        raise ValueError("recording provenance classification")
    rows = recording_review.get("records")
    if type(rows) is not list or not rows or len(rows) > 100000:
        raise ValueError("timing record count must be 1..100000")
    groups: dict[int, list[tuple[int, int, int]]] = {}
    last_arrival = None
    for r in rows:
        if type(r) is not dict:
            raise ValueError("timing record object")
        ch = integer(r.get("channel"), 0, 2, "channel")
        native = integer(r.get("tick_us"), 0, 0xFFFFFFFF, "native tick")
        arrival = integer(
            r.get("pico_arrival_us"), 0, (1 << 64) - 1, "Pico arrival time"
        )
        if last_arrival is not None and arrival < last_arrival:
            raise ValueError("Pico processing timestamps went backward")
        last_arrival = arrival
        group = groups.setdefault(ch, [])
        if group:
            delta = (native - group[-1][0]) & 0xFFFFFFFF
            if not 0 < delta < 0x80000000:
                raise ValueError("native clock order or wrap ambiguity")
            unwrapped = group[-1][1] + delta
        else:
            unwrapped = native
        declared = r.get("unwrapped_tick_us")
        if declared is not None and declared != unwrapped:
            raise ValueError("review unwrapped timestamp mismatch")
        group.append((native, unwrapped, arrival))
    channels = []
    for ch, group in sorted(groups.items()):
        origin_b, origin_p = group[0][1:]
        native = [(r[1] - origin_b) / 1e6 for r in group]
        pico = [(r[2] - origin_p) / 1e6 for r in group]
        residual = [p - b for p, b in zip(pico, native)]
        native_steps = [b - a for a, b in zip(native, native[1:])]
        pico_steps = [b - a for a, b in zip(pico, pico[1:])]
        fit = None
        if len(group) >= 3 and native[-1] > 0 and pico[-1] > 0:
            mx, my = statistics.fmean(native), statistics.fmean(pico)
            denominator = math.fsum((x - mx) ** 2 for x in native)
            slope = (
                math.fsum((x - mx) * (y - my) for x, y in zip(native, pico))
                / denominator
            )
            intercept = my - slope * mx
            detrended = [y - (intercept + slope * x) for x, y in zip(native, pico)]
            fit = {
                "apparent_relative_rate_error_ppm": (slope - 1) * 1e6,
                "slope": slope,
                "offset_after_origin_removal_s": intercept,
                "detrended_residual_s": _stats(detrended),
                "meaning": "combined clock-rate and transport-buffering proxy; not independent clock calibration",
            }
        channels.append(
            {
                "channel": ch,
                "records": len(group),
                "board_b_native_interval_s": _stats(native_steps),
                "pico_processing_interval_s": _stats(pico_steps),
                "relative_timing_residual_s": _stats(residual),
                "fit": fit,
                "overlay": [
                    {"board_b_relative_s": b, "pico_relative_s": p, "residual_s": p - b}
                    for b, p in zip(native, pico)
                ],
                "timestamp_resolution_s": {
                    "board_b_nominal": 1e-6,
                    "pico_representation": 1e-6,
                },
                "absolute_latency_s": None,
                "independent_time_accuracy_s": None,
            }
        )
    return {
        "schema": "demotest.pico-timing/1",
        "classification": "calculated",
        "source_classification": recording_review["classification"],
        "source_raw_sha256": recording_review.get("raw_sha256"),
        "source_capture_complete": bool(recording_review.get("complete")),
        "source_errors": list(recording_review.get("errors", [])),
        "physical_qualification": False,
        "channels": channels,
        "clock_domains_synchronized": False,
        "absolute_latency_s": None,
        "limitations": [
            "Origins are removed separately: absolute propagation or input-to-output latency cannot be inferred.",
            "Pico timestamps are line-processing times after UART/USB buffering, not analog sample instants.",
            "Relative rate and residuals include transport scheduling and buffering; they are not independent electrical jitter measurements.",
            "Nominal timestamp representation is separate from independently calibrated clock uncertainty.",
        ],
    }


def trace_csv(trace):
    """Structured CSV of a validated trace; string labels cannot inject formulas."""
    validate_trace(trace)
    output = io.StringIO(newline="")
    writer = csv.writer(output)
    writer.writerow(
        [
            "instrument_id",
            "channel",
            "index",
            "time_s",
            "voltage_v",
            "voltage_uncertainty_v",
            "classification",
        ]
    )

    def cell(value):
        value = str(value)
        return "'" + value if value[:1] in ("=", "+", "-", "@", "\t", "\r") else value

    for ch in trace["channels"]:
        for index, t, v in ch["samples"]:
            writer.writerow(
                [
                    cell(trace["instrument_id"]),
                    cell(ch["name"]),
                    index,
                    repr(t),
                    repr(v),
                    repr(ch["voltage_u_v"]),
                    trace["classification"],
                ]
            )
    return output.getvalue()
