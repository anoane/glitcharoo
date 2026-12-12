import threading
import unittest

from board_a_host import live, protocol, simulator


class TestRecording(unittest.TestCase):
    def test_multichannel_complete(self):
        raw = simulator.make_recording()
        doc = protocol.review(raw, "simulated")
        self.assertTrue(doc["complete"], doc["errors"])
        self.assertEqual(len(doc["records"]), 12)
        self.assertEqual(len(doc["channels"]), 3)
        self.assertEqual(doc["classification"], "simulated")
        self.assertEqual(sum(c["raw_codes"] for c in doc["channels"]), 48)

    def test_wrap_and_reconstruction(self):
        doc = protocol.review(
            simulator.make_recording(start_tick_us=0xFFFFFFFF - 50000), "simulated"
        )
        self.assertTrue(doc["complete"])
        line = [r for r in doc["records"] if r["channel"] == 0]
        self.assertGreater(line[1]["unwrapped_tick_us"], line[0]["unwrapped_tick_us"])
        trace = protocol.recording_trace(doc, 0.05, 0.01, 0.101)
        self.assertEqual(trace["classification"], "calculated")
        self.assertEqual(len(trace["channels"]), 3)
        self.assertGreater(trace["channels"][0]["samples"][-1][1], 0.2)

    def test_explicit_cancellation(self):
        doc = protocol.review(
            simulator.make_recording(cancel_after_frames=2), "simulated"
        )
        self.assertFalse(doc["complete"])
        self.assertEqual(len(doc["records"]), 6)
        self.assertEqual(doc["terminal"]["reason"], "cancel")

    def test_gap_and_wrong_terminal(self):
        packets = protocol.Decoder().feed(simulator.make_recording())
        raw = b"".join(p["raw"] for i, p in enumerate(packets) if i != 5)
        doc = protocol.review(raw, "simulated")
        self.assertFalse(doc["complete"])
        self.assertTrue(any("sequence gap" in error for error in doc["errors"]))
        self.assertTrue(any("received count" in error for error in doc["errors"]))

    def test_tampered_adc_rejected_despite_correct_transport_crc(self):
        packets = protocol.Decoder().feed(simulator.make_recording())
        p = packets[2]
        body = dict(p["payload"])
        line = bytes.fromhex(body["uart_hex"]).decode().split(" crc=")[0]
        parts = line.split()
        parts = [("raw=4000" if x.startswith("raw=") else x) for x in parts]
        wire = simulator.crc_line(" ".join(parts))
        body["uart_hex"] = wire.hex()
        body["uart_len"] = len(wire)
        packets[2]["raw"] = protocol.packet(
            p["type"], p["session"], p["sequence"], body
        )
        with self.assertRaisesRegex(ValueError, "derived ADC"):
            protocol.review(b"".join(p["raw"] for p in packets), "simulated")

    def test_usb_crc_and_truncation(self):
        raw = bytearray(simulator.make_recording())
        raw[-1] ^= 1
        with self.assertRaisesRegex(ValueError, "CRC"):
            protocol.review(bytes(raw), "simulated")
        doc = protocol.review(simulator.make_recording()[:-3], "simulated")
        self.assertFalse(doc["complete"])
        self.assertIn("truncated final USB packet", doc["errors"])

    def test_wire_budget_and_thresholds(self):
        with self.assertRaisesRegex(ValueError, "UART budget"):
            live.validate_acquisition({"mask": 7, "interval_ms": 10, "oversample": 16})
        raw = simulator.make_recording(
            {
                "mask": 1,
                "interval_ms": 100,
                "oversample": 4,
                "frames": 3,
                "duration_ms": 1000,
                "thresholds": [{"channel": 0, "low_mv": 100, "high_mv": 200}],
            }
        )
        doc = protocol.review(raw, "simulated")
        self.assertEqual({r["bits"] for r in doc["records"]}, {1})

    def test_mock_full_native_session(self):
        port = simulator.MockSerial(read_chunk=17)
        client = live.Client(port)
        result = live.capture(
            client,
            {
                "mask": 7,
                "interval_ms": 100,
                "oversample": 4,
                "frames": 4,
                "duration_ms": 1000,
            },
            include_a=True,
        )
        self.assertTrue(result["report"]["complete"], result["report"]["errors"])
        self.assertEqual(
            set(result["report"]["firmware_identities"]), {"A", "B", "Pico"}
        )
        self.assertEqual(len(result["report"]["records"]), 12)
        self.assertTrue(result["identities"]["Pico"]["simulation"])
        client.close()
        self.assertTrue(port.closed)

    def test_mock_mid_capture_cancel(self):
        port = simulator.MockSerial(read_chunk=31)
        client = live.Client(port)
        cancel = threading.Event()

        def progress(update):
            if update.get("records", 0) >= 2:
                cancel.set()

        result = live.capture(
            client,
            {
                "mask": 7,
                "interval_ms": 100,
                "oversample": 4,
                "frames": 10,
                "duration_ms": 2000,
            },
            cancel=cancel,
            progress=progress,
        )
        self.assertTrue(result["cancelled"])
        self.assertFalse(result["report"]["complete"])
        self.assertEqual(result["report"]["terminal"]["reason"], "cancel")
        client.close()

    def test_mock_disallows_actuation(self):
        client = live.Client(simulator.MockSerial())
        client.discover()
        sid, _ = client.open("A")
        with self.assertRaisesRegex(ValueError, "A diagnostics only"):
            client.request(sid, "start", mode="finite", frames=1, duration_ms=1000)
        client.close()


if __name__ == "__main__":
    unittest.main()
