"""Independent regressions for specific integrity defects identified in V6.1 review."""

import pathlib
import sys
import tempfile
import types
import unittest
from typing import Any
from unittest.mock import patch

from board_a_host import (
    capabilities,
    engine,
    protocol,
    simulator,
    standalone,
    store,
    waveform,
)
from board_a_host.common import encode


def changed_packet(raw, index, change):
    packets = protocol.Decoder().feed(raw)
    packet = packets[index]
    payload = dict(packet["payload"])
    line = bytes.fromhex(payload["uart_hex"]).decode().split(" crc=")[0]
    parts = line.split(" ")
    fields = dict(item.split("=", 1) for item in parts[1:] if "=" in item)
    change(fields)
    wire = simulator.crc_line(
        parts[0]
        + " "
        + " ".join(key + "=" + str(value) for key, value in fields.items())
    )
    payload["uart_hex"] = wire.hex()
    payload["uart_len"] = len(wire)
    packets[index]["raw"] = protocol.packet(
        packet["type"], packet["session"], packet["sequence"], payload
    )
    return b"".join(p["raw"] for p in packets)


class ReviewIntegrity(unittest.TestCase):
    def assert_incomplete(self, raw):
        try:
            report = protocol.review(raw, "simulated")
        except ValueError:
            return
        self.assertFalse(report["complete"], report)

    def test_missing_identity_is_not_complete(self):
        packets = protocol.Decoder().feed(simulator.make_recording())
        self.assert_incomplete(
            b"".join(p["raw"] for p in packets if p["type"] == protocol.MEASUREMENT)
        )

    def test_per_frame_enabled_channel_coverage(self):
        raw = simulator.make_recording()
        packets = protocol.Decoder().feed(raw)
        for index, p in enumerate(packets):
            if p["type"] == protocol.MEASUREMENT and bytes.fromhex(
                p["payload"]["uart_hex"]
            ).startswith(b"R "):

                def change(fields):
                    fields.update(channel="0", frame=fields["seq"])

                raw = changed_packet(raw, index, change)
        self.assert_incomplete(raw)

    def test_finite_requested_goal_must_match(self):
        raw = simulator.make_recording()
        count = len(protocol.Decoder().feed(raw))
        self.assert_incomplete(
            changed_packet(raw, count - 1, lambda fields: fields.update(goal="999"))
        )

    def test_record_aperture_cannot_exceed_firmware_interval(self):
        raw = simulator.make_recording()
        self.assert_incomplete(
            changed_packet(raw, 2, lambda fields: fields.update(duration_us="100000"))
        )

    def test_simulation_cannot_be_imported_as_instrument_measurement(self):
        try:
            report = protocol.review(
                simulator.make_recording(), "instrument-recorded-unverified"
            )
        except ValueError:
            return
        self.assertEqual(report["classification"], "simulated")


