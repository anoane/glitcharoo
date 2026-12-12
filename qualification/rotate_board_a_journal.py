"""Guarded Board A journal rotation through one halted ST-LINK session.

Run with ``python -m qualification.rotate_board_a_journal`` from the project
root. The ``plan`` command is read-only. ``rotate`` and ``resume`` are physical
operations and require an independently stored, verified archive mirror.
"""

import argparse
import hashlib
import json
import os
import plistlib
import shutil
import socket
import subprocess  # nosec B404
import tempfile
import time
from pathlib import Path

from qualification.archive_board_a_journal import (
    ARCHIVE_FILES,
    JOURNAL_BYTES,
    _sync_directory,
    verify_archive,
    verify_mirror,
)
from qualification.validate_board_a_flash import (
    FLASH_BYTES,
    JOURNAL_OFFSET,
    scan_journal,
)

STLINK_SERIAL = "000000000000000000000001"
PICO_PORT = "/dev/cu.usbmodem12401"
PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
FLASH_ADDRESS = 0x08000000
JOURNAL_ADDRESS = FLASH_ADDRESS + JOURNAL_OFFSET
ERASED_JOURNAL = b"\xff" * JOURNAL_BYTES
# DBANK selects 2 KiB or 4 KiB erase pages. A 4 KiB recovery block is
# conservative for both layouts until the installed option byte is checked.
RECOVERY_BLOCK_BYTES = 4096
SUCCESS_PHASE = "running"


def _safe_fields(a, b, flash):
    a_required = {
        "armed": 0,
        "out": 0,
        "dac_on": 0,
        "flt": 0,
        "pa9": 1,
        "pa10": 1,
        "prot_state": 1,
        "unwired": 0,
    }
    b_required = {
        "out": "Z",
        "dacs": "-1",
        "dacg": "-1",
        "passive": 1,
        "source_lease_active": 0,
        "target_sim": 0,
    }
    if any(a.get(key) != value for key, value in a_required.items()):
        raise ValueError("Board A is not disarmed with outputs off")
    if any(b.get(key) != value for key, value in b_required.items()):
        raise ValueError("Board B is not passive with sources off")
    if (
        flash.get("status") != 0
        or flash.get("used") != flash.get("next_seq")
        or flash.get("free") != 2048 - flash.get("used", 2049)
    ):
        raise ValueError("Board A flash journal is not healthy")
    return {"a": a, "b": b, "flash": flash}


def _live_safe_snapshot():
    # Imported only for a physical run; offline plan/tests need no serial port.
    from serial.tools import list_ports

    from board_a_host.live import Client
    from board_a_host.protocol import uart_line, unwrap_uart

    ports = [port for port in list_ports.comports() if port.device == PICO_PORT]
    if (
        len(ports) != 1
        or (
            ports[0].vid,
            ports[0].pid,
            ports[0].serial_number,
        )
        != PICO_ID
    ):
        raise ValueError("the identified Pico 2 bridge is unavailable")
    client = Client(PICO_PORT, timeout_s=5.0)
    try:
        hello = client.discover()
        if (
            hello.get("a_profile") != "weact_stm32g474ceu6_fi_dev"
            or hello.get("b_profile") != "weact_stm32g474ceu6_target_sim_dev"
        ):
            raise ValueError("unexpected three-board bridge profile")
        a_session, a_identity = client.open("A")
        b_session, b_identity = client.open("B")
        a_ident = uart_line(unwrap_uart(a_identity))
        b_ident = uart_line(unwrap_uart(b_identity))
        if (
            a_ident.get("ext") != "weact_stm32g474ceu6_fi_dev"
            or b_ident.get("ext") != "weact_stm32g474ceu6_target_sim_dev"
        ):
            raise ValueError("unexpected Board A or Board B firmware identity")
        a = uart_line(unwrap_uart(client.request(a_session, "query", query="status")))
        b = uart_line(unwrap_uart(client.request(b_session, "query", query="status")))
        flash = uart_line(unwrap_uart(client.request(a_session, "a_flash_status")))
        return _safe_fields(a, b, flash)
    finally:
        client.close()


