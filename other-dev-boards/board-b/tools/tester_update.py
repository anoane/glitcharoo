"""Update the second WeAct STM32G474CEU6 through the native Pico 2 bridge.

Build the Board B application with ``make -C firmware`` before running this
tool. The Pico development profile exposes a typed, Board B only loader
session. It verifies the old application or resident loader before allowing
an update and verifies the exact new application after GO.
"""

import argparse
import hashlib
import os
import struct
import sys
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
APP_IMAGE = os.path.join(
    HERE, "..", "firmware", "build", "weact_stm32g474ceu6_target_sim_dev-app.bin"
)
MARK = 0x32545354
CHUNK = 48
APP_BASE = 0x08002000
APP_MAX = 0x0003C000
EXPECTED_SHA256 = "1ca0cbda4cfdc456d4830a7f0813a5f99a06449b050749ab9163f231437443ab"
PICO_VID = 0x2E8A
PICO_PID = 0x000A
PICO_SERIAL = "B182FB16D12053F4"
EXPECTED = {
    "kind": "OK",
    "fw": "tester",
    "ver": 3,
    "ext": "weact_stm32g474ceu6_target_sim_dev",
    "profile": "dual_mode",
    "acq": 1,
    "baud": 921600,
}


def validate_image(img):
    """Check the same header, vectors and CRC that the resident loader checks."""
    if len(img) < 0x208 or len(img) > APP_MAX - 8 or len(img) % 8:
        return False
    stack, reset = struct.unpack_from("<II", img)
    n, mark = struct.unpack_from("<II", img, 0x20)
    return (
        0x20000100 <= stack <= 0x20020000
        and stack % 4 == 0
        and APP_BASE <= reset < APP_BASE + n
        and reset & 1 == 1
        and mark == MARK
        and n >= 0x200
        and n + 8 == len(img)
        and n % 8 == 0
        and zlib.crc32(img[:n]) & 0xFFFFFFFF == struct.unpack_from("<I", img, n)[0]
        and img[n + 4 :] == b"\xff" * 4
    )


def validate_reviewed_image(img, expected_sha256=EXPECTED_SHA256):
    if not validate_image(img):
        raise ValueError("invalid resident-loader application image")
    actual = hashlib.sha256(img).hexdigest()
    if actual != expected_sha256:
        raise ValueError(
            "image SHA-256 does not match the reviewed Board B build: " + actual
        )


def require_pico_port(port):
    """Require the identified Pico 2 before opening any USB serial device."""
    import serial.tools.list_ports

    for candidate in serial.tools.list_ports.comports():
        if candidate.device == port:
            if (
                candidate.vid == PICO_VID
                and candidate.pid == PICO_PID
                and candidate.serial_number == PICO_SERIAL
            ):
                return
            raise ValueError("port is not the identified Pico 2: " + port)
    raise ValueError("identified Pico 2 port is unavailable: " + port)


def uart_reply(client, session, op, timeout_s=3.0, expected_device="B", **params):
    """Request a typed operation and require one valid, successful UART reply."""
    if PROJECT not in sys.path:
        sys.path.insert(0, PROJECT)
    from board_a_host import protocol

    previous_timeout = client.timeout_s
    try:
        client.timeout_s = timeout_s
        reply = client.request(session, op, **params)
    finally:
        client.timeout_s = previous_timeout
    if reply.get("device") != expected_device:
        raise RuntimeError("unexpected UART device for " + op + ": " + str(reply))
    fields = protocol.uart_line(protocol.unwrap_uart(reply))
    if fields.get("kind") != "OK":
        raise RuntimeError("Board B rejected " + op + ": " + str(fields))
    return fields


def verify_running(fields):
    """Require every version and profile token after the new image starts."""
    if any(fields.get(key) != value for key, value in EXPECTED.items()):
        raise RuntimeError("wrong Board B application after GO: " + str(fields))


def verify_board_a_safe(fields):
    required = {
        "armed": 0,
        "out": 0,
        "flt": 0,
        "pa9": 1,
        "prot_state": 1,
        "unwired": 0,
        "dac_on": 0,
    }
    if any(fields.get(key) != value for key, value in required.items()):
        raise RuntimeError("Board A is not in its safe off state: " + str(fields))


