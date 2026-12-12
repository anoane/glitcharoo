"""Direct Board A transport checks without a serial device."""

from __future__ import annotations

import re
from pathlib import Path
from tempfile import TemporaryDirectory

import pytest

from board_a_host.direct_board_a import (
    DirectBoardA,
    command_bytes,
    load_commands,
    run_commands,
)

IDENTITY = (
    b"OK fw=dutbus ver=3 ext=connected_a_v66 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V67 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v67 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V68 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v68 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V69 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v69 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V70 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v70 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V71 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v71 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V72 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v72 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V73 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v73 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V74 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v74 profile=connected_hrtim baud=921600\n"
)
IDENTITY_V78 = (
    b"OK fw=dutbus ver=3 ext=connected_a_v78 profile=connected_hrtim baud=921600\n"
)
IDENTITY_CURRENT_SOURCE = b"OK fw=dutbus ver=3 ext=weact_stm32g474ceu6_fi_dev profile=connected_hrtim baud=921600\n"
SAFE = b"OK armed=0 out=0 dac_on=0 flt=0 pa9=1 prot_state=1 unwired=0\n"


class FakePort:
    def __init__(self, identity: bytes = IDENTITY) -> None:
        self.identity = identity
        self.pending = bytearray()
        self.sent: list[bytes] = []
        self.campaign_reads = 0
        self.clone_reads = 0
        self.reject_plan = False
        self.closed = False

    def write(self, data: bytes) -> int:
        self.sent.append(data)
        if data == b"ID?\n":
            reply = self.identity
        elif data == b"ST?\n":
            reply = SAFE
        elif data == b"FI_CAMP?\n":
            self.campaign_reads += 1
            reply = (
                b"OK state=2 dac_on=1\n"
                if self.campaign_reads == 1
                else b"OK state=4 dac_on=0\n"
            )
        elif data == b"FI_CLONE_SWEEP?\n":
            self.clone_reads += 1
            reply = (
                b"OK result=1 active=1 out=0\n"
                if self.clone_reads == 1
                else b"OK result=2 active=0 out=0\n"
            )
        elif self.reject_plan and data == b"FI_LOG_CLEAR\n":
            reply = b"ERR FI_CAMP_GUARD\n"
        else:
            reply = b"OK\n"
        self.pending.extend(reply)
        return len(data)

    def read(self, size: int = 1) -> bytes:
        if not self.pending:
            return b""
        result = bytes(self.pending[:size])
        del self.pending[:size]
        return result

    def close(self) -> None:
        self.closed = True


def test_direct_run_waits_then_stops_safely() -> None:
    port = FakePort()
    report = run_commands(
        DirectBoardA(port),
        ["FI_LOG_CLEAR", "FI_CAMP_RUN_UNWIRED 1", "WAIT_CAMPAIGN 500"],
    )
    assert report["passed"] is True
    assert report["commands"][-1]["reply"]["state"] == 4
    assert port.campaign_reads == 2
    assert port.sent[-5:] == [
        b"FI_CLONE_SWEEP_CANCEL\n",
        b"FI_CAMP_CANCEL\n",
        b"FI_DAC_OFF\n",
        b"STOP\n",
        b"ST?\n",
    ]


def test_wrong_identity_never_sends_control() -> None:
    port = FakePort(b"OK fw=other ver=3 ext=other profile=other baud=921600\n")
    with pytest.raises(ValueError, match="wrong Board A identity"):
        run_commands(DirectBoardA(port), ["FI_LOG_CLEAR"])
    assert port.sent == [b"ID?\n"]


def test_v67_identity_allows_pwm_campaign() -> None:
    port = FakePort(IDENTITY_V67)
    report = run_commands(
        DirectBoardA(port),
        [
            "FI_CAMP_PWM_PLAN 2000 400 800 900 0 1 2500",
            "FI_CAMP_PRED 1900 2100 50 1000",
            "FI_CAMP_COMMIT",
        ],
    )
    assert report["passed"] is True
    assert b"FI_CAMP_PWM_PLAN 2000 400 800 900 0 1 2500\n" in port.sent


@pytest.mark.parametrize("identity", [IDENTITY_V78, IDENTITY_CURRENT_SOURCE])
def test_clone_sweep_waits_for_board_a_terminal(identity: bytes) -> None:
    port = FakePort(identity)
    report = run_commands(
        DirectBoardA(port),
        [
            "FI_CLONE_SWEEP_PRED_MODE outside 900 1100 50",
            "FI_CLONE_SWEEP_RUN_UNWIRED 1",
            "WAIT_CLONE_SWEEP 500",
        ],
    )
    assert report["passed"] is True
    assert report["commands"][-1]["reply"]["result"] == 2
    assert port.clone_reads == 2
    assert b"FI_CLONE_SWEEP_CANCEL\n" in port.sent


