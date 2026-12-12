"""Finite dual-mode B source orchestration with a typed transport fake."""

from __future__ import annotations

import unittest
from typing import Any
from unittest import mock

from board_a_host import connected_b_run, engine
from board_a_host.store import Store

PROFILE = {
    "lease_ms": 400,
    "duration_ms": 200,
    "actions": [
        {"op": "gpu_period", "period_counts": 8059},
        {"op": "gpu_duty", "compare_counts": 4030},
        {"op": "gpu_out", "mode": "on"},
    ],
}


class SourceClientFake:
    def __init__(
        self, fail_action: str = "", unsafe_a: bool = False, off_stuck: bool = False
    ) -> None:
        self.fail_action = fail_action
        self.unsafe_a = unsafe_a
        self.off_stuck = off_stuck
        self.tx: list[dict[str, Any]] = []
        self.rx = bytearray(b"retained raw USB bytes")
        self.sessions: dict[str, int] = {}
        self.active = False
        self.enforced = False
        self.out: Any = "Z"
        self.dacs: Any = "-1"
        self.dacg: Any = "-1"
        self.period = 8059
        self.compare = 4030
        self.timeout_s = 2.5
        self.closed = False
        self.gap_timeout_seen = 0.0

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
            "a_identity_tokens": connected_b_run.A_IDENTITY,
            "b_profile": "connected_b_v61",
            "b_expected": "tester",
            "b_identity_tokens": connected_b_run.B_IDENTITY,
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
        if device == "A":
            if op == "keepalive":
                return {"ok": True, "lease_ms": 5000}
            if op != "query" or fields.get("query") != "status":
                raise AssertionError("unexpected A request")
            armed = 1 if self.unsafe_a else 0
            return self._reply(
                "A",
                f"OK armed={armed} out=0 flt=0 pa9=1 pa10=1 prot_state=1 unwired=0",
            )
        if op == "keepalive":
            return {"ok": True, "lease_ms": 5000}
        if op == "query" and fields.get("query") == "capabilities":
            return self._reply(
                "B",
                "OK firmware=connected_b_v61 drive_capable=1 simultaneous=0 "
                "source_lease_supported=1 source_lease_ms_min=100 source_lease_ms_max=30000",
            )
        if op == "query" and fields.get("query") == "health":
            return self._reply(
                "B", "OK passive=1 drive=0 adc_ok=1 watchdog_configured=1"
            )
        if op == "query" and fields.get("query") == "status":
            drive = int(self.out != "Z" or self.dacs != "-1" or self.dacg != "-1")
            return self._reply(
                "B",
                f"OK out={self.out} per={self.period} cmp={self.compare} dacs={self.dacs} dacg={self.dacg} drive={drive} passive={int(not drive)} "
                f"source_lease_enforced={int(self.enforced)} source_lease_active={int(self.active)} source_lease_left_ms={250 if self.active else 0} "
                "acq_busy=0 acq_state=idle",
            )
        if op == "source_lease":
            lease_ms = fields["lease_ms"]
            self.enforced = True
            self.active = lease_ms != 0
            if lease_ms == 0 and not self.off_stuck:
                self.out = "Z"
                self.dacs = "-1"
                self.dacg = "-1"
            return self._reply(
                "B",
                f"OK source_lease_ms={lease_ms} source_lease_active={int(self.active)}",
            )
        if op == self.fail_action:
            raise TimeoutError("simulated USB timeout")
        if op == "gpu_period":
            self.period = fields["period_counts"]
        elif op == "gpu_duty":
            self.compare = fields["compare_counts"]
        elif op == "gpu_out":
            self.out = {"z": "Z", "low": 0, "on": 1}[fields["mode"]]
        elif op == "gpu_gap":
            self.gap_timeout_seen = self.timeout_s
        else:
            raise AssertionError("unexpected source action")
        return self._reply("B", "OK")

    def close_session(self, device: str) -> None:
        self.tx.append({"op": "close", "device": device})
        del self.sessions[device]

    def close(self) -> None:
        self.closed = True


