"""Evidence package of one demotest_v2.py run (--record DIR).

DIR must not exist. It receives, as the run goes:
  session.json      who and what: time, command line, device IDs, SHA-256 of the programs and scripts, switch positions
  progress.jsonl    one line per test start and end, flushed to disk at once (a run that stops leaves its trail)
  obs/*.csv         observations in the input formats of evidence/ (telemetry, clock, comparison, calibration, recovery,
                    unpowered), one file per kind and unit, each row with its provenance
  obs/trace_*.csv   a recorded waveform (time_s, voltage_v, provenance): the input of the v5.1 trace summary
  obs/stream_*.jsonl  a LOG record of a converter in the v5.1 receive-only recorder's format (schema 1, seq, time_ms,
                    raw_u16, nominal_ref_v): replayed through evidence/capture.py at the end
  obs/shape_*.csv   a record of a modulation, each point with what the program did and the v5.1 reference curve
and at the end:
  results.json      every test, every check, the summary (evidence/evidence.py reads it as a run)
  analysis/*.json   the evidence/ analyses of each observation file
  manifest.json     SHA-256 of every file; check with: python3 evidence/demotest_v51.py verify DIR
A package without manifest.json is incomplete: the run stopped before its end.
"""

import csv
import hashlib
import json
import os
import platform
import sys
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(HERE / "evidence"))
import capture as v51capture
import metrology
import waveforms
from recovery import recovery_report

SCHEMAS = {
    "telemetry": (
        "session",
        "instrument",
        "channel",
        "unit",
        "provenance",
        "time_s",
        "value",
    ),
    "clock": (
        "session",
        "instrument",
        "channel",
        "provenance",
        "time_s",
        "nominal_hz",
        "frequency_hz",
        "duty_fraction",
    ),
    "comparison": (
        "session",
        "channel",
        "unit",
        "provenance",
        "pair_id",
        "instrument",
        "value",
    ),
    "calibration": (
        "session",
        "instrument",
        "reference_id",
        "channel",
        "unit",
        "provenance",
        "role",
        "reading",
        "reference",
    ),
    "recovery": (
        "session",
        "scenario",
        "provenance",
        "time_s",
        "event",
        "output_state",
        "operator_ack",
    ),
    "unpowered": (
        "session",
        "source",
        "source_v",
        "node",
        "unit",
        "provenance",
        "value",
    ),
    "shape": (
        "session",
        "instrument",
        "channel",
        "shape",
        "unit",
        "provenance",
        "time_ms",
        "value",
        "expected",
        "reference",
    ),
}
# Parameters of the evidence/ analyses, per unit: quantizer step of the reported value, reference and other standard
# uncertainty, tolerance. Bench estimates (DS12288, the edge timer's 1 ps reporting step, the tester's DAC), not certificates.
PARAMS = {
    "ns": {
        "resolution": 0.001,
        "reference_u": 0.0,
        "other_u": 0.002,
        "tolerance": 8.0,
        "u_a": 0.05,
        "u_b": 0.05,
    },  # means of 10^5 periods: X41 gave sd 0.010 ns
    "V": {
        "resolution": 0.001,
        "reference_u": 0.005,
        "other_u": 0.001,
        "tolerance": 0.05,
        "u_a": 0.003,
        "u_b": 0.003,
    },
    "ppm": {
        "resolution": 1.0,
        "reference_u": 0.0,
        "other_u": 1.0,
        "tolerance": 15000.0,
        "u_a": 100.0,
        "u_b": 100.0,
    },
}
FILES = (
    "fw/dut.bin",
    "fw/dut_bus.bin",
    "fw/tester.bin",
    "fw/tester_app.bin",
    "fw/tboot.bin",
    "pico/main.py",
    "fw/v3/dut.bin",
    "fw/v3/dut_bus.bin",
    "fw/v3/tester.bin",
    "fw/v3/tester_app.bin",
    "demotest_v2.py",
    "host/rig.py",
    "host/record.py",
    "host/shapes.py",
)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def now():
    return datetime.now(timezone.utc).isoformat()


