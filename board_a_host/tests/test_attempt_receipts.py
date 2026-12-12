"""Durable one-use attempt behavior with no connected instrument."""

from dataclasses import replace

import pytest

from board_a_host.attempt_receipts import AttemptLedger, SourceBinding
from board_a_host.common import encode
from board_a_host.store import Store


def source() -> SourceBinding:
    return SourceBinding(
        target_id="synthetic-mcu-01",
        boot_id="boot-001",
        board_id="weact-g474-a",
        firmware_sha256="a" * 64,
        profile_sha256="b" * 64,
        calibration_sha256="c" * 64,
    )


def plan() -> bytes:
    return encode(
        {
            "method": "pmbus",
            "settings": {
                "vdip_mv": 331,
                "pulse_width_us": 198,
                "pulses": 3,
                "t_dip_us": -60,
            },
        }
    )


def receipt(record, *, outcome="found", **changes):
    value = {
        "attempt_id": record.attempt_id,
        "source_sha256": record.source_sha256,
        "plan_sha256": record.plan_sha256,
        "executed": True,
        "output_off": True,
        "restore_verified": True,
        "rail_verified": True,
        "external_verified": True,
        "outcome": outcome,
    }
    value.update(changes)
    return value


def test_restart_holds_uncertain_issue_and_never_reuses_slot(tmp_path) -> None:
    path = tmp_path / "attempts.sqlite3"
    with AttemptLedger(path) as ledger:
        reserved = ledger.reserve(source(), plan(), slot=0)
        issued = ledger.issue(reserved.attempt_id, source())
        assert issued.state == "issuing"
        assert issued.plan_bytes == plan()
        with pytest.raises(ValueError, match="state forbids"):
            ledger.issue(reserved.attempt_id, source())
    with AttemptLedger(path) as ledger:
        assert ledger.get(reserved.attempt_id).state == "issuing"
        assert ledger.recover_uncertain() == 1
        held = ledger.get(reserved.attempt_id)
        assert held.state == "uncertain"
        with pytest.raises(ValueError, match="already been reserved"):
            ledger.reserve(source(), plan(), slot=0)
        completed = ledger.reconcile(held.attempt_id, receipt(held))
        assert completed.state == "complete"
        assert completed.result["outcome"] == "found"
        with pytest.raises(ValueError, match="no unresolved issue"):
            ledger.reconcile(held.attempt_id, receipt(held))
        repeat = ledger.reserve(source(), plan(), slot=1)
        assert repeat.attempt_id != held.attempt_id


def test_identity_change_and_noncanonical_plan_refuse_reservation_or_issue(tmp_path):
    with AttemptLedger(tmp_path / "attempts.sqlite3") as ledger:
        with pytest.raises(ValueError, match="canonical"):
            ledger.reserve(source(), b'{"b":2, "a":1}', slot=0)
        reserved = ledger.reserve(source(), plan(), slot=0)
        with pytest.raises(ValueError, match="identity changed"):
            ledger.issue(
                reserved.attempt_id,
                replace(source(), firmware_sha256="d" * 64),
            )
        assert ledger.get(reserved.attempt_id).state == "reserved"
        assert ledger.issue(reserved.attempt_id, source()).state == "issuing"


def test_uncertain_receipt_needs_exact_identity_and_independent_evidence(tmp_path):
    with AttemptLedger(tmp_path / "attempts.sqlite3") as ledger:
        reserved = ledger.reserve(source(), plan(), slot=0)
        ledger.issue(reserved.attempt_id, source())
        held = ledger.mark_uncertain(reserved.attempt_id, "USB reply lost")
        assert ledger.mark_uncertain(reserved.attempt_id, "still lost") == held
        with pytest.raises(ValueError, match="identity mismatch"):
            ledger.reconcile(held.attempt_id, receipt(held, plan_sha256="d" * 64))
        with pytest.raises(ValueError, match="success lacks"):
            ledger.reconcile(held.attempt_id, receipt(held, rail_verified=False))
        with pytest.raises(ValueError, match="miss lacks"):
            ledger.reconcile(
                held.attempt_id,
                receipt(held, outcome="miss", restore_verified=False),
            )
        assert ledger.get(held.attempt_id).state == "uncertain"
        assert (
            ledger.reconcile(
                held.attempt_id,
                receipt(held, outcome="incomplete", rail_verified=False),
            ).state
            == "complete"
        )


def test_void_is_one_use_and_cannot_follow_issue(tmp_path):
    with AttemptLedger(tmp_path / "attempts.sqlite3") as ledger:
        reserved = ledger.reserve(source(), plan(), slot=0)
        assert ledger.void(reserved.attempt_id, "candidate rejected").state == "void"
        with pytest.raises(ValueError, match="state forbids"):
            ledger.issue(reserved.attempt_id, source())
        with pytest.raises(ValueError, match="already been reserved"):
            ledger.reserve(source(), plan(), slot=0)
        next_one = ledger.reserve(source(), plan(), slot=1)
        ledger.issue(next_one.attempt_id, source())
        with pytest.raises(ValueError, match="state forbids"):
            ledger.void(next_one.attempt_id, "too late")


def test_attempt_tables_can_share_store_database_and_detect_tampering(tmp_path):
    path = tmp_path / "experiments.sqlite3"
    with Store(path) as store:
        assert store.audit()["valid"] is True
        with AttemptLedger(path) as ledger:
            reserved = ledger.reserve(source(), plan(), slot=0)
            assert ledger.get(reserved.attempt_id).state == "reserved"
            ledger.db.execute(
                "UPDATE fi_attempt_receipts SET plan_bytes=? WHERE attempt_id=?",
                (encode({"method": "changed"}), reserved.attempt_id),
            )
            with pytest.raises(ValueError, match="integrity error"):
                ledger.get(reserved.attempt_id)
        assert store.audit()["valid"] is True


def test_completion_receipt_tampering_is_detected(tmp_path):
    with AttemptLedger(tmp_path / "attempts.sqlite3") as ledger:
        reserved = ledger.reserve(source(), plan(), slot=0)
        issued = ledger.issue(reserved.attempt_id, source())
        ledger.reconcile(issued.attempt_id, receipt(issued))
        ledger.db.execute(
            "UPDATE fi_attempt_receipts SET result_bytes=? WHERE attempt_id=?",
            (encode({"outcome": "miss"}), issued.attempt_id),
        )
        with pytest.raises(ValueError, match="receipt/event mismatch"):
            ledger.get(issued.attempt_id)


def test_source_and_slot_types_are_strict(tmp_path):
    with pytest.raises(ValueError, match="lowercase SHA-256"):
        replace(source(), profile_sha256="Z" * 64)
    with (
        AttemptLedger(tmp_path / "attempts.sqlite3") as ledger,
        pytest.raises(ValueError, match="repeat slot"),
    ):
        ledger.reserve(source(), plan(), slot=True)
