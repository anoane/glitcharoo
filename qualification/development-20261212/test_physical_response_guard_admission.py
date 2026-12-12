"""Offline rejection-frame checks for the disarmed physical admission runner."""

from __future__ import annotations

import importlib.util
from pathlib import Path
from typing import Any

import pytest

from board_a_host.protocol import ERROR, packet


def runner() -> Any:
    path = Path(__file__).with_name("physical-response-guard-admission.py")
    spec = importlib.util.spec_from_file_location(
        "physical_response_guard_admission", path
    )
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class RejectedClient:
    def __init__(self, raw: bytes) -> None:
        self.tx: list[dict[str, int]] = []
        self.rx = raw

    def request(self, session: int, operation: str) -> None:
        assert operation == "a_campaign_response_readback"
        self.tx.append({"session": session, "sequence": 0})
        raise ValueError("device rejected a_campaign_response_readback")


def summary_uart(
    module: Any, case: str, *, valid: int = 0, hash_delta: int = 0
) -> bytes:
    nodes = module.CASES[case]
    mask = (1 << len(nodes)) - 1
    rule_hash = (module.response_hash(nodes) + hash_delta) & 0xFFFFFFFF
    return (
        f"OK nodes={len(nodes)} node_mask={mask} window_start_ms=0 window_end_ms=300 "
        f"timeout_ms=500 cooldown_ms=0 active_watchdog_ms=600 hash={rule_hash} valid={valid}\n"
    ).encode("ascii")


def rejected_frame(
    uart: bytes, *, error: str = "a_command_or_readback_failed"
) -> bytes:
    return packet(
        ERROR,
        41,
        0,
        {
            "ok": False,
            "error": error,
            "uart_len": len(uart),
            "uart_hex": uart.hex(),
            "pending_kind": 0,
        },
    )


@pytest.mark.parametrize("case", ["elapsed_only", "or_bypass"])
def test_guard_rejection_preserves_exact_board_a_summary(case: str) -> None:
    module = runner()
    uart = summary_uart(module, case)
    result = module.rejected_summary(
        RejectedClient(rejected_frame(uart)), 41, module.CASES[case]
    )
    assert result["board_a_summary"]["valid"] == 0
    assert result["board_a_summary"]["hash"] == module.response_hash(module.CASES[case])


@pytest.mark.parametrize(
    "error", ["restricted_request", "a_command_or_readback_failed"]
)
def test_guard_rejection_fails_on_unrelated_or_tampered_evidence(error: str) -> None:
    module = runner()
    uart = summary_uart(module, "or_bypass", hash_delta=1)
    client = RejectedClient(rejected_frame(uart, error=error))
    with pytest.raises(ValueError, match="different reason|summary mismatch"):
        module.rejected_summary(client, 41, module.CASES["or_bypass"])


def test_sense_grounded_summary_requires_valid_one() -> None:
    module = runner()
    fields = {
        "kind": "OK",
        "nodes": 3,
        "node_mask": 7,
        "window_start_ms": 0,
        "window_end_ms": 300,
        "timeout_ms": 500,
        "cooldown_ms": 0,
        "active_watchdog_ms": 600,
        "hash": module.response_hash(module.CASES["sense_and_elapsed"]),
        "valid": 1,
    }
    module.check_summary(fields, module.CASES["sense_and_elapsed"], 1)
    fields["valid"] = 0
    with pytest.raises(ValueError, match="summary mismatch"):
        module.check_summary(fields, module.CASES["sense_and_elapsed"], 1)