def _json(path, value):
    with open(path, "w", encoding="utf-8") as f:
        json.dump(value, f, indent=1, sort_keys=True, allow_nan=False, default=str)
        f.write("\n")
        f.flush()
        os.fsync(f.fileno())


class Recorder:
    def __init__(self, directory, simulated, argv):
        self.dir = Path(directory).absolute()
        if self.dir.exists():
            raise SystemExit(
                f"--record {directory}: it exists already; give a new folder"
            )
        (self.dir / "obs").mkdir(parents=True)
        self.simulated, self.t0 = simulated, time.monotonic()
        self.name = self.dir.name
        self.session = {
            "schema": 1,
            "run": self.name,
            "started_utc": now(),
            "argv": argv,
            "simulated": simulated,
            "python": platform.python_version(),
            "platform": platform.platform(),
            "files": {f: sha256(HERE / f) for f in FILES if (HERE / f).is_file()},
        }
        self.provenance = "simulated" if simulated else None
        _json(self.dir / "session.json", self.session)

    def elapsed(self):
        return round(time.monotonic() - self.t0, 3)

    def progress(self, event, **kv):
        with open(self.dir / "progress.jsonl", "a", encoding="utf-8") as f:
            f.write(
                json.dumps(
                    dict(utc=now(), t_s=self.elapsed(), event=event, **kv), default=str
                )
                + "\n"
            )
            f.flush()
            os.fsync(f.fileno())

    def identity(self, **kv):
        self.session.update(kv)
        _json(self.dir / "session.json", self.session)

    def obs(self, kind, **row):
        """One observation row. provenance: firmware_measured (a reading of a program), counter_derived (from timer
        counts); a simulated run writes 'simulated' whatever the test says."""
        cols = SCHEMAS[kind]
        if self.provenance:
            row["provenance"] = self.provenance
        row.setdefault("session", self.name)
        unit = row.get("unit")
        path = self.dir / "obs" / (f"{kind}_{unit}.csv" if unit else f"{kind}.csv")
        new = not path.exists()
        with open(path, "a", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=cols)
            if new:
                w.writeheader()
            w.writerow({k: row.get(k, "") for k in cols})

    def trace(self, name, times_s, volts, provenance="firmware_measured"):
        """A recorded waveform for the v5.1 trace summary (waveforms.analyze_trace): strictly increasing times."""
        prov = self.provenance or provenance
        with open(
            self.dir / "obs" / f"trace_{name}.csv", "w", newline="", encoding="utf-8"
        ) as f:
            w = csv.writer(f)
            w.writerow(("time_s", "voltage_v", "provenance"))
            for t, v in zip(times_s, volts):
                w.writerow((f"{t:.12g}", f"{v:.6f}", prov))

    def stream(self, name, instrument, channel, raw16, every_ms, first_ms, vdda_mv):
        """A LOG ADC record as the v5.1 recorder's input (one JSON object a line). That recorder accepts a reference of at
        most 3.3 V: above it the codes are scaled to 3.3 V (value = raw_u16 / 65535 x nominal_ref_v is unchanged)."""
        ref = vdda_mv / 1000
        if ref > 3.3:
            raw16 = [min(65535, round(v * ref / 3.3)) for v in raw16]
            ref = 3.3
        with open(
            self.dir / "obs" / f"stream_{name}.jsonl", "w", encoding="utf-8"
        ) as f:
            f.writelines(
                json.dumps(
                    {
                        "schema": 1,
                        "instrument": instrument,
                        "channel": channel,
                        "seq": k,
                        "time_ms": first_ms + k * every_ms,
                        "raw_u16": int(v),
                        "nominal_ref_v": round(ref, 4),
                    }
                )
                + "\n"
                for k, v in enumerate(raw16)
            )

    def finish(self, results, summary, trip_filter, switches):
        _json(
            self.dir / "results.json",
            {
                "run": self.name,
                "simulated": self.simulated,
                "trip_filter": trip_filter,
                "summary": summary,
                "switches": switches,
                "tests": results,
            },
        )
        (self.dir / "analysis").mkdir(exist_ok=True)
        for path in sorted((self.dir / "obs").glob("*.csv")):
            kind, _, unit = path.stem.partition("_")
            p: dict[str, Any] = PARAMS.get(unit, PARAMS["V"])
            try:
                if kind == "telemetry":
                    out = metrology.series_report(
                        path, p["resolution"], p["reference_u"], p["other_u"]
                    )
                elif kind == "clock":
                    out = metrology.clock_report(path)
                elif kind == "comparison":
                    out = metrology.comparison_report(
                        path, p["tolerance"], p["u_a"], p["u_b"]
                    )
                elif kind == "calibration":
                    out = metrology.calibration_report(
                        path, p["resolution"], p["reference_u"], p["other_u"], 0.015
                    )
                elif kind == "recovery":
                    out = recovery_report(path)
                elif kind == "trace":
                    out = waveforms.analyze_trace(path)
                    p = {"tool": "evidence/waveforms.py analyze_trace"}
                elif kind == "shape":
                    out = shape_report(path)
                    p = {"tool": "host/record.py shape_report"}
                else:
                    out = None  # 'unpowered': no evidence/ analysis; read the rows
            except (ValueError, OSError) as e:
                out = {"error": str(e)}
            if out is not None:
                _json(
                    self.dir / "analysis" / f"{path.stem}.json",
                    {"input": f"obs/{path.name}", "parameters": p, "results": out},
                )
        for path in sorted(
            (self.dir / "obs").glob("stream_*.jsonl")
        ):  # replayed through the v5.1 recorder, as from a device
            with path.open(encoding="utf-8") as stream:
                n = sum(1 for _ in stream)
            fd = os.open(path, os.O_RDONLY)
            try:
                out = v51capture.capture(
                    self.dir / "analysis" / f"capture_{path.stem[7:]}",
                    path.stem,
                    n,
                    10.0,
                    fd=fd,
                    simulated=self.simulated,
                )
            except (ValueError, OSError) as e:
                out = {"error": str(e)}
            finally:
                os.close(fd)
            _json(
                self.dir / "analysis" / f"{path.stem}.json",
                {
                    "input": f"obs/{path.name}",
                    "parameters": {"tool": "evidence/capture.py capture"},
                    "results": out,
                },
            )
        self.session.update(
            completed_utc=now(), duration_s=self.elapsed(), summary=summary
        )
        _json(self.dir / "session.json", self.session)
        self.progress("end", summary=summary)
        manifest = {
            p.relative_to(self.dir).as_posix(): sha256(p)
            for p in sorted(self.dir.rglob("*"))
            if p.is_file()
        }
        _json(self.dir / "manifest.json", manifest)
        return self.dir


