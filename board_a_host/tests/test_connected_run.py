"""Offline host orchestration against a typed native-Pico fake client."""

from __future__ import annotations

import collections
import json
import pathlib
import threading
import time
import unittest
from typing import Any
from unittest import mock

from board_a_host import connected_run, engine, protocol, simulator
from board_a_host.connected_profile import connected_commands
from board_a_host.store import Store

ROOT = pathlib.Path(__file__).resolve().parents[2]
PROFILE = json.loads(
    (ROOT / "board_a_host/examples/connected-hrtim-duty.json").read_text(
        encoding="utf-8"
    )
)
ACQUISITION = {
    "mask": 7,
    "interval_ms": 100,
    "oversample": 1,
    "mode": "stream",
    "frames": 0,
    "duration_ms": 6000,
}
HRPWM_SETTINGS = {
    "carrier_period_counts": 8059,
    "compare_min_counts": 96,
    "compare_max_counts": 7963,
    "duty_code": 2048,
}


class ConnectedClientFake:
    """Uses real B record serialization while modeling only request scheduling."""

    def __init__(
        self, fail: str = "", profile: dict[str, Any] = PROFILE, dual_b: bool = False
    ) -> None:
        self.fail = fail
        self.dual_b = dual_b
        self.queue: collections.deque[dict[str, Any]] = collections.deque()
        self.rx = bytearray()
        self.tx: list[dict[str, Any]] = []
        self.sessions: dict[str, int] = {}
        self.plan = connected_commands(profile)
        self.origin = time.monotonic()
        self.hello = {
            "ok": True,
            "firmware": "pico_v61",
            "version": 61,
            "protocol": 1,
            "a_profile": "connected_v43_v61",
            "a_expected": "dutbus",
            "a_version": 3,
            "a_baud": 921600,
            "a_identity_tokens": "fw=dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim",
            "a_control": True,
            "measurement_only": False,
            "simulation": True,
            "boot_id": "0000000000000001",
        }
        if dual_b:
            self.hello.update(
                b_profile="connected_b_v61",
                b_expected="tester",
                b_identity_tokens=(
                    "fw=tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1"
                ),
            )
        self.b_config = dict(ACQUISITION, thresholds=[])
        self.b_started = False
        self.a_started = False
        self.a_complete = False
        self.a_mode = ""
        self.a_start_time = 0.0
        self.a_lease_ms = 0
        self.program_queries = 0
        self.fast_program = self.plan["duration_ms"] == 1
        self.polls = 0
        self.b_records = 0
        self.terminal = False
        self.stopped_a = False
        self.stopped_b = False
        self.closed = False

    def _envelope(self, device: str, line: bytes) -> dict[str, Any]:
        return {
            "ok": True,
            "device": device,
            "uart_hex": line.hex(),
            "uart_len": len(line),
            "pico_us": 100 + int((time.monotonic() - self.origin) * 1000000),
            "queue_dropped": 0,
            "simulation": True,
        }

    def discover(self) -> dict[str, Any]:
        self.tx.append({"op": "hello", "session": 0})
        self.rx.extend(protocol.packet(protocol.RESPONSE, 0, 0, self.hello))
        return dict(self.hello)

    def open(self, device: str) -> tuple[int, dict[str, Any]]:
        session = 2 if device == "A" else 1
        self.sessions[device] = session
        if device == "A":
            extension = "wrong" if self.fail == "identity" else "connected_a_v61"
            line = (
                f"OK fw=dutbus ver=3 baud=921600 ext={extension} "
                "profile=connected_hrtim dll=1\n"
            ).encode()
        else:
            if self.dual_b:
                line = (
                    b"OK fw=tester ver=3 baud=921600 ext=connected_b_v61 "
                    b"profile=dual_mode acq=1\n"
                )
            else:
                line = b"OK fw=monitor_v61 ver=61 baud=921600\n"
        reply = self._envelope(device, line)
        self.tx.append({"op": "open", "device": device, "session": session})
        self.rx.extend(protocol.packet(protocol.RESPONSE, session, 0, reply))
        return session, reply

    def _program_line(self) -> bytes:
        running = int(self.a_started and not self.a_complete)
        complete = int(self.a_complete)
        crc = 1 if self.fail == "crc" else self.plan["expected_program_crc"]
        return (
            "OK profile=connected_hrtim output_unit=duty_code_12bit ready=1 "
            f"segments=1 duration_ms={self.plan['duration_ms']} crc={crc} running={running} "
            f"complete={complete} cancelled=0 armed={running} out={running} "
            f"unwired={running}\n"
        ).encode()

    def request(self, session: int, op: str, **fields: Any) -> dict[str, Any]:
        self.tx.append({"op": op, "session": session, **fields})
        if op == "keepalive":
            return {"ok": True, "lease_ms": 5000}
        if session == 2:
            if op == "query" and fields["query"] == "capabilities":
                if self.fail == "caps":
                    line = b"OK profile=connected_hrtim output_unit=duty_code_12bit\n"
                else:
                    line = (
                        b"OK profile=connected_hrtim output_unit=duty_code_12bit "
                        b"unwired_commands=RUN_PROGRAM_UNWIRED,RUN_HRPWM_UNWIRED,PLAY_UNWIRED "
                        b"unwired_ack=1\n"
                    )
            elif op == "query" and fields["query"] == "status":
                if self.a_mode == "hrpwm" and self.a_started:
                    self.a_complete = (
                        time.monotonic() - self.a_start_time >= self.a_lease_ms / 1000.0
                    )
                active = int(self.a_started and not self.a_complete)
                line = (
                    f"OK armed={active} out={active} flt=0 pa9={1 - active} "
                    f"pa10=1 prot_state=1 unwired={active}\n"
                ).encode()
            elif op == "set_period":
                line = f"OK per={fields['period_counts']}\n".encode()
            elif op == "set_limits":
                line = (
                    f"OK lo={fields['min_counts']} hi={fields['max_counts']}\n"
                ).encode()
            elif op in (
                "table_begin",
                "table_set",
                "table_commit",
                "program_begin",
                "program_segment",
            ):
                line = b"OK\n"
            elif op in ("program_commit", "program_status"):
                if op == "program_status" and self.a_started:
                    self.program_queries += 1
                    if self.program_queries > 1:
                        self.a_complete = True
                line = self._program_line()
            elif op == "run_program_unwired":
                if self.b_records == 0:
                    raise ValueError("A output attempted before a valid B record")
                if fields["ack_reduced_protection"] != 1:
                    raise ValueError("missing reduced-protection acknowledgement")
                if fields["program_crc"] != self.plan["expected_program_crc"]:
                    raise ValueError("wrong program CRC")
                self.a_started = True
                self.a_mode = "program"
                self.a_start_time = time.monotonic()
                self.a_lease_ms = fields["lease_ms"]
                if self.fast_program:
                    self.a_complete = True
                line = self._program_line()
            elif op == "run_hrpwm_unwired":
                if self.b_records == 0:
                    raise ValueError("A output attempted before a valid B record")
                if fields["ack_reduced_protection"] != 1:
                    raise ValueError("missing reduced-protection acknowledgement")
                self.a_started = True
                self.a_mode = "hrpwm"
                self.a_start_time = time.monotonic()
                self.a_lease_ms = fields["lease_ms"]
                line = (
                    "OK profile=connected_hrtim output_unit=duty_code_12bit "
                    f"per=8059 cmp=4030 code={fields['duty_code']} "
                    f"lease_ms={fields['lease_ms']} armed=1 out=1 unwired=1\n"
                ).encode()
            elif op == "stop":
                self.a_started = False
                self.stopped_a = True
                line = b"OK armed=0 out=0 pa9=1 unwired=0\n"
            else:
                raise ValueError("unexpected A operation " + op)
            return self._envelope("A", line)

        if session != 1:
            raise ValueError("unknown fake session")
        if op == "query" and fields["query"] == "capabilities":
            line = b"OK channels=LINE,OUT,SENSE drive=0 simultaneous=0\n"
        elif op == "query" and fields["query"] == "health":
            passive = 0 if self.fail == "b_health" else 1
            line = (
                f"OK passive={passive} adc_ok=1 watchdog_configured=1 drive=0\n"
            ).encode()
        elif op == "configure":
            self.b_config.update(fields)
            returned_mask = 1 if self.fail == "b_config_mismatch" else fields["mask"]
            line = (
                f"OK command=CONFIG mask={returned_mask} "
                f"interval_ms={fields['interval_ms']} samples={fields['oversample']} "
                "wire_bytes_frame=1024\n"
            ).encode()
        elif op == "channel_config":
            line = b"OK command=CHANNEL? channel=0 low_mv=500 high_mv=2500\n"
        elif op == "channel":
            line = b"OK channel=1\n"
        elif op == "start":
            self.b_config.update(fields)
            self.b_started = True
            goal = 1 if self.fail == "b_start_mismatch" else 0
            line = (
                f"OK command=START capture=1 mode=stream goal={goal} "
                f"duration_ms={fields['duration_ms']}\n"
            ).encode()
        elif op == "stop":
            self.stopped_b = True
            line = b"OK stopped=1\n"
        else:
            raise ValueError("unexpected B operation " + op)
        return self._envelope("B", line)

    def close(self) -> None:
        self.closed = True

    def _measurement(self, line: bytes, seq: int, *, gap: bool = False) -> None:
        body = self._envelope("B", line)
        raw = protocol.packet(protocol.MEASUREMENT, 1, seq, body)
        self.rx.extend(raw)
        self.queue.append(
            {
                "type": protocol.MEASUREMENT,
                "session": 1,
                "sequence": seq,
                "sequence_gap": gap,
                "payload": body,
            }
        )

    def poll(self) -> bool:
        self.polls += 1
        if not self.b_started or self.terminal:
            return False
        if self.b_records == 0:
            for channel in range(3):
                self._measurement(
                    simulator.record_line(self.b_config, 0, channel, channel), channel
                )
            self.b_records = 3
        elif (
            self.a_started
            and self.b_records == 3
            and (
                self.a_mode == "program" or time.monotonic() - self.a_start_time >= 0.02
            )
        ):
            for channel in range(3):
                sequence = 3 + channel
                self._measurement(
                    simulator.record_line(self.b_config, 1, channel, sequence),
                    sequence,
                    gap=self.fail == "sequence_gap" and channel == 0,
                )
            self.b_records = 6
        elif self.a_complete and self.b_records == 6 and not self.terminal:
            self._measurement(
                simulator._terminal(self.b_config, 2, 6, reason="duration"), 6
            )
            self.terminal = True
        return True


