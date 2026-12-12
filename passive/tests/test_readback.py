"""Exercise the review checks without a device or a physical measurement claim."""

import hashlib
import struct
import zlib

import pytest

from observation_report import InvalidRecording
from review_readback import check_flash, check_restart


def mailbox(boot: int, code: int = 1024, step: int = 10, state: int = 1) -> bytes:
    body = struct.pack("<4sIHH", b"PAD1", boot, 16, state)
    body += b"".join(struct.pack("<HHI", i, code, step * i) for i in range(16))
    payload = body + struct.pack("<I", zlib.crc32(body))
    return struct.pack("<III", len(payload), boot, boot ^ 0xFFFFFFFF) + payload.ljust(528, b"\x00")


@pytest.mark.parametrize(("first", "second"), [(1, 2), (0xFFFFFFFF, 1)])
def test_stable_restarts(first: int, second: int) -> None:
    a, b = mailbox(first), mailbox(second)
    assert check_restart((a, a), (b, b)) == (a[12:156], b[12:156])


@pytest.mark.parametrize(
    "bad",
    [
        mailbox(1),
        mailbox(3),
        mailbox(2, 0),
        mailbox(2, 4095),
        mailbox(2, step=9),
        mailbox(2, state=3),
        mailbox(2)[:-1],
        bytes(4) + mailbox(2)[4:],
        mailbox(2)[:-1] + b"\x01",
        mailbox(2)[:8] + bytes(4) + mailbox(2)[12:],
        mailbox(2)[:12] + mailbox(3)[12:],
        mailbox(2)[:150] + b"\xff" + mailbox(2)[151:],
    ],
    ids=[
        "reused",
        "skipped",
        "zero",
        "maximum",
        "timing",
        "interrupted",
        "truncated",
        "unpublished",
        "padding",
        "inverse",
        "different-boot",
        "crc",
    ],
)
def test_stale_or_invalid(bad: bytes) -> None:
    old = mailbox(1)
    with pytest.raises(InvalidRecording):
        check_restart((old, old), (bad, bad))


def test_unstable_read() -> None:
    old, new = mailbox(1), mailbox(2)
    with pytest.raises(InvalidRecording, match="unstable"):
        check_restart((old, old), (new, mailbox(2, 1025)))


def test_application_and_journal() -> None:
    previous = bytes(52872)
    image = b"Q" * 1000
    application = image + previous[len(image) :]
    journal = bytes(65536)
    expected = hashlib.sha256(journal).hexdigest()
    check_flash(
        image=image,
        application=application,
        previous=previous,
        journal=journal,
        journal_before=expected,
    )
    for data, retained in (
        (previous, journal),
        (application[:-1], journal),
        (application[:-1] + b"!", journal),
        (application, journal[:-1]),
        (application, b"!" + journal[1:]),
    ):
        with pytest.raises(ValueError):
            check_flash(
                image=image,
                application=data,
                previous=previous,
                journal=retained,
                journal_before=expected,
            )