def shape_report(path):
    """Per instrument, channel and shape: how far the record lies from what the program did and from the v5.1 reference
    (both as the root mean square and the largest difference, in the record's unit)."""
    groups: dict[tuple[str, str, str, str], list[dict[str, str]]] = {}
    with open(path, newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            groups.setdefault(
                (row["instrument"], row["channel"], row["shape"], row["unit"]), []
            ).append(row)
    out = []
    for (inst, ch, shape, unit), rows in sorted(groups.items()):
        v = [float(r["value"]) for r in rows]
        e = [float(r["expected"]) for r in rows]
        ref = [r["reference"] for r in rows]
        d = [a - b for a, b in zip(v, e)]
        item = {
            "instrument": inst,
            "channel": ch,
            "shape": shape,
            "unit": unit,
            "points": len(rows),
            "rms_vs_program": (sum(x * x for x in d) / len(d)) ** 0.5,
            "max_vs_program": max(abs(x) for x in d),
        }
        if all(x != "" for x in ref):
            dr = [a - float(b) for a, b in zip(v, ref)]
            item.update(
                rms_vs_reference=(sum(x * x for x in dr) / len(dr)) ** 0.5,
                max_vs_reference=max(abs(x) for x in dr),
            )
        out.append(item)
    return {
        "groups": out,
        "provenance": sorted(
            {r for g in groups.values() for r in (x["provenance"] for x in g)}
        ),
    }