class ConnectedRunTests(unittest.TestCase):
    def test_dual_mode_b_runs_passive_capture_with_explicit_identity(self) -> None:
        client = ConnectedClientFake(dual_b=True)
        batch = connected_run.run_program(
            client,
            PROFILE,
            ACQUISITION,
            1000,
            qualified_fixture=True,
            ack_reduced_protection=True,
        )
        self.assertTrue(batch["complete"])
        self.assertTrue(batch["report"]["complete"], batch["report"]["errors"])
        self.assertEqual(
            batch["report"]["firmware_identities"]["B"]["ext"], "connected_b_v61"
        )

    def test_program_waits_for_b_record_and_finishes_with_raw_evidence(self) -> None:
        client = ConnectedClientFake()
        batch = connected_run.run_program(
            client,
            PROFILE,
            ACQUISITION,
            1000,
            qualified_fixture=True,
            ack_reduced_protection=True,
        )
        self.assertTrue(batch["complete"])
        self.assertTrue(batch["report"]["complete"], batch["report"]["errors"])
        self.assertEqual(batch["b_records"], 6)
        self.assertTrue(batch["stream_overlap_observed"])
        self.assertEqual(batch["observation_basis"], "Pico UART arrival overlap")
        self.assertFalse(batch["waveform_verified"])
        self.assertFalse(batch["physical_qualification"])
        self.assertTrue(client.stopped_a)
        ops = [item["op"] for item in client.tx]
        self.assertLess(ops.index("start"), ops.index("run_program_unwired"))
        self.assertLess(ops.index("program_status"), ops.index("run_program_unwired"))
        self.assertEqual(
            batch["program_crc"], connected_commands(PROFILE)["expected_program_crc"]
        )

    def test_bad_preflight_cannot_open_device(self) -> None:
        client = ConnectedClientFake()
        with self.assertRaisesRegex(ValueError, "qualification"):
            connected_run.run_program(client, PROFILE, ACQUISITION, 1000)
        self.assertEqual(client.tx, [])
        with self.assertRaisesRegex(ValueError, "reduced-protection"):
            connected_run.run_program(
                client, PROFILE, ACQUISITION, 1000, qualified_fixture=True
            )
        self.assertEqual(client.tx, [])
        with self.assertRaisesRegex(ValueError, "stream"):
            connected_run.run_program(
                client,
                PROFILE,
                dict(ACQUISITION, mode="finite", frames=2),
                1000,
                qualified_fixture=True,
                ack_reduced_protection=True,
            )
        self.assertEqual(client.tx, [])
        with self.assertRaisesRegex(ValueError, "three channels"):
            connected_run.run_program(
                client,
                PROFILE,
                dict(ACQUISITION, mask=1),
                1000,
                qualified_fixture=True,
                ack_reduced_protection=True,
            )
        self.assertEqual(client.tx, [])

    def test_identity_crc_and_b_health_fail_before_output(self) -> None:
        for failure in (
            "identity",
            "caps",
            "crc",
            "b_health",
            "b_config_mismatch",
            "b_start_mismatch",
        ):
            with self.subTest(failure=failure):
                client = ConnectedClientFake(failure)
                with self.assertRaises(ValueError):
                    connected_run.run_program(
                        client,
                        PROFILE,
                        ACQUISITION,
                        1000,
                        qualified_fixture=True,
                        ack_reduced_protection=True,
                    )
                self.assertNotIn(
                    "run_program_unwired", [row["op"] for row in client.tx]
                )
                self.assertTrue(client.stopped_a)

    def test_b_loss_after_start_aborts_both_sessions(self) -> None:
        client = ConnectedClientFake("sequence_gap")
        with self.assertRaisesRegex(ValueError, "sequence"):
            connected_run.run_program(
                client,
                PROFILE,
                ACQUISITION,
                1000,
                qualified_fixture=True,
                ack_reduced_protection=True,
            )
        self.assertTrue(client.stopped_a)
        self.assertTrue(client.stopped_b)

    def test_cancel_during_warmup_never_starts_a(self) -> None:
        client = ConnectedClientFake()
        cancelled = threading.Event()

        def progress(_: dict[str, Any]) -> None:
            cancelled.set()

        with self.assertRaisesRegex(ValueError, "cancelled"):
            connected_run.run_program(
                client,
                PROFILE,
                ACQUISITION,
                1000,
                qualified_fixture=True,
                ack_reduced_protection=True,
                cancel=cancelled,
                progress=progress,
            )
        self.assertNotIn("run_program_unwired", [row["op"] for row in client.tx])
        self.assertTrue(client.stopped_a)
        self.assertTrue(client.stopped_b)

    def test_constant_duty_has_b_first_interlock_and_confirmed_stop(self) -> None:
        client = ConnectedClientFake()
        batch = connected_run.run_hrpwm(
            client,
            HRPWM_SETTINGS,
            ACQUISITION,
            400,
            qualified_fixture=True,
            ack_reduced_protection=True,
        )
        self.assertTrue(batch["complete"])
        self.assertTrue(batch["stream_overlap_observed"])
        self.assertFalse(batch["waveform_verified"])
        self.assertEqual(batch["compare_counts"], 4030)
        ops = [item["op"] for item in client.tx]
        self.assertLess(ops.index("start"), ops.index("run_hrpwm_unwired"))
        self.assertNotIn("program_begin", ops)
        self.assertTrue(client.stopped_a)

    def test_one_ms_program_is_complete_without_stream_overlap(self) -> None:
        profile = json.loads(json.dumps(PROFILE))
        profile["segments"][0]["duration_ms"] = 1
        client = ConnectedClientFake(profile=profile)
        batch = connected_run.run_program(
            client,
            profile,
            ACQUISITION,
            1000,
            qualified_fixture=True,
            ack_reduced_protection=True,
        )
        self.assertTrue(batch["complete"])
        self.assertFalse(batch["stream_overlap_observed"])
        self.assertFalse(batch["waveform_verified"])
        self.assertFalse(batch["physical_qualification"])

    def test_engine_persists_raw_and_never_replays_connected_output(self) -> None:
        client = ConnectedClientFake()
        with (
            Store(":memory:") as db,
            mock.patch("board_a_host.live.Client", return_value=client),
        ):
            outcome = engine.execute(
                db,
                "connected-run-program",
                {
                    "port": "fake-pico",
                    "profile": PROFILE,
                    "acquisition": ACQUISITION,
                    "lease_ms": 1000,
                    "qualified_fixture": True,
                    "ack_reduced_protection": True,
                },
            )
            self.assertEqual(outcome["status"], "completed")
            self.assertTrue(client.closed)
            self.assertFalse(outcome["result"]["physical_qualification"])
            entry = db.get(outcome["experiment_id"])
            self.assertTrue(
                any(
                    db.get_artifact(item["id"])["content"] == bytes(client.rx)
                    for item in entry["artifacts"]
                    if item["role"] == "raw_usb"
                )
            )
            with self.assertRaisesRegex(ValueError, "cannot be replayed"):
                engine.replay(db, outcome["experiment_id"])

    def test_engine_requires_explicit_ack_before_constructing_usb_client(self) -> None:
        with (
            Store(":memory:") as db,
            mock.patch("board_a_host.live.Client") as construct,
        ):
            with self.assertRaises(engine.ExecutionError):
                engine.execute(
                    db,
                    "connected-run-hrpwm",
                    {
                        "port": "fake-pico",
                        "settings": HRPWM_SETTINGS,
                        "acquisition": ACQUISITION,
                        "lease_ms": 400,
                        "qualified_fixture": True,
                    },
                )
            construct.assert_not_called()


if __name__ == "__main__":
    unittest.main()