def _live_b_safe_snapshot():
    """Recovery can proceed when a torn Board A journal blocks its UART."""
    from serial.tools import list_ports

    from board_a_host.live import Client
    from board_a_host.protocol import uart_line, unwrap_uart

    ports = [port for port in list_ports.comports() if port.device == PICO_PORT]
    if (
        len(ports) != 1
        or (
            ports[0].vid,
            ports[0].pid,
            ports[0].serial_number,
        )
        != PICO_ID
    ):
        raise ValueError("the identified Pico 2 bridge is unavailable")
    client = Client(PICO_PORT, timeout_s=5.0)
    try:
        hello = client.discover()
        if hello.get("b_profile") != "weact_stm32g474ceu6_target_sim_dev":
            raise ValueError("unexpected Board B bridge profile")
        b_session, b_identity = client.open("B")
        identity = uart_line(unwrap_uart(b_identity))
        if identity.get("ext") != "weact_stm32g474ceu6_target_sim_dev":
            raise ValueError("unexpected Board B firmware identity")
        b = uart_line(unwrap_uart(client.request(b_session, "query", query="status")))
        required = {
            "out": "Z",
            "dacs": "-1",
            "dacg": "-1",
            "passive": 1,
            "source_lease_active": 0,
            "target_sim": 0,
        }
        if any(b.get(key) != value for key, value in required.items()):
            raise ValueError("Board B is not passive with sources off")
        return b
    finally:
        client.close()


def _check_archive_pair(archive, mirror, expected_id, require_other_filesystem):
    if not expected_id or len(expected_id) != 64:
        raise ValueError("the externally recorded 64-character archive ID is required")
    placement = verify_mirror(archive, mirror, expected_id)
    if require_other_filesystem and not placement["different_filesystems"]:
        raise ValueError("archive mirror must be on another mounted filesystem")
    if require_other_filesystem:
        placement["physical_media"] = _physical_mirror_guard(archive, mirror)
    return verify_archive(archive, expected_id), placement


def _disk_info(path):
    """Resolve the actual macOS block device beneath an archive directory."""
    location = str(path.resolve())
    report = subprocess.run(  # nosec B603
        ["/bin/df", "-P", location],
        capture_output=True,
        text=True,
        check=True,
        timeout=5.0,
    )
    lines = report.stdout.splitlines()
    if len(lines) != 2:
        raise ValueError("cannot identify archive filesystem")
    device = lines[1].split()[0]
    if not device.startswith("/dev/disk"):
        raise ValueError("archive mirror requires a physical block device")
    details = subprocess.run(  # nosec B603
        ["/usr/sbin/diskutil", "info", "-plist", device],
        capture_output=True,
        check=True,
        timeout=5.0,
    )
    info = plistlib.loads(details.stdout)
    if info.get("Error") or not info.get("ParentWholeDisk"):
        raise ValueError("diskutil could not identify archive physical media")
    return info


def _physical_mirror_guard(archive, mirror):
    source_info = _disk_info(archive)
    mirror_info = _disk_info(mirror)
    if mirror_info.get("BusProtocol") == "Disk Image":
        raise ValueError("archive mirror is a disk image, not independent media")
    if mirror_info.get("Internal") is not False:
        raise ValueError("archive mirror must be on external physical media")
    if mirror_info["ParentWholeDisk"] == source_info["ParentWholeDisk"]:
        raise ValueError("archive mirror shares the source physical disk")
    return {
        "source_disk": source_info["ParentWholeDisk"],
        "mirror_disk": mirror_info["ParentWholeDisk"],
        "mirror_bus": mirror_info.get("BusProtocol"),
        "mirror_external": True,
    }


def _write_state(directory, state, filename="state.json"):
    path = directory / filename
    descriptor, temporary_name = tempfile.mkstemp(prefix=".state-", dir=str(directory))
    temporary = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "wb") as output:
            output.write(
                (json.dumps(state, indent=2, sort_keys=True) + "\n").encode("utf-8")
            )
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary, path)
        _sync_directory(directory)
    finally:
        if temporary.exists():
            temporary.unlink()


