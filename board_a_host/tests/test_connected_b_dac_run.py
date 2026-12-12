"""Simulated typed DAC S playlist transport; no hardware is opened."""

from __future__ import annotations

import itertools
import unittest
from typing import Any
from unittest import mock

from board_a_host import connected_b_dac, connected_b_dac_run, engine
from board_a_host.connected_b_run import A_IDENTITY, B_IDENTITY
from board_a_host.store import Store

PROFILE = {
    "firmware": "lab_v61",
    "classification": "calculated",
    "table_values": [0, 2048, 4095],
    "period_ms": 20,
    "low_code": 128,
    "high_code": 3967,
    "repetitions": 8,
    "duration_ms": 150,
}


class DacClientFake:
    def __init__(
        self,
        *,
        profile: dict[str, Any] = PROFILE,
        fail_op: str = "",
        early_complete: bool = False,
        wrong_crc: bool = False,
        unsafe_a_after_upload: bool = False,
        off_stuck: bool = False,
        acq_busy: bool = False,
        bad_b_identity: bool = False,
    ) -> None:
        self.fail_op = fail_op
        self.early_complete = early_complete
        self.wrong_crc = wrong_crc
        self.unsafe_a_after_upload = unsafe_a_after_upload
        self.off_stuck = off_stuck
        self.acq_busy = acq_busy
        self.bad_b_identity = bad_b_identity
        self.tx: list[dict[str, Any]] = []
        self.rx = bytearray(b"retained raw USB frame bytes")
        self.sessions: dict[str, int] = {}
        self.plan = connected_b_dac.plan(profile)
        self.ready = False
        self.running = False
        self.complete = False
        self.cancelled = False
        self.enforced = False
        self.source_active = False
        self.elapsed = 0
        self.upload_finished = False
        self.stop_count = 0
        self.closed = False

    @staticmethod
    def _reply(device: str, fields: dict[str, Any]) -> dict[str, Any]:
        line = (
            "OK " + " ".join(f"{key}={value}" for key, value in fields.items()) + "\n"
        )
        raw = line.encode("ascii")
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
            fields = {
                "fw": "dutbus",
                "ver": 3,
                "ext": "connected_a_v61",
                "profile": "connected_hrtim",
                "baud": 921600,
                "dll": 1,
            }
        else:
            fields = {
                "fw": "tester",
                "ver": 3,
                "ext": "unrelated" if self.bad_b_identity else "connected_b_v61",
                "profile": "dual_mode",
                "acq": 1,
                "baud": 921600,
            }
        return session, self._reply(device, fields)

    def _program_fields(self, *, lease_ms: int = 0) -> dict[str, Any]:
        fields: dict[str, Any] = {
            "ready": int(self.ready),
            "profile": "connected_b_dac_s",
            "output_unit": "dac_code_12bit",
            "crc": self.plan["expected_program_crc"] + int(self.wrong_crc),
            "segments": self.plan["segments"],
            "duration_ms": self.plan["duration_ms"],
            "running": int(self.running),
            "complete": int(self.complete),
            "cancelled": int(self.cancelled),
            "segment": 0,
            "elapsed_ms": self.elapsed,
            "sample_index": 0,
            "updates": self.elapsed,
            "dac_code": 2048 if self.running else 0,
            "source_lease_active": int(self.source_active),
            "source_lease_left_ms": max(1, lease_ms - self.elapsed)
            if self.running
            else 0,
            "dac_s_mv": 1500 if self.running else -1,
            "out": int(self.running),
        }
        if lease_ms:
            fields["source_lease_ms"] = lease_ms
        return fields

    def request(self, session: int, op: str, **fields: Any) -> dict[str, Any]:
        device = "A" if session == 1 else "B"
        self.tx.append({"op": op, "device": device, **fields})
        if op == "keepalive":
            return {"ok": True, "lease_ms": 5000}
        if device == "A":
            if op != "query" or fields.get("query") != "status":
                raise AssertionError("unexpected Board A operation")
            return self._reply(
                "A",
                {
                    "armed": int(self.unsafe_a_after_upload and self.upload_finished),
                    "out": 0,
                    "flt": 0,
                    "pa9": 1,
                    "pa10": 1,
                    "prot_state": 1,
                    "unwired": 0,
                },
            )
        if op == self.fail_op:
            raise TimeoutError("simulated USB timeout on " + op)
        if op == "query" and fields.get("query") == "capabilities":
            return self._reply(
                "B",
                {
                    "firmware": "connected_b_v61",
                    "drive_capable": 1,
                    "simultaneous": 0,
                    "source_lease_supported": 1,
                    "source_lease_ms_min": 100,
                    "source_lease_ms_max": 30000,
                    "dac_s_program": 1,
                    "dac_s_output_unit": "dac_code_12bit",
                },
            )
        if op == "query" and fields.get("query") == "health":
            return self._reply(
                "B", {"passive": 1, "drive": 0, "adc_ok": 1, "watchdog_configured": 1}
            )
        if op == "query" and fields.get("query") == "status":
            driven = self.running or (self.off_stuck and self.stop_count > 0)
            return self._reply(
                "B",
                {
                    "out": "Z",
                    "dacs": 1500 if driven else -1,
                    "dacg": -1,
                    "drive": int(driven),
                    "passive": int(not driven),
                    "source_lease_enforced": int(self.enforced),
                    "source_lease_active": int(self.source_active),
                    "source_lease_left_ms": 50 if self.source_active else 0,
                    "acq_busy": int(self.acq_busy),
                    "acq_state": "running" if self.acq_busy else "idle",
                },
            )
        if op == "dac_s_table_begin":
            return self._reply(
                "B",
                {
                    "dac_s_table": "begin",
                    "bank": fields["bank"],
                    "points": fields["length"],
                },
            )
        if op == "dac_s_table_set":
            return self._reply(
                "B",
                {
                    "dac_s_table": "set",
                    "bank": fields["bank"],
                    "index": fields["index"],
                    "code": fields["value"],
                },
            )
        if op == "dac_s_table_commit":
            return self._reply(
                "B",
                {
                    "dac_s_table": "committed",
                    "bank": fields["bank"],
                    "crc": fields["crc"],
                },
            )
        if op == "dac_s_program_begin":
            return self._reply(
                "B", {"dac_s_program": "begin", "count": fields["segments"]}
            )
        if op == "dac_s_program_segment":
            return self._reply(
                "B", {"dac_s_program": "segment", "index": fields["index"]}
            )
        if op == "dac_s_program_commit":
            self.ready = True
            return self._reply("B", self._program_fields())
        if op == "dac_s_program_status":
            if self.running:
                self.elapsed = min(self.plan["duration_ms"], self.elapsed + 50)
                if self.elapsed == self.plan["duration_ms"]:
                    self.running = False
                    self.complete = True
                    self.source_active = False
            elif self.ready:
                self.upload_finished = True
            return self._reply("B", self._program_fields())
        if op == "dac_s_run_program":
            self.enforced = True
            if self.early_complete:
                self.elapsed = self.plan["duration_ms"]
                self.complete = True
            else:
                self.running = True
                self.source_active = True
            return self._reply("B", self._program_fields(lease_ms=fields["lease_ms"]))
        if op == "dac_s_stop":
            self.stop_count += 1
            self.enforced = True
            self.running = False
            self.source_active = False
            return self._reply(
                "B",
                {
                    "dac_s_program": "stopped",
                    "running": 0,
                    "out": 0,
                    "dac_s_mv": -1,
                    "source_lease_active": 0,
                },
            )
        raise AssertionError("unexpected Board B operation: " + op)

    def close_session(self, device: str) -> None:
        self.tx.append({"op": "close", "device": device})
        del self.sessions[device]

    def close(self) -> None:
        self.closed = True


