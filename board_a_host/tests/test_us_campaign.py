"""Finite Board A US campaign checks using a fake Pico; no hardware I/O."""

from __future__ import annotations

import copy
import json
from pathlib import Path
from types import SimpleNamespace
from typing import Any

import pytest

from board_a_host import us_campaign

EXAMPLE = Path(__file__).resolve().parents[1] / "examples" / "us_campaign_331.json"


def example() -> dict[str, Any]:
    return json.loads(EXAMPLE.read_text(encoding="utf-8"))


def _uart(fields: dict[str, Any], device: str = "A") -> dict[str, Any]:
    tokens = ["OK"] + [str(key) + "=" + str(value) for key, value in fields.items()]
    raw = (" ".join(tokens) + "\n").encode("ascii")
    return {
        "device": device,
        "pico_us": 12345,
        "uart_len": len(raw),
        "uart_hex": raw.hex(),
    }


class FakeClient:
    def __init__(
        self,
        config: dict[str, Any],
        *,
        mismatch: bool = False,
        flash_dirty: bool = False,
        board_b_absent: bool = False,
        board_b_vdda: int = 3300,
        board_b_adc_ok: int = 1,
    ) -> None:
        self.steps = us_campaign.render(config)["operations"]
        self.next_step = 0
        self.mismatch = mismatch
        self.flash_dirty = flash_dirty
        self.board_b_absent = board_b_absent
        self.board_b_vdda = board_b_vdda
        self.board_b_adc_ok = board_b_adc_ok
        self.safe_seen = False
        self.calls: list[str] = []
        self.closed = False
        self.rx = bytearray(b"fake-pico-record")
        self.tx: list[dict[str, Any]] = []

    def discover(self) -> dict[str, Any]:
        return {
            "a_profile": us_campaign.A_PROFILE,
            "b_profile": us_campaign.B_PROFILE,
            "a_control": True,
            "measurement_only": False,
        }

    def open(self, device: str) -> tuple[int, dict[str, Any]]:
        if device == "B":
            if self.board_b_absent:
                raise TimeoutError("Board B UART is silent")
            return 38, _uart(
                {**us_campaign.B_ID, "hclk": 170000000, "baud": 921600, "acq": 1}, "B"
            )
        assert device == "A"
        return 37, _uart({**us_campaign.A_ID, "hclk": 170000000, "baud": 921600})

    def request(self, session: int, operation: str, **params: Any) -> dict[str, Any]:
        assert session in (37, 38)
        self.calls.append(operation)
        if operation == "keepalive":
            return {"ok": True, "lease_ms": 5000}
        if session == 38:
            assert operation == "query"
            if params == {"query": "status"}:
                return _uart({**us_campaign.SAFE_B, "vdda": self.board_b_vdda}, "B")
            assert params == {"query": "health"}
            return _uart({**us_campaign.HEALTH_B, "adc_ok": self.board_b_adc_ok}, "B")
        if operation == "query":
            assert params == {"query": "status"}
            self.safe_seen = True
            return _uart(us_campaign.SAFE_A)
        if operation == "a_flash_status":
            return _uart(
                {"status": int(self.flash_dirty), "used": 0, "free": 512, "next_seq": 1}
            )
        if operation == "a_campaign_commit_ram_unwired":
            assert self.next_step == len(self.steps)
            assert self.safe_seen
            self.safe_seen = False
            return _uart(
                {
                    "ready": 1,
                    "state": 0,
                    "total": 4,
                    "storage": "ram",
                    "volatile": 1,
                    "log_volatile": 0,
                    "log_used": 0,
                    "us_mode": 1,
                    "trig": 8,
                }
            )
        if operation == "a_campaign_run_ram_unwired":
            assert self.safe_seen
            self.safe_seen = False
            return _uart(
                {
                    "ready": 1,
                    "state": 1,
                    "total": 4,
                    "storage": "ram",
                    "volatile": 1,
                    "log_volatile": 1,
                    "us_mode": 1,
                    "trig": 8,
                }
            )
        if operation == "a_campaign_status":
            return _uart(
                {
                    "state": 3,
                    "error": 0,
                    "log_used": 1,
                    "us_mode": 1,
                    "offset_us": -60,
                    "storage": "ram",
                    "volatile": 1,
                    "log_volatile": 1,
                }
            )
        if operation == "a_campaign_log":
            assert params == {"index": 0}
            return _uart({"seq": 0, "event": 6})
        if operation == "stop":
            return _uart({"out": 0, "armed": 0})
        step = self.steps[self.next_step]
        assert operation == step["operation"]
        assert params == step["params"]
        if step["safe_status_before"]:
            assert self.safe_seen
            self.safe_seen = False
        self.next_step += 1
        expected = copy.deepcopy(step["expected"])
        if self.mismatch and operation == "a_campaign_rule_readback":
            expected["hash"] ^= 1
        return _uart(expected)

    def close(self) -> None:
        self.closed = True


