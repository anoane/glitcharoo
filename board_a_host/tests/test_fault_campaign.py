"""Campaign behavior with a simulated backend; no physical shot is fired."""

from __future__ import annotations

import copy
import threading

import pytest

from board_a_host.fault_campaign import SCHEMA, candidates, run_campaign, validate_plan
from board_a_host.store import Store


def plan() -> dict:
    return {
        "schema": SCHEMA,
        "mode": "pwm_vid",
        "base": {"delay_ns": 100, "duty_code": 1000, "shape": [0, 1, 0]},
        "axes": [
            {"path": "delay_ns", "values": [100, 200]},
            {"path": "duty_code", "values": [1000, 1100]},
        ],
        "max_attempts": 4,
        "max_total_ms": 60000,
        "cooldown_ms": 1,
        "success": {"path": "external.target_passed", "operator": "eq", "value": True},
    }


class SimulatedBackend:
    classification = "simulated"

    def __init__(self) -> None:
        self.ready_calls = 0
        self.fire_calls = 0
        self.restore_calls = 0
        self.reject_duty: int | None = None
        self.omit_external = False
        self.none_external = False
        self.lose_board_b = False
        self.raise_on_fire = False
        self.mutate_command = False
        self.external_sequence: list[dict] | None = None

    def validate_candidate(self, mode: str, candidate: dict) -> None:
        assert mode == "pwm_vid"
        if candidate["duty_code"] == self.reject_duty:
            raise ValueError("unsupported duty")
        if self.mutate_command:
            candidate["delay_ns"] = -1

    def ready(self, mode: str) -> dict:
        self.ready_calls += 1
        return {"ready": mode == "pwm_vid", "identity": "simulated"}

    def fire(self, mode: str, candidate: dict) -> dict:
        self.fire_calls += 1
        if self.raise_on_fire:
            raise RuntimeError("transport lost")
        if self.mutate_command:
            candidate["shape"].append(99)
        external = (
            {}
            if self.omit_external
            else {
                "target_passed": None
                if self.none_external
                else candidate["delay_ns"] == 200 and candidate["duty_code"] == 1000
            }
        )
        if self.external_sequence is not None:
            external = self.external_sequence[self.fire_calls - 1]
        return {
            "external": external,
            "actuator_verified": True,
            "rail_verified": True,
            "observers": {
                "pico2": {
                    "raw": b"simulated pico edge and rail trace",
                    "complete": True,
                    "lost": 0,
                    "resolution_ns": 5.88,
                },
                "board_b": {
                    "raw": b"simulated board b edge and rail trace",
                    "complete": True,
                    "lost": 1 if self.lose_board_b else 0,
                    "resolution_ns": 5.88,
                },
            },
        }

    def restore(self) -> dict:
        self.restore_calls += 1
        return {"output_off": True}


def test_stops_on_verified_external_condition_and_journals_every_shot(tmp_path) -> None:
    backend = SimulatedBackend()
    with Store(tmp_path / "campaign.sqlite3") as store:
        result = run_campaign(store, plan(), backend, sleeper=lambda _: None)
        record = store.get(result["experiment_id"])
        audit = store.audit()
    assert result["status"] == "success"
    assert result["attempts"] == 3
    assert result["winner"]["command"] == {
        "delay_ns": 200,
        "duty_code": 1000,
        "shape": [0, 1, 0],
    }
    assert backend.ready_calls == 1
    assert backend.fire_calls == 3
    assert backend.restore_calls == 7
    assert record["status"] == "completed"
    assert sum(event["kind"] == "attempt_started" for event in record["events"]) == 3
    assert sum(event["kind"] == "attempt_result" for event in record["events"]) == 3
    assert len(record["artifacts"]) == 6
    assert audit["valid"] is True


def test_rejects_entire_grid_before_backend_ready_or_output(tmp_path) -> None:
    backend = SimulatedBackend()
    backend.reject_duty = 1100
    with Store(tmp_path / "campaign.sqlite3") as store:
        with pytest.raises(ValueError, match="unsupported duty"):
            run_campaign(store, plan(), backend)
        assert store.audit()["experiments"] == 0
    assert backend.ready_calls == 0
    assert backend.fire_calls == 0


@pytest.mark.parametrize(
    "missing_external,none_external,lose_board_b",
    [(True, False, False), (False, True, False), (False, False, True)],
)
def test_missing_outcome_or_probe_loss_cannot_be_a_success(
    tmp_path, missing_external: bool, none_external: bool, lose_board_b: bool
) -> None:
    config = plan()
    config["success"] = {
        "not": {"path": "external.target_passed", "operator": "eq", "value": True}
    }
    backend = SimulatedBackend()
    backend.omit_external = missing_external
    backend.none_external = none_external
    backend.lose_board_b = lose_board_b
    with Store(tmp_path / "campaign.sqlite3") as store:
        result = run_campaign(store, config, backend, sleeper=lambda _: None)
        record = store.get(result["experiment_id"])
    assert result["status"] == "incomplete"
    assert result["attempts"] == 1
    assert record["status"] == "incomplete"
    assert backend.restore_calls >= 3


def test_backend_exception_restores_output_and_records_error(tmp_path) -> None:
    backend = SimulatedBackend()
    backend.raise_on_fire = True
    with Store(tmp_path / "campaign.sqlite3") as store:
        result = run_campaign(store, plan(), backend)
        record = store.get(result["experiment_id"])
    assert result["status"] == "incomplete"
    assert result["attempts"] == 1
    assert backend.restore_calls >= 3
    assert any(event["kind"] == "campaign_error" for event in record["events"])