def test_v68_identity_allows_shape_points() -> None:
    port = FakePort(IDENTITY_V68)
    report = run_commands(
        DirectBoardA(port),
        [
            "FI_CAMP_PWM_PLAN 2000 400 800 900 0 1 2500",
            "FI_CAMP_POINT 300 -200",
            "FI_CAMP_PRED 1900 2100 50 1000",
            "FI_CAMP_COMMIT",
        ],
    )
    assert report["passed"] is True
    assert b"FI_CAMP_POINT 300 -200\n" in port.sent


@pytest.mark.parametrize(
    "identity",
    [
        IDENTITY_V69,
        IDENTITY_V70,
        IDENTITY_V71,
        IDENTITY_V72,
        IDENTITY_V73,
        IDENTITY_V74,
    ],
)
def test_v69_v70_identity_allows_point_axis(identity: bytes) -> None:
    port = FakePort(identity)
    report = run_commands(
        DirectBoardA(port),
        [
            "FI_CAMP_PWM_PLAN 2000 400 200 300 0 1 1000",
            "FI_CAMP_POINT 100 -500",
            "FI_CAMP_POINT 200 800",
            "FI_CAMP_AXIS_POINT 2 delta_code 600 200 2",
            "FI_CAMP_PRED 3000 3100 50 1000",
            "FI_CAMP_COMMIT",
        ],
    )
    assert report["passed"] is True
    assert b"FI_CAMP_AXIS_POINT 2 delta_code 600 200 2\n" in port.sent


def test_error_still_requests_safe_off() -> None:
    port = FakePort()
    port.reject_plan = True
    report = run_commands(DirectBoardA(port), ["FI_LOG_CLEAR"])
    assert report["passed"] is False
    assert "rejected" in report["error"]
    assert port.sent[-5:] == [
        b"FI_CLONE_SWEEP_CANCEL\n",
        b"FI_CAMP_CANCEL\n",
        b"FI_DAC_OFF\n",
        b"STOP\n",
        b"ST?\n",
    ]


def test_command_file_requires_wait_and_valid_ascii() -> None:
    with TemporaryDirectory() as directory:
        path = Path(directory) / "commands.txt"
        path.write_text("FI_CAMP_RUN_UNWIRED 1\n", encoding="ascii")
        with pytest.raises(ValueError, match="requires WAIT_CAMPAIGN"):
            load_commands(path)
        path.write_text("# comment\nFI_CAMP_RUN_UNWIRED 1\nWAIT_CAMPAIGN 500\n")
        assert load_commands(path) == ["FI_CAMP_RUN_UNWIRED 1", "WAIT_CAMPAIGN 500"]
        path.write_text("FI_CLONE_SWEEP_RUN_UNWIRED 1\n", encoding="ascii")
        with pytest.raises(ValueError, match="requires WAIT_CLONE_SWEEP"):
            load_commands(path)
        path.write_text(
            "FI_CLONE_SWEEP_RUN_UNWIRED 1\nWAIT_CLONE_SWEEP 500\n", encoding="ascii"
        )
        assert load_commands(path)[-1] == "WAIT_CLONE_SWEEP 500"
    for bad in ("", " FI_CAMP?", "FI_CAMP?\nSTOP", "Ω", "A" * 128):
        with pytest.raises(ValueError):
            command_bytes(bad)


def test_unverified_client_rejects_control() -> None:
    port = FakePort()
    with pytest.raises(ValueError, match="identity not verified"):
        DirectBoardA(port).command("STOP")
    assert port.sent == []


def test_documented_commands_exist_in_v78_firmware() -> None:
    project = Path(__file__).resolve().parents[2]
    document = (project / "board_a_host/docs/DIRECT_BOARD_A_UART.md").read_text()
    example = document.split("```text\n", 1)[1].split("\n```", 1)[0].splitlines()
    firmware = (project / "board-a/firmware/app/main.c").read_text()
    names = set(re.findall(r'eq\(args\[0\], "([A-Z_?]+)"\)', firmware))
    for line in example:
        command = line.split(" ", 1)[0]
        if command != "WAIT_CAMPAIGN":
            assert command in names