def _flash_relation(live, archived):
    if len(live) != FLASH_BYTES or len(archived) != FLASH_BYTES:
        raise ValueError("full-flash readback has an invalid length")
    if live[:JOURNAL_OFFSET] != archived[:JOURNAL_OFFSET]:
        raise ValueError("Board A application region differs from archive")
    if live[JOURNAL_OFFSET:] == archived[JOURNAL_OFFSET:]:
        return "archived"
    if live[JOURNAL_OFFSET:] == ERASED_JOURNAL:
        return "erased"
    return "partial"


def _resume_relation(live, archived, phase):
    """Accept only old or erased 4 KiB blocks after an interrupted erase."""
    relation = _flash_relation(live, archived)
    if phase == "prepared" and relation != "archived":
        raise ValueError("unstarted transaction no longer matches archive")
    if phase == "erase_verified" and relation != "erased":
        raise ValueError("verified erase changed; preserve any new epoch records")
    if relation == "partial":
        if phase != "erase_intent":
            raise ValueError("unexpected partial journal outside erase intent")
        for offset in range(JOURNAL_OFFSET, FLASH_BYTES, RECOVERY_BLOCK_BYTES):
            current = live[offset : offset + RECOVERY_BLOCK_BYTES]
            older = archived[offset : offset + RECOVERY_BLOCK_BYTES]
            if current != older and current != b"\xff" * RECOVERY_BLOCK_BYTES:
                raise ValueError("journal block is neither archived nor erased")
    return relation


def _tcl_path(path):
    resolved = str(path.resolve())
    if any(character in resolved for character in ("{", "}", "\n", "\r", "\x1a")):
        raise ValueError("unsafe filename for OpenOCD Tcl command")
    return "{" + resolved + "}"


