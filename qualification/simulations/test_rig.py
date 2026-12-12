"""Independent oracles for the bounded, explicitly simulated rig roles."""

from __future__ import annotations

from copy import deepcopy
from typing import Any

import pytest

from board_a_host.fault_campaign import run_campaign
from board_a_host.store import Store
from qualification.simulations.rig import (
    SimulatedRig,
    base_action,
    mixed_trigger,
    plan,
    pulse_schedule,
    recognize,
    run_case,
    run_suite,
    staged_duty_geometry_stimulus,
    staged_duty_geometry_trigger,
    staged_stimulus,
    staged_trigger,
    stimulus,
    validate_action,
    validate_stimulus,
    validate_trigger,
)


def test_real_campaign_planner_stops_on_mixed_trigger_and_target_condition() -> None:
    first = run_suite()
    assert first == run_suite()
    assert first["classification"] == "simulated"
    found, timeout, malformed, exhausted = first["cases"][:4]
    assert (found["status"], found["attempts"], found["winner_index"]) == (
        "success",
        4,
        3,
    )
    assert [shot["outcome"] for shot in found["shots"]] == [
        "nominal",
        "nominal",
        "nominal",
        "changed",
    ]
    assert found["shots"][3]["trigger_ns"] == 4500
    assert found["shots"][3]["pulses"] == [
        {"index": 0, "start_ns": 4850, "end_ns": 202850, "shift_counts": 220},
        {"index": 1, "start_ns": 352850, "end_ns": 550850, "shift_counts": 220},
        {"index": 2, "start_ns": 700850, "end_ns": 898850, "shift_counts": 220},
    ]
    assert found["artifact_count"] == 8
    assert found["event_kinds"].count("attempt_result") == 4
    assert (found["ready_calls"], found["fire_calls"], found["restore_calls"]) == (
        1,
        4,
        9,
    )
    assert found["audit_valid"] is True
    assert timeout["status"] == "exhausted" and timeout["attempts"] == 2
    assert timeout["restore_calls"] == 5
    assert all(
        shot["outcome"] == "no_response" and not shot["pulses"]
        for shot in timeout["shots"]
    )
    assert malformed["shots"][1]["outcome"] == "malformed"
    assert malformed["status"] == "success" and malformed["winner_index"] == 3
    assert exhausted["status"] == "exhausted" and exhausted["attempts"] == 3
    assert [case["name"] for case in first["cases"][4:]] == [
        "near_period_timeout",
        "missing_event_timeout",
        "sense_fall_reset",
        "sense_run_biphasic",
        "signed_offset_target_response",
        "staged_mixed_found",
        "staged_noise_timeout",
        "later_event_alignment_found",
        "pwm_high_period_ramp_found",
        "staircase_sweep_external_stop",
        "triangle_overstress_reset",
        "width_gap_window_found",
        "interval_count_window_found",
        "negative_offset_amplitude_window_found",
        "external_reset_condition_stops_scan",
        "overlapping_preamble_later_match",
        "sixteen_cycle_gap_timeout",
        "geometric_late_match_found",
        "stale_sense_gap_timeout",
        "rail_pattern_without_outcome_rejected",
        "missing_external_field_aborts",
        "board_b_capture_loss_aborts",
        "cancel_after_one_attempt",
        "time_budget_after_one_attempt",
        "eight_axis_biphasic_search_found",
        "pwm_duty_exact_ratio_event_found",
        "pwm_duty_run_event_found",
        "pwm_duty_run_sample_gap_timeout",
        "staged_geometric_duty_response_found",
        "staged_geometric_wrong_period_exhausted",
        "staged_geometric_stale_sense_exhausted",
    ]
    assert all(
        not shot["pulses"] for case in first["cases"][4:6] for shot in case["shots"]
    )
    assert first["cases"][6]["shots"][0]["outcome"] == "reset"
    assert first["cases"][7]["shots"][0]["pulses"][1]["shift_counts"] == 220
    signed = first["cases"][8]
    assert (signed["status"], signed["attempts"], signed["winner_index"]) == (
        "success",
        1,
        0,
    )
    assert signed["shots"][0]["outcome"] == "changed"
    assert signed["shots"][0]["pulses"] == [
        {"index": 0, "start_ns": 295500, "end_ns": 493500, "shift_counts": -331},
        {"index": 1, "start_ns": 643500, "end_ns": 841500, "shift_counts": -331},
        {"index": 2, "start_ns": 991500, "end_ns": 1189500, "shift_counts": -331},
    ]
    assert all(case["audit_valid"] is True for case in first["cases"])
    width_gap, interval_count, negative_grid, reset_stop, overlap = first["cases"][
        15:20
    ]
    assert [
        (case["attempts"], case["winner_index"])
        for case in (width_gap, interval_count, negative_grid)
    ] == [(4, 3)] * 3
    assert [pulse["shift_counts"] for pulse in negative_grid["shots"][3]["pulses"]] == [
        -331,
        -331,
        -331,
    ]
    assert negative_grid["shots"][3]["pulses"][0]["start_ns"] == 295_500
    assert reset_stop["shots"][0]["outcome"] == "nominal"
    assert reset_stop["shots"][1]["outcome"] == "reset"
    assert (reset_stop["attempts"], reset_stop["winner_index"]) == (2, 1)
    assert overlap["shots"][3]["trigger_ns"] == 8200
    assert all(case["audit_valid"] for case in first["cases"])


