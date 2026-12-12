#!/usr/bin/env python3
"""Static UF2/BIN/ELF consistency. This does not certify boot or physical USB/UART."""

import argparse
import hashlib
import json
import pathlib
import struct

IMAGE_NAMES = (
    (
        "pico_v61",
        "pico_v61_connected_legacy_a",
        "pico_v61_connected_a",
        "pico_v61_connected_dual",
    )
    + tuple(f"pico_v61_connected_v{version}_dual" for version in range(62, 75))
    + (
        "pico_v61_connected_v74_measure_dual",
        "pico_v61_connected_v75_measure_dual",
        "pico_v61_connected_v76_measure_dual",
        "pico_v61_connected_v77_measure_dual",
        "pico_v61_connected_v78_measure_dual",
        "pico_weact_stm32g474ceu6_fi_dev_dual",
    )
)


def verify(directory, name="pico_v61"):
    if name not in IMAGE_NAMES:
        raise ValueError("unknown image name")
    root = pathlib.Path(directory)
    raw = (root / (name + ".uf2")).read_bytes()
    binary = (root / (name + ".bin")).read_bytes()
    elf = (root / (name + ".elf")).read_bytes()
    if not raw or len(raw) % 512:
        raise ValueError("UF2 block alignment")
    if elf[:4] != b"\x7fELF" or elf[4:6] != bytes([1, 1]):
        raise ValueError("Expected ELF32 little endian")
    if struct.unpack_from("<H", elf, 18)[0] != 40:
        raise ValueError("ELF is not ARM")
    image = bytearray(len(binary))
    seen = bytearray(len(binary))
    families: set[int] = set()
    groups: dict[tuple[int, int, int], set[int]] = {}
    for i in range(0, len(raw), 512):
        block = raw[i : i + 512]
        magic0, magic1, flags, address, count, number, total, family = (
            struct.unpack_from("<8I", block)
        )
        if (magic0, magic1, struct.unpack_from("<I", block, 508)[0]) != (
            0x0A324655,
            0x9E5D5157,
            0x0AB16F30,
        ):
            raise ValueError("UF2 magic")
        if not flags & 0x2000 or count > 476 or number >= total:
            raise ValueError("UF2 metadata")
        families.add(family)
        group = groups.setdefault((flags, family, total), set())
        if number in group:
            raise ValueError("Duplicate UF2 block sequence")
        group.add(number)
        for j, value in enumerate(block[32 : 32 + count]):
            at = address + j - 0x10000000
            if 0 <= at < len(binary):
                if seen[at] and image[at] != value:
                    raise ValueError("Conflicting UF2 payload")
                seen[at] = 1
                image[at] = value
    if not all(seen) or image != binary:
        raise ValueError("UF2 does not reproduce binary payload")
    for (flags, _, total), indices in groups.items():
        # Picotool prepends an RP2350 compatibility/extension block whose
        # family count intentionally differs from the payload group.
        if not flags & 0x8000 and indices != set(range(total)):
            raise ValueError("UF2 incomplete block group")
    return {
        "classification": "static-file-validation",
        "physical_validation": False,
        "elf_machine": "ARM",
        "uf2_blocks": len(raw) // 512,
        "uf2_family_ids": [hex(v) for v in sorted(families)],
        "binary_payload_equal": True,
        "auxiliary_extension_blocks": sum(
            len(v) for (flags, _, _), v in groups.items() if flags & 0x8000
        ),
        "files": {
            p.name: {
                "bytes": p.stat().st_size,
                "sha256": hashlib.sha256(p.read_bytes()).hexdigest(),
            }
            for p in (
                root / (name + ".uf2"),
                root / (name + ".elf"),
                root / (name + ".bin"),
            )
        },
    }


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("directory")
    p.add_argument(
        "--name",
        choices=IMAGE_NAMES,
        default="pico_v61",
    )
    a = p.parse_args()
    print(json.dumps(verify(a.directory, a.name), indent=2))