class OpenOcdSession:
    """One exclusive ST-LINK session across compare and erase.

    OpenOCD resolves to an absolute executable and receives an argument
    vector. No command is run through a shell.
    """

    def __init__(self, log_path):
        self.log_path = log_path
        self.process = None
        self.connection = None
        self.log_file = None
        self.ran = False

    def __enter__(self):
        openocd_path = shutil.which("openocd")
        if openocd_path is None:
            raise ValueError("OpenOCD is unavailable")
        openocd_path = str(Path(openocd_path).resolve())
        version = subprocess.run(  # nosec B603
            [openocd_path, "--version"],
            capture_output=True,
            text=True,
            check=True,
            timeout=5.0,
        )
        if "Open On-Chip Debugger 0.12.0" not in version.stdout + version.stderr:
            raise ValueError("OpenOCD version changed; review flash commands")
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as reserve:
            reserve.bind(("127.0.0.1", 0))
            port = reserve.getsockname()[1]
        args = [
            openocd_path,
            "-c",
            "bindto 127.0.0.1",
            "-c",
            "tcl_port " + str(port),
            "-c",
            "gdb_port disabled",
            "-c",
            "telnet_port disabled",
            "-f",
            "interface/stlink.cfg",
            "-c",
            "adapter serial " + STLINK_SERIAL,
            "-f",
            "target/stm32g4x.cfg",
            "-c",
            "init; halt",
        ]
        self.log_file = self.log_path.open("xb")
        # This is the fixed absolute OpenOCD binary; shell expansion is disabled.
        self.process = subprocess.Popen(  # nosec B603
            args, stdout=self.log_file, stderr=subprocess.STDOUT
        )
        deadline = time.monotonic() + 15.0
        try:
            while time.monotonic() < deadline:
                if self.process.poll() is not None:
                    raise RuntimeError("OpenOCD exited before Tcl RPC became available")
                try:
                    self.connection = socket.create_connection(
                        ("127.0.0.1", port), 0.25
                    )
                    self.connection.settimeout(45.0)
                    break
                except OSError:
                    time.sleep(0.05)
            if self.connection is None:
                raise TimeoutError("OpenOCD Tcl RPC did not become available")
            self.command("halt")
            return self
        except Exception:
            self.__exit__(RuntimeError, None, None)
            raise

    def command(self, command):
        if self.connection is None:
            raise RuntimeError("OpenOCD is not connected")
        wrapped = (
            "set __fi_err [catch {"
            + command
            + "} __fi_msg]; format {FI_STATUS:%d:%s} $__fi_err $__fi_msg"
        )
        self.connection.sendall(wrapped.encode("ascii") + b"\x1a")
        response = bytearray()
        while True:
            fragment = self.connection.recv(4096)
            if not fragment:
                raise ConnectionError("OpenOCD closed Tcl RPC")
            response.extend(fragment)
            if len(response) > 1024 * 1024:
                raise ValueError("OpenOCD Tcl RPC response exceeds limit")
            if b"\x1a" in response:
                break
        decoded = response.split(b"\x1a", 1)[0].decode("utf-8", errors="replace")
        status = decoded.rsplit("FI_STATUS:", 1)[-1]
        if status == decoded:
            raise RuntimeError("OpenOCD Tcl RPC lacked a status marker: " + decoded)
        code, separator, result = status.partition(":")
        if not separator or code not in ("0", "1"):
            raise RuntimeError("invalid OpenOCD Tcl RPC status: " + decoded)
        if code != "0":
            raise RuntimeError("OpenOCD command failed: " + result)
        return result

    def dump(self, path):
        if path.exists():
            raise FileExistsError(str(path))
        self.command("dump_image " + _tcl_path(path) + " 0x08000000 0x80000")
        data = path.read_bytes()
        if len(data) != FLASH_BYTES:
            raise ValueError("OpenOCD produced an incomplete full-flash readback")
        with path.open("rb") as readback:
            os.fsync(readback.fileno())
        return data

    def erase_journal(self):
        self.command("flash erase_address 0x08070000 0x10000")

    def run(self):
        self.command("reset run")
        self.ran = True

    def __exit__(self, kind, _value, _traceback):
        if self.connection is not None:
            if kind is not None and not self.ran:
                try:
                    self.command("halt")
                except (OSError, RuntimeError, TimeoutError, ValueError):
                    pass
            try:
                self.connection.sendall(b"shutdown\x1a")
            except OSError:
                pass
            self.connection.close()
            self.connection = None
        if self.process is not None:
            try:
                self.process.wait(timeout=5.0)
            except subprocess.TimeoutExpired:
                self.process.terminate()
                try:
                    self.process.wait(timeout=5.0)
                except subprocess.TimeoutExpired:
                    self.process.kill()
                    self.process.wait(timeout=5.0)
            self.process = None
        if self.log_file is not None:
            self.log_file.close()
            self.log_file = None


def plan(archive, mirror, expected_id):
    """Read-only preflight; never contact the hardware."""
    manifest, placement = _check_archive_pair(archive, mirror, expected_id, True)
    return {
        "archive_id": manifest["archive_id"],
        "journal_records_to_preserve": manifest["journal"]["used"],
        "mirror": placement,
        "erase_address": hex(JOURNAL_ADDRESS),
        "erase_bytes": JOURNAL_BYTES,
        "stlink_serial": STLINK_SERIAL,
        "physical_operation_executed": False,
    }


def acquire(output_dir):
    """Take two read-only full-flash reads in one halted session, then run."""
    safe_before = _live_safe_snapshot()
    if output_dir.exists():
        raise FileExistsError(str(output_dir))
    output_dir.mkdir()
    with OpenOcdSession(output_dir / "openocd.log") as session:
        try:
            first = session.dump(output_dir / "readback-a.bin")
            second = session.dump(output_dir / "readback-b.bin")
        finally:
            session.run()
    safe_after = _live_safe_snapshot()
    if first != second:
        raise ValueError("halted full-flash reads differed")
    journal = scan_journal(first)
    if (
        journal["used"] != safe_before["flash"]["used"]
        or journal["used"] != safe_after["flash"]["used"]
    ):
        raise ValueError("journal changed across the read-only acquisition")
    report = {
        "stlink_serial": STLINK_SERIAL,
        "pico_serial": PICO_ID[2],
        "full_flash_sha256": hashlib.sha256(first).hexdigest(),
        "journal": journal,
        "pre_safe": safe_before,
        "post_safe": safe_after,
        "erase_executed": False,
    }
    _write_state(output_dir, report, "acquisition.json")
    return report