class ReviewPersistence(unittest.TestCase):
    def test_configuration_corruption_is_detected(self):
        with store.Store(":memory:") as db:
            ident = db.begin("original", "waveform", {"a": 1})
            db.finish(ident)
            db.db.execute(
                "UPDATE experiments_v61 SET configuration=? WHERE id=?",
                (encode({"a": 2}), ident),
            )
            db.db.commit()
            self.assertFalse(db.audit()["valid"])

    def test_terminal_event_removal_is_detected(self):
        with store.Store(":memory:") as db:
            ident = db.begin("original", "waveform", {"a": 1})
            db.finish(ident)
            db.db.execute(
                "DELETE FROM events_v61 WHERE experiment_id=? AND sequence=(SELECT MAX(sequence) FROM events_v61 WHERE experiment_id=?)",
                (ident, ident),
            )
            db.db.commit()
            self.assertFalse(db.audit()["valid"])

    def test_simulated_raw_input_has_simulated_provenance(self):
        with tempfile.TemporaryDirectory() as directory, store.Store(":memory:") as db:
            filename = pathlib.Path(directory) / "synthetic.d61"
            filename.write_bytes(simulator.make_recording())
            result = engine.execute(
                db,
                "review-recording",
                {"recording": str(filename), "classification": "simulated"},
            )
            entry = db.get(result["experiment_id"])
            inputs = [a for a in entry["artifacts"] if a["role"] == "input"]
            self.assertTrue(inputs)
            self.assertEqual({a["classification"] for a in inputs}, {"simulated"})

    def test_bad_input_bytes_are_retained_with_failed_analysis(self):
        with tempfile.TemporaryDirectory() as directory, store.Store(":memory:") as db:
            raw = bytearray(simulator.make_recording())
            raw[-1] ^= 1
            corrupted = bytes(raw)
            filename = pathlib.Path(directory) / "broken.d61"
            filename.write_bytes(corrupted)
            with self.assertRaises(engine.ExecutionError) as failed:
                engine.execute(
                    db,
                    "review-recording",
                    {"recording": str(filename), "classification": "simulated"},
                )
            entry = db.get(failed.exception.experiment_id)
            self.assertEqual(entry["status"], "failed")
            self.assertTrue(
                any(
                    db.get_artifact(a["id"])["content"] == raw
                    for a in entry["artifacts"]
                )
            )

    def test_acceptance_snapshot_corruption_is_detected(self):
        with store.Store(":memory:") as db:
            criteria = [{"path": "value", "operator": "le", "value": 1}]
            ident = db.begin("original", "waveform", {}, criteria=criteria)
            db.finish(ident)
            db.db.execute(
                "UPDATE experiments_v61 SET acceptance=? WHERE id=?",
                (encode([{"path": "value", "operator": "le", "value": 999}]), ident),
            )
            db.db.commit()
            self.assertFalse(db.audit()["valid"])

    def test_terminal_artifact_inventory_is_verified(self):
        with store.Store(":memory:") as db:
            ident = db.begin("original", "waveform", {})
            artifact = db.artifact(ident, "input", "source", b'{"a":1}')
            db.finish(ident)
            db.db.execute("DELETE FROM artifacts_v61 WHERE id=?", (artifact,))
            db.db.commit()
            self.assertFalse(db.audit()["valid"])

    def test_offline_replay_uses_original_source_bytes(self):
        with tempfile.TemporaryDirectory() as directory, store.Store(":memory:") as db:
            filename = pathlib.Path(directory) / "wave.json"
            filename.write_bytes(encode({"shape": "sine", "duration_s": 0.2}))
            first = engine.execute(db, "waveform", {"definition": str(filename)})
            filename.write_bytes(
                encode({"shape": "constant", "baseline_v": 0.5, "duration_s": 0.2})
            )
            second = engine.replay(db, first["experiment_id"])
            self.assertEqual(first["result"], second["result"])


class ReplyPort:
    def __init__(self, line=b"OK fw=lab_v61 ver=61\n", short=False):
        self.buffer = bytearray(line)
        self.short = short
        self.closed = False

    def write(self, raw):
        return len(raw) - 1 if self.short else len(raw)

    def read(self, n):
        result = bytes(self.buffer[:n])
        del self.buffer[:n]
        return result

    def close(self):
        self.closed = True


class ReviewInterfaces(unittest.TestCase):
    def test_default_waveform_controls_are_consistent(self):
        skip = {"table", "pieces", "segments"}
        definition = {
            key: value["default"]
            for key, value in capabilities.WAVEFORM_PARAMETERS.items()
            if key not in skip and "default" in value
        }
        waveform.validate_config(definition)

    def test_standalone_identity_requires_exact_tokens(self):
        fake = types.SimpleNamespace(
            Serial=lambda *a, **k: ReplyPort(b"OK fw=lab_v610 ver=610\n")
        )
        with patch.dict(sys.modules, {"serial": fake}), self.assertRaises(ValueError):
            standalone.Standalone("simulated", True)

    def test_standalone_partial_write_is_rejected(self):
        obj: Any = standalone.Standalone.__new__(standalone.Standalone)
        obj.port = ReplyPort(b"OK\n", True)
        obj.journal = []
        with self.assertRaises(OSError):
            obj.request("ID?")


if __name__ == "__main__":
    unittest.main()
