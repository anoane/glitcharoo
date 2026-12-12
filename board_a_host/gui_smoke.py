"""Run on a desktop or an authorized display server; never connects to devices."""

import json
import tempfile
import time
import tkinter as tk
from pathlib import Path

from .common import decode, read
from .gui import Application


def main():
    try:
        root = tk.Tk()
    except tk.TclError as exc:
        print(
            json.dumps(
                {
                    "status": "not_executed",
                    "reason": str(exc),
                    "physical_validation": False,
                }
            )
        )
        return 77
    root.withdraw()  # Avoid display geometry event storms on older Tk during the smoke run.
    with tempfile.TemporaryDirectory() as tmp:
        app = Application(root, str(Path(tmp) / "smoke.sqlite3"))
        root.update()
        for name in (
            "numerical_waveform_sine.json",
            "numerical_waveform_table.json",
            "numerical_waveform_piecewise.json",
        ):
            app.wave_form.set(decode(read(Path(__file__).parent / "examples" / name)))
            app.update_preview()
            root.update()
            if not app.preview or len(app.preview["channels"][0]["samples"]) < 2:
                raise AssertionError("numerical preview did not produce samples")
        for name in app.operation_box["values"]:
            app.operation.set(name)
            app.select_operation()
            root.update()
        app.wave_form.set(
            {
                "shape": "sine",
                "period_s": "",
                "frequency_hz": 5,
                "duration_s": 0.4,
                "repetitions": 2,
            }
        )
        app.save_waveform()
        worker = app.worker
        if worker is None:
            raise AssertionError("save did not start a background worker")
        deadline = time.monotonic() + 10
        while worker.is_alive() and time.monotonic() < deadline:
            root.update()
            time.sleep(0.01)
        if worker.is_alive():
            app.cancel.set()
            raise AssertionError("background save did not finish")
        root.update()
        app.refresh_history()
        if not app.history.get_children():
            raise AssertionError("saved waveform is absent from history")
        app.close()
    print(
        json.dumps(
            {
                "status": "passed",
                "scope": "Tk widgets / numerical preview / schema forms / async database",
                "physical_validation": False,
            }
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