def verify_board_b_safe(fields):
    required = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "watch": 0,
        "smod": 0,
        "drive": 0,
        "passive": 1,
        "acq_busy": 0,
        "source_lease_active": 0,
    }
    if any(fields.get(key) != value for key, value in required.items()):
        raise RuntimeError("Board B sources or capture are active: " + str(fields))


def update(client, image, report=print, expected_sha256=EXPECTED_SHA256):
    """Erase, write, read back and start a loader application on Board B."""
    validate_reviewed_image(image, expected_sha256)
    client.discover()
    board_a_session, _ = client.open("A")
    session, _ = client.open_loader_b()
    last_a_check = 0.0

    def refresh_a(force=False):
        nonlocal board_a_session, last_a_check
        if not force and time.monotonic() - last_a_check < 0.25:
            return
        try:
            client.request(board_a_session, "keepalive")
            fields = uart_reply(
                client, board_a_session, "query", expected_device="A", query="status"
            )
        except ValueError as error:
            if "unknown_session" not in str(
                error
            ) and "session_lease_expired" not in str(error):
                raise
            try:
                client.close_session("A")
            except (OSError, ValueError, TimeoutError):
                pass
            board_a_session, _ = client.open("A")
            client.request(board_a_session, "keepalive")
            fields = uart_reply(
                client, board_a_session, "query", expected_device="A", query="status"
            )
        verify_board_a_safe(fields)
        last_a_check = time.monotonic()

    identity = uart_reply(client, session, "b_loader_identity")
    if identity.get("fw") == "tester":
        verify_board_b_safe(uart_reply(client, session, "query", query="status"))
    refresh_a(force=True)
    if identity.get("fw") == "tester":
        identity = uart_reply(client, session, "b_loader_enter", timeout_s=5.0)
    if identity.get("fw") != "tboot" or identity.get("ver") != 1:
        raise RuntimeError("Board B resident loader identity missing: " + str(identity))
    report("loader:", identity)
    refresh_a(force=True)
    erased = uart_reply(
        client, session, "b_loader_erase", timeout_s=20.0, size=len(image)
    )
    if "pages" not in erased:
        raise RuntimeError("Board B loader did not acknowledge erase")
    refresh_a(force=True)
    start = time.monotonic()
    for offset in range(0, len(image), CHUNK):
        refresh_a()
        part = image[offset : offset + CHUNK]
        ack = uart_reply(
            client,
            session,
            "b_loader_write",
            timeout_s=3.0,
            offset=offset,
            data=part.hex().upper(),
        )
        if ack.get("n") != len(part):
            raise RuntimeError("Board B loader write mismatch at " + str(offset))
        if offset % (CHUNK * 32) == 0:
            report("written", offset, "of", len(image), "bytes")
    want = zlib.crc32(image) & 0xFFFFFFFF
    refresh_a(force=True)
    checked = uart_reply(
        client, session, "b_loader_crc", timeout_s=10.0, size=len(image), crc=want
    )
    if checked.get("crc") != want:
        raise RuntimeError("Board B loader readback CRC mismatch: " + str(checked))
    report("verified", len(image), "bytes in", round(time.monotonic() - start, 1), "s")
    refresh_a(force=True)
    running = uart_reply(client, session, "b_loader_go", timeout_s=5.0)
    verify_running(running)
    second = uart_reply(client, session, "b_loader_identity")
    verify_running(second)
    report("running:", second)
    return second


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Pico 2 USB CDC port")
    parser.add_argument("image", nargs="?", default=APP_IMAGE)
    parser.add_argument(
        "--info", action="store_true", help="read Board B identity only"
    )
    args = parser.parse_args(argv)
    try:
        require_pico_port(args.port)
    except ValueError as error:
        raise SystemExit(str(error)) from error
    if not args.info:
        with open(args.image, "rb") as stream:
            image = stream.read()
        try:
            validate_reviewed_image(image)
        except ValueError as error:
            raise SystemExit(str(error) + ": " + args.image) from error
    sys.path.insert(0, PROJECT)
    from board_a_host.live import Client

    client = Client(args.port, timeout_s=5.0)
    try:
        if args.info:
            client.discover()
            session, _ = client.open_loader_b()
            print(uart_reply(client, session, "b_loader_identity"), flush=True)
        else:
            update(client, image)
    finally:
        client.close()


if __name__ == "__main__":
    main()
