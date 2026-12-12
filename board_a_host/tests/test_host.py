import json
import pathlib
import subprocess  # nosec B404
import sys
import tempfile
import unittest

from board_a_host import calibration, engine, standalone, waveform
from board_a_host.common import decode, encode
from board_a_host.store import Store

ROOT = pathlib.Path(__file__).resolve().parents[2]


class HostIntegration(unittest.TestCase):
    def test_recorded_trace_copy_is_independent_and_editable(self):
        from board_a_host import editor

        trace = waveform.render({"shape": "sine", "period_s": 0.2, "duration_s": 0.2})
        original = encode(trace)
        copy = editor.from_trace(trace, trace["channels"][0]["name"], 0, 0.2, 32)
        self.assertEqual(encode(trace), original)
        self.assertEqual(copy["classification"], "calculated")
        copy["definition"]["offset_v"] = 0.05
        modified = waveform.render(copy["definition"])
        self.assertAlmostEqual(modified["channels"][0]["samples"][0][2], 1.7)

    def test_known_independent_calibration_fit_and_uncertainty(self):
        source = decode((ROOT / "board_a_host/examples/calibration.json").read_bytes())
        r = calibration.fit(source)
        self.assertAlmostEqual(r["gain"], 1.02, 12)
        self.assertAlmostEqual(r["offset_v"], -0.01, 12)
        self.assertTrue(r["acceptance_passed"])
        self.assertGreater(r["covariance"]["gain_variance"], 0)
        self.assertTrue(all(v["expanded_u_v"] > 0 for v in r["validation"]))

    def test_calibration_rejects_reused_reference_samples(self):
        source = decode((ROOT / "board_a_host/examples/calibration.json").read_bytes())
        source["validation"][0]["id"] = "t1"
        with self.assertRaises(ValueError):
            calibration.fit(source)

    def test_criteria_unavailable_is_failed_not_passed(self):
        r = engine.acceptance(
            {"a": 1}, [{"path": "missing", "operator": "le", "value": 2}]
        )
        self.assertFalse(r["passed"])

    def test_profile_crc_changes_with_timing(self):
        a = waveform.compile_standalone(
            {"shape": "sine", "period_s": 0.2, "duration_s": 0.4}
        )
        b = dict(a, period_ms=201)
        self.assertNotEqual(
            standalone.commands(a)["expected_program_crc"],
            standalone.commands(b)["expected_program_crc"],
        )

    def test_simulation_discovery_and_database_export(self):
        with (
            tempfile.TemporaryDirectory() as tmp,
            Store(pathlib.Path(tmp) / "db.sqlite3") as db,
        ):
            result = engine.execute(
                db,
                "simulate-acquisition",
                {
                    "configuration": {
                        "mask": 7,
                        "frames": 4,
                        "interval_ms": 100,
                        "duration_ms": 1000,
                    }
                },
            )
            self.assertTrue(result["result"]["complete"])
            self.assertEqual(result["result"]["classification"], "simulated")
            row = db.get(result["experiment_id"])
            roles = {a["role"] for a in row["artifacts"]}
            self.assertTrue(
                {"raw_usb", "channel_configuration", "firmware", "transmissions"}
                <= roles
            )
            self.assertTrue(db.audit()["valid"])
            target = pathlib.Path(tmp) / "export"
            db.export(result["experiment_id"], target)
            for a in decode((target / "experiment.json").read_bytes())["artifacts"]:
                self.assertEqual(
                    (target / a["file"]).read_bytes(),
                    db.get_artifact(a["id"])["content"],
                )

    def test_cli_waveform_compile_and_recording_chain(self):
        with tempfile.TemporaryDirectory() as tmp:
            db = str(pathlib.Path(tmp) / "cli.sqlite3")
            output = pathlib.Path(tmp) / "profile.json"
            # Fixed local CLI arguments; no shell or untrusted executable.
            p = subprocess.run(  # nosec B603
                [
                    sys.executable,
                    str(ROOT / "board_a_host/run_v61.py"),
                    "--db",
                    db,
                    "compile-waveform",
                    "--definition",
                    str(ROOT / "board_a_host/examples/numerical_waveform_sine.json"),
                    "--table-length",
                    "16",
                    "--output",
                    str(output),
                ],
                capture_output=True,
                check=False,
                text=True,
            )
            self.assertEqual(p.returncode, 0, p.stderr)
            profile = decode(output.read_bytes())
            self.assertEqual(len(profile["table_values"]), 16)
            # Fixed local CLI arguments; no shell or untrusted executable.
            p = subprocess.run(  # nosec B603
                [
                    sys.executable,
                    str(ROOT / "board_a_host/run_v61.py"),
                    "--db",
                    db,
                    "standalone-commands",
                    "--profile",
                    str(output),
                ],
                capture_output=True,
                check=False,
                text=True,
            )
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertFalse(json.loads(p.stdout)["result"]["starts_output"])

    def test_all_unsupported_live_fixtures_are_logged(self):
        with Store(":memory:") as db:
            with self.assertRaises(engine.ExecutionError) as ctx:
                engine.execute(db, "discover", {"port": "unused"})
            record = db.get(ctx.exception.experiment_id)
            self.assertEqual(record["status"], "failed")
            self.assertIn("qualified", record["error"])

    def test_adc_adapter_stores_original_simulated_bytes(self):
        with Store(":memory:") as db:
            result = engine.execute(
                db,
                "import-board-a-adc",
                {
                    "recording": str(
                        ROOT / "board_a_host/examples/diagnostics-adc.txt"
                    ),
                    "configuration": str(
                        ROOT / "board_a_host/examples/diagnostics-adc-config.json"
                    ),
                },
            )
            self.assertEqual(result["result"]["trace"]["classification"], "calculated")
            inputs = [
                a
                for a in db.get(result["experiment_id"])["artifacts"]
                if a["name"] == "recording"
            ]
            self.assertEqual(inputs[0]["classification"], "simulated")


if __name__ == "__main__":
    unittest.main()
