#!/usr/bin/env python3
"""Populate a separate example database and results directory without hardware."""

import argparse
import json
import sys
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from board_a_host.common import decode, encode, read
from board_a_host.engine import execute, replay
from board_a_host.store import Store

EXAMPLES = Path(__file__).resolve().parent / "examples"


def example(name):
    return decode(read(EXAMPLES / name))


def build(destination):
    destination = Path(destination)
    destination.mkdir(parents=True, exist_ok=False)
    runs = []
    with Store(destination / "experiments.sqlite3") as store:

        def run(name, params, label):
            value = execute(store, name, params, label=label)
            runs.append(
                {
                    "name": label,
                    "operation": name,
                    "experiment_id": value["experiment_id"],
                    "status": value["status"],
                }
            )
            (destination / (label + ".json")).write_bytes(encode(value["result"]))
            return value

        for label in ("sine", "table", "piecewise", "concat"):
            definition = example("numerical_waveform_" + label + ".json")
            run("waveform", {"definition": definition}, "waveform-" + label)
            result = run(
                "compile-waveform", {"definition": definition}, "profile-" + label
            )
            run(
                "standalone-commands",
                {"profile": result["result"]},
                "commands-" + label,
            )
        ref = example("numerical_trace_reference.json")
        obs = example("numerical_trace_observed.json")
        multi = example("numerical_trace_multichannel.json")
        run(
            "reconstruct",
            {"trace": ref, "configuration": example("numerical_reconstruction.json")},
            "reconstructed",
        )
        recognition = run(
            "recognize",
            {"trace": multi, "configuration": example("numerical_recognition.json")},
            "recognition",
        )
        run(
            "compare",
            {
                "reference": ref,
                "observed": obs,
                "configuration": example("numerical_comparison.json"),
            },
            "comparison",
        )
        run("calibrate", {"dataset": example("calibration.json")}, "calibration")
        for objective in ("calibration", "waveform", "recognition", "comparison"):
            config = example("numerical_exploration_" + objective + ".json")
            checkpoint = None
            for batch in range(32):
                args = {"configuration": config}
                if checkpoint is not None:
                    args["checkpoint"] = checkpoint
                r = run("explore", args, "exploration-" + objective + "-" + str(batch))
                checkpoint = r["result"]
                if checkpoint["status"] not in ("running", "paused"):
                    break
        measured = run(
            "simulate-acquisition",
            {"configuration": example("acquisition.json")},
            "simulated-recording",
        )
        run(
            "recording-trace",
            {
                "recording": measured["result"],
                "step_s": 0.1,
                "voltage_u_v": 0.02,
                "max_gap_s": 0.25,
            },
            "recording-reconstruction",
        )
        run("pico-timing", {"recording": measured["result"]}, "transport-intervals")
        replayed = replay(store, recognition["experiment_id"])
        runs.append(
            {
                "name": "recognition-replay",
                "experiment_id": replayed["experiment_id"],
                "status": replayed["status"],
            }
        )
        (destination / "database-audit.json").write_bytes(encode(store.audit()))
    (destination / "index.json").write_bytes(
        encode(
            {
                "classification": "simulated/calculated only",
                "physical_validation": False,
                "runs": runs,
            }
        )
    )
    return {
        "destination": str(destination),
        "experiments": len(runs),
        "physical_validation": False,
    }


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("destination")
    a = p.parse_args()
    print(json.dumps(build(a.destination), indent=2))
