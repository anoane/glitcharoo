"""Typed native Pico V2 Board B diagnostic transport without hardware access."""

from __future__ import annotations

import unittest
from typing import Any
from unittest import mock

from board_a_host import connected_b_v2_read, engine
from board_a_host.connected_b_run import A_IDENTITY, B_IDENTITY
from board_a_host.store import Store


class DiagnosticClientFake:
    def __init__(self, *, failure: str = "", unsafe_after: bool = False) -> None:
        self.failure = failure
        self.unsafe_after = unsafe_after
        self.tx: list[dict[str, Any]] = []
        self.rx = bytearray(b"retained binary USB frames")
        self.sessions: dict[str, int] = {}
        self.timeout_s = 2.5
        self.timeout_during_read = 0.0
        self.did_read = False
        self.closed = False

    @staticmethod
    def _reply(device: str, line: str) -> dict[str, Any]:
        raw = (line + "\n").encode("ascii")
        return {
            "ok": True,
            "device": device,
            "uart_hex": raw.hex(),
            "uart_len": len(raw),
            "pico_us": 123456,
            "queue_dropped": 0,
        }

    def discover(self) -> dict[str, Any]:
        self.tx.append({"op": "hello"})
        return {
            "ok": True,
            "firmware": "pico_v61",
            "version": 61,
            "protocol": 1,
            "a_profile": "connected_v43_v61",
            "a_control": True,
            "measurement_only": False,
            "a_expected": "dutbus",
            "a_version": 3,
            "a_identity_tokens": A_IDENTITY,
            "b_profile": "connected_b_v61",
            "b_expected": "tester",
            "b_identity_tokens": B_IDENTITY,
        }

    def open(self, device: str) -> tuple[int, dict[str, Any]]:
        session = 1 if device == "A" else 2
        self.sessions[device] = session
        self.tx.append({"op": "open", "device": device})
        if device == "A":
            line = (
                "OK fw=dutbus ver=3 ext=connected_a_v61 "
                "profile=connected_hrtim baud=921600 dll=1"
            )
        else:
            line = (
                "OK fw=tester ver=3 ext=connected_b_v61 "
                "profile=dual_mode acq=1 baud=921600"
            )
        return session, self._reply(device, line)

    def request(self, session: int, op: str, **fields: Any) -> dict[str, Any]:
        device = "A" if session == 1 else "B"
        self.tx.append({"op": op, "device": device, **fields})
        if op == "keepalive":
            return {"ok": True, "lease_ms": 5000}
        if device == "A":
            if op != "query" or fields.get("query") != "status":
                raise AssertionError("unexpected Board A operation")
            return self._reply(
                "A", "OK armed=0 out=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0"
            )
        if op == "query" and fields.get("query") == "status":
            driven = self.unsafe_after and self.did_read
            return self._reply(
                "B",
                "OK out={} dacs=-1 dacg=-1 drive={} passive={} "
                "source_lease_enforced=0 source_lease_active=0 "
                "source_lease_left_ms=0 acq_busy=0 acq_state=idle watch=0".format(
                    "1" if driven else "Z", int(driven), int(not driven)
                ),
            )
        if op == self.failure:
            raise TimeoutError("simulated diagnostic timeout")
        if op == "v2_scope":
            self.did_read = True
            return self._reply("B", "OK n=35 dt_ps=1000 vdda=3300")
        if op == "v2_scope_dump":
            offset, count = fields["offset"], fields["count"]
            values = "".join(f"{index:03X}" for index in range(offset, offset + count))
            if self.failure == "short_scope_dump":
                values = values[:-3]
            return self._reply("B", "OK d=" + values)
        if op in ("v2_capture", "v2_delay"):
            self.did_read = True
            self.timeout_during_read = self.timeout_s
            return self._reply("B", "OK n=17 snap=17")
        if op == "v2_capture_dump":
            offset, count = fields["offset"], fields["count"]
            values = ",".join(
                f"{index}:{index + 1}" for index in range(offset, offset + count)
            )
            return self._reply("B", "OK d=" + values)
        if op == "v2_meter":
            self.did_read = True
            self.timeout_during_read = self.timeout_s
            return self._reply("B", "OK f_mHz=0 duty_ppm=0 edges=0 f_Hz=0")
        if op == "v2_adc":
            self.did_read = True
            return self._reply("B", "OK min=0 mean=0 max=0 mid=0 p1=0 p99=0")
        if op in (
            "v2_info",
            "v2_crc",
            "v2_temp",
            "v2_counters",
            "v2_selftest",
            "v2_events",
        ):
            self.did_read = True
            return self._reply(
                "B",
                "OK pass=0"
                if op == "v2_selftest" and self.failure == "selftest_failed"
                else "OK pass=1",
            )
        raise AssertionError("unexpected Board B operation: " + op)

    def close_session(self, device: str) -> None:
        self.tx.append({"op": "close", "device": device})
        del self.sessions[device]

    def close(self) -> None:
        self.closed = True