def test_extended_failure_and_search_cases_have_independent_outcomes() -> None:
    cases = run_suite()["cases"][20:29]
    long_gap, geometry, stale, false_rail, missing, lost, cancelled, timed, grid = cases
    assert long_gap["status"] == "exhausted"
    assert long_gap["shots"][0]["trigger_ns"] is None
    assert long_gap["shots"][0]["pulses"] == []
    assert geometry["status"] == "success" and geometry["winner_index"] == 3
    assert geometry["shots"][0]["trigger_ns"] == 13_500
    assert stale["status"] == "exhausted" and stale["shots"][0]["pulses"] == []
    assert false_rail["shots"][0]["outcome"] == "nominal"
    assert false_rail["shots"][0]["rail_samples_mv"][2] == 875
    assert (false_rail["status"], false_rail["winner_index"]) == ("success", 3)
    assert (missing["status"], missing["attempts"], missing["restore_calls"]) == (
        "incomplete",
        1,
        3,
    )
    assert missing["event_kinds"].count("campaign_error") == 1
    assert (lost["status"], lost["attempts"], lost["restore_calls"]) == (
        "incomplete",
        1,
        3,
    )
    assert lost["artifact_count"] == 1
    assert lost["event_kinds"].count("campaign_error") == 1
    assert (cancelled["status"], cancelled["attempts"]) == ("cancelled", 1)
    assert (timed["status"], timed["attempts"]) == ("time_budget", 1)
    assert (grid["status"], grid["attempts"], grid["winner_index"]) == (
        "success",
        8,
        7,
    )
    assert grid["prevalidated_candidates"] == 256
    assert [pulse["shift_counts"] for pulse in grid["shots"][7]["pulses"]] == [
        -331,
        331,
        -331,
    ]
    assert grid["shots"][7]["pulses"][0]["start_ns"] == 295_500
    assert all(case["audit_valid"] for case in cases)


def test_duty_ratio_and_run_use_complete_consecutive_pwm_cycles() -> None:
    source = stimulus()
    trigger: dict[str, Any] = {
        "pwm_pattern": [],
        "pwm_duty_rule": {
            "kind": "range",
            "basis_points": [4000, 4000],
            "run_count": 1,
            "max_gap_ns": 2000,
        },
        "sense_rule": None,
        "event_mask": 1,
        "max_skew_ns": 1500,
    }
    assert recognize(trigger, source) == 4200
    source["pwm_cycles"][1]["period_ticks"] = 251
    assert recognize(trigger, source) is None
    source = stimulus()
    trigger["pwm_duty_rule"] = {
        "kind": "run",
        "basis_points": [3000, 5000],
        "run_count": 3,
        "max_gap_ns": 2000,
    }
    trigger["max_skew_ns"] = 500
    assert recognize(trigger, source) == 4500
    source["pwm_cycles"][1]["sample_id"] = 3
    source["pwm_cycles"][2]["sample_id"] = 4
    assert recognize(trigger, source) is None
    source = stimulus()
    source["pwm_cycles"][2]["tick_ns"] = 4001
    assert recognize(trigger, source) is None
    assert [case["status"] for case in run_suite()["cases"][29:32]] == [
        "success",
        "success",
        "exhausted",
    ]


