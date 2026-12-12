"""Lossless journal archive checks, including destructive-data failure cases."""

import json
import shutil
import struct
import zlib

import pytest

from qualification.archive_board_a_journal import (
    compare_live_readback,
    create_archive,
    verify_archive,
    verify_mirror,
)
from qualification.validate_board_a_flash import (
    FLASH_BYTES,
    JOURNAL_OFFSET,
    RECORD_BYTES,
)

APPLICATION = b"\x00\x20\x01\x08" * 256


def _record(sequence):
    tag = (1 << 24) | (1 << 16)
    body = struct.pack("<7I", 0x46494C47, tag, sequence, 0, 0, 0, 0)
    return body + struct.pack("<I", zlib.crc32(body))


def _flash(record_count=2, first_sequence=0):
    result = bytearray(b"\xff" * FLASH_BYTES)
    result[: len(APPLICATION)] = APPLICATION
    for index in range(record_count):
        start = JOURNAL_OFFSET + index * RECORD_BYTES
        result[start : start + RECORD_BYTES] = _record(index + first_sequence)
    return bytes(result)


def _inputs(tmp_path, flash):
    first = tmp_path / "first.bin"
    second = tmp_path / "second.bin"
    application = tmp_path / "application.bin"
    first.write_bytes(flash)
    second.write_bytes(flash)
    application.write_bytes(APPLICATION)
    return first, second, application


def test_archives_and_rechecks_full_flash_and_separate_journal(tmp_path):
    first, second, application = _inputs(tmp_path, _flash())
    destination = tmp_path / "epoch-0"
    created = create_archive(first, second, application, destination)
    verified = verify_archive(destination, created["archive_id"])
    assert verified == created
    assert verified["journal"]["used"] == 2
    assert verified["journal"]["free"] == 2046
    assert (destination / "journal.bin").read_bytes() == _flash()[JOURNAL_OFFSET:]
    with pytest.raises(FileExistsError):
        create_archive(first, second, application, destination)


def test_rejects_differing_reads_and_corrupt_records(tmp_path):
    first, second, application = _inputs(tmp_path, _flash())
    second.write_bytes(_flash(3))
    with pytest.raises(ValueError, match="readbacks differ"):
        create_archive(first, second, application, tmp_path / "bad")
    damaged = bytearray(_flash())
    damaged[JOURNAL_OFFSET + 20] ^= 1
    first.write_bytes(damaged)
    second.write_bytes(damaged)
    with pytest.raises(ValueError, match="CRC"):
        create_archive(first, second, application, tmp_path / "bad")


def test_rejects_nonzero_start_and_changed_previous_prefix(tmp_path):
    first, second, application = _inputs(tmp_path, _flash(first_sequence=1))
    with pytest.raises(ValueError, match="nonzero starting"):
        create_archive(first, second, application, tmp_path / "bad")
    first.write_bytes(_flash(3))
    second.write_bytes(_flash(3))
    previous = tmp_path / "previous.bin"
    prior = bytearray(_flash(2))
    prior[JOURNAL_OFFSET + 1 * RECORD_BYTES + 20] ^= 1
    previous.write_bytes(prior)
    with pytest.raises(ValueError, match="CRC"):
        create_archive(first, second, application, tmp_path / "bad", previous=previous)
    previous.write_bytes(_flash(4))
    with pytest.raises(ValueError, match="record count decreased"):
        create_archive(first, second, application, tmp_path / "bad", previous=previous)


def test_detects_archive_tampering(tmp_path):
    first, second, application = _inputs(tmp_path, _flash())
    archive = tmp_path / "epoch-0"
    manifest = create_archive(first, second, application, archive)
    full_flash = bytearray((archive / "full-flash.bin").read_bytes())
    full_flash[2000] ^= 1
    (archive / "full-flash.bin").write_bytes(full_flash)
    with pytest.raises(ValueError, match="manifest mismatch"):
        verify_archive(archive, manifest["archive_id"])


def test_fresh_live_comparison_and_exact_mirror(tmp_path):
    first, second, application = _inputs(tmp_path, _flash())
    archive = tmp_path / "epoch-0"
    created = create_archive(first, second, application, archive)
    assert compare_live_readback(archive, first, created["archive_id"]) == created
    first.write_bytes(_flash(3))
    with pytest.raises(ValueError, match="acquire a new archive"):
        compare_live_readback(archive, first, created["archive_id"])
    mirror = tmp_path / "mirror"
    shutil.copytree(archive, mirror)
    result = verify_mirror(archive, mirror, created["archive_id"])
    assert result["copies_equal"]
    assert not result["different_filesystems"]
    (mirror / "journal.bin").write_bytes(b"corrupt")
    with pytest.raises(ValueError, match="separate journal copy"):
        verify_mirror(archive, mirror, created["archive_id"])


def test_links_successive_epochs_without_inheriting_old_sequence(tmp_path):
    first, second, application = _inputs(tmp_path, _flash(3))
    archive_zero = tmp_path / "epoch-0"
    created_zero = create_archive(first, second, application, archive_zero)
    first.write_bytes(_flash(1))
    second.write_bytes(_flash(1))
    archive_one = tmp_path / "epoch-1"
    created_one = create_archive(
        first,
        second,
        application,
        archive_one,
        epoch=1,
        parent_manifest=archive_zero / "manifest.json",
    )
    assert created_one["parent"]["archive_id"] == created_zero["archive_id"]
    assert created_one["journal"]["last_sequence"] == 0
    with pytest.raises(ValueError, match="previous epoch"):
        create_archive(
            first,
            second,
            application,
            tmp_path / "epoch-3",
            epoch=3,
            parent_manifest=archive_zero / "manifest.json",
        )
    altered = json.loads((archive_zero / "manifest.json").read_text())
    altered["journal"]["used"] = 999
    (archive_zero / "manifest.json").write_text(json.dumps(altered))
    with pytest.raises(ValueError, match="manifest mismatch"):
        create_archive(
            first,
            second,
            application,
            tmp_path / "epoch-2",
            epoch=1,
            parent_manifest=archive_zero / "manifest.json",
        )