def test_cancel_before_first_shot_keeps_output_off(tmp_path) -> None:
    backend = SimulatedBackend()
    cancelled = threading.Event()
    cancelled.set()
    with Store(tmp_path / "campaign.sqlite3") as store:
        result = run_campaign(store, plan(), backend, cancel=cancelled)
        record = store.get(result["experiment_id"])
    assert result["status"] == "cancelled"
    assert result["attempts"] == 0
    assert record["status"] == "cancelled"
    assert backend.fire_calls == 0
    assert backend.restore_calls == 1


def test_backend_cannot_mutate_logged_or_prevalidated_candidate(tmp_path) -> None:
    backend = SimulatedBackend()
    backend.mutate_command = True
    with Store(tmp_path / "campaign.sqlite3") as store:
        result = run_campaign(store, plan(), backend, sleeper=lambda _: None)
        record = store.get(result["experiment_id"])
    first = next(
        event for event in record["events"] if event["kind"] == "attempt_started"
    )
    assert first["content"]["command"]["delay_ns"] == 100
    assert first["content"]["command"]["shape"] == [0, 1, 0]
    assert result["winner"]["command"]["shape"] == [0, 1, 0]


def test_plan_is_bounded_and_candidate_order_is_stable() -> None:
    config = plan()
    assert [
        (index, item["delay_ns"], item["duty_code"])
        for index, item in candidates(config)
    ] == [(0, 100, 1000), (1, 100, 1100), (2, 200, 1000), (3, 200, 1100)]
    assert validate_plan(config) == config
    bad = copy.deepcopy(config)
    bad["axes"][0]["values"] = [100] * 257
    with pytest.raises(ValueError, match="axis values"):
        validate_plan(bad)
    bad = copy.deepcopy(config)
    bad["success"] = {"path": "observers.pico2", "operator": "eq", "value": True}
    with pytest.raises(ValueError, match="external evidence"):
        validate_plan(bad)
    bad = copy.deepcopy(config)
    bad["axes"][1] = {"path": "shape.0", "values": [0, 1]}
    bad["axes"].append({"path": "shape", "values": [[0, 1, 0]]})
    with pytest.raises(ValueError, match="overlapping"):
        validate_plan(bad)


def test_sweep_stops_on_bounded_numeric_and_sampled_pattern_condition(tmp_path) -> None:
    config = plan()
    config["max_attempts"] = 2
    config["success"] = {
        "all": [
            {
                "path": "external.sense_mv",
                "operator": "in_range",
                "value": [900, 1100],
            },
            {
                "path": "external.rail_samples_mv",
                "operator": "sample_pattern",
                "value": [[990, 1010], [850, 900], [990, 1010]],
            },
        ]
    }
    backend = SimulatedBackend()
    backend.external_sequence = [
        {"sense_mv": 1000, "rail_samples_mv": [1000, 1000, 1000, 1000]},
        {"sense_mv": 995, "rail_samples_mv": [1200, 1002, 875, 1004, 1200]},
    ]
    with Store(tmp_path / "campaign.sqlite3") as store:
        result = run_campaign(store, config, backend, sleeper=lambda _: None)
        record = store.get(result["experiment_id"])
    assert result["status"] == "success"
    assert result["attempts"] == 2
    assert result["winner"]["index"] == 1
    assert len(record["artifacts"]) == 4
    assert [
        event["content"]["index"]
        for event in record["events"]
        if event["kind"] == "attempt_result"
    ] == [0, 1]


@pytest.mark.parametrize(
    "rule",
    [
        {"path": "external.x", "operator": "in_range", "value": [1, 0]},
        {"path": "external.x", "operator": "in_range", "value": [False, 1]},
        {"path": "external.x", "operator": "in_range", "value": [0, float("inf")]},
        {"path": "external.x", "operator": "sample_pattern", "value": [[0, 1]]},
        {
            "path": "external.x",
            "operator": "sample_pattern",
            "value": [[0, 1], [float("nan"), 2]],
        },
        {
            "path": "external.x",
            "operator": "sample_pattern",
            "value": [[0, 1]] * 65,
        },
    ],
)
def test_invalid_outcome_pattern_is_rejected_before_backend_ready(
    tmp_path, rule
) -> None:
    config = plan()
    config["success"] = rule
    backend = SimulatedBackend()
    with Store(tmp_path / "campaign.sqlite3") as store:
        with pytest.raises(ValueError, match="range|sample pattern"):
            run_campaign(store, config, backend)
        assert store.audit()["experiments"] == 0
    assert backend.ready_calls == 0
    assert backend.fire_calls == 0


@pytest.mark.parametrize(
    "samples",
    [None, [1000, "bad", 875], [1000] * 4097, [1000, float("inf")]],
)
def test_malformed_sampled_outcome_cannot_satisfy_a_negated_rule(
    tmp_path, samples
) -> None:
    config = plan()
    config["success"] = {
        "not": {
            "path": "external.rail_samples_mv",
            "operator": "sample_pattern",
            "value": [[990, 1010], [850, 900]],
        }
    }
    backend = SimulatedBackend()
    backend.external_sequence = [{"rail_samples_mv": samples}]
    with Store(tmp_path / "campaign.sqlite3") as store:
        result = run_campaign(store, config, backend, sleeper=lambda _: None)
        record = store.get(result["experiment_id"])
    assert result["status"] == "incomplete"
    assert result["attempts"] == 1
    assert result["winner"] is None
    assert record["status"] == "incomplete"