def test_example_renders_finite_duty_code_sweep() -> None:
    config = us_campaign.validate(example())
    rendered = us_campaign.render(config)
    assert rendered["candidate_count"] == 4
    assert rendered["ram_record_reserve"] == 49
    assert rendered["max_last_event_us"] == 1225
    assert [step["operation"] for step in rendered["operations"]].count(
        "a_campaign_rule_node_readback"
    ) == 3
    assert rendered["operations"][-1]["operation"] == "a_campaign_response_readback"
    plan = next(
        step
        for step in rendered["operations"]
        if step["operation"] == "a_campaign_pwm_plan_us"
    )
    assert plan["params"]["delta_code"] == -331
    assert plan["params"]["delay_us"] == 351
    assert plan["params"]["width_us"] == 198
    assert plan["params"]["gap_us"] == 150
    assert plan["params"]["count"] == 3


def test_signed_axis_and_signed_sense_response_use_directions() -> None:
    data = example()
    data["axes"] = [{"field": "offset_us", "first": -60, "step": -10, "choices": 2}]
    data["response"]["nodes"][0] = {
        "kind": "sense_delta",
        "lower": -200,
        "upper": -100,
        "run_length": 0,
        "maximum_gap_ms": 0,
    }
    config = us_campaign.validate(data)
    steps = us_campaign.render(config)["operations"]
    axis = next(step for step in steps if step["operation"] == "a_campaign_axis")
    assert axis["params"]["first_direction"] == "down"
    assert axis["params"]["first"] == 60
    assert axis["params"]["step_direction"] == "down"
    assert axis["params"]["step"] == 10
    response = next(
        step for step in steps if step["operation"] == "a_campaign_response_node"
    )
    assert response["params"]["lower_direction"] == "down"
    assert response["params"]["lower"] == 200
    assert response["params"]["upper_direction"] == "down"
    assert response["params"]["upper"] == 100


@pytest.mark.parametrize("mask,required", [(3, 2), (1, 0)])
def test_mixed_rule_event_mask_accepts_optional_bits(mask: int, required: int) -> None:
    data = example()
    data["rule"]["nodes"][1] = {
        "kind": "event_mask",
        "lo": mask,
        "hi": required,
        "aux_lo": 0,
        "aux_hi": 0,
        "age_ms": 0,
    }
    checked = us_campaign.validate(data)
    assert checked["rule"]["nodes"][1]["hi"] == required
    data["rule"]["nodes"][1]["hi"] = 4
    with pytest.raises(ValueError, match="event mask"):
        us_campaign.validate(data)


@pytest.mark.parametrize(
    "kind,aux_lo,aux_hi,age", [("pwm_duty_range", 0, 0, 2), ("pwm_duty_run", 3, 1, 0)]
)
def test_pwm_duty_rule_validates_basis_points(
    kind: str, aux_lo: int, aux_hi: int, age: int
) -> None:
    data = example()
    data["rule"]["nodes"][0] = {
        "kind": kind,
        "lo": 4900,
        "hi": 5100,
        "aux_lo": aux_lo,
        "aux_hi": aux_hi,
        "age_ms": age,
    }
    checked = us_campaign.validate(data)
    assert checked["rule"]["nodes"][0]["kind"] == us_campaign.TRIGGER_KINDS[kind]
    node = data["rule"]["nodes"][0]
    node["hi"] = 10001
    with pytest.raises(ValueError, match="PWM duty"):
        us_campaign.validate(data)
    node["hi"] = 5100
    node["aux_lo"] = 1
    with pytest.raises(ValueError, match="PWM duty"):
        us_campaign.validate(data)
    if kind == "pwm_duty_run":
        node["aux_lo"] = 3
        node["age_ms"] = 1
        with pytest.raises(ValueError, match="PWM duty"):
            us_campaign.validate(data)


