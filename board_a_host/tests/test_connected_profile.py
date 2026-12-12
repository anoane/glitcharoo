"""Offline connected HRTIM duty profile and CRC compatibility checks."""

from __future__ import annotations

import copy
import json
import pathlib
import subprocess  # nosec B404
import sys
import tempfile
import unittest
from typing import Any

from board_a_host import engine, standalone
from board_a_host.connected_profile import connected_commands, duty_code_to_compare
from board_a_host.store import Store


def sample_profile() -> dict[str, Any]:
    return {
        "firmware": "dutbus",
        "firmware_version": 3,
        "extension": "connected_a_v61",
        "hardware_profile": "connected_hrtim",
        "classification": "calculated",
        "output_unit": "duty_code_12bit",
        "carrier_period_counts": 8059,
        "compare_min_counts": 96,
        "compare_max_counts": 7963,
        "tables": [{"bank": 0, "values": [0, 2048, 4095]}],
        "segments": [
            {
                "bank": 0,
                "period_ms": 20,
                "low_code": 512,
                "high_code": 3072,
                "phase": 0,
                "interpolation": "linear",
                "repetitions": 2,
                "duration_ms": 40,
            }
        ],
    }


class ConnectedProfileTests(unittest.TestCase):
    def test_exact_half_up_mapping_matches_default_hrtim_compare(self) -> None:
        self.assertEqual(duty_code_to_compare(2048, 8059), 4030)
        self.assertEqual(duty_code_to_compare(0, 8059), 0)
        self.assertEqual(duty_code_to_compare(4095, 8059), 8059)
        with self.assertRaises(ValueError):
            duty_code_to_compare(True, 8059)

    def test_pure_plan_crc_and_no_output_start(self) -> None:
        profile = sample_profile()
        original = copy.deepcopy(profile)
        plan = connected_commands(profile)
        self.assertEqual(profile, original)
        self.assertEqual(
            plan["commands"][:6],
            ["MOD OFF", "SLEW 0", "LEVEL P", "OUT 0", "PER 8059", "LIM 96 7963"],
        )
        self.assertEqual(
            plan["endpoint_compare_counts"],
            [
                {
                    "segment": 0,
                    "low_compare": duty_code_to_compare(512, 8059),
                    "high_compare": duty_code_to_compare(3072, 8059),
                }
            ],
        )
        self.assertFalse(plan["starts_output"])
        self.assertEqual(plan["transmission"], "none")
        self.assertFalse(
            any(
                line.startswith(("ARM", "RUN_", "PLAY_", "STOP"))
                for line in plan["commands"]
            )
        )

        standalone_profile = copy.deepcopy(profile)
        standalone_profile["firmware"] = "lab_v61"
        standalone_profile.pop("firmware_version")
        standalone_profile.pop("extension")
        standalone_profile.pop("hardware_profile")
        standalone_profile.pop("output_unit")
        standalone_profile.pop("carrier_period_counts")
        standalone_profile.pop("compare_min_counts")
        standalone_profile.pop("compare_max_counts")
        reference = standalone.commands(standalone_profile)
        self.assertEqual(plan["commands"][6:], reference["commands"])
        self.assertEqual(
            plan["expected_program_crc"], reference["expected_program_crc"]
        )

    def test_registered_cli_plan_is_persisted_without_device_io(self) -> None:
        profile = sample_profile()
        with tempfile.TemporaryDirectory() as temp_dir:
            directory = pathlib.Path(temp_dir)
            path = directory / "connected-profile.json"
            path.write_text(json.dumps(profile), encoding="utf-8")
            db_path = directory / "experiments.sqlite3"
            with Store(db_path) as db:
                result = engine.execute(
                    db, "connected-commands", {"profile": str(path)}
                )
                self.assertEqual(result["result"], connected_commands(profile))
                self.assertTrue(db.audit()["valid"])
            command = [
                sys.executable,
                str(
                    pathlib.Path(__file__).resolve().parents[2]
                    / "board_a_host/run_v61.py"
                ),
                "--db",
                str(db_path),
                "connected-commands",
                "--profile",
                str(path),
            ]
            run = subprocess.run(command, capture_output=True, text=True, check=False)  # nosec B603
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertEqual(
                json.loads(run.stdout)["result"], connected_commands(profile)
            )

    def test_dac_profiles_and_unbounded_hardware_values_are_rejected(self) -> None:
        edits = (
            {"firmware": "lab_v61"},
            {"firmware_version": 61},
            {"firmware_version": 3.0},
            {"extension": ""},
            {"hardware_profile": "standalone_dac"},
            {"output_unit": "dac_code_12bit"},
            {"reference_v": 3.3},
            {"carrier_period_counts": True},
            {"carrier_period_counts": 255},
            {"compare_min_counts": 95},
            {"compare_max_counts": 8059},
        )
        for edit in edits:
            profile = sample_profile()
            profile.update(edit)
            with self.subTest(edit=edit), self.assertRaises(ValueError):
                connected_commands(profile)

    def test_endpoint_and_segment_bounds_are_checked_before_a_plan_exists(self) -> None:
        for change in (
            {"low_code": 0},
            {"low_code": 127},
            {"high_code": 4095},
            {"high_code": 3968},
            {"period_ms": 19},
            {"duration_ms": 30001},
            {"bank": 1},
            {"interpolation": "cubic"},
        ):
            profile = sample_profile()
            profile["segments"][0].update(change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                connected_commands(profile)


if __name__ == "__main__":
    unittest.main()
