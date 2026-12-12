"""Create and verify a lossless Board A flash-journal archive.

Run with ``python -m qualification.archive_board_a_journal`` from the project
root. This tool never connects to a probe or erases flash. Both inputs must be
full flash readbacks acquired while the STM32G474 is halted at the same state.
"""

import argparse
import hashlib
import json
import os
import shutil
import tempfile
from pathlib import Path

from qualification.validate_board_a_flash import (
    FLASH_BYTES,
    JOURNAL_OFFSET,
    RECORD_BYTES,
    scan_journal,
)

SCHEMA = 1
JOURNAL_BYTES = FLASH_BYTES - JOURNAL_OFFSET
ARCHIVE_FILES = ("full-flash.bin", "application.bin", "journal.bin")


def _digest(data):
    return hashlib.sha256(data).hexdigest()


def _json_bytes(value):
    return (json.dumps(value, indent=2, sort_keys=True) + "\n").encode("utf-8")


def _journal_summary(full_flash):
    if len(full_flash) != FLASH_BYTES:
        raise ValueError("Board A readback must contain exactly 512 KiB")
    journal = scan_journal(full_flash)
    occupied = journal["used"] * RECORD_BYTES
    return {
        "used": journal["used"],
        "free": journal["free"],
        "first_sequence": 0 if occupied else None,
        "last_sequence": journal["last_sequence"],
        "occupied_bytes": occupied,
        "occupied_sha256": _digest(
            full_flash[JOURNAL_OFFSET : JOURNAL_OFFSET + occupied]
        ),
        "region_sha256": _digest(full_flash[JOURNAL_OFFSET:]),
    }


def _inspect(full_flash, application):
    if len(full_flash) != FLASH_BYTES:
        raise ValueError("Board A readback must contain exactly 512 KiB")
    if not application or len(application) > JOURNAL_OFFSET:
        raise ValueError("Board A application has an invalid length")
    if full_flash[: len(application)] != application:
        raise ValueError("application prefix differs from the reviewed image")
    return _journal_summary(full_flash)


def _read_parent(parent_manifest):
    if parent_manifest is None:
        return None
    data = parent_manifest.read_bytes()
    parsed = verify_archive(parent_manifest.parent)
    return {
        "archive_id": parsed["archive_id"],
        "epoch": parsed["epoch"],
        "manifest_sha256": _digest(data),
    }


def _archive_id(manifest):
    binding = {
        "schema": manifest["schema"],
        "epoch": manifest["epoch"],
        "full_flash_sha256": manifest["full_flash_sha256"],
        "journal": manifest["journal"],
        "parent": manifest["parent"],
    }
    return _digest(
        json.dumps(binding, sort_keys=True, separators=(",", ":")).encode("utf-8")
    )


def _manifest(first, second, application, previous, epoch, parent_manifest):
    if first.resolve() == second.resolve():
        raise ValueError("two distinct full-flash readback files are required")
    first_bytes = first.read_bytes()
    second_bytes = second.read_bytes()
    if first_bytes != second_bytes:
        raise ValueError("full-flash readbacks differ; repeat both reads while halted")
    app_bytes = application.read_bytes()
    journal = _inspect(first_bytes, app_bytes)
    if epoch < 0:
        raise ValueError("archive epoch must be nonnegative")
    parent = _read_parent(parent_manifest)
    if (epoch == 0) != (parent is None):
        raise ValueError("epoch zero has no parent; later epochs require one")
    if parent is not None and parent["epoch"] != epoch - 1:
        raise ValueError("parent archive is not the previous epoch")
    previous_sha256 = None
    if previous is not None:
        older = previous.read_bytes()
        if len(older) != FLASH_BYTES:
            raise ValueError("previous checkpoint must contain exactly 512 KiB")
        older_journal = _journal_summary(older)
        if older_journal["used"] > journal["used"]:
            raise ValueError("journal record count decreased within an epoch")
        prefix_end = JOURNAL_OFFSET + older_journal["occupied_bytes"]
        if first_bytes[JOURNAL_OFFSET:prefix_end] != older[JOURNAL_OFFSET:prefix_end]:
            raise ValueError("previously archived journal prefix changed")
        previous_sha256 = _digest(older)
    manifest = {
        "schema": SCHEMA,
        "epoch": epoch,
        "board": "HRTIM PWM-VID V4.3 / WeAct STM32G474CEU6 Long",
        "flash_bytes": FLASH_BYTES,
        "journal_address": "0x08070000",
        "journal_bytes": JOURNAL_BYTES,
        "record_bytes": RECORD_BYTES,
        "full_flash_sha256": _digest(first_bytes),
        "application_bytes": len(app_bytes),
        "application_sha256": _digest(app_bytes),
        "journal": journal,
        "parent": parent,
        "previous_checkpoint_sha256": previous_sha256,
        "readbacks": [str(first), str(second)],
    }
    manifest["archive_id"] = _archive_id(manifest)
    return manifest, first_bytes, app_bytes


def _write_durable(path, data):
    with path.open("xb") as output:
        output.write(data)
        output.flush()
        os.fsync(output.fileno())


def _sync_directory(path):
    descriptor = os.open(str(path), os.O_RDONLY)
    try:
        os.fsync(descriptor)
    finally:
        os.close(descriptor)