@pytest.mark.parametrize(
    "mutate",
    [
        lambda data: data["plan"].update(count=True),
        lambda data: data.update(unknown=1),
        lambda data: data["axes"].append(copy.deepcopy(data["axes"][0])),
        lambda data: data["axes"].append(
            {"field": "offset_us", "first": -400, "step": -100, "choices": 30}
        ),
        lambda data: data["response"]["nodes"].extend(
            [
                {
                    "kind": "elapsed_range",
                    "lower": 1,
                    "upper": 10,
                    "run_length": 0,
                    "maximum_gap_ms": 0,
                },
                {
                    "kind": "or",
                    "lower": 0,
                    "upper": 0,
                    "run_length": 0,
                    "maximum_gap_ms": 0,
                },
            ]
        ),
        lambda data: data["rule"]["nodes"].insert(
            0, {"kind": "and", "lo": 0, "hi": 0, "aux_lo": 0, "aux_hi": 0, "age_ms": 0}
        ),
        lambda data: data["rule"]["nodes"][0].update(hi=3000),
    ],
)
def test_rejects_malformed_or_unguarded_configs(mutate: Any) -> None:
    data = example()
    mutate(data)
    with pytest.raises(ValueError):
        us_campaign.validate(data)


def test_fake_live_run_reads_all_config_and_cleans_up() -> None:
    config = us_campaign.validate(example())
    fake = FakeClient(config)
    report = us_campaign.execute(config, fake)
    assert report["passed"] is True
    assert report["matched"] is True
    assert report["final"]["state"] == 3
    assert report["ram_records"] == [{"kind": "OK", "seq": 0, "event": 6}]
    assert report["cleanup_passed"] is True
    assert report["flash_before"] == report["flash_after"]
    assert fake.calls[-5:] == ["stop", "query", "a_flash_status", "query", "query"]
    assert fake.closed
    assert report["final_board_b_status"]["passive"] == 1


def test_mismatched_rule_hash_blocks_commit_and_stops() -> None:
    config = us_campaign.validate(example())
    fake = FakeClient(config, mismatch=True)
    report = us_campaign.execute(config, fake)
    assert report["passed"] is False
    assert "readback mismatch" in report["error"]
    assert "a_campaign_commit_ram_unwired" not in fake.calls
    assert "stop" in fake.calls and fake.closed


def test_dirty_flash_journal_blocks_configuration() -> None:
    config = us_campaign.validate(example())
    fake = FakeClient(config, flash_dirty=True)
    report = us_campaign.execute(config, fake)
    assert report["passed"] is False
    assert "flash journal is not clean" in report["error"]
    assert fake.next_step == 0
    assert "stop" in fake.calls and fake.closed


def test_unpowered_development_board_b_blocks_line_run() -> None:
    config = us_campaign.validate(example())
    fake = FakeClient(config, board_b_absent=True)
    report = us_campaign.execute(config, fake)
    assert report["passed"] is False
    assert "Board B UART is silent" in report["error"]
    assert "a_campaign_run_ram_unwired" not in fake.calls
    assert "stop" in fake.calls and fake.closed
    assert report["cleanup_a_passed"] is True
    assert report["final_flash_status"]["status"] == 0
    assert "cleanup_b_error" in report


@pytest.mark.parametrize(
    "fake_args",
    [
        {"board_b_vdda": 2800},
        {"board_b_adc_ok": 0},
    ],
)
def test_bad_b_power_or_health_blocks_line_run(fake_args: dict[str, int]) -> None:
    config = us_campaign.validate(example())
    fake = FakeClient(
        config,
        board_b_vdda=fake_args.get("board_b_vdda", 3300),
        board_b_adc_ok=fake_args.get("board_b_adc_ok", 1),
    )
    report = us_campaign.execute(config, fake)
    assert report["passed"] is False
    assert "a_campaign_run_ram_unwired" not in fake.calls
    assert fake.next_step == 0
    assert "stop" in fake.calls and fake.closed
    assert report["cleanup_a_passed"] is True


def test_cancel_callback_stops_after_run_start() -> None:
    config = us_campaign.validate(example())
    fake = FakeClient(config)
    report = us_campaign.execute(config, fake, cancel=lambda: True)
    assert report["passed"] is False
    assert "cancelled by host" in report["error"]
    assert "a_campaign_run_ram_unwired" in fake.calls
    assert "a_campaign_log" not in fake.calls
    assert "stop" in fake.calls and fake.closed


def test_disk_full_journal_after_run_cannot_block_emergency_stop() -> None:
    config = us_campaign.validate(example())
    fake = FakeClient(config)
    disk_full = False

    def fail_after_run(entry: dict[str, Any]) -> None:
        nonlocal disk_full
        if (
            entry.get("kind") == "operation_intent"
            and entry.get("operation") == "a_campaign_status"
        ):
            disk_full = True
        if disk_full:
            raise OSError("journal disk full")

    report = us_campaign.execute(config, fake, journal=fail_after_run)
    assert report["passed"] is False
    assert "journal disk full" in report["error"]
    assert "a_campaign_run_ram_unwired" in fake.calls
    assert "stop" in fake.calls
    assert report["cleanup_stop"]["out"] == 0
    assert report["cleanup_a_passed"] is True
    assert report["cleanup_b_passed"] is True
    assert report["journal_errors"]
    assert fake.closed


