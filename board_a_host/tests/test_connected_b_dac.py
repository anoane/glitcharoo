"""Compiled standalone playlists map to typed Board B SENSE DAC requests."""

from __future__ import annotations

import json
import pathlib
import unittest

from board_a_host import connected_b_dac, standalone

EXAMPLES = pathlib.Path(__file__).resolve().parents[1] / "examples/demo"


class ConnectedBDacPlanTests(unittest.TestCase):
    def test_existing_compiled_profiles_preserve_crc_and_duration(self) -> None:
        for name in ("profile-sine.json", "profile-concat.json"):
            with self.subTest(name=name):
                profile = json.loads((EXAMPLES / name).read_text(encoding="utf-8"))
                original = standalone.commands(profile)
                mapped = connected_b_dac.plan(profile)
                self.assertEqual(
                    mapped["expected_program_crc"], original["expected_program_crc"]
                )
                self.assertEqual(mapped["segments"], original["segments"])
                self.assertEqual(mapped["duration_ms"], original["duration_ms"])
                self.assertEqual(mapped["output_route"], "Board_A_SENSE")
                self.assertFalse(mapped["starts_output"])
                self.assertFalse(mapped["waveform_verified"])
                self.assertTrue(
                    all(
                        type(request) is dict and "op" in request
                        for request in mapped["requests"]
                    )
                )
                self.assertEqual(mapped["requests"][-1], {"op": "dac_s_program_status"})

    def test_wrong_profile_is_rejected_before_typed_requests(self) -> None:
        profile = json.loads(
            (EXAMPLES / "profile-sine.json").read_text(encoding="utf-8")
        )
        profile["firmware"] = "dutbus"
        with self.assertRaises(ValueError):
            connected_b_dac.plan(profile)


if __name__ == "__main__":
    unittest.main()
