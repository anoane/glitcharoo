"""Recording review recognizes only exact connected Pico and Board A roles."""

from __future__ import annotations

import unittest

from board_a_host import protocol, simulator


def _recording(
    *,
    a_profile: str = "connected_v43_v61",
    a_ext: str = "connected_a_v61",
    b_profile: str = "monitor_v61",
    b_ext: str = "connected_b_v61",
) -> bytes:
    packets = protocol.Decoder().feed(simulator.make_recording())
    hello = dict(packets[0]["payload"])
    hello.update(
        a_profile=a_profile,
        a_expected="dutbus",
        a_version=3,
        a_baud=921600,
        measurement_only=a_profile != "connected_v43_v61",
    )
    if a_profile == "connected_v43_v61":
        hello.update(
            a_control=True,
            a_identity_tokens="fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim",
        )
    else:
        hello["a_control"] = False
    b_packet = packets[1]["raw"]
    if b_profile == "connected_b_v61":
        hello.update(
            b_profile="connected_b_v61",
            b_expected="tester",
            b_identity_tokens=(
                "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
            ),
        )
        b_line = (
            f"OK fw=tester ver=3 baud=921600 ext={b_ext} profile=dual_mode acq=1\n"
        ).encode()
        b_reply = dict(packets[1]["payload"])
        b_reply.update(uart_hex=b_line.hex(), uart_len=len(b_line))
        b_packet = protocol.packet(protocol.RESPONSE, 1, 0, b_reply)
    a_line = (
        f"OK fw=dutbus ver=3 baud=921600 ext={a_ext} profile=connected_hrtim\n".encode()
    )
    a_reply = protocol.packet(
        protocol.RESPONSE,
        2,
        0,
        {
            "ok": True,
            "device": "A",
            "uart_hex": a_line.hex(),
            "uart_len": len(a_line),
            "pico_us": 20,
            "queue_dropped": 0,
            "simulation": True,
        },
    )
    out = bytearray(protocol.packet(protocol.RESPONSE, 0, 0, hello))
    out.extend(b_packet)
    out.extend(a_reply)
    out.extend(b"".join(packet["raw"] for packet in packets[2:]))
    return bytes(out)


class ConnectedReviewTests(unittest.TestCase):
    def test_dual_mode_b_identity_preserves_complete_capture(self) -> None:
        result = protocol.review(_recording(b_profile="connected_b_v61"), "simulated")
        self.assertTrue(result["complete"], result["errors"])
        self.assertEqual(result["firmware_identities"]["B"]["ext"], "connected_b_v61")
        wrong = protocol.review(
            _recording(b_profile="connected_b_v61", b_ext="wrong"), "simulated"
        )
        self.assertFalse(wrong["complete"])
        self.assertIn("device firmware identity mismatch", wrong["errors"])

    def test_exact_connected_identity_preserves_complete_passive_capture(self) -> None:
        result = protocol.review(_recording(), "simulated")
        self.assertTrue(result["complete"], result["errors"])
        self.assertEqual(result["firmware_identities"]["A"]["fw"], "dutbus")
        self.assertEqual(result["firmware_identities"]["B"]["fw"], "monitor_v61")
        self.assertFalse(result["physical_qualification"])

    def test_connected_hello_and_a_extension_mismatches_fail_review(self) -> None:
        raw = _recording(a_ext="wrong_extension")
        result = protocol.review(raw, "simulated")
        self.assertFalse(result["complete"])
        self.assertIn("device firmware identity mismatch", result["errors"])

        packets = protocol.Decoder().feed(_recording())
        hello = dict(packets[0]["payload"])
        hello["a_control"] = False
        wrong = protocol.packet(protocol.RESPONSE, 0, 0, hello) + b"".join(
            packet["raw"] for packet in packets[1:]
        )
        result = protocol.review(wrong, "simulated")
        self.assertFalse(result["complete"])
        self.assertIn("Pico identity/version mismatch", result["errors"])

    def test_legacy_connected_profile_remains_passive(self) -> None:
        result = protocol.review(
            _recording(a_profile="connected_v43_legacy"), "simulated"
        )
        self.assertTrue(result["complete"], result["errors"])


if __name__ == "__main__":
    unittest.main()
