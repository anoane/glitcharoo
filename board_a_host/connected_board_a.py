"""Read-only V6.1 host profile for the wired V4.3 Board A.

The legacy Pico forwards ``D`` commands to the V3 HRTIM firmware. This profile
changes only the Pico's D UART baud and sends exact diagnostic commands to A.
It does not configure output, arm A, or interpret a standalone DAC profile.
"""

from __future__ import annotations

from typing import Protocol


class CommandLink(Protocol):
    """The small part of the legacy Pico command link used by this profile."""

    def cmd(self, dev: str, line: str, timeout: float = 1.0) -> str:
        """Send one line to the specified Pico device."""


_A_QUERIES = frozenset(
    {"ID?", "ST?", "INFO?", "CRC?", "TEMP?", "CNT?", "EVT?", "PINS?", "SELFTEST"}
)


def _fields(reply: str) -> dict[str, str]:
    """Parse one strict OK key/value reply without accepting duplicate fields."""
    if not isinstance(reply, str):
        raise TypeError("non-text device reply")
    words = reply.split()
    if not words or words[0] != "OK":
        raise ValueError("device did not return OK: " + reply[:80])
    values: dict[str, str] = {}
    for word in words[1:]:
        key, separator, value = word.partition("=")
        if not separator or not key or key in values:
            raise ValueError("malformed or duplicate device field")
        values[key] = value
    return values


class ConnectedBoardA:
    """Diagnostic-only access to V3 ``dutbus`` on the connected V4.3 board.

    ``qualified=True`` is an explicit operator assertion about the physical
    fixture. It does not measure electrical isolation. Construct this object
    only after the bench has separately passed its physical checks.
    """

    def __init__(self, link: CommandLink, *, qualified: bool = False) -> None:
        if qualified is not True:
            raise ValueError("connected Board A fixture qualification required")
        self._link = link
        pico = _fields(link.cmd("P", "ID?"))
        if pico.get("fw") != "pico" or pico.get("ver") != "2":
            raise ValueError("legacy Pico bridge identity not verified")
        baud = _fields(link.cmd("P", "BAUD D 921600"))
        if baud.get("dev") != "D" or baud.get("baud") != "921600":
            raise ValueError("Pico D UART baud change not confirmed")
        pico = _fields(link.cmd("P", "ID?"))
        if (
            pico.get("fw") != "pico"
            or pico.get("ver") != "2"
            or pico.get("baud_d") != "921600"
        ):
            raise ValueError("Pico D UART baud readback not confirmed")
        identity = _fields(link.cmd("D", "ID?"))
        if (
            identity.get("fw") != "dutbus"
            or identity.get("ver") != "3"
            or identity.get("baud") != "921600"
        ):
            raise ValueError("connected V3 Board A identity not verified")
        self._identity = identity

    def identity(self) -> dict[str, str]:
        """Return the verified Board A identity without sending another line."""
        return dict(self._identity)

    def query(self, command: str) -> dict[str, str]:
        """Send one exact V3 diagnostic query; reject every output command."""
        if command not in _A_QUERIES:
            raise ValueError("command is outside connected Board A read-only profile")
        return _fields(self._link.cmd("D", command))

    def status(self) -> dict[str, str]:
        """Read the V3 ``ST?`` response."""
        reply = self.query("ST?")
        if not {"armed", "out", "flt", "cause", "pa9", "pa10"} <= reply.keys():
            raise ValueError("incomplete connected Board A status")
        return reply

    def capabilities(self) -> dict[str, str]:
        """Read V3 ``INFO?``; V3 has no ``CAPS?`` command."""
        reply = self.query("INFO?")
        if (
            reply.get("fw") != "dutbus"
            or reply.get("ver") != "3"
            or "feat" not in reply
        ):
            raise ValueError("incomplete connected Board A information")
        return reply

    def health(self) -> dict[str, str]:
        """Read V3 ``SELFTEST``; V3 has no ``HEALTH?`` command."""
        reply = self.query("SELFTEST")
        if not {"pass", "fails", "dll"} <= reply.keys():
            raise ValueError("incomplete connected Board A self-test")
        return reply

    def verify_v61_extension(self) -> dict[str, dict[str, str]]:
        """Read back the exact connected V6.1 marker and output unit.

        This is a diagnostic gate only; it never sends a configuration or run
        command, and it does not establish physical switch isolation.
        """
        identity = self.query("ID?")
        if (
            identity.get("fw") != "dutbus"
            or identity.get("ver") != "3"
            or identity.get("baud") != "921600"
            or identity.get("ext") != "connected_a_v61"
            or identity.get("profile") != "connected_hrtim"
        ):
            raise ValueError("connected V6.1 Board A extension not verified")
        caps = _fields(self._link.cmd("D", "CAPS?"))
        if caps.get("output_unit") != "duty_code_12bit":
            raise ValueError("connected V6.1 HRTIM output unit not verified")
        return {"identity": identity, "capabilities": caps}
