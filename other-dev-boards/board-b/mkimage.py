#!/usr/bin/env python3
"""Makes the two files of the second WeAct from the linker's output.

mkimage.py build/tboot.bin build/tester_app_raw.bin OUT_DIR

OUT_DIR/tester_app.bin   the tester program as the resident loader wants it: padded to a multiple of 8 bytes,
                         its length at offset 0x20 and the mark "TST2" at 0x24 (two unused vector slots),
                         then the CRC-32 of all that and four bytes 0xFF. Sent over the serial link by
                         tools/tester_update.py.
OUT_DIR/tester.bin       loader (8 KB) + that file: the whole flash image from 0x08000000, for the ST-LINK
                         or USB DFU.
"""

import os
import struct
import sys
import zlib

BOOT_SIZE, MARK = 0x2000, 0x32545354


def app_image(raw):
    app = bytearray(raw)
    while len(app) % 8:
        app.append(0xFF)
    if struct.unpack_from("<II", app, 0x20) != (0, 0):
        raise ValueError("vector slots 8 and 9 are not free")
    struct.pack_into("<II", app, 0x20, len(app), MARK)
    return (
        bytes(app)
        + struct.pack("<I", zlib.crc32(bytes(app)) & 0xFFFFFFFF)
        + b"\xff" * 4
    )


def main():
    with open(sys.argv[1], "rb") as boot_stream, open(sys.argv[2], "rb") as raw_stream:
        boot, raw = boot_stream.read(), raw_stream.read()
    out = sys.argv[3]
    if len(boot) > BOOT_SIZE:
        raise ValueError(f"loader is {len(boot)} bytes, more than {BOOT_SIZE}")
    img = app_image(raw)
    with open(os.path.join(out, "tester_app.bin"), "wb") as app_stream:
        app_stream.write(img)
    with open(os.path.join(out, "tester.bin"), "wb") as full_stream:
        full_stream.write(boot + b"\xff" * (BOOT_SIZE - len(boot)) + img)
    print(
        f"loader {len(boot)} bytes, tester program {len(img)} bytes with header and CRC"
    )


if __name__ == "__main__":
    main()
