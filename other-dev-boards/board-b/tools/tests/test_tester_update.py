"""Offline native Pico resident-loader update tests. No serial port is opened."""

import hashlib
import struct
import sys
import types
import unittest
import zlib
from pathlib import Path
from typing import Any, cast
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools import tester_update as update


def make_image():
    raw = bytearray(0x200)
    struct.pack_into("<II", raw, 0, 0x20018000, update.APP_BASE + 0x101)
    struct.pack_into("<II", raw, 0x20, len(raw), update.MARK)
    return bytes(raw) + struct.pack("<I", zlib.crc32(raw)) + b"\xff" * 4


class FakeClient:
    timeout_s = 2.5

    def __init__(
        self,
        initial="tester",
        bad_crc=False,
        bad_final=False,
        bad_write=False,
        active=False,
        active_a=False,
    ):
        self.state = initial
        self.bad_crc = bad_crc
        self.bad_final = bad_final
        self.bad_write = bad_write
        self.active = active
        self.active_a = active_a
        self.calls = []
        self.written = bytearray()
        self.discovered = False

    def discover(self):
        self.discovered = True
        return {"b_profile": "weact_stm32g474ceu6_target_sim_dev"}

    def open_loader_b(self):
        if not self.discovered:
            raise AssertionError("Pico profile was not discovered")
        return 7, self.envelope(
            "OK fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
        )

    def open(self, device):
        if device != "A" or not self.discovered:
            raise AssertionError("wrong Board A open")
        return 6, self.envelope("OK fw=dutbus ver=3", device="A")

    @staticmethod
    def envelope(line, device="B"):
        raw = (line + "\n").encode("ascii")
        return {
            "device": device,
            "uart_hex": raw.hex(),
            "uart_len": len(raw),
            "pico_us": 1,
        }

    def request(self, session, op, **params):
        if session not in (6, 7):
            raise AssertionError("wrong native session")
        self.calls.append((op, params))
        if op == "keepalive" and session == 6:
            return {"ok": True, "lease_ms": 5000}
        if op == "query" and params.get("query") == "status":
            if session == 6:
                armed = "1" if self.active_a else "0"
                return self.envelope(
                    "OK armed="
                    + armed
                    + " out=0 flt=0 pa9=1 prot_state=1 unwired=0 dac_on=0",
                    device="A",
                )
            source = "1" if self.active else "Z"
            return self.envelope(
                "OK out="
                + source
                + " dacs=-1 dacg=-1 watch=0 smod=0 drive=0 passive=1 acq_busy=0"
                + " source_lease_active=0"
            )
        if op == "b_loader_identity":
            if self.state == "tester":
                return self.envelope(
                    "OK fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1 baud=921600"
                )
            if self.state == "tboot":
                return self.envelope("OK fw=tboot ver=1 app=1")
            extension = "wrong" if self.bad_final else update.EXPECTED["ext"]
            return self.envelope(
                "OK fw=tester ver=3 ext="
                + extension
                + " profile=dual_mode acq=1 baud=921600"
            )
        if op == "b_loader_enter":
            if self.state != "tester":
                raise AssertionError("unexpected BOOT")
            self.state = "tboot"
            return self.request(session, "b_loader_identity")
        if self.state != "tboot":
            raise AssertionError("loader was not entered")
        if op == "b_loader_erase":
            self.written = bytearray(b"\xff" * params["size"])
            return self.envelope("OK pages=1")
        if op == "b_loader_write":
            data = bytes.fromhex(params["data"])
            if len(data) > update.CHUNK or params["offset"] + len(data) > len(
                self.written
            ):
                raise AssertionError("unbounded write")
            self.written[params["offset"] : params["offset"] + len(data)] = data
            count = len(data) - 1 if self.bad_write else len(data)
            return self.envelope("OK n=" + str(count))
        if op == "b_loader_crc":
            crc = zlib.crc32(self.written[: params["size"]]) & 0xFFFFFFFF
            if self.bad_crc:
                crc ^= 1
            return self.envelope("OK len=" + str(params["size"]) + " crc=" + str(crc))
        if op == "b_loader_go":
            if not update.validate_image(bytes(self.written)):
                raise AssertionError("fake loader received invalid image")
            self.state = "running"
            return self.request(session, "b_loader_identity")
        raise AssertionError("unexpected operation " + op)