class ConnectedBRunTests(unittest.TestCase):
    def test_engine_rejects_unqualified_run_before_opening_port(self) -> None:
        with (
            Store(":memory:") as db,
            mock.patch("board_a_host.live.Client") as construct,
        ):
            with self.assertRaises(engine.ExecutionError):
                engine.execute(
                    db,
                    "connected-b-run",
                    {
                        "port": "fake-pico",
                        "profile": PROFILE,
                        "qualified_fixture": False,
                    },
                )
            construct.assert_not_called()

    def test_engine_keeps_raw_success_and_partial_failure_evidence(self) -> None:
        for failure in ("", "gpu_out"):
            with self.subTest(failure=failure):
                client = SourceClientFake(fail_action=failure)
                with (
                    Store(":memory:") as db,
                    mock.patch("board_a_host.live.Client", return_value=client),
                ):
                    if failure:
                        with self.assertRaises(engine.ExecutionError) as raised:
                            engine.execute(
                                db,
                                "connected-b-run",
                                {
                                    "port": "fake-pico",
                                    "profile": PROFILE,
                                    "qualified_fixture": True,
                                },
                            )
                        experiment_id = raised.exception.experiment_id
                    else:
                        outcome = engine.execute(
                            db,
                            "connected-b-run",
                            {
                                "port": "fake-pico",
                                "profile": PROFILE,
                                "qualified_fixture": True,
                            },
                        )
                        experiment_id = outcome["experiment_id"]
                        self.assertEqual(outcome["status"], "completed")
                        self.assertTrue(outcome["result"]["source_off_verified"])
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

    def test_requires_explicit_qualification_before_transport(self) -> None:
        client = SourceClientFake()
        with self.assertRaisesRegex(ValueError, "qualification"):
            connected_b_run.run(client, PROFILE)
        self.assertEqual(client.tx, [])
        with self.assertRaises(ValueError):
            connected_b_run.run(
                client,
                dict(PROFILE, lease_ms=200),
                qualified_fixture=True,
            )
        self.assertEqual(client.tx, [])

    def test_finite_source_and_verified_off(self) -> None:
        client = SourceClientFake()
        result = connected_b_run.run(client, PROFILE, qualified_fixture=True)
        self.assertTrue(result["complete"])
        self.assertTrue(result["source_off_verified"])
        self.assertFalse(result["waveform_verified"])
        self.assertFalse(result["physical_qualification"])
        self.assertEqual(client.out, "Z")
        self.assertFalse(client.active)
        status_samples = [
            entry["parsed"]
            for entry in result["observations"]
            if entry["device"] == "B" and entry["label"] == "status"
        ]
        self.assertEqual(status_samples[0]["source_lease_enforced"], 0)
        self.assertEqual(status_samples[-1]["source_lease_enforced"], 1)
        self.assertEqual(client.sessions, {})
        self.assertEqual(
            [entry["lease_ms"] for entry in client.tx if entry["op"] == "source_lease"],
            [400, 0],
        )
        self.assertGreaterEqual(
            len(
                [
                    entry
                    for entry in client.tx
                    if entry.get("query") == "status" and entry["device"] == "A"
                ]
            ),
            3,
        )

    def test_transport_failure_retains_raw_and_turns_source_off(self) -> None:
        client = SourceClientFake(fail_action="gpu_out")
        with self.assertRaises(connected_b_run.ConnectedBRunError) as raised:
            connected_b_run.run(client, PROFILE, qualified_fixture=True)
        evidence = raised.exception.evidence
        self.assertEqual(evidence["raw"], b"retained raw USB bytes")
        self.assertTrue(evidence["source_off_verified"])
        self.assertEqual(client.out, "Z")
        self.assertEqual(
            len([entry for entry in client.tx if entry["op"] == "gpu_out"]), 1
        )
        self.assertEqual(client.tx[-3]["op"], "query")

    def test_gap_expands_only_its_transaction_timeout(self) -> None:
        client = SourceClientFake()
        profile = {
            "lease_ms": 500,
            "duration_ms": 250,
            "actions": [{"op": "gpu_gap", "duration_us": 100000, "level": 0}],
        }
        result = connected_b_run.run(client, profile, qualified_fixture=True)
        self.assertTrue(result["complete"])
        self.assertGreaterEqual(client.gap_timeout_seen, 3.1)
        self.assertEqual(client.timeout_s, 2.5)

    def test_unsafe_board_a_blocks_source_before_b_open(self) -> None:
        client = SourceClientFake(unsafe_a=True)
        with self.assertRaises(connected_b_run.ConnectedBRunError):
            connected_b_run.run(client, PROFILE, qualified_fixture=True)
        self.assertFalse(any(entry.get("device") == "B" for entry in client.tx))

    def test_bad_off_readback_fails_closed(self) -> None:
        client = SourceClientFake(off_stuck=True)
        with self.assertRaises(connected_b_run.ConnectedBRunError) as raised:
            connected_b_run.run(client, PROFILE, qualified_fixture=True)
        self.assertFalse(raised.exception.evidence["source_off_verified"])
        self.assertIn("source-off unconfirmed", str(raised.exception))


if __name__ == "__main__":
    unittest.main()
