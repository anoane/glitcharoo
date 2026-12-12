"""Direct USART3 control of connected Board A firmware without Pico."""

from __future__ import annotations

import argparse
import json
import time
from pathlib import Path
from typing import Any, Optional, Protocol

from . import protocol

BAUD = 921600
MAX_COMMAND = 127
MAX_REPLY = 768


class SerialPort(Protocol):
    def read(self, size: int = 1) -> bytes: ...

    def write(self, data: bytes) -> Optional[int]: ...  # noqa: UP045 -- Python 3.9

    def close(self) -> None: ...


def command_bytes(command: str) -> bytes:
    if not isinstance(command, str) or not 1 <= len(command) <= MAX_COMMAND:
        raise ValueError("command length")
    if command != command.strip() or any(
        ord(char) < 32 or ord(char) > 126 for char in command
    ):
        raise ValueError("command characters")
    return command.encode("ascii") + b"\n"


def status_safe(status: dict[str, Any]) -> bool:
    return (
        status.get("kind") == "OK"
        and status.get("armed") == 0
        and status.get("out") == 0
        and status.get("dac_on") == 0
        and status.get("flt") == 0
        and status.get("pa9") == 1
        and status.get("prot_state") == 1
        and status.get("unwired") == 0
    )


class DirectBoardA:
    def __init__(self, port: SerialPort) -> None:
        self.port = port
        self.verified = False
        self.events: list[dict[str, Any]] = []

    def close(self) -> None:
        self.port.close()

    def _readline(self, deadline: float) -> bytes:
        data = bytearray()
        while time.monotonic() < deadline:
            byte = self.port.read(1)
            if not byte:
                continue
            if len(byte) != 1:
                raise ValueError("serial read size")
            data.extend(byte)
            if len(data) > MAX_REPLY:
                raise ValueError("UART reply length")
            if byte == b"\n":
                return bytes(data)
        raise TimeoutError("Board A UART reply timeout")

    def command(self, value: str, timeout_s: float = 2.0) -> dict[str, Any]:
        if timeout_s <= 0 or timeout_s > 60:
            raise ValueError("UART timeout range")
        if not self.verified and value != "ID?":
            raise ValueError("Board A identity not verified")
        payload = command_bytes(value)
        if self.port.write(payload) != len(payload):
            raise OSError("short UART write")
        deadline = time.monotonic() + timeout_s
        while True:
            raw = self._readline(deadline)
            reply = protocol.uart_line(raw)
            reply["line"] = raw[:-1].decode("ascii")
            if reply.get("kind") in ("EVT", "E"):
                self.events.append(reply)
                continue
            if reply.get("kind") not in ("OK", "ERR"):
                raise ValueError("unexpected Board A UART line")
            return reply

    def identify(self) -> dict[str, Any]:
        reply = self.command("ID?")
        if not (
            reply.get("kind") == "OK"
            and reply.get("fw") == "dutbus"
            and reply.get("ver") == 3
            and reply.get("ext")
            in (
                "connected_a_v66",
                "connected_a_v67",
                "connected_a_v68",
                "connected_a_v69",
                "connected_a_v70",
                "connected_a_v71",
                "connected_a_v72",
                "connected_a_v73",
                "connected_a_v74",
                "connected_a_v75",
                "connected_a_v76",
                "connected_a_v77",
                "connected_a_v78",
                "weact_stm32g474ceu6_fi_dev",
            )
            and reply.get("profile") == "connected_hrtim"
            and reply.get("baud") == BAUD
        ):
            raise ValueError("wrong Board A identity")
        self.verified = True
        return reply

    def status(self) -> dict[str, Any]:
        return self.command("ST?")

    def safe_off(self) -> dict[str, Any]:
        if not self.verified:
            raise ValueError("Board A identity not verified")
        for value in ("FI_CLONE_SWEEP_CANCEL", "FI_CAMP_CANCEL", "FI_DAC_OFF", "STOP"):
            self.command(value)
        status = self.status()
        if not status_safe(status):
            raise RuntimeError("Board A did not report safe output state")
        return status

    def wait_campaign(self, timeout_ms: int) -> dict[str, Any]:
        if not 100 <= timeout_ms <= 60000:
            raise ValueError("campaign wait range")
        deadline = time.monotonic() + timeout_ms / 1000.0
        while time.monotonic() < deadline:
            reply = self.command("FI_CAMP?")
            if reply.get("kind") != "OK":
                raise RuntimeError("campaign status rejected")
            if reply.get("state") in (3, 4, 5, 6):
                if reply.get("dac_on") != 0:
                    raise RuntimeError("terminal campaign left DAC active")
                if not status_safe(self.status()):
                    raise RuntimeError("terminal campaign left Board A output active")
                return reply
            if reply.get("state") not in (1, 2):
                raise RuntimeError("unexpected campaign state")
            time.sleep(0.02)
        raise TimeoutError("campaign did not terminate")

    def wait_clone_sweep(self, timeout_ms: int) -> dict[str, Any]:
        if not 100 <= timeout_ms <= 60000:
            raise ValueError("clone sweep wait range")
        deadline = time.monotonic() + timeout_ms / 1000.0
        while time.monotonic() < deadline:
            reply = self.command("FI_CLONE_SWEEP?")
            if reply.get("kind") != "OK":
                raise RuntimeError("clone sweep status rejected")
            if reply.get("active") == 0:
                if reply.get("result") not in (2, 3, 4):
                    raise RuntimeError("clone sweep did not finish normally")
                if not status_safe(self.status()):
                    raise RuntimeError(
                        "terminal clone sweep left Board A output active"
                    )
                return reply
            if reply.get("active") != 1 or reply.get("result") != 1:
                raise RuntimeError("unexpected clone sweep state")
            time.sleep(0.02)
        raise TimeoutError("clone sweep did not terminate")