def rotate(archive, mirror, expected_id, transaction_dir, resume=False):
    """Rotate only the journal after durable evidence and exact live checks."""
    manifest, _placement = _check_archive_pair(archive, mirror, expected_id, True)
    archived = (archive / ARCHIVE_FILES[0]).read_bytes()
    if resume:
        state = json.loads((transaction_dir / "state.json").read_text(encoding="utf-8"))
        if (
            state.get("archive_id") != expected_id
            or state.get("phase") == SUCCESS_PHASE
        ):
            raise ValueError("transaction is unrelated or already complete")
        if state.get("phase") not in ("prepared", "erase_intent", "erase_verified"):
            raise ValueError("transaction phase is not resumable")
        state["attempt"] += 1
    else:
        if transaction_dir.exists():
            raise FileExistsError(str(transaction_dir))
        transaction_dir.mkdir()
        state = {
            "schema": 1,
            "archive_id": manifest["archive_id"],
            "phase": "prepared",
            "attempt": 0,
            "journal_address": hex(JOURNAL_ADDRESS),
            "journal_bytes": JOURNAL_BYTES,
        }
    if resume:
        safe = {"b": _live_b_safe_snapshot()}
    else:
        safe = _live_safe_snapshot()
        if safe["flash"]["used"] != manifest["journal"]["used"]:
            raise ValueError("journal changed since the archived readbacks")
    state["pre_safe"] = safe
    _write_state(transaction_dir, state)
    attempt = state["attempt"]
    with OpenOcdSession(
        transaction_dir / ("openocd-" + str(attempt) + ".log")
    ) as session:
        first = session.dump(transaction_dir / ("pre-" + str(attempt) + "-a.bin"))
        second = session.dump(transaction_dir / ("pre-" + str(attempt) + "-b.bin"))
        if first != second:
            raise ValueError("halted full-flash reads differed")
        relation = (
            _resume_relation(first, archived, state["phase"])
            if resume
            else _flash_relation(first, archived)
        )
        if not resume and relation != "archived":
            raise ValueError("live full flash differs from archive; do not erase")
        state["pre_relation"] = relation
        state["phase"] = "erase_intent"
        _write_state(transaction_dir, state)
        if relation != "erased":
            session.erase_journal()
        after = session.dump(transaction_dir / ("post-" + str(attempt) + ".bin"))
        if _flash_relation(after, archived) != "erased":
            raise ValueError(
                "post-erase readback did not preserve the application and blank the journal"
            )
        if scan_journal(after)["used"] != 0:
            raise ValueError("post-erase journal is not empty")
        state["phase"] = "erase_verified"
        _write_state(transaction_dir, state)
        session.run()
    safe_after = _live_safe_snapshot()
    if safe_after["flash"]["used"] != 0 or safe_after["flash"]["free"] != 2048:
        raise ValueError("Board A did not reopen a blank journal after reset")
    state["post_safe"] = safe_after
    state["phase"] = SUCCESS_PHASE
    _write_state(transaction_dir, state)
    return state


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    acquisition = commands.add_parser(
        "acquire", help="two read-only halted flash dumps"
    )
    acquisition.add_argument("--output-dir", type=Path, required=True)
    for name in ("plan", "rotate", "resume"):
        sub = commands.add_parser(name)
        sub.add_argument("--archive", type=Path, required=True)
        sub.add_argument("--mirror", type=Path, required=True)
        sub.add_argument("--expected-id", required=True)
        if name != "plan":
            sub.add_argument("--transaction-dir", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "acquire":
        result = acquire(args.output_dir)
    elif args.command == "plan":
        result = plan(args.archive, args.mirror, args.expected_id)
    else:
        result = rotate(
            args.archive,
            args.mirror,
            args.expected_id,
            args.transaction_dir,
            resume=args.command == "resume",
        )
    print(json.dumps(result, indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
