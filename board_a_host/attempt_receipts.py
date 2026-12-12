"""Durable, source-bound, one-use attempt reservations for either actuator.

The state model adapts the one-use/reconciliation contract from the MIT-licensed
kate-land/ga100vfi glitch-loop and the CMP 170HX PMBus toolkit. This module
opens no instrument and issues no waveform or regulator command. It may share
an SQLite file with board_a_host.store.Store, but uses its own tables because
Store does not enforce one-use candidate slots across experiment sessions.
"""

# ruff: noqa: UP045 - Optional annotations also parse on Python 3.9.

from __future__ import annotations

import sqlite3
import uuid
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any, Optional

from .common import decode, encode, label, sha

MAX_PLAN_BYTES = 1024 * 1024
MAX_SLOT = 1_000_000_000
STATES = ("reserved", "issuing", "uncertain", "complete", "void")
OUTCOMES = ("found", "miss", "fault", "incomplete")
SCHEMA = """
CREATE TABLE IF NOT EXISTS fi_attempt_receipts(
 attempt_id TEXT PRIMARY KEY,
 source_bytes BLOB NOT NULL,
 source_sha256 TEXT NOT NULL,
 plan_bytes BLOB NOT NULL,
 plan_sha256 TEXT NOT NULL,
 slot INTEGER NOT NULL,
 state TEXT NOT NULL,
 result_bytes BLOB,
 UNIQUE(source_sha256, plan_sha256, slot));
CREATE TABLE IF NOT EXISTS fi_attempt_events(
 attempt_id TEXT NOT NULL REFERENCES fi_attempt_receipts(attempt_id),
 sequence INTEGER NOT NULL,
 kind TEXT NOT NULL,
 payload BLOB NOT NULL,
 previous_hash TEXT NOT NULL,
 hash TEXT NOT NULL,
 PRIMARY KEY(attempt_id, sequence));
"""


def _digest(value: object, field: str) -> str:
    if (
        type(value) is not str
        or len(value) != 64
        or any(char not in "0123456789abcdef" for char in value)
    ):
        raise ValueError(field + " must be a lowercase SHA-256 digest")
    return value


@dataclass(frozen=True)
class SourceBinding:
    """Identifiers that must be re-read before a physical issue."""

    target_id: str
    boot_id: str
    board_id: str
    firmware_sha256: str
    profile_sha256: str
    calibration_sha256: str

    def __post_init__(self) -> None:
        for field in ("target_id", "boot_id", "board_id"):
            label(getattr(self, field))
        for field in ("firmware_sha256", "profile_sha256", "calibration_sha256"):
            _digest(getattr(self, field), field)

    @property
    def fingerprint_sha256(self) -> str:
        return sha(encode(asdict(self)))


@dataclass(frozen=True)
class AttemptRecord:
    attempt_id: str
    source: SourceBinding
    source_sha256: str
    plan_bytes: bytes
    plan_sha256: str
    slot: int
    state: str
    result: Optional[dict[str, Any]]


