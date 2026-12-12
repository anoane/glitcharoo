#!/usr/bin/env python3
"""Verify every original ZIP entry, byte content, order and stored metadata."""

import argparse
import hashlib
import json
import zipfile
from pathlib import Path

FIELDS = (
    "date_time",
    "compress_type",
    "comment",
    "extra",
    "create_system",
    "create_version",
    "extract_version",
    "flag_bits",
    "volume",
    "internal_attr",
    "external_attr",
    "file_size",
    "CRC",
)


def verify(before, after):
    with zipfile.ZipFile(before) as old, zipfile.ZipFile(after) as new:
        a = old.infolist()
        b = new.infolist()
        missing = []
        changed = []
        metadata = []
        names = [i.filename for i in b]
        duplicates = sorted({n for n in names if names.count(n) > 1})
        for index, entry in enumerate(a):
            if index >= len(b) or b[index].filename != entry.filename:
                missing.append({"index": index, "name": entry.filename})
                continue
            now = b[index]
            if old.read(entry) != new.read(now):
                changed.append(entry.filename)
            if any(getattr(entry, k) != getattr(now, k) for k in FIELDS):
                metadata.append(entry.filename)
        crc = new.testzip()
        return {
            "baseline_archive": Path(before).name,
            "baseline_sha256": hashlib.sha256(Path(before).read_bytes()).hexdigest(),
            "baseline_entries": len(a),
            "successor_archive": Path(after).name,
            "successor_entries": len(b),
            "added_entries": len(b) - len(a),
            "preserved_entries": len(a) - len(missing) - len(changed),
            "missing_or_reordered": missing,
            "changed_content": changed,
            "changed_metadata": metadata,
            "duplicates": duplicates,
            "crc_failure": crc,
            "archive_comment_preserved": old.comment == new.comment,
            "passed": not (missing or changed or metadata or duplicates or crc)
            and old.comment == new.comment,
        }


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("baseline")
    p.add_argument("successor")
    a = p.parse_args()
    result = verify(a.baseline, a.successor)
    print(json.dumps(result, indent=2))
    raise SystemExit(0 if result["passed"] else 1)
