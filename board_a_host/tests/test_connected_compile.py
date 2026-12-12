"""Connected numerical waveform compiler and registered CLI integration."""

from __future__ import annotations

import json
import pathlib
import subprocess  # nosec B404
import sys
import tempfile
import unittest

from board_a_host import capabilities, standalone
from board_a_host.connected_compile import compile_connected_hrtim
from board_a_host.connected_profile import connected_commands
from board_a_host.store import Store

ROOT = pathlib.Path(__file__).resolve().parents[2]


def _definition(name: str) -> dict:
    return json.loads(
        (ROOT / "board_a_host/examples" / name).read_text(encoding="utf-8")
    )


class ConnectedCompilerTests(unittest.TestCase):
    def test_constant_midpoint_has_explicit_duty_not_line_voltage(self) -> None:
        definition = {
            "shape": "constant",
            "baseline_v": 1.65,
            "amplitude_v": 0.0,
            "period_s": 0.2,
            "duration_s": 0.2,
            "repetitions": 1,
        }
        profile = compile_connected_hrtim(
            definition,
            input_low_v=0.0,
            input_high_v=3.3,
            duty_low_code=128,
            duty_high_code=3967,
            table_length=8,
        )
        self.assertEqual(profile["output_unit"], "duty_code_12bit")
        self.assertEqual(profile["transfer"]["source_unit"], "numerical_volt")
        self.assertFalse(profile["transfer"]["line_voltage_claim"])
        self.assertEqual(profile["tables"][0]["values"], [2048] * 8)
        self.assertEqual(
            profile["model"]["segments"][0]["predicted_duty_code_min"], 2048
        )
        self.assertEqual(profile["model"]["segments"][0]["predicted_compare_min"], 4030)
        self.assertLess(
            profile["model"]["segments"][0]["maximum_abs_error_duty_code"], 1
        )
        self.assertFalse(connected_commands(profile)["starts_output"])
        with self.assertRaises(ValueError):
            standalone.commands(profile)

    def test_concat_compiles_to_two_banks_and_bounded_program(self) -> None:
        profile = compile_connected_hrtim(
            _definition("numerical_waveform_concat.json"),
            input_low_v=0.0,
            input_high_v=3.3,
            duty_low_code=512,
            duty_high_code=3072,
            table_length=16,
        )
        self.assertEqual(len(profile["tables"]), 2)
        self.assertEqual(len(profile["segments"]), 2)
        self.assertEqual(sum(row["duration_ms"] for row in profile["segments"]), 400)
        self.assertEqual(profile["model"]["total_samples"], 400)
        self.assertEqual(connected_commands(profile)["duration_ms"], 400)

    def test_transfer_and_compare_limits_fail_before_export(self) -> None:
        definition = _definition("numerical_waveform_sine.json")
        args = {
            "input_low_v": 0.0,
            "input_high_v": 3.3,
            "duty_low_code": 128,
            "duty_high_code": 3967,
        }
        for edit in (
            {"input_low_v": 1.0},
            {"input_high_v": 2.0},
            {"input_high_v": 0.0},
            {"duty_high_code": 4095},
            {"compare_max_counts": 7700},
            {"table_length": 65},
        ):
            with self.subTest(edit=edit), self.assertRaises(ValueError):
                compile_connected_hrtim(definition, **dict(args, **edit))
        with self.assertRaises(ValueError):
            capabilities.validate("compile-connected-hrtim", {"definition": definition})

    def test_cli_compile_feeds_command_planner_without_output_start(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            directory = pathlib.Path(temp_dir)
            profile_path = directory / "connected-profile.json"
            db_path = directory / "experiments.sqlite3"
            compile_command = [
                sys.executable,
                str(ROOT / "board_a_host/run_v61.py"),
                "--db",
                str(db_path),
                "compile-connected-hrtim",
                "--definition",
                str(ROOT / "board_a_host/examples/numerical_waveform_sine.json"),
                "--input-low-v",
                "0",
                "--input-high-v",
                "3.3",
                "--duty-low-code",
                "128",
                "--duty-high-code",
                "3967",
                "--table-length",
                "16",
                "--output",
                str(profile_path),
            ]
            compiled = subprocess.run(
                compile_command, capture_output=True, text=True, check=False
            )  # nosec B603
            self.assertEqual(compiled.returncode, 0, compiled.stderr)
            profile = json.loads(profile_path.read_text(encoding="utf-8"))
            plan_command = [
                sys.executable,
                str(ROOT / "board_a_host/run_v61.py"),
                "--db",
                str(db_path),
                "connected-commands",
                "--profile",
                str(profile_path),
            ]
            planned = subprocess.run(
                plan_command, capture_output=True, text=True, check=False
            )  # nosec B603
            self.assertEqual(planned.returncode, 0, planned.stderr)
            result = json.loads(planned.stdout)["result"]
            self.assertEqual(
                result["expected_program_crc"],
                connected_commands(profile)["expected_program_crc"],
            )
            self.assertEqual(result["transmission"], "none")
            self.assertFalse(result["starts_output"])
            self.assertFalse(
                any(
                    line.startswith(("ARM", "RUN_", "PLAY_"))
                    for line in result["commands"]
                )
            )
            with Store(db_path) as store:
                self.assertTrue(store.audit()["valid"])


if __name__ == "__main__":
    unittest.main()