class AttemptLedger:
    """SQLite ledger whose ISSUING/UNCERTAIN reservations are never reissued."""

    def __init__(self, path: str | Path):
        self.path = str(Path(path))
        self.db = sqlite3.connect(self.path, timeout=10, isolation_level=None)
        self.db.row_factory = sqlite3.Row
        self.db.execute("PRAGMA foreign_keys=ON")
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA synchronous=FULL")
        self.db.execute("PRAGMA busy_timeout=10000")
        self.db.executescript(SCHEMA)

    def close(self) -> None:
        self.db.close()

    def __enter__(self) -> AttemptLedger:  # noqa: PYI034 - Python 3.9 lacks Self
        return self

    def __exit__(self, *_args: object) -> None:
        self.close()

    def _begin(self) -> None:
        self.db.execute("BEGIN IMMEDIATE")

    def _append(self, attempt_id: str, kind: str, payload: dict[str, Any]) -> None:
        row = self.db.execute(
            "SELECT sequence,hash FROM fi_attempt_events WHERE attempt_id=? "
            "ORDER BY sequence DESC LIMIT 1",
            (attempt_id,),
        ).fetchone()
        sequence = int(row["sequence"]) + 1 if row else 0
        previous = str(row["hash"]) if row else ""
        content = encode(payload)
        digest = sha(encode([attempt_id, sequence, kind, sha(content), previous]))
        self.db.execute(
            "INSERT INTO fi_attempt_events VALUES (?,?,?,?,?,?)",
            (attempt_id, sequence, kind, content, previous, digest),
        )

    def _transition(
        self,
        attempt_id: str,
        expected: tuple[str, ...],
        target: str,
        payload: dict[str, Any],
        result: Optional[dict[str, Any]] = None,
    ) -> None:
        self._begin()
        try:
            row = self.db.execute(
                "SELECT state FROM fi_attempt_receipts WHERE attempt_id=?",
                (attempt_id,),
            ).fetchone()
            if row is None or row["state"] not in expected:
                raise ValueError("attempt state forbids " + target)
            self.db.execute(
                "UPDATE fi_attempt_receipts SET state=?,result_bytes=? WHERE attempt_id=?",
                (target, encode(result) if result is not None else None, attempt_id),
            )
            self._append(attempt_id, target, payload)
            self.db.execute("COMMIT")
        except BaseException:
            self.db.execute("ROLLBACK")
            raise

    def reserve(
        self, source: SourceBinding, plan_bytes: bytes, *, slot: int
    ) -> AttemptRecord:
        """Persist the exact canonical plan before an instrument may see it."""
        if type(source) is not SourceBinding:
            raise TypeError("source binding required")
        if type(plan_bytes) is not bytes or not 1 <= len(plan_bytes) <= MAX_PLAN_BYTES:
            raise ValueError("bounded canonical JSON plan bytes required")
        plan = decode(plan_bytes)
        if type(plan) is not dict or not plan or encode(plan) != plan_bytes:
            raise ValueError("plan must be nonempty canonical JSON object")
        if type(slot) is not int or not 0 <= slot <= MAX_SLOT:
            raise ValueError("explicit nonnegative repeat slot required")
        attempt_id = str(uuid.uuid4())
        source_bytes = encode(asdict(source))
        source_sha256 = sha(source_bytes)
        plan_sha256 = sha(plan_bytes)
        self._begin()
        try:
            self.db.execute(
                "INSERT INTO fi_attempt_receipts VALUES (?,?,?,?,?,?,?,?)",
                (
                    attempt_id,
                    source_bytes,
                    source_sha256,
                    plan_bytes,
                    plan_sha256,
                    slot,
                    "reserved",
                    None,
                ),
            )
            self._append(
                attempt_id,
                "reserved",
                {
                    "source_sha256": source_sha256,
                    "plan_sha256": plan_sha256,
                    "slot": slot,
                },
            )
            self.db.execute("COMMIT")
        except sqlite3.IntegrityError as exc:
            self.db.execute("ROLLBACK")
            raise ValueError("candidate slot has already been reserved") from exc
        except BaseException:
            self.db.execute("ROLLBACK")
            raise
        return self.get(attempt_id)

    def issue(self, attempt_id: str, observed_source: SourceBinding) -> AttemptRecord:
        """Spend a reservation before returning bytes to the caller.

        A crash after this commit is uncertain, even if the caller did not
        actually transmit. The caller must not call issue a second time.
        """
        record = self.get(attempt_id)
        if type(observed_source) is not SourceBinding or (
            observed_source.fingerprint_sha256 != record.source_sha256
        ):
            raise ValueError("source identity changed since reservation")
        self._transition(
            attempt_id,
            ("reserved",),
            "issuing",
            {
                "source_sha256": record.source_sha256,
                "plan_sha256": record.plan_sha256,
                "slot": record.slot,
            },
        )
        return self.get(attempt_id)

    def void(self, attempt_id: str, reason: str) -> AttemptRecord:
        """Cancel a reservation that has never been marked for issue."""
        label(reason)
        self._transition(attempt_id, ("reserved",), "void", {"reason": reason})
        return self.get(attempt_id)

    def mark_uncertain(self, attempt_id: str, reason: str) -> AttemptRecord:
        """Hold an attempt after a missing or ambiguous issue response."""
        label(reason)
        record = self.get(attempt_id)
        if record.state == "uncertain":
            return record
        self._transition(attempt_id, ("issuing",), "uncertain", {"reason": reason})
        return self.get(attempt_id)

    def reconcile(
        self, attempt_id: str, device_receipt: dict[str, Any]
    ) -> AttemptRecord:
        """Classify a spent attempt from an independently read durable receipt.

        This method only consumes supplied data and updates the local ledger.
        It does not send an issue command or probe a device.
        """
        record = self.get(attempt_id)
        required = {
            "attempt_id",
            "source_sha256",
            "plan_sha256",
            "executed",
            "output_off",
            "restore_verified",
            "rail_verified",
            "external_verified",
            "outcome",
        }
        if type(device_receipt) is not dict or set(device_receipt) != required:
            raise ValueError("incomplete durable device receipt")
        if (
            device_receipt["attempt_id"] != attempt_id
            or device_receipt["source_sha256"] != record.source_sha256
            or device_receipt["plan_sha256"] != record.plan_sha256
        ):
            raise ValueError("device receipt identity mismatch")
        for key in (
            "executed",
            "output_off",
            "restore_verified",
            "rail_verified",
            "external_verified",
        ):
            if type(device_receipt[key]) is not bool:
                raise ValueError("device receipt has invalid boolean field")
        outcome = device_receipt["outcome"]
        if type(outcome) is not str or outcome not in OUTCOMES:
            raise ValueError("device receipt outcome")
        if outcome == "found" and (
            device_receipt["executed"] is not True
            or device_receipt["output_off"] is not True
            or device_receipt["restore_verified"] is not True
            or device_receipt["rail_verified"] is not True
            or device_receipt["external_verified"] is not True
        ):
            raise ValueError("success lacks verified issue, restore or outcome")
        if device_receipt["executed"] is not True and outcome != "incomplete":
            raise ValueError("unexecuted attempt cannot have an outcome")
        if outcome == "miss" and (
            device_receipt["output_off"] is not True
            or device_receipt["restore_verified"] is not True
            or device_receipt["rail_verified"] is not True
            or device_receipt["external_verified"] is not True
        ):
            raise ValueError("miss lacks verified restore, rail or outcome")
        if record.state not in ("issuing", "uncertain"):
            raise ValueError("attempt has no unresolved issue")
        result = dict(device_receipt)
        self._transition(
            attempt_id,
            ("issuing", "uncertain"),
            "complete",
            {"device_receipt_sha256": sha(encode(result)), "outcome": outcome},
            result,
        )
        return self.get(attempt_id)

    def recover_uncertain(self) -> int:
        """Hold interrupted issues after the caller has exclusive ownership.

        A second process may read this database while the controller is live,
        so merely opening the file does not convert an active issue.
        """
        rows = self.db.execute(
            "SELECT attempt_id FROM fi_attempt_receipts WHERE state='issuing' "
            "ORDER BY attempt_id"
        ).fetchall()
        for row in rows:
            self._transition(
                str(row["attempt_id"]),
                ("issuing",),
                "uncertain",
                {"reason": "process restarted before durable reconciliation"},
            )
        return len(rows)

    def get(self, attempt_id: str) -> AttemptRecord:
        """Read and verify a reservation, its exact bytes and transition chain."""
        row = self.db.execute(
            "SELECT * FROM fi_attempt_receipts WHERE attempt_id=?", (attempt_id,)
        ).fetchone()
        if row is None:
            raise ValueError("unknown attempt")
        source_value = decode(row["source_bytes"])
        if type(source_value) is not dict:
            raise ValueError("invalid source record")
        source = SourceBinding(**source_value)
        source_sha256 = sha(row["source_bytes"])
        plan_sha256 = sha(row["plan_bytes"])
        if (
            source_sha256 != row["source_sha256"]
            or source.fingerprint_sha256 != source_sha256
            or plan_sha256 != row["plan_sha256"]
        ):
            raise ValueError("attempt source or plan integrity error")
        if type(row["slot"]) is not int or not 0 <= row["slot"] <= MAX_SLOT:
            raise ValueError("attempt repeat slot integrity error")
        plan = decode(row["plan_bytes"])
        if type(plan) is not dict or encode(plan) != row["plan_bytes"]:
            raise ValueError("attempt plan is not canonical")
        events = self.db.execute(
            "SELECT * FROM fi_attempt_events WHERE attempt_id=? ORDER BY sequence",
            (attempt_id,),
        ).fetchall()
        previous = ""
        for expected_sequence, event in enumerate(events):
            payload = event["payload"]
            digest = sha(
                encode(
                    [
                        attempt_id,
                        expected_sequence,
                        event["kind"],
                        sha(payload),
                        previous,
                    ]
                )
            )
            if (
                event["sequence"] != expected_sequence
                or event["previous_hash"] != previous
                or event["hash"] != digest
            ):
                raise ValueError("attempt event chain integrity error")
            previous = event["hash"]
        if (
            not events
            or events[0]["kind"] != "reserved"
            or events[-1]["kind"] != row["state"]
            or row["state"] not in STATES
        ):
            raise ValueError("attempt state/event mismatch")
        first = decode(events[0]["payload"])
        if first != {
            "source_sha256": source_sha256,
            "plan_sha256": plan_sha256,
            "slot": row["slot"],
        }:
            raise ValueError("reservation identity/event mismatch")
        result = (
            decode(row["result_bytes"]) if row["result_bytes"] is not None else None
        )
        if result is not None and type(result) is not dict:
            raise ValueError("attempt result type mismatch")
        if (row["state"] == "complete") != (result is not None):
            raise ValueError("attempt result/state mismatch")
        if result is not None:
            last = decode(events[-1]["payload"])
            if last.get("device_receipt_sha256") != sha(
                row["result_bytes"]
            ) or last.get("outcome") != result.get("outcome"):
                raise ValueError("completion receipt/event mismatch")
        return AttemptRecord(
            attempt_id=str(row["attempt_id"]),
            source=source,
            source_sha256=source_sha256,
            plan_bytes=row["plan_bytes"],
            plan_sha256=plan_sha256,
            slot=int(row["slot"]),
            state=str(row["state"]),
            result=result,
        )
