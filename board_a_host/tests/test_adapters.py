import copy
import unittest

from board_a_host import adapters, protocol, simulator

ADC = b"OK ADC period_us=1000 complete=1 first=100 count=4\nADC 0 0\nADC 1 1365\nADC 2 2730\nADC 3 4095\nEND\n"
EDGE = b"OK EDGE tick_hz=1000000 complete=1 count=4\nEDGE 0 1000\nEDGE 1 2000\nEDGE 2 3000\nEDGE 3 4000\nEND\n"
ADC_CONFIG = {
    "instrument_id": "standalone-a",
    "reference_v": 3.3,
    "voltage_u_v": 0.02,
    "classification": "simulated",
    "acquisition_total": 4,
}
EDGE_CONFIG = {
    "instrument_id": "standalone-a",
    "edge_polarity": "rising",
    "classification": "simulated",
    "acquisition_total": 4,
}


class TestDiagnosticAdapters(unittest.TestCase):
    def test_adc_complete_conversion(self):
        d = adapters.board_a_adc(ADC, ADC_CONFIG)
        self.assertEqual(d["classification"], "calculated")
        self.assertEqual(d["metadata"]["source_classification"], "simulated")
        self.assertTrue(d["metadata"]["acquisition_evidence_complete"])
        self.assertEqual(d["trace"]["channels"][0]["samples"][3], [3, 0.103, 3.3])
        self.assertEqual(d["metadata"]["source_records"][0]["code"], 0)
        self.assertFalse(d["metadata"]["electrical_sample_instant_measured"])
        self.assertEqual(bytes.fromhex(d["metadata"]["raw_hex"]), ADC)

    def test_adc_slice_not_whole_capture(self):
        raw = (
            ADC.replace(b"ADC 0 ", b"ADC 64 ")
            .replace(b"ADC 1 ", b"ADC 65 ")
            .replace(b"ADC 2 ", b"ADC 66 ")
            .replace(b"ADC 3 ", b"ADC 67 ")
        )
        d = adapters.board_a_adc(raw, dict(ADC_CONFIG, acquisition_total=128))
        self.assertTrue(d["metadata"]["export_slice_complete"])
        self.assertTrue(d["metadata"]["firmware_acquisition_complete"])
        self.assertFalse(d["metadata"]["exported_whole_acquisition"])
        self.assertFalse(d["metadata"]["acquisition_evidence_complete"])
        self.assertEqual(d["trace"]["channels"][0]["samples"][0][1], 0.164)
        cfg = dict(ADC_CONFIG)
        cfg.pop("acquisition_total")
        self.assertIsNone(
            adapters.board_a_adc(ADC, cfg)["metadata"]["acquisition_evidence_complete"]
        )

    def test_adc_reject_bad_exports(self):
        for raw in [
            ADC[:-1],
            ADC.replace(b"END\n", b""),
            ADC + b"END\n",
            ADC.replace(b"ADC 2 ", b"ADC 1 "),
            ADC.replace(b"count=4", b"count=3"),
            ADC.replace(b"4095", b"4096"),
            ADC.replace(b"first=100", b"first=100 first=200"),
            ADC.replace(b"ADC 1 1365", b"ADC 1\x001365"),
        ]:
            with self.subTest(raw=raw), self.assertRaises(ValueError):
                adapters.board_a_adc(raw, ADC_CONFIG)
        with self.assertRaises(ValueError):
            adapters.board_a_adc(ADC, dict(ADC_CONFIG, acquisition_total=3))

    def test_adc_counter_wrap(self):
        raw = ADC.replace(b"first=100", b"first=4294967294")
        d = adapters.board_a_adc(raw, ADC_CONFIG)
        self.assertEqual(d["metadata"]["source_records"][-1]["counter_mod32"], 1)
        self.assertGreater(
            d["trace"]["channels"][0]["samples"][-1][1],
            d["trace"]["channels"][0]["samples"][0][1],
        )
        self.assertFalse(d["metadata"]["timestamp_epoch_known"])

    def test_edge_period(self):
        d = adapters.board_a_edges(EDGE, EDGE_CONFIG)
        self.assertAlmostEqual(d["period_s"]["mean"], 0.001)
        self.assertEqual(d["reciprocal_mean_period_hz"], 1000)
        self.assertEqual(d["metadata"]["counter_quantization_s"], 1e-6)
        self.assertIsNone(d["metadata"]["independent_time_uncertainty_s"])
        self.assertIsNone(d["absolute_latency_s"])

    def test_edge_wrap_and_reversal(self):
        raw = b"OK EDGE tick_hz=1000000 complete=1 count=3\nEDGE 0 4294967280\nEDGE 1 10\nEDGE 2 40\nEND\n"
        cfg = dict(EDGE_CONFIG, acquisition_total=3)
        d = adapters.board_a_edges(raw, cfg)
        self.assertEqual(d["annotations"][1]["unwrapped_counter"], 4294967306)
        self.assertAlmostEqual(d["period_s"]["mean"], 28e-6)
        with self.assertRaises(ValueError):
            adapters.board_a_edges(
                EDGE.replace(b"EDGE 2 3000", b"EDGE 2 1000"), EDGE_CONFIG
            )
        with self.assertRaises(ValueError):
            adapters.board_a_edges(
                EDGE.replace(b"tick_hz=1000000", b"tick_hz=1000001"), EDGE_CONFIG
            )

    def test_no_period_from_one_edge(self):
        raw = b"OK EDGE tick_hz=1000000 complete=0 count=1\nEDGE 2 1000\nEND\n"
        d = adapters.board_a_edges(raw, EDGE_CONFIG)
        self.assertEqual(d["measurement_status"], "not_enough_edges")
        self.assertIsNone(d["period_s"]["mean"])
        self.assertFalse(d["metadata"]["acquisition_evidence_complete"])

    def test_transport_comparison(self):
        d = protocol.review(simulator.make_recording(), "simulated")
        t = adapters.pico_timing(d)
        self.assertEqual(len(t["channels"]), 3)
        self.assertFalse(t["clock_domains_synchronized"])
        self.assertIsNone(t["absolute_latency_s"])
        self.assertTrue(t["source_capture_complete"])
        for ch in t["channels"]:
            self.assertAlmostEqual(ch["board_b_native_interval_s"]["mean"], 0.1)
            self.assertEqual(ch["timestamp_resolution_s"]["pico_representation"], 1e-6)
            self.assertIsNone(ch["absolute_latency_s"])

    def test_transport_wrap_cancel_and_corruption(self):
        d = protocol.review(
            simulator.make_recording(
                start_tick_us=0xFFFFFFFF - 50000, cancel_after_frames=2
            ),
            "simulated",
        )
        t = adapters.pico_timing(d)
        self.assertFalse(t["source_capture_complete"])
        self.assertTrue(t["source_errors"])
        bad = copy.deepcopy(d)
        bad["records"][1]["pico_arrival_us"] = 0
        with self.assertRaises(ValueError):
            adapters.pico_timing(bad)
        bad = copy.deepcopy(d)
        bad["records"][0]["unwrapped_tick_us"] += 1
        with self.assertRaises(ValueError):
            adapters.pico_timing(bad)

    def test_csv_and_explicit_configuration(self):
        d = adapters.board_a_adc(ADC, dict(ADC_CONFIG, channel_name="=external()"))
        exported = adapters.trace_csv(d["trace"])
        self.assertIn("'=external()", exported)
        self.assertIn("calculated", exported)
        cfg = dict(ADC_CONFIG)
        cfg.pop("reference_v")
        with self.assertRaises(ValueError):
            adapters.board_a_adc(ADC, cfg)
        with self.assertRaises(ValueError):
            adapters.board_a_edges(EDGE, dict(EDGE_CONFIG, edge_polarity="both"))


if __name__ == "__main__":
    unittest.main()
