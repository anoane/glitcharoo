"""Simulate a Board A journal erase transaction without any probe access."""

import json
import shutil
import socket
import struct
import threading
import zlib

import pytest

from qualification import rotate_board_a_journal as rotation
from qualification.archive_board_a_journal import create_archive
from qualification.validate_board_a_flash import FLASH_BYTES, JOURNAL_OFFSET

APPLICATION = b"\x00\x20\x01\x08" * 256


def _image(record_count=2):
    result = bytearray(b"\xff" * FLASH_BYTES)
    result[: len(APPLICATION)] = APPLICATION
    for sequence in range(record_count):
        tag = (1 << 24) | (1 << 16)
        body = struct.pack("<7I", 0x46494C47, tag, sequence, 0, 0, 0, 0)
        record = body + struct.pack("<I", zlib.crc32(body))
        offset = JOURNAL_OFFSET + sequence * 32
        result[offset : offset + 32] = record
    return bytes(result)


def _archive(tmp_path, record_count=2):
    first = tmp_path / "first.bin"
    second = tmp_path / "second.bin"
    app = tmp_path / "app.bin"
    first.write_bytes(_image(record_count))
    second.write_bytes(_image(record_count))
    app.write_bytes(APPLICATION)
    archive = tmp_path / "archive"
    manifest = create_archive(first, second, app, archive)
    mirror = tmp_path / "mirror"
    shutil.copytree(archive, mirror)
    return archive, mirror, manifest


def _safe(used):
    return {
        "a": {"armed": 0, "out": 0, "dac_on": 0, "flt": 0},
        "b": {"out": "Z", "passive": 1},
        "flash": {"status": 0, "used": used, "next_seq": used, "free": 2048 - used},
    }


class FakeOpenOcdSession:
    flash = b""
    erases = 0
    runs = 0
    corrupt_application = False

    def __init__(self, _log_path):
        pass

    def __enter__(self):
        return self

    def __exit__(self, _kind, _value, _traceback):
        pass

    def dump(self, path):
        path.write_bytes(self.flash)
        return self.flash

    def erase_journal(self):
        type(self).erases += 1
        self.flash = self.flash[:JOURNAL_OFFSET] + rotation.ERASED_JOURNAL
        if self.corrupt_application:
            broken = bytearray(self.flash)
            broken[100] ^= 1
            self.flash = bytes(broken)

    def run(self):
        type(self).runs += 1


def _patch_hardware(monkeypatch, manifest, image=None):
    FakeOpenOcdSession.flash = _image() if image is None else image
    FakeOpenOcdSession.erases = 0
    FakeOpenOcdSession.runs = 0
    FakeOpenOcdSession.corrupt_application = False
    monkeypatch.setattr(rotation, "OpenOcdSession", FakeOpenOcdSession)
    monkeypatch.setattr(
        rotation,
        "_check_archive_pair",
        lambda _archive, _mirror, _id, _different: (manifest, {"copies_equal": True}),
    )
    monkeypatch.setattr(
        rotation,
        "_live_safe_snapshot",
        lambda: _safe(0 if FakeOpenOcdSession.runs else manifest["journal"]["used"]),
    )
    monkeypatch.setattr(
        rotation, "_live_b_safe_snapshot", lambda: {"out": "Z", "passive": 1}
    )


def test_rotation_preserves_application_and_reopens_empty_journal(
    monkeypatch, tmp_path
):
    archive, mirror, manifest = _archive(tmp_path)
    _patch_hardware(monkeypatch, manifest)
    transaction = tmp_path / "transaction"
    result = rotation.rotate(archive, mirror, manifest["archive_id"], transaction)
    assert result["phase"] == "running"
    assert FakeOpenOcdSession.erases == 1
    assert FakeOpenOcdSession.runs == 1
    assert (transaction / "pre-0-a.bin").read_bytes() == _image()
    assert (transaction / "post-0.bin").read_bytes() == (
        _image()[:JOURNAL_OFFSET] + rotation.ERASED_JOURNAL
    )
    assert json.loads((transaction / "state.json").read_text())["phase"] == "running"