class ConnectedBDacRunTests(unittest.TestCase):
    def test_engine_rejects_unqualified_run_before_opening_port(self) -> None:
        with (
            Store(":memory:") as db,
            mock.patch("board_a_host.live.Client") as construct,
        ):
            with self.assertRaises(engine.ExecutionError):
                engine.execute(
                    db,
                    "connected-b-dac-run",
                    {
                        "port": "fake-pico",
                        "profile": PROFILE,
                        "qualified_fixture": False,
                    },
                )
            construct.assert_not_called()

    def test_engine_retains_raw_success_and_partial_failure(self) -> None:
        for failure in ("", "dac_s_table_set"):
            with self.subTest(failure=failure):
                client = DacClientFake(fail_op=failure)
                with (
                    Store(":memory:") as db,
                    mock.patch("board_a_host.live.Client", return_value=client),
                ):
                    parameters = {
                        "port": "fake-pico",
                        "profile": PROFILE,
                        "qualified_fixture": True,
                    }
                    if failure:
                        with self.assertRaises(engine.ExecutionError) as raised:
                            engine.execute(db, "connected-b-dac-run", parameters)
                        experiment_id = raised.exception.experiment_id
                    else:
                        outcome = engine.execute(db, "connected-b-dac-run", parameters)
                        experiment_id = outcome["experiment_id"]
                        self.assertEqual(outcome["status"], "completed")
                        self.assertTrue(outcome["result"]["dac_s_off_verified"])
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

    def test_requires_qualification_and_legal_lease_before_transport(self) -> None:
        client = DacClientFake()
        with self.assertRaisesRegex(ValueError, "qualification"):
            connected_b_dac_run.run(client, PROFILE)
        with self.assertRaisesRegex(ValueError, "lease"):
            connected_b_dac_run.run(
                client, PROFILE, lease_ms=149, qualified_fixture=True
            )
        self.assertEqual(client.tx, [])

    def test_finite_program_and_source_off_readback(self) -> None:
        client = DacClientFake()
        result = connected_b_dac_run.run(
            client, PROFILE, lease_ms=150, qualified_fixture=True
        )
        self.assertTrue(result["complete"])
        self.assertTrue(result["playback_complete"])
        self.assertTrue(result["dac_s_off_verified"])
        self.assertFalse(result["waveform_verified"])
        self.assertFalse(result["line_waveform_verified"])
        self.assertEqual(result["output_route"], "Board_A_SENSE")
        self.assertEqual(client.sessions, {})
        self.assertEqual(client.stop_count, 1)
        run_index = next(
            i for i, item in enumerate(client.tx) if item["op"] == "dac_s_run_program"
        )
        self.assertEqual(
            client.tx[run_index - 1], {"op": "query", "device": "B", "query": "status"}
        )
        self.assertEqual(
            client.tx[run_index]["program_crc"], client.plan["expected_program_crc"]
        )
        self.assertGreaterEqual(
            sum(item["op"] == "dac_s_program_status" for item in client.tx), 2
        )

    def test_early_completion_and_equal_duration_lease(self) -> None:
        client = DacClientFake(early_complete=True)
        result = connected_b_dac_run.run(
            client, PROFILE, lease_ms=150, qualified_fixture=True
        )
        self.assertTrue(result["complete"])
        self.assertEqual(
            sum(item["op"] == "dac_s_program_status" for item in client.tx), 1
        )

    def test_thirty_second_program_accepts_equal_lease(self) -> None:
        profile = {**PROFILE, "repetitions": 1500, "duration_ms": 30000}
        client = DacClientFake(profile=profile, early_complete=True)
        result = connected_b_dac_run.run(
            client, profile, lease_ms=30000, qualified_fixture=True
        )
        self.assertTrue(result["complete"])
        self.assertEqual(result["lease_ms"], 30000)

    def test_upload_timeout_retains_raw_and_stops_without_running(self) -> None:
        client = DacClientFake(fail_op="dac_s_table_set")
        with self.assertRaises(connected_b_dac_run.ConnectedBDacRunError) as raised:
            connected_b_dac_run.run(client, PROFILE, qualified_fixture=True)
        evidence = raised.exception.evidence
        self.assertEqual(evidence["raw"], bytes(client.rx))
        self.assertEqual(evidence["transmissions"], client.tx)
        self.assertTrue(evidence["dac_s_off_verified"])
        self.assertFalse(evidence["playback_complete"])
        self.assertNotIn("dac_s_run_program", [entry["op"] for entry in client.tx])
        self.assertEqual(client.stop_count, 1)

    def test_crc_or_a_state_mismatch_never_starts_output(self) -> None:
        for wrong_crc, unsafe_a in ((True, False), (False, True)):
            with self.subTest(wrong_crc=wrong_crc, unsafe_a=unsafe_a):
                client = DacClientFake(
                    wrong_crc=wrong_crc, unsafe_a_after_upload=unsafe_a
                )
                with self.assertRaises(connected_b_dac_run.ConnectedBDacRunError):
                    connected_b_dac_run.run(client, PROFILE, qualified_fixture=True)
                self.assertNotIn(
                    "dac_s_run_program", [entry["op"] for entry in client.tx]
                )
                self.assertEqual(client.stop_count, 1)

    def test_failed_off_readback_is_reported(self) -> None:
        client = DacClientFake(off_stuck=True)
        with self.assertRaises(connected_b_dac_run.ConnectedBDacRunError) as raised:
            connected_b_dac_run.run(client, PROFILE, qualified_fixture=True)
        self.assertFalse(raised.exception.evidence["dac_s_off_verified"])
        self.assertTrue(raised.exception.evidence["cleanup_errors"])

    def test_acquisition_busy_blocks_upload_before_output(self) -> None:
        client = DacClientFake(acq_busy=True)
        with self.assertRaises(connected_b_dac_run.ConnectedBDacRunError):
            connected_b_dac_run.run(client, PROFILE, qualified_fixture=True)
        self.assertNotIn("dac_s_run_program", [entry["op"] for entry in client.tx])
        self.assertEqual(client.stop_count, 1)

    def test_wrong_board_b_identity_never_sends_source_command(self) -> None:
        client = DacClientFake(bad_b_identity=True)
        with self.assertRaises(connected_b_dac_run.ConnectedBDacRunError):
            connected_b_dac_run.run(client, PROFILE, qualified_fixture=True)
        self.assertEqual(client.stop_count, 0)
        self.assertFalse(any(entry["op"].startswith("dac_s_") for entry in client.tx))

    def test_long_upload_sends_both_session_keepalives(self) -> None:
        client = DacClientFake(fail_op="dac_s_program_begin")
        ticks = itertools.count()
        with (
            mock.patch(
                "board_a_host.connected_b_dac_run.time.monotonic",
                side_effect=lambda: next(ticks) * 0.6,
            ),
            self.assertRaises(connected_b_dac_run.ConnectedBDacRunError),
        ):
            connected_b_dac_run.run(client, PROFILE, qualified_fixture=True)
        keepalive_devices = {
            entry["device"] for entry in client.tx if entry["op"] == "keepalive"
        }
        self.assertEqual(keepalive_devices, {"A", "B"})
        self.assertEqual(client.stop_count, 1)


if __name__ == "__main__":
    unittest.main()