class UpdateTests(unittest.TestCase):
    @staticmethod
    def candidate_update(client, image):
        return update.update(
            client,
            image,
            report=lambda *args: None,
            expected_sha256=hashlib.sha256(image).hexdigest(),
        )

    def test_image_validation_rejects_bad_crc_and_vectors(self):
        image = make_image()
        self.assertTrue(update.validate_image(image))
        self.assertFalse(update.validate_image(image[:30]))
        changed = bytearray(image)
        changed[0x40] ^= 1
        self.assertFalse(update.validate_image(changed))
        changed = bytearray(image)
        struct.pack_into("<I", changed, 0, 0x10000000)
        self.assertFalse(update.validate_image(changed))
        changed = bytearray(image)
        changed[-1] = 0
        self.assertFalse(update.validate_image(changed))

    def test_old_app_enters_loader_and_verifies_new_identity(self):
        client = FakeClient()
        result = self.candidate_update(client, make_image())
        self.assertEqual(result["ext"], update.EXPECTED["ext"])
        self.assertEqual(bytes(client.written), make_image())
        self.assertEqual(client.calls[0][0], "b_loader_identity")
        self.assertIn("b_loader_enter", [call[0] for call in client.calls])
        self.assertEqual(client.calls[-1][0], "b_loader_identity")
        self.assertEqual(client.timeout_s, 2.5)
        operations = [call[0] for call in client.calls]
        for gate in ("b_loader_erase", "b_loader_crc", "b_loader_go"):
            previous = operations[: operations.index(gate)]
            self.assertEqual(previous[-2:], ["keepalive", "query"])

    def test_pico_usb_identity_is_checked_before_serial_open(self):
        # The fake modules intentionally gain attributes at runtime to model pyserial.
        serial_module = cast(Any, types.ModuleType("serial"))
        serial_module.__path__ = []
        tools_module = cast(Any, types.ModuleType("serial.tools"))
        tools_module.__path__ = []
        ports_module = cast(Any, types.ModuleType("serial.tools.list_ports"))
        ports_module.comports = lambda: [
            types.SimpleNamespace(
                device="/dev/unrelated",
                vid=0x303A,
                pid=0x1001,
                serial_number="ESP",
            )
        ]
        tools_module.list_ports = ports_module
        serial_module.tools = tools_module
        fake_modules = {
            "serial": serial_module,
            "serial.tools": tools_module,
            "serial.tools.list_ports": ports_module,
        }
        with mock.patch.dict(sys.modules, fake_modules):
            with self.assertRaisesRegex(SystemExit, "not the identified Pico 2"):
                update.main(["--port", "/dev/unrelated", "--info"])
            ports_module.comports = lambda: [
                types.SimpleNamespace(
                    device="/dev/pico",
                    vid=update.PICO_VID,
                    pid=update.PICO_PID,
                    serial_number=update.PICO_SERIAL,
                )
            ]
            update.require_pico_port("/dev/pico")

    def test_existing_loader_needs_no_boot(self):
        client = FakeClient(initial="tboot")
        self.candidate_update(client, make_image())
        self.assertNotIn("b_loader_enter", [call[0] for call in client.calls])

    def test_active_board_is_rejected_before_boot(self):
        client = FakeClient(active=True)
        with self.assertRaisesRegex(RuntimeError, "sources or capture are active"):
            self.candidate_update(client, make_image())
        self.assertNotIn("b_loader_enter", [call[0] for call in client.calls])

    def test_active_board_a_is_rejected_before_boot(self):
        client = FakeClient(active_a=True)
        with self.assertRaisesRegex(
            RuntimeError, "Board A is not in its safe off state"
        ):
            self.candidate_update(client, make_image())
        self.assertNotIn("b_loader_enter", [call[0] for call in client.calls])

    def test_invalid_image_causes_no_device_action(self):
        client = FakeClient()
        with self.assertRaisesRegex(ValueError, "invalid resident-loader"):
            update.update(client, b"bad", report=lambda *args: None)
        self.assertEqual(client.calls, [])

    def test_unreviewed_sha_causes_no_device_action(self):
        client = FakeClient()
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            update.update(client, make_image(), report=lambda *args: None)
        self.assertEqual(client.calls, [])

    def test_mismatched_write_stops_before_go(self):
        client = FakeClient(bad_write=True)
        with self.assertRaisesRegex(RuntimeError, "write mismatch"):
            self.candidate_update(client, make_image())
        self.assertNotIn("b_loader_go", [call[0] for call in client.calls])

    def test_mismatched_crc_stops_before_go(self):
        client = FakeClient(bad_crc=True)
        with self.assertRaisesRegex(RuntimeError, "CRC mismatch"):
            self.candidate_update(client, make_image())
        self.assertNotIn("b_loader_go", [call[0] for call in client.calls])

    def test_mismatched_new_identity_is_rejected(self):
        client = FakeClient(bad_final=True)
        with self.assertRaisesRegex(RuntimeError, "wrong Board B application"):
            self.candidate_update(client, make_image())


if __name__ == "__main__":
    unittest.main()
