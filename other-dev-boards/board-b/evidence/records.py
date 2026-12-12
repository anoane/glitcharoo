"""Persistent evidence packages: atomic directory publication and SHA-256 integrity checks."""

from __future__ import annotations

import hashlib
import json
import os
import shutil
import tempfile
from datetime import datetime, timezone
from pathlib import Path


def digest_file(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for b in iter(lambda: f.read(1024 * 1024), b""):
            h.update(b)
    return h.hexdigest()


def write_json(path, value):
    with Path(path).open("w", encoding="utf-8") as f:
        json.dump(value, f, indent=2, sort_keys=True, allow_nan=False)
        f.write("\n")
        f.flush()
        os.fsync(f.fileno())


def progress(work, event):
    with (work / "progress.jsonl").open("a", encoding="utf-8") as f:
        f.write(
            json.dumps({"utc": datetime.now(timezone.utc).isoformat(), "event": event})
            + "\n"
        )
        f.flush()
        os.fsync(f.fileno())


def publish(destination, inputs, build):
    destination = Path(destination).absolute()
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        raise ValueError("output already exists; use a new session directory")
    work = Path(tempfile.mkdtemp(prefix=".v4-", dir=destination.parent))
    try:
        progress(work, "started")
        input_dir = work / "inputs"
        input_dir.mkdir()
        copied = {}
        hashes = {}
        for label, src in inputs.items():
            src = Path(src)
            if not src.is_file():
                raise ValueError(f"not an input file: {src}")
            dest = input_dir / (label + src.suffix)
            shutil.copyfile(src, dest)
            copied[label] = dest
            hashes[label] = {
                "original_name": src.name,
                "stored_path": dest.relative_to(work).as_posix(),
                "sha256": digest_file(dest),
            }
        progress(work, "input_snapshots_complete")
        start = datetime.now(timezone.utc).isoformat()
        result = build(work, copied)
        progress(work, "analysis_complete")
        write_json(
            work / "session.json",
            {
                "schema": 1,
                "started_utc": start,
                "completed_utc": datetime.now(timezone.utc).isoformat(),
                "inputs": hashes,
                "result": result,
                "hardware_actions": 0,
            },
        )
        progress(work, "report_ready")
        manifest = {
            p.relative_to(work).as_posix(): digest_file(p)
            for p in sorted(work.rglob("*"))
            if p.is_file()
        }
        write_json(work / "manifest.json", manifest)
        if destination.exists():
            raise ValueError("destination appeared during run")
        work.rename(destination)
        return result
    except BaseException:
        shutil.rmtree(work, ignore_errors=True)
        raise


def verify(directory):
    directory = Path(directory)
    expected = json.loads((directory / "manifest.json").read_text(encoding="utf-8"))
    if not isinstance(expected, dict) or not expected:
        raise ValueError("empty/invalid manifest")
    actual = {
        p.relative_to(directory).as_posix(): digest_file(p)
        for p in directory.rglob("*")
        if p.is_file()
        and p.relative_to(directory).as_posix() != "manifest.json"
        and not p.is_symlink()
    }
    changes = []
    for key in sorted(set(expected) | set(actual)):
        if key not in actual:
            changes.append(f"missing: {key}")
        elif key not in expected:
            changes.append(f"unexpected: {key}")
        elif expected[key] != actual[key]:
            changes.append(f"changed: {key}")
    for p in directory.rglob("*"):
        if p.is_symlink():
            changes.append(f"symlink: {p.relative_to(directory)}")
    return changes
