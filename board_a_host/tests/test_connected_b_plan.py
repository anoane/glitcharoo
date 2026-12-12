"""Finite dual-mode Board B source plans remain typed and bounded."""

from __future__ import annotations

import json
import pathlib
import unittest

from board_a_host import connected_b_plan

EXAMPLE = (
    pathlib.Path(__file__).resolve().parents[1] / "examples/connected-b-source.json"
)


class ConnectedBPlanTests(unittest.TestCase):
    def test_example_has_one_finite_lease_and_explicit_off(self) -> None:
        profile = json.loads(EXAMPLE.read_text(encoding="utf-8"))
        result = connected_b_plan.plan(profile)
        self.assertEqual(result["schema"], "demotest.connected-b-source-plan/1")
        self.assertEqual(
            result["requests"][0],
            {"op": "source_lease", "lease_ms": profile["lease_ms"]},
        )
        self.assertEqual(result["requests"][-1], {"op": "source_lease", "lease_ms": 0})
        self.assertEqual(result["requests"][3], {"op": "gpu_out", "mode": "on"})
        self.assertFalse(result["physical_qualification"])
        self.assertFalse(result["waveform_verified"])

    def test_rejects_raw_uart_and_overlong_modulation(self) -> None:
        example = json.loads(EXAMPLE.read_text(encoding="utf-8"))
        for action in (
            {"op": "uart", "line": "GPU OUT 1"},
            {
                "op": "gpu_mod",
                "shape": "step",
                "low_counts": 100,
                "high_counts": 200,
                "period_ms": 1000,
                "cycles": 31,
            },
            {"op": "gpu_blip", "mode": "low", "periods": 10001},
            {
                "op": "dac_s_mod",
                "shape": [],
                "low_mv": 0,
                "high_mv": 100,
                "period_ms": 100,
                "cycles": 1,
            },
        ):
            with self.subTest(action=action):
                candidate = dict(example, actions=[action])
                with self.assertRaises(ValueError):
                    connected_b_plan.plan(candidate)

    def test_dac_sense_and_pwm_input_are_separate_typed_outputs(self) -> None:
        result = connected_b_plan.plan(
            {
                "lease_ms": 500,
                "duration_ms": 250,
                "actions": [
                    {"op": "dac_s", "millivolts": 800},
                    {"op": "dac_g", "millivolts": 900},
                    {"op": "dac_s", "mode": "off"},
                    {"op": "dac_g", "mode": "off"},
                ],
            }
        )
        self.assertEqual(result["requests"][1]["op"], "dac_s")
        self.assertEqual(result["requests"][2]["op"], "dac_g")

    def test_source_lease_covers_blocking_gap_and_finite_modulation(self) -> None:
        for action in (
            {"op": "gpu_gap", "duration_us": 1100001, "level": 0},
            {
                "op": "dac_s_mod",
                "shape": "sine",
                "low_mv": 100,
                "high_mv": 1200,
                "period_ms": 600,
                "cycles": 2,
            },
        ):
            with self.subTest(action=action), self.assertRaises(ValueError):
                connected_b_plan.plan(
                    {"lease_ms": 1200, "duration_ms": 1000, "actions": [action]}
                )

    def test_finite_modulation_must_fit_the_actual_run_window(self) -> None:
        for action in (
            {
                "op": "gpu_mod",
                "shape": "sine",
                "low_counts": 100,
                "high_counts": 200,
                "period_ms": 500,
                "cycles": 2,
            },
            {
                "op": "dac_s_mod",
                "shape": "sine",
                "low_mv": 100,
                "high_mv": 1200,
                "period_ms": 500,
                "cycles": 2,
            },
        ):
            with (
                self.subTest(action=action),
                self.assertRaisesRegex(ValueError, "planned source duration"),
            ):
                connected_b_plan.plan(
                    {"lease_ms": 1200, "duration_ms": 200, "actions": [action]}
                )


if __name__ == "__main__":
    unittest.main()