def create_archive(
    first,
    second,
    application,
    destination,
    previous=None,
    epoch=0,
    parent_manifest=None,
):
    """Validate two reads, then atomically publish one self-contained archive."""
    manifest, full_flash, app_bytes = _manifest(
        first, second, application, previous, epoch, parent_manifest
    )
    if not destination.parent.is_dir():
        raise ValueError("archive parent directory does not exist")
    if destination.exists():
        raise FileExistsError(str(destination))
    temporary = Path(
        tempfile.mkdtemp(prefix=".board-a-journal-", dir=str(destination.parent))
    )
    try:
        _write_durable(temporary / ARCHIVE_FILES[0], full_flash)
        _write_durable(temporary / ARCHIVE_FILES[1], app_bytes)
        _write_durable(temporary / ARCHIVE_FILES[2], full_flash[JOURNAL_OFFSET:])
        _write_durable(temporary / "manifest.json", _json_bytes(manifest))
        _sync_directory(temporary)
        verify_archive(temporary)
        if destination.exists():
            raise FileExistsError(str(destination))
        os.rename(temporary, destination)
        _sync_directory(destination.parent)
    finally:
        if temporary.exists():
            shutil.rmtree(temporary)
    return manifest


def verify_archive(directory, expected_id=None):
    """Recheck every byte and record of a self-contained archive."""
    manifest = json.loads((directory / "manifest.json").read_text(encoding="utf-8"))
    if manifest.get("schema") != SCHEMA:
        raise ValueError("unsupported journal archive schema")
    full_flash = (directory / ARCHIVE_FILES[0]).read_bytes()
    application = (directory / ARCHIVE_FILES[1]).read_bytes()
    separate_journal = (directory / ARCHIVE_FILES[2]).read_bytes()
    journal = _inspect(full_flash, application)
    if (
        len(separate_journal) != JOURNAL_BYTES
        or separate_journal != full_flash[JOURNAL_OFFSET:]
    ):
        raise ValueError("separate journal copy differs from full-flash archive")
    checks = {
        "flash_bytes": FLASH_BYTES,
        "journal_bytes": JOURNAL_BYTES,
        "record_bytes": RECORD_BYTES,
        "full_flash_sha256": _digest(full_flash),
        "application_bytes": len(application),
        "application_sha256": _digest(application),
        "journal": journal,
    }
    for key, expected in checks.items():
        if manifest.get(key) != expected:
            raise ValueError("archive manifest mismatch: " + key)
    if manifest.get("archive_id") != _archive_id(manifest):
        raise ValueError("archive identity mismatch")
    if expected_id is not None and manifest["archive_id"] != expected_id:
        raise ValueError("archive differs from externally recorded identity")
    return manifest


def compare_live_readback(directory, readback, expected_id=None):
    """Require the current halted readback to equal the retained archive."""
    manifest = verify_archive(directory, expected_id)
    live = readback.read_bytes()
    if len(live) != FLASH_BYTES or live != (directory / ARCHIVE_FILES[0]).read_bytes():
        raise ValueError("live readback differs from archive; acquire a new archive")
    return manifest


def verify_mirror(first, second, expected_id=None):
    """Check two exact archive copies and report their filesystem placement."""
    first_manifest = verify_archive(first, expected_id)
    second_manifest = verify_archive(second, expected_id)
    if first_manifest != second_manifest:
        raise ValueError("archive manifests differ")
    for name in ARCHIVE_FILES + ("manifest.json",):
        if (first / name).read_bytes() != (second / name).read_bytes():
            raise ValueError("archive copies differ: " + name)
    return {
        "archive_id": first_manifest["archive_id"],
        "copies_equal": True,
        "different_filesystems": first.stat().st_dev != second.stat().st_dev,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    create = commands.add_parser("create", help="archive two halted full-flash reads")
    create.add_argument("--readback-a", type=Path, required=True)
    create.add_argument("--readback-b", type=Path, required=True)
    create.add_argument("--application", type=Path, required=True)
    create.add_argument("--destination", type=Path, required=True)
    create.add_argument("--previous", type=Path)
    create.add_argument("--epoch", type=int, default=0)
    create.add_argument("--parent-manifest", type=Path)
    verify = commands.add_parser("verify", help="recheck an archive")
    verify.add_argument("archive", type=Path)
    verify.add_argument("--expected-id")
    compare = commands.add_parser(
        "compare-live", help="compare a fresh halted readback"
    )
    compare.add_argument("archive", type=Path)
    compare.add_argument("readback", type=Path)
    compare.add_argument("--expected-id")
    mirror = commands.add_parser("verify-mirror", help="compare two archive copies")
    mirror.add_argument("first", type=Path)
    mirror.add_argument("second", type=Path)
    mirror.add_argument("--expected-id")
    args = parser.parse_args()
    if args.command == "create":
        result = create_archive(
            args.readback_a,
            args.readback_b,
            args.application,
            args.destination,
            args.previous,
            args.epoch,
            args.parent_manifest,
        )
    elif args.command == "verify":
        result = verify_archive(args.archive, args.expected_id)
    elif args.command == "compare-live":
        result = compare_live_readback(args.archive, args.readback, args.expected_id)
    else:
        result = verify_mirror(args.first, args.second, args.expected_id)
    print(_json_bytes(result).decode("utf-8"), end="")


if __name__ == "__main__":
    main()