def test_exact_pico_port_ignores_unrelated_usb(monkeypatch: Any) -> None:
    from serial.tools import list_ports

    ports = [
        SimpleNamespace(
            device="/dev/esp32", vid=0x303A, pid=0x1001, serial_number="ESP"
        ),
        SimpleNamespace(
            device="/dev/pico2",
            vid=0x2E8A,
            pid=0x000A,
            serial_number="B182FB16D12053F4",
        ),
    ]
    monkeypatch.setattr(list_ports, "comports", lambda: ports)
    assert us_campaign.exact_pico_port() == "/dev/pico2"
    with pytest.raises(ValueError):
        us_campaign.exact_pico_port("/dev/esp32")


def test_default_cli_only_renders(monkeypatch: Any, capsys: Any) -> None:
    monkeypatch.setattr(
        us_campaign, "exact_pico_port", lambda preferred=None: pytest.fail("USB opened")
    )
    assert us_campaign.main([str(EXAMPLE)]) == 0
    output = json.loads(capsys.readouterr().out)
    assert output["candidate_count"] == 4


@pytest.mark.parametrize(
    "text",
    [
        '{"plan": 1, "plan": 2}',
        '{"value": NaN}',
        '{"value": Infinity}',
        '{"value": -Infinity}',
    ],
)
def test_strict_json_rejects_duplicate_and_nonfinite_tokens(text: str) -> None:
    with pytest.raises(ValueError):
        us_campaign.strict_json(text)


def test_cli_rejects_duplicate_keys_before_usb(
    tmp_path: Path, monkeypatch: Any
) -> None:
    path = tmp_path / "duplicate.json"
    path.write_text('{"plan": 1, "plan": 2}', encoding="utf-8")
    monkeypatch.setattr(
        us_campaign, "exact_pico_port", lambda preferred=None: pytest.fail("USB opened")
    )
    with pytest.raises(ValueError, match="duplicate JSON key"):
        us_campaign.main([str(path)])


def test_programmatic_invalid_compiled_plan_never_opens_client() -> None:
    config = us_campaign.validate(example())
    config["candidate_count"] = 999
    fake = FakeClient(config)
    with pytest.raises(ValueError, match="compiled campaign differs"):
        us_campaign.execute(config, fake)
    assert fake.calls == []
    assert fake.closed is False


def test_live_cli_reserves_evidence_before_client_open(
    tmp_path: Path, monkeypatch: Any, capsys: Any
) -> None:
    output = tmp_path / "run.json"
    config = us_campaign.validate(example())
    fake = FakeClient(config)

    def fake_client(_port: str, timeout_s: float) -> FakeClient:
        assert timeout_s == 5.0
        assert json.loads(output.read_text(encoding="utf-8"))["state"] == "in_progress"
        assert output.with_name(output.name + ".events.jsonl").exists()
        return fake

    monkeypatch.setattr(
        us_campaign, "exact_pico_port", lambda preferred=None: "/dev/fake-pico"
    )
    monkeypatch.setattr(us_campaign, "Client", fake_client)
    assert (
        us_campaign.main(
            [str(EXAMPLE), "--run", "--ack-reduced-protection", "--output", str(output)]
        )
        == 0
    )
    report = json.loads(output.read_text(encoding="utf-8"))
    assert report["passed"] is True
    assert report["local_candidate_pins"]["board_a"]["sha256"].startswith("bc66")
    assert report["local_candidate_pins"]["pico2"]["sha256"].startswith("f278")
    events = output.with_name(output.name + ".events.jsonl").read_text(encoding="utf-8")
    assert '"kind": "campaign_reserved"' in events
    assert '"kind": "campaign_final"' in events
    assert (
        '"kind": "operation_intent", "operation": "a_campaign_run_ram_unwired"'
        in events
    )
    assert json.loads(capsys.readouterr().out)["passed"] is True


def test_bad_live_output_directory_blocks_before_usb(
    tmp_path: Path, monkeypatch: Any
) -> None:
    monkeypatch.setattr(
        us_campaign, "exact_pico_port", lambda preferred=None: pytest.fail("USB opened")
    )
    with pytest.raises(FileNotFoundError):
        us_campaign.main(
            [
                str(EXAMPLE),
                "--run",
                "--ack-reduced-protection",
                "--output",
                str(tmp_path / "missing" / "run.json"),
            ]
        )