def test_read_only_acquisition_runs_board_without_erasing(monkeypatch, tmp_path):
    _archive_dir, _mirror, manifest = _archive(tmp_path)
    _patch_hardware(monkeypatch, manifest)
    monkeypatch.setattr(rotation, "_live_safe_snapshot", lambda: _safe(2))
    output = tmp_path / "acquisition"
    report = rotation.acquire(output)
    assert report["journal"]["used"] == 2
    assert report["erase_executed"] is False
    assert (output / "readback-a.bin").read_bytes() == _image()
    assert (output / "readback-b.bin").read_bytes() == _image()
    assert json.loads((output / "acquisition.json").read_text()) == report
    assert FakeOpenOcdSession.erases == 0
    assert FakeOpenOcdSession.runs == 1


def test_mismatched_application_fails_before_erase(monkeypatch, tmp_path):
    archive, mirror, manifest = _archive(tmp_path)
    _patch_hardware(monkeypatch, manifest)
    broken = bytearray(_image())
    broken[100] ^= 1
    FakeOpenOcdSession.flash = bytes(broken)
    with pytest.raises(ValueError, match="application region differs"):
        rotation.rotate(
            archive, mirror, manifest["archive_id"], tmp_path / "transaction"
        )
    assert FakeOpenOcdSession.erases == 0
    assert FakeOpenOcdSession.runs == 0


def test_changed_live_journal_fails_before_erase(monkeypatch, tmp_path):
    archive, mirror, manifest = _archive(tmp_path)
    _patch_hardware(monkeypatch, manifest)
    FakeOpenOcdSession.flash = _image(3)
    with pytest.raises(ValueError, match="live full flash differs from archive"):
        rotation.rotate(
            archive, mirror, manifest["archive_id"], tmp_path / "transaction"
        )
    assert FakeOpenOcdSession.erases == 0
    assert FakeOpenOcdSession.runs == 0


def test_resume_repairs_partial_erase_from_durable_intent(monkeypatch, tmp_path):
    archive, mirror, manifest = _archive(tmp_path, record_count=129)
    _patch_hardware(monkeypatch, manifest, _image(129))
    transaction = tmp_path / "transaction"
    transaction.mkdir()
    state = {
        "schema": 1,
        "archive_id": manifest["archive_id"],
        "phase": "erase_intent",
        "attempt": 0,
    }
    rotation._write_state(transaction, state)
    old = _image(129)
    FakeOpenOcdSession.flash = (
        old[:JOURNAL_OFFSET] + b"\xff" * 4096 + old[JOURNAL_OFFSET + 4096 :]
    )
    result = rotation.rotate(
        archive, mirror, manifest["archive_id"], transaction, resume=True
    )
    assert result["phase"] == "running"
    assert result["pre_relation"] == "partial"
    assert result["attempt"] == 1
    assert FakeOpenOcdSession.erases == 1
    assert FakeOpenOcdSession.runs == 1


def test_resume_preserves_new_epoch_records(monkeypatch, tmp_path):
    archive, mirror, manifest = _archive(tmp_path)
    _patch_hardware(monkeypatch, manifest)
    transaction = tmp_path / "transaction"
    transaction.mkdir()
    rotation._write_state(
        transaction,
        {
            "schema": 1,
            "archive_id": manifest["archive_id"],
            "phase": "erase_verified",
            "attempt": 0,
        },
    )
    new_epoch = bytearray(_image()[:JOURNAL_OFFSET] + rotation.ERASED_JOURNAL)
    new_epoch[JOURNAL_OFFSET : JOURNAL_OFFSET + 32] = _image()[
        JOURNAL_OFFSET : JOURNAL_OFFSET + 32
    ]
    FakeOpenOcdSession.flash = bytes(new_epoch)
    with pytest.raises(ValueError, match="preserve any new epoch records"):
        rotation.rotate(
            archive, mirror, manifest["archive_id"], transaction, resume=True
        )
    assert FakeOpenOcdSession.erases == 0
    assert FakeOpenOcdSession.runs == 0