def test_staged_geometry_and_external_response_stop_exact_eight_candidate_scan() -> (
    None
):
    source = staged_duty_geometry_stimulus()
    trigger = staged_duty_geometry_trigger()
    assert recognize(trigger, source) == 12000
    wrong_period = deepcopy(source)
    wrong_period["pwm_cycles"][-1]["period_ticks"] = 272
    assert recognize(trigger, wrong_period) is None
    stale_sense = deepcopy(source)
    stale_sense["sense"][-1]["tick_ns"] = 12700
    broader_stage = deepcopy(trigger)
    broader_stage["stages"][1]["maximum_delay_ns"] = 2500
    assert recognize(broader_stage, stale_sense) is None
    found, period_miss, sense_miss = run_suite()["cases"][32:]
    assert (found["status"], found["attempts"], found["winner_index"]) == (
        "success",
        8,
        7,
    )
    assert found["prevalidated_candidates"] == 8
    assert found["event_kinds"].count("attempt_result") == 8
    assert found["artifact_count"] == 16
    assert [shot["outcome"] for shot in found["shots"]] == ["nominal"] * 7 + ["changed"]
    winner = found["shots"][7]
    assert winner["trigger_ns"] == 12000
    assert winner["pulses"][0] == {
        "index": 0,
        "start_ns": 303000,
        "end_ns": 501000,
        "shift_counts": -331,
    }
    assert all(
        case["status"] == "exhausted"
        and case["attempts"] == 2
        and all(not shot["pulses"] for shot in case["shots"])
        for case in (period_miss, sense_miss)
    )
    assert all(case["audit_valid"] for case in (found, period_miss, sense_miss))


def test_staged_mixed_rule_requires_ordered_debounced_sense() -> None:
    inputs = staged_stimulus()
    rule = staged_trigger()
    assert recognize(rule, inputs) == 7000
    noisy = deepcopy(inputs)
    noisy["sense"][4]["code"] = 800
    assert recognize(rule, noisy) is None
    too_soon = deepcopy(rule)
    too_soon["stages"][1]["minimum_delay_ns"] = 2501
    assert recognize(too_soon, inputs) is None
    too_late = deepcopy(rule)
    too_late["stages"][1]["maximum_delay_ns"] = 2499
    assert recognize(too_late, inputs) is None
    assert run_suite()["cases"][9]["shots"][3]["trigger_ns"] == 7000
    assert all(not shot["pulses"] for shot in run_suite()["cases"][10]["shots"])


def test_staged_rule_can_use_later_preamble_when_first_window_expires() -> None:
    inputs = stimulus()
    inputs["pwm_cycles"].extend(
        [
            {"sample_id": 4, "tick_ns": 10000, "period_ticks": 250, "high_ticks": 80},
            {"sample_id": 5, "tick_ns": 11500, "period_ticks": 250, "high_ticks": 100},
            {"sample_id": 6, "tick_ns": 13000, "period_ticks": 250, "high_ticks": 120},
        ]
    )
    inputs["sense"].extend(
        [
            {"tick_ns": 15000, "code": 1000},
            {"tick_ns": 16000, "code": 1002},
            {"tick_ns": 17000, "code": 999},
        ]
    )
    inputs["events"].append({"tick_ns": 14200, "bits": 1})
    rule = staged_trigger()
    rule["stages"][0]["maximum_delay_ns"] = 15000
    assert recognize(rule, inputs) == 17000


def test_later_aligned_event_and_period_ramp_are_accepted() -> None:
    late = deepcopy(stimulus())
    late["events"] = [
        {"tick_ns": 1000, "bits": 1},
        {"tick_ns": 4600, "bits": 1},
    ]
    assert recognize(mixed_trigger(), late) == 4600
    summary = run_suite()
    assert summary["cases"][11]["shots"][0]["trigger_ns"] == 4600
    assert summary["cases"][12]["shots"][0]["trigger_ns"] == 4680
    assert summary["cases"][12]["status"] == "success"


