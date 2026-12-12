"""Copy a selected recorded interval into an editable numerical table definition."""

import bisect

from .waveform import digest, integer, number, validate_config, validate_trace


def from_trace(
    trace, channel, start_s, period_s, table_length=64, interpolation="linear"
):
    validate_trace(trace)
    number(start_s, 0, 1e9, "start_s")
    number(period_s, 2e-6, 1e6, "period_s")
    integer(table_length, 2, 4096, "table_length")
    if interpolation not in ("linear", "nearest", "hold"):
        raise ValueError("table interpolation")
    selected = next((c for c in trace["channels"] if c["name"] == channel), None)
    if selected is None:
        raise ValueError("selected channel not found")
    rows = selected["samples"]
    times = [r[1] for r in rows]
    if (
        start_s < times[0]
        or start_s + period_s > times[-1] + selected["time_tolerance_s"]
    ):
        raise ValueError("recorded interval must cover the selected period")
    if period_s / table_length < selected["sample_interval_s"] / 16:
        raise ValueError("table import exceeds 16x interpolation budget")
    values = []
    for i in range(table_length):
        t = start_s + i * period_s / table_length
        j = min(max(bisect.bisect_right(times, t) - 1, 0), len(times) - 2)
        a, b = rows[j], rows[j + 1]
        if interpolation == "hold":
            v = a[2]
        elif interpolation == "nearest":
            v = a[2] if t - a[1] <= b[1] - t else b[2]
        else:
            v = a[2] + (b[2] - a[2]) * (t - a[1]) / (b[1] - a[1])
        values.append(v)
    low, high = min(values), max(values)
    baseline = (low + high) / 2
    amplitude = (high - low) / 2
    definition = {
        "schema": "demotest.waveform/1",
        "name": ("copy-" + channel)[:64],
        "shape": "table",
        "baseline_v": baseline,
        "amplitude_v": amplitude,
        "offset_v": 0,
        "period_s": period_s,
        "phase_turns": 0,
        "duty_cycle": 0.5,
        "duration_s": period_s,
        "repetitions": 1,
        "sample_interval_s": max(1e-6, period_s / table_length),
        "interpolation": interpolation,
        "table": [(v - baseline) / amplitude if amplitude else 0 for v in values],
    }
    validate_config(definition)
    return {
        "classification": "calculated",
        "definition": definition,
        "source_sha256": digest(trace),
        "source_instrument_id": trace["instrument_id"],
        "source_classification": trace["classification"],
        "source_channel": channel,
        "selected_interval_s": [start_s, start_s + period_s],
        "periodic_join_difference_v": values[0] - values[-1],
        "source_preserved": True,
        "physical_qualification": False,
        "limitations": [
            "This creates a separate numerical table; original raw observations remain unchanged.",
            "Declaring a periodic repetition does not establish that the recorded source was periodic.",
            "Interpolation, quantization and finite standalone output bandwidth require separate evaluation.",
        ],
    }