def test_resume_rejects_partly_modified_page(monkeypatch, tmp_path):
    archive, mirror, manifest = _archive(tmp_path)
    _patch_hardware(monkeypatch, manifest)
    transaction = tmp_path / "transaction"
    transaction.mkdir()
    rotation._write_state(
        transaction,
        {
            "schema": 1,
            "archive_id": manifest["archive_id"],
            "phase": "erase_intent",
            "attempt": 0,
        },
    )
    old = _image()
    FakeOpenOcdSession.flash = (
        old[:JOURNAL_OFFSET] + b"\xff" * 32 + old[JOURNAL_OFFSET + 32 :]
    )
    with pytest.raises(ValueError, match="neither archived nor erased"):
        rotation.rotate(
            archive, mirror, manifest["archive_id"], transaction, resume=True
        )
    assert FakeOpenOcdSession.erases == 0
    assert FakeOpenOcdSession.runs == 0


def test_post_erase_application_damage_does_not_restart(monkeypatch, tmp_path):
    archive, mirror, manifest = _archive(tmp_path)
    _patch_hardware(monkeypatch, manifest)
    FakeOpenOcdSession.corrupt_application = True
    transaction = tmp_path / "transaction"
    with pytest.raises(ValueError, match="application region differs"):
        rotation.rotate(archive, mirror, manifest["archive_id"], transaction)
    assert FakeOpenOcdSession.erases == 1
    assert FakeOpenOcdSession.runs == 0
    assert (
        json.loads((transaction / "state.json").read_text())["phase"] == "erase_intent"
    )


def test_plan_requires_a_different_filesystem_mirror(tmp_path):
    archive, mirror, manifest = _archive(tmp_path)
    with pytest.raises(ValueError, match="another mounted filesystem"):
        rotation.plan(archive, mirror, manifest["archive_id"])


def test_disk_image_or_shared_physical_media_cannot_be_a_mirror(monkeypatch):
    source = object()
    mirror = object()
    source_info = {"ParentWholeDisk": "disk3", "Internal": True}
    mirror_info = {
        "ParentWholeDisk": "disk14",
        "Internal": False,
        "BusProtocol": "Disk Image",
    }
    monkeypatch.setattr(
        rotation,
        "_disk_info",
        lambda candidate: source_info if candidate is source else mirror_info,
    )
    with pytest.raises(ValueError, match="disk image"):
        rotation._physical_mirror_guard(source, mirror)
    mirror_info["BusProtocol"] = "USB"
    mirror_info["Internal"] = True
    with pytest.raises(ValueError, match="external physical media"):
        rotation._physical_mirror_guard(source, mirror)
    mirror_info["Internal"] = False
    mirror_info["ParentWholeDisk"] = "disk3"
    with pytest.raises(ValueError, match="shares the source physical disk"):
        rotation._physical_mirror_guard(source, mirror)
    mirror_info["ParentWholeDisk"] = "disk15"
    assert rotation._physical_mirror_guard(source, mirror)["mirror_disk"] == "disk15"


def test_tcl_rpc_requires_explicit_status_and_rejects_command_failure(tmp_path):
    client, server = socket.socketpair()
    session = rotation.OpenOcdSession(tmp_path / "unused.log")
    session.connection = client
    requests = []

    def server_reply():
        for reply in (b"FI_STATUS:0:halted\x1a", b"FI_STATUS:1:flash locked\x1a"):
            request = bytearray()
            while b"\x1a" not in request:
                request.extend(server.recv(4096))
            requests.append(bytes(request))
            server.sendall(reply)
        server.close()

    worker = threading.Thread(target=server_reply)
    worker.start()
    try:
        assert session.command("halt") == "halted"
        with pytest.raises(RuntimeError, match="flash locked"):
            session.command("flash erase_address 0x08070000 0x10000")
    finally:
        client.close()
        worker.join(timeout=2)
    assert len(requests) == 2
    assert all(request.endswith(b"\x1a") for request in requests)