def test_variable_shapes_and_external_stop_remain_bounded() -> None:
    summary = run_suite()
    staircase = summary["cases"][13]
    assert (staircase["status"], staircase["attempts"], staircase["winner_index"]) == (
        "success",
        6,
        5,
    )
    assert [shot["outcome"] for shot in staircase["shots"]] == [
        "nominal",
        "nominal",
        "nominal",
        "nominal",
        "nominal",
        "changed",
    ]
    assert [pulse["shift_counts"] for pulse in staircase["shots"][5]["pulses"]] == [
        55,
        110,
        165,
        220,
    ]
    assert staircase["event_kinds"].count("attempt_result") == 6
    triangle = summary["cases"][14]
    assert triangle["status"] == "exhausted"
    assert triangle["shots"][0]["outcome"] == "reset"
    assert [pulse["shift_counts"] for pulse in triangle["shots"][0]["pulses"]] == [
        300,
        600,
        900,
        600,
        300,
    ]
    negative = base_action()
    negative.update({"shape": "staircase", "count": 3, "shift_counts": -331})
    assert [pulse["shift_counts"] for pulse in pulse_schedule(negative, 0)] == [
        -110,
        -220,
        -331,
    ]


def test_staged_and_shape_bounds_reject_before_ready() -> None:
    bad = staged_trigger()
    bad["stages"] *= 5
    with pytest.raises(ValueError, match="stage count"):
        validate_trigger(bad)
    bad = staged_trigger()
    bad["stages"][1]["maximum_delay_ns"] = 1999
    with pytest.raises(ValueError, match="stage maximum delay"):
        validate_trigger(bad)
    bad_action = base_action()
    bad_action.update({"shape": "triangle", "count": 2})
    with pytest.raises(ValueError, match="three pulses"):
        validate_action(bad_action)
    bad_action.update({"shape": "staircase", "count": 1})
    with pytest.raises(ValueError, match="two pulses"):
        validate_action(bad_action)


def test_pwm_geometric_pattern_rejects_near_miss_id_gap_and_period_error() -> None:
    trigger = mixed_trigger()
    source = stimulus()
    assert recognize(trigger, source) == 4500
    wrong_high = deepcopy(source)
    wrong_high["pwm_cycles"][1]["high_ticks"] = 102
    assert recognize(trigger, wrong_high) is None
    wrong_period = deepcopy(source)
    wrong_period["pwm_cycles"][2]["period_ticks"] = 253
    assert recognize(trigger, wrong_period) is None
    missing_cycle = deepcopy(source)
    missing_cycle["pwm_cycles"][1]["sample_id"] = 4
    missing_cycle["pwm_cycles"][2]["sample_id"] = 5
    assert recognize(trigger, missing_cycle) is None


def test_sense_rise_fall_range_run_noise_and_mixed_skew() -> None:
    source = stimulus()
    trigger = mixed_trigger()
    assert recognize(trigger, source) == 4500
    noisy = deepcopy(source)
    noisy["sense"] = [
        {"tick_ns": 1000, "code": 500},
        {"tick_ns": 2500, "code": 503},
        {"tick_ns": 4000, "code": 498},
    ]
    assert recognize(trigger, noisy) is None
    fall = deepcopy(trigger)
    fall["pwm_pattern"] = []
    fall["event_mask"] = 0
    fall["sense_rule"]["kind"] = "fall"
    falling = deepcopy(source)
    falling["sense"] = [
        {"tick_ns": 1000, "code": 900},
        {"tick_ns": 2500, "code": 890},
        {"tick_ns": 4000, "code": 500},
    ]
    assert recognize(fall, falling) == 4000
    run = deepcopy(fall)
    run["sense_rule"].update({"kind": "run", "code_range": [495, 505], "run_count": 2})
    assert recognize(run, noisy) == 2500
    range_trigger = deepcopy(run)
    range_trigger["sense_rule"].update(
        {"kind": "range", "code_range": [890, 910], "run_count": 1}
    )
    assert recognize(range_trigger, source) == 4000
    skewed = deepcopy(trigger)
    skewed["max_skew_ns"] = 100
    assert recognize(skewed, source) is None


def test_shapes_counts_intervals_and_restore_fit_finite_lease() -> None:
    action = base_action()
    action.update(
        {
            "shape": "biphasic",
            "count": 2,
            "shift_counts": -220,
            "pulse_width_ns": 100,
            "gap_ns": 150,
            "interval_ns": 50,
            "delay_ns": 350,
            "offset_ns": 60,
            "lease_ns": 1000,
        }
    )
    assert pulse_schedule(action, 4500) == [
        {"index": 0, "start_ns": 4910, "end_ns": 5010, "shift_counts": -220},
        {"index": 1, "start_ns": 5210, "end_ns": 5310, "shift_counts": 220},
    ]
    too_short = deepcopy(action)
    too_short["lease_ns"] = 809
    with pytest.raises(ValueError, match="finite lease"):
        validate_action(too_short)
    too_short["lease_ns"] = 810
    validate_action(too_short)


