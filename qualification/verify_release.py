#!/usr/bin/env python3
"""Verify the archived V7.8 images, physical reports, and flash journal."""

from __future__ import annotations

import hashlib
import json
import struct
import zlib
from pathlib import Path
from typing import Any, cast

ROOT = Path(__file__).resolve().parents[1]
RESULTS = ROOT / "qualification/results"
RELEASE = ROOT / "releases/v7.8"
SLOT_BYTES = 32
JOURNAL_BYTES = 65536
MAGIC = 0x46494C47
BOARD_SHA256 = "79b1adaf996323972bace94b32a9b832e8508b4b62263682e997b272ae6fad31"
PICO_SHA256 = "10c764df5e54970ce0dff011371c3bbc9f490d8bc04d1ad50185734adc7b75c9"
FINAL_SHA256 = "771ef8cd878872972dbaedf22e00ba45b90b34238fb349e4fb93bda031b8ade3"


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def report(name: str) -> dict[str, Any]:
    value = json.loads((RESULTS / name).read_text(encoding="utf-8"))
    require(isinstance(value, dict) and value.get("passed") is True, name)
    return cast(dict[str, Any], value)


def journal(name: str, expected_records: int) -> bytes:
    raw = (RESULTS / name).read_bytes()
    require(len(raw) == JOURNAL_BYTES, f"{name}: wrong flash region size")
    erased = False
    used = 0
    for offset in range(0, JOURNAL_BYTES, SLOT_BYTES):
        slot = raw[offset : offset + SLOT_BYTES]
        if slot == b"\xff" * SLOT_BYTES:
            erased = True
            continue
        require(not erased, f"{name}: programmed record after erased gap")
        magic, tag, sequence, _, _, _, _, checksum = struct.unpack("<8I", slot)
        require(magic == MAGIC, f"{name}: bad record magic at {used}")
        require(zlib.crc32(slot[:28]) == checksum, f"{name}: bad CRC at {used}")
        require(tag >> 24 == 1, f"{name}: bad record version at {used}")
        require(
            (tag >> 16) & 0xFF in (1, 2, 3, 4, 5, 6), f"{name}: bad event at {used}"
        )
        require(sequence == used, f"{name}: sequence gap at {used}")
        used += 1
    require(
        used == expected_records, f"{name}: expected {expected_records}, got {used}"
    )
    return raw


def main() -> None:
    image = (RELEASE / "board-a-v7.8.bin").read_bytes()
    readback = (RESULTS / "v78-board-a-image-readback-exact.bin").read_bytes()
    pico = (RELEASE / "pico2-v7.8-measure.uf2").read_bytes()
    require(len(image) == 52872, "wrong Board A image length")
    require(
        image == readback and sha256(image) == BOARD_SHA256,
        "Board A image differs from independent ST-LINK readback",
    )
    require(sha256(pico) == PICO_SHA256, "Pico 2 measurement image changed")

    prior = journal("v77-board-a-journal-final.bin", 788)
    sweeps = journal("v78-board-a-journal-final.bin", 824)
    final = journal("v78-board-a-journal-qualified-final.bin", 834)
    require(
        sweeps[: 788 * SLOT_BYTES] == prior[: 788 * SLOT_BYTES],
        "V7.8 sweep overwrote earlier records",
    )
    require(
        final[: 824 * SLOT_BYTES] == sweeps[: 824 * SLOT_BYTES],
        "V7.8 edge probes overwrote earlier records",
    )
    require(sha256(final) == FINAL_SHA256, "final journal hash changed")

    found = report("v78-sweep-found-physical.json")
    exhausted = report("v78-sweep-exhausted-physical.json")
    require(
        found["end"]["first_seq"] == 788
        and found["end"]["terminal_seq"] == 802
        and found["end"]["attempted"] == 1,
        "found sweep result changed",
    )
    require(
        exhausted["end"]["first_seq"] == 803
        and exhausted["end"]["terminal_seq"] == 823
        and exhausted["end"]["attempted"] == 2,
        "exhausted sweep result changed",
    )
    for direction, observed in (("up", 73580), ("down", -73884)):
        capture = report(f"v78-train-edge-{direction}-probe.json")
        require(
            capture["observed_shift_ps"] == observed,
            f"{direction} high-time shift changed",
        )
        for key in ("source_capture", "line_capture", "dual_capture"):
            sample = capture[key]
            require(
                sample["n"] >= 67000
                and all(
                    sample[field] == 0 for field in ("miss", "extra", "ovf", "gaps")
                ),
                f"{direction} {key} has missing/extra/overrun edges",
            )

    verified = report("v78-board-a-journal-qualified-verified.json")
    require(
        verified["sha256"] == FINAL_SHA256
        and verified["used"] == 834
        and verified["free"] == 1214,
        "independent journal summary changed",
    )
    safe = report("v78-final-safe-readback.json")
    board_a = safe["board_a"]
    require(
        all(
            board_a[key] == expected
            for key, expected in (
                ("armed", 0),
                ("out", 0),
                ("dac_on", 0),
                ("flt", 0),
                ("pa9", 1),
                ("pa10", 1),
            )
        ),
        "Board A was not passive",
    )
    require(
        safe["board_b"]["out"] == "Z" and safe["board_b"]["source_lease_active"] == 0,
        "Board B was not passive",
    )
    print(
        "V7.8 release verified: exact image readback, 834 CRC-valid journal "
        "records, two sweeps, two high-resolution probes, safe final state"
    )


if __name__ == "__main__":
    main()
