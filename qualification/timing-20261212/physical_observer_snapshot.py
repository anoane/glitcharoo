"""Capture maximum-length Pico input snapshots while Board A stays off.

Only the pinned Pico 2 USB serial is opened. Board A requests are read-only;
Pico snapshot requests configure input-only GP10/GP11 sampling and read it back.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

from serial.tools import list_ports

from board_a_host.live import Client
from board_a_host.us_campaign import _flash_same, _parsed, _safe

PICO_ID = (0x2E8A, 0x000A, "B182FB16D12053F4")
BOARD_A_OPS = frozenset({"query", "a_flash_status"})
PICO_OPS = frozenset(
    {
        "pico_gpio",
        "pico_observer_snapshot",
        "pico_observer_status",
        "pico_observer_raw",
        "pico_observer_edges",
    }
)
CAPTURES = ((150, 6990), (75, 13981))
SAMPLES_PER_WORD = 16
MAX_WORDS = 65536


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def artifact(path: Path) -> dict[str, Any]:
    return {
        "path": str(path.resolve()),
        "bytes": path.stat().st_size,
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
    }


def words_for(rate_mhz: int, duration_us: int) -> int:
    return (rate_mhz * duration_us + SAMPLES_PER_WORD - 1) // SAMPLES_PER_WORD


def check_raw_page(page: dict[str, Any], offset: int, count: int) -> list[int]:
    require(page.get("offset") == offset, "raw page offset mismatch")
    require(page.get("next") == offset + count, "raw page next mismatch")
    raw_words = page.get("words")
    if not isinstance(raw_words, list):
        raise TypeError("raw page words missing")
    require(len(raw_words) == count, "raw page length mismatch")
    decoded = []
    for word in raw_words:
        require(
            isinstance(word, str)
            and len(word) == 8
            and all(char in "0123456789abcdef" for char in word),
            "raw page word is not canonical lowercase hex",
        )
        decoded.append(int(word, 16))
    return decoded


def check_edge_page(page: dict[str, Any], samples: int, transitions: int) -> None:
    require(page.get("offset") == 0, "edge page offset mismatch")
    edges = page.get("edges")
    if not isinstance(edges, list):
        raise TypeError("edge page missing")
    require(len(edges) <= 8, "edge page exceeds bound")
    require(page.get("next") == len(edges), "edge page next mismatch")
    total = page.get("total")
    require(isinstance(total, int) and 0 <= total <= transitions, "edge total invalid")
    require(page.get("truncated") in (0, 1), "edge truncation flag invalid")
    for edge in edges:
        require(
            isinstance(edge, list)
            and len(edge) == 2
            and isinstance(edge[0], int)
            and isinstance(edge[1], int)
            and 0 < edge[0] < samples
            and 0 <= edge[1] <= 3,
            "edge sample or level invalid",
        )


def run(report: dict[str, Any]) -> None:
    matches = [
        port
        for port in list_ports.comports()
        if (port.vid, port.pid, port.serial_number) == PICO_ID
    ]
    require(len(matches) == 1, "exactly one pinned Pico 2 must be present")
    report["pico_usb"] = {
        "port": matches[0].device,
        "vid": PICO_ID[0],
        "pid": PICO_ID[1],
        "serial": PICO_ID[2],
    }
    client = Client(matches[0].device, timeout_s=2.5)
    try:
        hello = client.discover()
        require(
            hello.get("a_profile") == "weact_stm32g474ceu6_fi_dev",
            "unexpected Pico development profile",
        )
        session, opened = client.open("A")
        report["hello"] = hello
        report["opened"] = opened

        def board_a(op: str, **params: Any) -> dict[str, Any]:
            require(op in BOARD_A_OPS, "Board A operation outside read-only allowlist")
            response = _parsed(client.request(session, op, **params), "A")
            report["operations"].append(
                {"operation": op, "params": params, "response": response}
            )
            return response

        def pico(op: str, **params: Any) -> dict[str, Any]:
            require(op in PICO_OPS, "Pico operation outside input-only allowlist")
            response = client.request(0, op, **params)
            require(response.get("ok") is True, "Pico observer rejected " + op)
            report["operations"].append(
                {"operation": op, "params": params, "response": response}
            )
            return response

        def safe() -> dict[str, Any]:
            response = board_a("query", query="status")
            _safe(response)
            return response

        report["safe_before"] = safe()
        report["flash_before"] = board_a("a_flash_status")
        for rate_mhz, duration_us in CAPTURES:
            board_gate_before = safe()["pa9"]
            gpio_before = pico("pico_gpio")
            pico_gate_before = gpio_before.get("pa9")
            require(
                pico_gate_before in (0, 1),
                "Pico GP10 baseline level is unavailable",
            )
            expected_words = words_for(rate_mhz, duration_us)
            require(2 <= expected_words <= MAX_WORDS, "snapshot word bound invalid")
            armed = pico(
                "pico_observer_snapshot",
                rate_mhz=rate_mhz,
                duration_us=duration_us,
            )
            deadline = time.monotonic() + 15.0
            status = pico("pico_observer_status")
            while status.get("state") in ("armed", "capturing", "analyzing"):
                require(time.monotonic() < deadline, "Pico snapshot completion timeout")
                time.sleep(0.01)
                status = pico("pico_observer_status")
            require(status.get("state") == "complete", "Pico snapshot failed")
            require(status.get("error") == 0, "Pico snapshot error flag")
            require(status.get("rate_mhz") == rate_mhz, "snapshot rate mismatch")
            require(status.get("duration_us") == duration_us, "duration mismatch")
            require(
                status.get("words") == expected_words
                and status.get("received") == expected_words
                and status.get("samples") == expected_words * SAMPLES_PER_WORD,
                "snapshot sample or DMA word count mismatch",
            )
            require(status.get("gate_edges") == 0, "PA9 gate edge during safe snapshot")
            require(
                status.get("first_gate") == -1,
                "PA9 gate edge index during safe snapshot",
            )
            transitions = status.get("transitions")
            if not isinstance(transitions, int):
                raise TypeError("snapshot transition count missing")
            require(
                0 <= transitions < expected_words * SAMPLES_PER_WORD,
                "snapshot transition count out of range",
            )
            first = pico("pico_observer_raw", offset=0, count=2)
            last = pico("pico_observer_raw", offset=expected_words - 2, count=2)
            first_words = check_raw_page(first, 0, 2)
            last_words = check_raw_page(last, expected_words - 2, 2)
            require(
                (first_words[0] & 1) == pico_gate_before,
                "snapshot first GP10 sample differs from its GPIO baseline",
            )
            require(
                ((last_words[-1] >> 30) & 1) == pico_gate_before,
                "snapshot last GP10 sample differs from its GPIO baseline",
            )
            edge_page = pico("pico_observer_edges", offset=0, count=8)
            check_edge_page(edge_page, expected_words * SAMPLES_PER_WORD, transitions)
            gpio_after = pico("pico_gpio")
            require(
                gpio_after.get("pa9") == pico_gate_before,
                "Pico GP10 level changed after snapshot",
            )
            require(
                gpio_after.get("pa9_falls", -1) == gpio_before.get("pa9_falls"),
                "GP10/PA9 falling-edge counter changed during safe snapshot",
            )
            safe()
            report["captures"].append(
                {
                    "rate_mhz": rate_mhz,
                    "duration_us": duration_us,
                    "configured_grid_ns": 1000 / rate_mhz,
                    "expected_words": expected_words,
                    "arm_reply": armed,
                    "status": status,
                    "first_raw_words": first["words"],
                    "last_raw_words": last["words"],
                    "first_edges": edge_page,
                    "board_a_reported_pa9": board_gate_before,
                    "pico_gp10_baseline": pico_gate_before,
                    "gate_readback_mismatch": board_gate_before != pico_gate_before,
                    "gpio_before": gpio_before,
                    "gpio_after": gpio_after,
                }
            )

        report["flash_after"] = board_a("a_flash_status")
        _flash_same(report["flash_before"], report["flash_after"])
        report["safe_after"] = safe()
        report["passed"] = True
    finally:
        client.close()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--board-a-bin", type=Path, required=True)
    parser.add_argument("--pico-uf2", type=Path, required=True)
    arguments = parser.parse_args()
    require(not arguments.output.exists(), "evidence output already exists")
    report: dict[str, Any] = {
        "time_utc": datetime.now(timezone.utc).isoformat(),
        "artifacts": {
            "board_a": artifact(arguments.board_a_bin),
            "pico2": artifact(arguments.pico_uf2),
        },
        "operations": [],
        "captures": [],
        "board_a_output_start_requests": 0,
        "trigger_to_line_latency_ns": None,
        "passed": False,
    }
    try:
        run(report)
    except (OSError, ValueError, TimeoutError, KeyError, TypeError) as exc:
        report["error"] = type(exc).__name__ + ": " + str(exc)
    arguments.output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n")
    if not report["passed"]:
        print("FAIL no-output Pico snapshots: " + report["error"])
        return 1
    print(
        "PASS no-output Pico snapshots: maximum 150/75 MHz captures, "
        "Board A safe, flash journal unchanged"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