def test_signed_offset_is_relative_to_delay_and_never_precedes_trigger() -> None:
    action = base_action()
    action.update(
        {
            "delay_ns": 351_000,
            "offset_ns": -60_000,
            "pulse_width_ns": 198_000,
            "gap_ns": 150_000,
            "count": 3,
            "shift_counts": -331,
        }
    )
    assert pulse_schedule(action, 0) == [
        {"index": 0, "start_ns": 291000, "end_ns": 489000, "shift_counts": -331},
        {"index": 1, "start_ns": 639000, "end_ns": 837000, "shift_counts": -331},
        {"index": 2, "start_ns": 987000, "end_ns": 1185000, "shift_counts": -331},
    ]
    action["offset_ns"] = -351_000
    validate_action(action)
    assert pulse_schedule(action, 0)[0]["start_ns"] == 0
    action["offset_ns"] = -351_001
    with pytest.raises(ValueError, match="before trigger"):
        validate_action(action)


def test_pretrigger_candidate_rejected_before_backend_ready() -> None:
    rig = SimulatedRig(stimulus(), mixed_trigger())
    invalid = plan(max_attempts=1)
    invalid["axes"] = []
    invalid["base"].update({"delay_ns": 351_000, "offset_ns": -351_001})
    with Store(":memory:") as store:
        with pytest.raises(ValueError, match="before trigger"):
            run_campaign(store, invalid, rig)
        assert store.audit()["experiments"] == 0
    assert rig.ready_calls == 0 and rig.fire_calls == 0


def test_invalid_candidate_rejected_before_backend_ready_or_store_event() -> None:
    rig = SimulatedRig(stimulus(), mixed_trigger())
    invalid = plan()
    invalid["axes"][0]["values"] = [200, 3_000_000]
    with Store(":memory:") as store:
        with pytest.raises(ValueError, match="finite lease"):
            run_campaign(store, invalid, rig)
        assert store.audit()["experiments"] == 0
    assert rig.ready_calls == 0 and rig.fire_calls == 0


@pytest.mark.parametrize(
    "change",
    [
        lambda value: value["pwm_cycles"].append(value["pwm_cycles"][-1].copy()),
        lambda value: value["sense"][0].update(code=4096),
        lambda value: value["events"][0].update(tick_ns=-1),
    ],
)
def test_malformed_stimulus_is_rejected(change) -> None:
    value = stimulus()
    change(value)
    with pytest.raises(ValueError):
        validate_stimulus(value)


def test_trigger_and_action_bounds_reject_ambiguous_or_unbounded_inputs() -> None:
    trigger = mixed_trigger()
    trigger["pwm_pattern"] *= 6
    with pytest.raises(ValueError, match="pattern length"):
        validate_trigger(trigger)
    trigger = mixed_trigger()
    trigger["sense_rule"]["delta_code"] = True
    with pytest.raises(ValueError, match="SENSE delta"):
        validate_trigger(trigger)
    action = base_action()
    action["count"] = 33
    with pytest.raises(ValueError, match="count"):
        validate_action(action)
    action = base_action()
    action["shape"] = "arbitrary_runtime_code"
    with pytest.raises(ValueError, match="shape"):
        validate_action(action)


def test_reset_and_malformed_are_distinct_from_changed_success() -> None:
    config = plan(max_attempts=1)
    config["axes"] = []
    config["base"]["shift_counts"] = 900
    reset = run_case("reset", stimulus(), mixed_trigger(), config)
    assert reset["status"] == "exhausted"
    assert reset["shots"][0]["outcome"] == "reset"
    config["base"]["shift_counts"] = 220
    config["base"]["delay_ns"] = 350
    malformed = run_case(
        "malformed", stimulus(), mixed_trigger(), config, malformed_attempts=(0,)
    )
    assert malformed["status"] == "exhausted"
    assert malformed["shots"][0]["outcome"] == "malformed"


def test_seed_changes_probe_noise_but_preserves_bounded_outcome() -> None:
    left = run_suite(1701)
    right = run_suite(1702)
    assert left != right
    assert [case["status"] for case in left["cases"]] == [
        case["status"] for case in right["cases"]
    ]
