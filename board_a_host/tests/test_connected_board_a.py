"""Offline fake-link tests for the connected V4.3 Board A diagnostic profile."""

from __future__ import annotations

import unittest

from board_a_host.connected_board_a import ConnectedBoardA


class FakeLink:
    def __init__(
        self,
        *,
        a_identity: str = "OK fw=dutbus ver=3 baud=921600",
        pico_firmware: str = "pico",
        baud_ack: str = "OK dev=D baud=921600",
        baud_readback: int | None = None,
        status_reply: str = "OK armed=0 out=1 flt=0 cause=0 pa9=1 pa10=0 hb=1",
        caps_reply: str = "OK output_unit=duty_code_12bit",
    ) -> None:
        self.calls: list[tuple[str, str]] = []
        self.a_identity = a_identity
        self.pico_firmware = pico_firmware
        self.baud_ack = baud_ack
        self.baud_readback = baud_readback
        self.status_reply = status_reply
        self.caps_reply = caps_reply
        self.baud = 115200

    def cmd(self, dev: str, line: str, timeout: float = 1.0) -> str:
        self.calls.append((dev, line))
        if (dev, line) == ("P", "ID?"):
            readback = self.baud if self.baud_readback is None else self.baud_readback
            return f"OK fw={self.pico_firmware} ver=2 baud_d={readback} baud_t=921600"
        if (dev, line) == ("P", "BAUD D 921600"):
            self.baud = 921600
            return self.baud_ack
        if (dev, line) == ("D", "ID?"):
            return self.a_identity
        if (dev, line) == ("D", "ST?"):
            return self.status_reply
        if (dev, line) == ("D", "INFO?"):
            return "OK fw=dutbus ver=3 feat=shapes,tab,slew,log,scope"
        if (dev, line) == ("D", "SELFTEST"):
            return "OK pass=1 fails=0 dll=1 clk=HSE"
        if (dev, line) == ("D", "CRC?"):
            return "OK crc=1BDF2B14 len=30000 same=1"
        if (dev, line) == ("D", "CAPS?"):
            return self.caps_reply
        raise AssertionError(f"unexpected test link command: {dev} {line}")


class ConnectedBoardATests(unittest.TestCase):
    def test_exact_identity_and_read_only_diagnostics(self) -> None:
        link = FakeLink()
        board = ConnectedBoardA(link, qualified=True)
        self.assertEqual(board.identity()["fw"], "dutbus")
        self.assertEqual(board.status()["armed"], "0")
        self.assertEqual(board.capabilities()["feat"], "shapes,tab,slew,log,scope")
        self.assertEqual(board.health()["pass"], "1")
        self.assertEqual(board.query("CRC?")["same"], "1")
        self.assertEqual(
            link.calls[:4],
            [
                ("P", "ID?"),
                ("P", "BAUD D 921600"),
                ("P", "ID?"),
                ("D", "ID?"),
            ],
        )
        self.assertFalse(any(command.startswith("ARM") for _, command in link.calls))

    def test_qualification_is_required_before_any_transport_call(self) -> None:
        link = FakeLink()
        with self.assertRaises(ValueError):
            ConnectedBoardA(link)
        self.assertEqual(link.calls, [])

    def test_wrong_connected_identity_is_rejected(self) -> None:
        for reply in (
            "OK fw=lab_v61 ver=61 baud=115200",
            "OK fw=dutbus ver=2 baud=921600",
            "OK fw=dutbus ver=3 baud=115200",
            "OK fw=dutbus fw=dutbus ver=3 baud=921600",
            "ERR timeout",
        ):
            with self.subTest(reply=reply), self.assertRaises(ValueError):
                ConnectedBoardA(FakeLink(a_identity=reply), qualified=True)

    def test_pico_handshake_must_complete_before_board_a_query(self) -> None:
        for options in (
            {"pico_firmware": "pico_v61"},
            {"baud_ack": "OK dev=D baud=115200"},
            {"baud_readback": 115200},
        ):
            link = FakeLink(**options)
            with self.subTest(options=options), self.assertRaises(ValueError):
                ConnectedBoardA(link, qualified=True)
            self.assertNotIn(("D", "ID?"), link.calls)

    def test_error_reply_does_not_appear_as_diagnostic_data(self) -> None:
        board = ConnectedBoardA(FakeLink(status_reply="ERR timeout"), qualified=True)
        with self.assertRaises(ValueError):
            board.status()
        incomplete = ConnectedBoardA(
            FakeLink(status_reply="OK armed=0"), qualified=True
        )
        with self.assertRaises(ValueError):
            incomplete.status()

    def test_v61_extension_requires_marker_and_unit(self) -> None:
        legacy = FakeLink()
        board = ConnectedBoardA(legacy, qualified=True)
        with self.assertRaises(ValueError):
            board.verify_v61_extension()
        self.assertNotIn(("D", "CAPS?"), legacy.calls)

        identity = (
            "OK fw=dutbus ver=3 baud=921600 ext=connected_a_v61 profile=connected_hrtim"
        )
        extended = ConnectedBoardA(FakeLink(a_identity=identity), qualified=True)
        verified = extended.verify_v61_extension()
        self.assertEqual(verified["capabilities"]["output_unit"], "duty_code_12bit")
        wrong_unit = ConnectedBoardA(
            FakeLink(a_identity=identity, caps_reply="OK output_unit=dac_code_12bit"),
            qualified=True,
        )
        with self.assertRaises(ValueError):
            wrong_unit.verify_v61_extension()

    def test_all_output_commands_are_rejected_without_transport(self) -> None:
        link = FakeLink()
        board = ConnectedBoardA(link, qualified=True)
        before = list(link.calls)
        for command in (
            "ARM 1",
            "ARM 0",
            "OUT 1",
            "RUN_PROGRAM 1000",
            "RUN_PWM 500 500 1000",
            "WAVE_TABLE_BEGIN 0 2",
            "STOP",
            "CAPS?",
            "HEALTH?",
            "ID?\nARM 1",
        ):
            with self.subTest(command=command), self.assertRaises(ValueError):
                board.query(command)
        self.assertEqual(link.calls, before)


if __name__ == "__main__":
    unittest.main()
