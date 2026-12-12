"""Dimensionless, one-cycle mathematical reference curves; no hardware export.

These are visualization and analysis aids, not timing setpoints or firmware tables.
"""

from __future__ import annotations

import csv
import html
import math
import statistics
from pathlib import Path

SHAPES = (
    "sine",
    "triangle",
    "sawtooth",
    "reverse-sawtooth",
    "square",
    "trapezoid",
    "dc",
)


def reference(shape, samples=257):
    if shape not in SHAPES or type(samples) is not int or not 9 <= samples <= 4097:
        raise ValueError("invalid shape or sample count")
    result = []
    for i in range(samples):
        x = i / (samples - 1)
        p = x % 1
        if shape == "sine":
            y = (1 + math.sin(2 * math.pi * p)) / 2
        elif shape == "triangle":
            y = 1 - abs(2 * p - 1)
        elif shape == "sawtooth":
            y = p
        elif shape == "reverse-sawtooth":
            y = 1 - p
        elif shape == "square":
            y = 1.0 if p < 0.5 else 0.0
        elif shape == "trapezoid":
            y = min(1.0, p * 4, (1 - p) * 4)
        else:
            y = 0.5
        result.append((x, y))
    return result


def render_reference(directory, samples):
    directory = Path(directory)
    directory.mkdir(parents=True, exist_ok=False)
    blocks = []
    for shape in SHAPES:
        points = reference(shape, samples)
        # SVG points are dimensionless display coordinates, never voltage/time commands.
        coords = " ".join(f"{30 + x * 500:.3f},{125 - y * 100:.3f}" for x, y in points)
        blocks.append(
            f'<section><h2>{html.escape(shape)}</h2><svg viewBox="0 0 560 155" role="img" aria-label="{html.escape(shape)} reference curve">'
            '<rect x="30" y="25" width="500" height="100" fill="none" stroke="#9ca3af"/>'
            '<path d="M30 75H530" stroke="#9ca3af" stroke-dasharray="4 4"/>'
            f'<polyline points="{coords}" fill="none" stroke="#1763ba" stroke-width="2"/>'
            '<g font-size="11" fill="currentColor"><text x="8" y="28">1</text><text x="8" y="128">0</text>'
            '<text x="30" y="145">0</text><text x="480" y="145">1 cycle</text></g></svg></section>'
        )
    report = (
        '<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">'
        "<title>V5 mathematical references</title><style>body{font:16px/1.5 system-ui;max-width:1000px;margin:2rem auto;padding:0 1rem}"
        "main{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:1rem}section{border:1px solid #cbd5e1;padding:1rem;border-radius:.5rem}svg{width:100%}h2{font-size:1.1rem}</style>"
        "<h1>Mathematical waveform references</h1><p>Normalized phase and amplitude only. Simulated, not measured. No hardware commands or electrical limits are implied.</p><main>"
        + "".join(blocks)
        + "</main></html>"
    )
    (directory / "references.html").write_text(report, encoding="utf-8")
    return {
        "shapes": list(SHAPES),
        "samples_per_curve": samples,
        "provenance": "simulated",
        "hardware_actions": 0,
    }


def analyze_trace(path):
    """Summary of an existing periodic analog record, not transient reconstruction."""
    columns = ("time_s", "voltage_v", "provenance")
    xs: list[float] = []
    ys: list[float] = []
    provenance = None
    with Path(path).open(newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        if tuple(reader.fieldnames or ()) != columns:
            raise ValueError("expected time_s,voltage_v,provenance")
        for row in reader:
            if len(xs) >= 1_000_000 or set(row) != set(columns) or None in row.values():
                raise ValueError("oversized or malformed trace")
            t, v = float(row["time_s"]), float(row["voltage_v"])
            p = row["provenance"]
            if not math.isfinite(t) or not math.isfinite(v) or t < 0 or abs(v) > 1000:
                raise ValueError("invalid reading")
            if xs and t <= xs[-1]:
                raise ValueError("timestamps must increase")
            if p not in (
                "physical_report",
                "firmware_measured",
                "counter_derived",
                "simulated",
            ) or (provenance is not None and provenance != p):
                raise ValueError("mixed or invalid provenance")
            provenance = p
            xs.append(t)
            ys.append(v)
    if len(xs) < 3:
        raise ValueError("at least three samples required")
    intervals = [b - a for a, b in zip(xs, xs[1:])]
    mean = statistics.fmean(ys)
    # Sample-weighted statistics; no interpolation of missing transients.
    return {
        "samples": len(xs),
        "provenance": provenance,
        "duration_s": xs[-1] - xs[0],
        "sample_interval_s": {
            "min": min(intervals),
            "median": statistics.median(intervals),
            "max": max(intervals),
        },
        "voltage_v": {
            "min": min(ys),
            "max": max(ys),
            "peak_to_peak": max(ys) - min(ys),
            "mean": mean,
            "median": statistics.median(ys),
            "sample_sd": statistics.stdev(ys),
            "sample_weighted_rms": math.sqrt(statistics.fmean(v * v for v in ys)),
        },
        "limitations": [
            "sample-weighted, not time-weighted",
            "no inference about unsampled behavior",
            "no calibrated timebase or bandwidth assumption",
            "no edge or trigger optimization",
        ],
        "qualification": "NOT ESTABLISHED",
    }