class ConnectedBV2ReadTests(unittest.TestCase):
    def test_engine_rejects_unqualified_run_before_opening_port(self) -> None:
        with (
            Store(":memory:") as db,
            mock.patch("board_a_host.live.Client") as construct,
        ):
            with self.assertRaises(engine.ExecutionError):
                engine.execute(
                    db,
                    "connected-b-v2-read",
                    {
                        "port": "fake-pico",
                        "request": {"op": "v2_info"},
                        "qualified_fixture": False,
                    },
                )
            construct.assert_not_called()

    def test_engine_retains_success_and_failure_raw_bytes(self) -> None:
        for failure in ("", "v2_adc"):
            with self.subTest(failure=failure):
                client = DiagnosticClientFake(failure=failure)
                with (
                    Store(":memory:") as db,
                    mock.patch("board_a_host.live.Client", return_value=client),
                ):
                    parameters = {
                        "port": "fake-pico",
                        "request": {
                            "op": "v2_adc",
                            "channel": "LINE",
                            "samples": 8,
                        },
                        "qualified_fixture": True,
                    }
                    if failure:
                        with self.assertRaises(engine.ExecutionError) as raised:
                            engine.execute(db, "connected-b-v2-read", parameters)
                        experiment_id = raised.exception.experiment_id
                    else:
                        outcome = engine.execute(db, "connected-b-v2-read", parameters)
                        experiment_id = outcome["experiment_id"]
                        self.assertEqual(outcome["status"], "completed")
                        self.assertIsNone(outcome["result"]["sample_format"])
                        self.assertIsNone(outcome["result"]["diagnostic_passed"])
                    self.assertTrue(client.closed)
                    entry = db.get(experiment_id)
                    role = "partial_raw_usb" if failure else "raw_usb"
                    self.assertTrue(
                        any(
                            db.get_artifact(item["id"])["content"] == bytes(client.rx)
                            for item in entry["artifacts"]
                            if item["role"] == role
                        )
                    )

    def test_engine_reports_unsuccessful_diagnostic(self) -> None:
        client = DiagnosticClientFake(failure="selftest_failed")
        with (
            Store(":memory:") as db,
            mock.patch("board_a_host.live.Client", return_value=client),
        ):
            outcome = engine.execute(
                db,
                "connected-b-v2-read",
                {
                    "port": "fake-pico",
                    "request": {"op": "v2_selftest"},
                    "qualified_fixture": True,
                },
            )
        self.assertEqual(outcome["status"], "completed")
        self.assertFalse(outcome["result"]["diagnostic_passed"])

    def test_requires_fixture_and_rejects_raw_requests_before_transport(self) -> None:
        client = DiagnosticClientFake()
        with self.assertRaisesRegex(ValueError, "qualification"):
            connected_b_v2_read.run(client, {"op": "v2_info"})
        for request in (
            {"op": "uart", "line": "GPU OUT 1"},
            {"op": "v2_capture", "source": "GPU", "selector": 0, "duration_ms": 5000},
            {"op": "v2_events", "first": 0},
        ):
            with self.subTest(request=request), self.assertRaises(ValueError):
                connected_b_v2_read.run(client, request, qualified_fixture=True)
        self.assertEqual(client.tx, [])

    def test_scope_and_capture_dumps_are_complete_in_one_session(self) -> None:
        for request, expected_samples, dump_op in (
            (
                {"op": "v2_scope", "channel": "LINE", "samples": 35},
                list(range(35)),
                "v2_scope_dump",
            ),
            (
                {
                    "op": "v2_capture",
                    "source": "LINE",
                    "selector": 0,
                    "duration_ms": 4000,
                },
                [(index, index + 1) for index in range(17)],
                "v2_capture_dump",
            ),
        ):
            with self.subTest(request=request):
                client = DiagnosticClientFake()
                result = connected_b_v2_read.run(
                    client, request, qualified_fixture=True
                )
                self.assertTrue(result["complete"])
                self.assertEqual(result["samples"], expected_samples)
                self.assertEqual(result["sample_count"], len(expected_samples))
                self.assertFalse(result["waveform_verified"])
                self.assertEqual(client.sessions, {})
                self.assertEqual(sum(item["op"] == dump_op for item in client.tx), 2)
                if request["op"] == "v2_capture":
                    self.assertGreaterEqual(client.timeout_during_read, 7.0)
                    self.assertEqual(client.timeout_s, 2.5)
                    capture_index = next(
                        index
                        for index, item in enumerate(client.tx)
                        if item["op"] == "v2_capture"
                    )
                    self.assertEqual(
                        [
                            item["device"]
                            for item in client.tx[capture_index - 2 : capture_index]
                        ],
                        ["A", "B"],
                    )
                    self.assertEqual(
                        [
                            item["op"]
                            for item in client.tx[capture_index - 2 : capture_index]
                        ],
                        ["keepalive", "keepalive"],
                    )

    def test_timeout_and_unsafe_readback_retain_raw(self) -> None:
        for failure, unsafe in (("v2_adc", False), ("", True)):
            with self.subTest(failure=failure, unsafe=unsafe):
                client = DiagnosticClientFake(failure=failure, unsafe_after=unsafe)
                with self.assertRaises(
                    connected_b_v2_read.ConnectedBV2ReadError
                ) as raised:
                    connected_b_v2_read.run(
                        client,
                        {"op": "v2_adc", "channel": "LINE", "samples": 8},
                        qualified_fixture=True,
                    )
                self.assertEqual(raised.exception.evidence["raw"], bytes(client.rx))
                self.assertEqual(client.sessions, {})

    def test_short_dump_fails_without_claiming_complete_capture(self) -> None:
        client = DiagnosticClientFake(failure="short_scope_dump")
        with self.assertRaises(connected_b_v2_read.ConnectedBV2ReadError) as raised:
            connected_b_v2_read.run(
                client,
                {"op": "v2_scope", "channel": "LINE", "samples": 35},
                qualified_fixture=True,
            )
        self.assertIn("scope dump length", str(raised.exception))
        self.assertEqual(raised.exception.evidence["sample_count"], 0)
        self.assertEqual(raised.exception.evidence["raw"], bytes(client.rx))


if __name__ == "__main__":
    unittest.main()