def load_commands(path: Path) -> list[str]:
    commands = [
        line.strip()
        for line in path.read_text(encoding="ascii").splitlines()
        if line.strip() and not line.lstrip().startswith("#")
    ]
    for value in commands:
        if value.startswith(("WAIT_CAMPAIGN ", "WAIT_CLONE_SWEEP ")):
            timeout = value.partition(" ")[2]
            if not timeout.isdecimal() or not 100 <= int(timeout) <= 60000:
                raise ValueError("WAIT_CAMPAIGN range")
        else:
            command_bytes(value)
    for index, value in enumerate(commands):
        if value.startswith("FI_CAMP_RUN") and not any(
            later.startswith("WAIT_CAMPAIGN ") for later in commands[index + 1 :]
        ):
            raise ValueError("campaign run requires WAIT_CAMPAIGN")
        if value.startswith("FI_CLONE_SWEEP_RUN_UNWIRED") and not any(
            later.startswith("WAIT_CLONE_SWEEP ") for later in commands[index + 1 :]
        ):
            raise ValueError("clone sweep run requires WAIT_CLONE_SWEEP")
    return commands


def run_commands(client: DirectBoardA, commands: list[str]) -> dict[str, Any]:
    report: dict[str, Any] = {
        "identity": client.identify(),
        "commands": [],
        "passed": False,
    }
    try:
        report["initial_status"] = client.status()
        if not status_safe(report["initial_status"]):
            raise RuntimeError("Board A not idle before commands")
        for value in commands:
            if value.startswith("WAIT_CAMPAIGN "):
                reply = client.wait_campaign(int(value.partition(" ")[2]))
            elif value.startswith("WAIT_CLONE_SWEEP "):
                reply = client.wait_clone_sweep(int(value.partition(" ")[2]))
            else:
                reply = client.command(value)
            report["commands"].append({"command": value, "reply": reply})
            if reply.get("kind") != "OK":
                raise RuntimeError(f"Board A rejected {value}")
        report["passed"] = True
    except (OSError, ValueError, TimeoutError, RuntimeError) as exc:
        report["error"] = f"{type(exc).__name__}: {exc}"
    finally:
        try:
            report["final_status"] = client.safe_off()
        except (OSError, ValueError, TimeoutError, RuntimeError) as exc:
            report["safe_error"] = f"{type(exc).__name__}: {exc}"
            report["passed"] = False
        report["events"] = client.events
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="explicit 3.3 V USB-UART port")
    parser.add_argument("--commands", type=Path, help="ASCII command file")
    parser.add_argument("--report", type=Path, help="write JSON run record")
    args = parser.parse_args()
    commands = load_commands(args.commands) if args.commands else []
    from serial import Serial

    client = DirectBoardA(
        Serial(args.port, baudrate=BAUD, timeout=0.1, write_timeout=1.0)
    )
    try:
        report = run_commands(client, commands)
    finally:
        client.close()
    output = json.dumps(report, indent=2, sort_keys=True) + "\n"
    if args.report:
        args.report.write_text(output, encoding="utf-8")
    print(output, end="")
    if not report["passed"]:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
