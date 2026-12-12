"""Validate an STM32G474 Board A flash readback and its append-only journal."""

import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path

FLASH_BYTES = 0x80000
JOURNAL_OFFSET = 0x70000
RECORD_BYTES = 32
MAGIC = 0x46494C47
VERSION = 1
MAX_EVENT = 6
ERASED = b"\xff" * RECORD_BYTES


def sha256(data):
    """Return a lowercase content digest."""
    return hashlib.sha256(data).hexdigest()


def scan_journal(flash):
    """Require a contiguous run of valid, sequential records then erased slots."""
    journal = flash[JOURNAL_OFFSET:FLASH_BYTES]
    used = 0
    last_sequence = None
    for offset in range(0, len(journal), RECORD_BYTES):
        record = journal[offset : offset + RECORD_BYTES]
        if record == ERASED:
            if any(
                journal[other : other + RECORD_BYTES] != ERASED
                for other in range(offset + RECORD_BYTES, len(journal), RECORD_BYTES)
            ):
                raise ValueError("non-erased journal slot after first empty slot")
            break
        magic, tag, sequence = struct.unpack_from("<III", record)
        event = (tag >> 16) & 0xFF
        if magic != MAGIC or tag >> 24 != VERSION or not 1 <= event <= MAX_EVENT:
            raise ValueError("invalid journal header at slot " + str(used))
        if struct.unpack_from("<I", record, 28)[0] != zlib.crc32(record[:28]):
            raise ValueError("invalid journal CRC at slot " + str(used))
        if used == 0 and sequence != 0:
            raise ValueError("nonzero starting journal sequence")
        if last_sequence is not None and sequence != last_sequence + 1:
            raise ValueError("nonsequential journal record at slot " + str(used))
        used += 1
        last_sequence = sequence
    return {
        "used": used,
        "free": len(journal) // RECORD_BYTES - used,
        "last_sequence": last_sequence,
    }


def validate(readback, application, previous, exact_journal):
    """Check exact image bytes and preserved journal records."""
    flash = readback.read_bytes()
    image = application.read_bytes()
    if len(flash) != FLASH_BYTES:
        raise ValueError("readback is not a full 512 KiB flash image")
    if not image or len(image) > JOURNAL_OFFSET:
        raise ValueError("application image has invalid size")
    if flash[: len(image)] != image:
        raise ValueError("application prefix differs from reviewed binary")
    journal = scan_journal(flash)
    result = {
        "readback": str(readback),
        "readback_sha256": sha256(flash),
        "application": str(application),
        "application_bytes": len(image),
        "application_sha256": sha256(image),
        "journal": journal,
    }
    if previous is not None:
        earlier = previous.read_bytes()
        if len(earlier) != FLASH_BYTES:
            raise ValueError("previous readback is not a full flash image")
        earlier_journal = scan_journal(earlier)
        occupied = earlier_journal["used"] * RECORD_BYTES
        if (
            flash[JOURNAL_OFFSET : JOURNAL_OFFSET + occupied]
            != earlier[JOURNAL_OFFSET : JOURNAL_OFFSET + occupied]
        ):
            raise ValueError("previously occupied journal prefix changed")
        if exact_journal and flash[JOURNAL_OFFSET:] != earlier[JOURNAL_OFFSET:]:
            raise ValueError("journal changed during application update")
        result["previous"] = str(previous)
        result["previous_journal_used"] = earlier_journal["used"]
        result["exact_journal_preserved"] = bool(exact_journal)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("readback", type=Path)
    parser.add_argument("application", type=Path)
    parser.add_argument("--previous", type=Path)
    parser.add_argument("--exact-journal", action="store_true")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.exact_journal and args.previous is None:
        parser.error("--exact-journal requires --previous")
    report = validate(
        args.readback, args.application, args.previous, args.exact_journal
    )
    rendered = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.output is not None:
        if args.output.exists():
            parser.error("output already exists: " + str(args.output))
        args.output.write_text(rendered)
    print(rendered, end="")


if __name__ == "__main__":
    main()
