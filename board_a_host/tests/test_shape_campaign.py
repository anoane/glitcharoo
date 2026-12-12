"""Offline shape campaign admission and exact event-grid fixtures."""

from __future__ import annotations

import copy
import json
from pathlib import Path
from typing import Any

import pytest

from board_a_host import shape_campaign
from board_a_host.us_campaign import strict_json

EXAMPLE = Path(__file__).resolve().parents[1] / "examples" / "shape_campaign_331.json"


def example() -> dict[str, Any]:
    return json.loads(EXAMPLE.read_text(encoding="utf-8"))


def single_pulse(kind: str) -> dict[str, Any]:
    data = example()
    data["axes"] = []
    data["shape"].update(kind=kind, pulse_count=1, gap_us=0, width_us=200)
    return data


def test_three_pulse_axis_order_and_bridge_gap() -> None:
    report = shape_campaign.render(shape_campaign.validate(example()))
    assert report["connected_execution"] is False
    assert report["candidate_order"] == "axis_0_fastest"
    assert report["candidate_count"] == 4
    assert report["ram_record_reserve_conservative"] == 57
    assert report["optional_bridge_unsupported_axes"] == []
    assert report["legacy_bridge_unsupported_axes"] == ["width_us", "delta_code"]
    assert report["ram_record_config_connected"] == 34
    assert report["ram_record_reserve_connected"] == 44
    assert [
        (row["parameters"]["width_us"], row["parameters"]["delta_code"])
        for row in report["candidates"]
    ] == [(198, -331), (204, -331), (198, -300), (204, -300)]
    assert [
        (event["at_us"], event["duty_code"])
        for event in report["candidates"][0]["events"]
    ] == [(291, 1717), (489, 2048), (639, 1717), (837, 2048), (987, 1717), (1185, 2048)]
    assert [event["kind"] for event in report["candidates"][0]["events"]] == [
        "apply",
        "apply",
        "apply",
        "apply",
        "apply",
        "restore",
    ]
    assert "a_campaign_run_ram_unwired" not in {
        op["operation"] for op in report["base_shape_typed_preview"]
    }


def test_ramp_and_triangle_compile_to_distinct_staircases() -> None:
    ramp = single_pulse("ramp")
    ramp["shape"].update(delta_code=-100, steps=4)
    result = shape_campaign.validate(ramp)["candidates"][0]
    assert [(event["at_us"], event["duty_code"]) for event in result["events"]] == [
        (291, 2023),
        (341, 1998),
        (391, 1973),
        (441, 1948),
        (491, 2048),
    ]
    triangle = single_pulse("triangle")
    triangle["shape"].update(delta_code=-100, steps=2)
    result = shape_campaign.validate(triangle)["candidates"][0]
    assert [(event["at_us"], event["duty_code"]) for event in result["events"]] == [
        (291, 2048),
        (341, 1998),
        (391, 1948),
        (441, 1998),
        (491, 2048),
    ]


def test_piecewise_anchor_count_and_position_sweeps() -> None:
    data = single_pulse("piecewise")
    data["shape"].update(
        delta_code=-200,
        anchor_count=1,
        anchors=[{"at_us": 0, "delta_code": 0}, {"at_us": 60, "delta_code": 100}],
    )
    data["axes"] = [{"field": "anchor_count", "first": 1, "step": 1, "choices": 2}]
    checked = shape_campaign.validate(data)
    assert [row["point_count"] for row in checked["candidates"]] == [1, 2]
    data["shape"]["anchor_count"] = 2
    data["axes"] = [
        {
            "field": "anchor_at_us",
            "anchor_index": 1,
            "first": 60,
            "step": 20,
            "choices": 2,
        }
    ]
    checked = shape_campaign.validate(data)
    assert [
        (event["at_us"], event["duty_code"])
        for event in checked["candidates"][0]["events"]
    ] == [(291, 1848), (351, 1948), (491, 2048)]
    assert checked["optional_bridge_unsupported_axes"] == []
    assert checked["legacy_bridge_unsupported_axes"] == ["anchor_at_us"]


def test_dormant_anchor_staging_and_typed_axis_preview() -> None:
    data = single_pulse("piecewise")
    data["shape"].update(
        delta_code=-200,
        anchor_count=1,
        anchors=[{"at_us": 0, "delta_code": 0}, {"at_us": 60, "delta_code": 100}],
    )
    data["axes"] = [{"field": "anchor_count", "first": 1, "step": 1, "choices": 2}]
    report = shape_campaign.render(shape_campaign.validate(data))
    assert report["candidate_count"] == 2
    assert report["optional_bridge_unsupported_axes"] == []
    assert [op["operation"] for op in report["base_shape_typed_preview"]].count(
        "a_campaign_shape_dormant_anchor"
    ) == 1
    assert [op["operation"] for op in report["base_shape_typed_preview"]].count(
        "a_campaign_shape_dormant_anchor_readback"
    ) == 1
    assert report["shape_grid_typed_preview"][0]["field_id"] == 14
    assert "field_id" not in report["shape_grid_typed_preview"][0]["params"]
    assert report["ram_record_config_connected"] == len(
        shape_campaign.expected_grid_config(shape_campaign.validate(data))
    )
    data["shape"]["anchors"][1]["at_us"] = 200
    with pytest.raises(ValueError, match="anchor staging"):
        shape_campaign.validate(data)


def test_base_compare_may_be_overridden_by_every_candidate() -> None:
    data = single_pulse("rectangle")
    data["carrier"] = {"period_counts": 2000, "min_counts": 500, "max_counts": 1900}
    data["shape"].update(baseline_code=200, delta_code=100)
    data["axes"] = [{"field": "baseline_code", "first": 2000, "step": 10, "choices": 2}]
    assert shape_campaign.validate(data)["candidate_count"] == 2
    data["axes"] = []
    with pytest.raises(ValueError, match="base shape duty code"):
        shape_campaign.validate(data)


def test_connected_grid_log_reconstructs_attempt_indices() -> None:
    checked = shape_campaign.validate(example())
    rows = [
        {
            "event": 6,
            "flags": flag,
            "seq": index,
            "attempt": 0,
            "uptime_ms": 100,
            "data0": 3300 if data0 is None else data0,
            "data1": 3300 if data1 is None else data1,
        }
        for index, (flag, data0, data1) in enumerate(
            shape_campaign.expected_grid_config(checked)
        )
    ]

    def append(event: int, flags: int, attempt: int, data0: int, data1: int) -> None:
        rows.append(
            {
                "event": event,
                "flags": flags,
                "seq": len(rows),
                "attempt": attempt,
                "uptime_ms": 100 + len(rows),
                "data0": data0,
                "data1": data1,
            }
        )

    append(1, 0, 0, 4, 1)
    append(2, 0, 0, 0, 1)
    append(3, 2, 0, 5, 1000 | (999 << 13))
    append(2, 0, 1, 1, 1)
    append(3, 3, 1, 5, 1000 | (1300 << 13) | (1 << 26))
    append(5, 3, 1, 1, 0)
    result = shape_campaign.validate_grid_log(checked, rows)
    assert result["attempt_count"] == 2
    assert result["vdda_mv"] == 3300
    assert result["attempts"][1]["parameters"]["width_us"] == 204
    assert result["attempts"][1]["matched"] is True
    assert result["attempts"][1]["baseline_sense_mv"] == 1000
    assert result["attempts"][1]["final_sense_mv"] == 1300
    rows[0]["data1"] ^= 1
    with pytest.raises(ValueError, match="configuration data1"):
        shape_campaign.validate_grid_log(checked, rows)
    rows[0]["data1"] ^= 1
    rows[-3]["data0"] = 2
    with pytest.raises(ValueError, match="attempt index"):
        shape_campaign.validate_grid_log(checked, rows)
    rows[-3]["data0"] = 1
    hash_row = next(row for row in rows if row["flags"] == 0xFE71)
    hash_row["data0"] ^= 1
    with pytest.raises(ValueError, match="configuration data0"):
        shape_campaign.validate_grid_log(checked, rows)
    hash_row["data0"] ^= 1
    rows[-2]["flags"] = 1
    with pytest.raises(ValueError, match="RESPONSE_RULE result"):
        shape_campaign.validate_grid_log(checked, rows)
    rows[-2]["flags"] = 3
    rows[-2]["data1"] |= 1 << 27
    with pytest.raises(ValueError, match="RESPONSE_RULE result"):
        shape_campaign.validate_grid_log(checked, rows)
    rows[-2]["data1"] ^= 1 << 27
    rows[1]["data1"] = 1799
    with pytest.raises(ValueError, match="VDDA"):
        shape_campaign.validate_grid_log(checked, rows)


def test_inactive_anchor_axis_rejected() -> None:
    data = single_pulse("piecewise")
    data["shape"].update(
        delta_code=-200,
        anchor_count=1,
        anchors=[{"at_us": 0, "delta_code": 0}, {"at_us": 60, "delta_code": 100}],
    )
    data["axes"] = [
        {"field": "anchor_count", "first": 1, "step": 1, "choices": 2},
        {
            "field": "anchor_at_us",
            "anchor_index": 1,
            "first": 60,
            "step": 20,
            "choices": 2,
        },
    ]
    with pytest.raises(ValueError, match="inactive candidate anchor"):
        shape_campaign.validate(data)


def test_candidate_carrier_compare_limit_is_prevalidated() -> None:
    data = single_pulse("rectangle")
    data["shape"]["delta_code"] = -300
    data["carrier"]["min_counts"] = 3400
    data["axes"] = [{"field": "delta_code", "first": -300, "step": -31, "choices": 2}]
    with pytest.raises(ValueError, match="shape candidate 1 duty code"):
        shape_campaign.validate(data)


def test_base_event_count_uses_staged_shape() -> None:
    data = single_pulse("triangle")
    data["shape"].update(width_us=240, steps=2)
    data["axes"] = [{"field": "steps", "first": 3, "step": 0, "choices": 1}]
    report = shape_campaign.render(shape_campaign.validate(data))
    assert report["base_event_count"] == 5
    assert report["candidates"][0]["event_count"] == 7


def test_ram_reserve_includes_larger_staged_base() -> None:
    data = single_pulse("ramp")
    data["shape"].update(width_us=240, steps=8, delta_code=-100)
    base_reserve = shape_campaign.validate(data)["ram_record_reserve_conservative"]
    data["axes"] = [{"field": "steps", "first": 2, "step": 0, "choices": 1}]
    checked = shape_campaign.validate(data)
    assert checked["candidates"][0]["point_count"] == 2
    assert checked["ram_record_reserve_conservative"] == base_reserve


def test_response_window_may_outlast_trigger_wait() -> None:
    data = example()
    data["rule"]["timeout_ms"] = 100
    data["rule"]["stages"][0]["max_ms"] = 90
    data["response"]["timeout_ms"] = 500
    checked = shape_campaign.validate(data)
    assert checked["rule"]["timeout_ms"] == 100
    assert checked["response"]["timeout_ms"] == 500


def test_pwm_duty_run_and_first_edge_require_sampled_time() -> None:
    data = single_pulse("rectangle")
    data["rule"]["timeout_ms"] = 10
    data["rule"]["nodes"] = [
        {
            "kind": "pwm_duty_run",
            "lo": 4900,
            "hi": 5100,
            "aux_lo": 3,
            "aux_hi": 1,
            "age_ms": 0,
        }
    ]
    data["rule"]["stages"] = [{"first": 0, "count": 1, "min_ms": 0, "max_ms": 1}]
    with pytest.raises(ValueError, match="1 ms sample rate"):
        shape_campaign.validate(data)
    data["rule"]["stages"][0]["max_ms"] = 2
    assert shape_campaign.validate(data)["rule"]["nodes"][0]["kind"] == 17

    data["rule"]["nodes"][0] = {
        "kind": "pwm_high_rise",
        "lo": 1,
        "hi": 1,
        "aux_lo": 1,
        "aux_hi": 1,
        "age_ms": 0,
    }
    data["rule"]["stages"][0]["max_ms"] = 0
    with pytest.raises(ValueError, match="1 ms sample rate"):
        shape_campaign.validate(data)
    data["rule"]["stages"][0]["max_ms"] = 1
    assert shape_campaign.validate(data)["rule"]["nodes"][0]["kind"] == 12


def test_shape_kind_axis_revalidates_all_forms() -> None:
    data = single_pulse("ramp")
    data["shape"].update(delta_code=-100, steps=2)
    data["axes"] = [{"field": "kind", "first": 2, "step": 1, "choices": 2}]
    checked = shape_campaign.validate(data)
    assert [row["shape"] for row in checked["candidates"]] == ["ramp", "triangle"]
    assert [row["event_count"] for row in checked["candidates"]] == [3, 5]


@pytest.mark.parametrize(
    "edit",
    [
        lambda value: value["shape"].update(offset_us=-352),
        lambda value: value["shape"].update(width_us=10001),
        lambda value: value["shape"].update(gap_us=0),
        lambda value: value["shape"].update(pulse_count=1),
        lambda value: value["shape"].update(delta_code=-2048),
        lambda value: value["shape"].update(max_lateness_us=11),
        lambda value: value["shape"].update(width_us=True),
        lambda value: value["axes"].append(copy.deepcopy(value["axes"][0])),
        lambda value: value["axes"].append(
            {"field": "offset_us", "first": 58000, "step": 1, "choices": 2}
        ),
        lambda value: value["axes"].append(
            {"field": "kind", "first": 1, "step": 9223372036854775807, "choices": 2}
        ),
        lambda value: value["axes"].append(
            {"field": "kind", "first": 1, "step": 1, "choices": 1}
        ),
        lambda value: value["response"]["nodes"].extend(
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
        lambda value: value["rule"].update(timeout_ms=1),
    ],
)
def test_invalid_candidate_or_condition_fails_before_preview(edit: Any) -> None:
    data = example()
    edit(data)
    with pytest.raises(ValueError):
        shape_campaign.validate(data)


def test_invalid_cartesian_point_and_timing_candidates() -> None:
    data = single_pulse("ramp")
    data["shape"].update(delta_code=-100, steps=4)
    data["axes"] = [{"field": "width_us", "first": 200, "step": 2, "choices": 2}]
    with pytest.raises(ValueError, match="candidate 1"):
        shape_campaign.validate(data)
    data = example()
    data["axes"] = [{"field": "pulse_count", "first": 2, "step": -1, "choices": 2}]
    with pytest.raises(ValueError, match="candidate 1"):
        shape_campaign.validate(data)


def test_event_window_and_memory_admission() -> None:
    data = single_pulse("rectangle")
    data["shape"].update(delay_us=58000, offset_us=0, width_us=1000)
    assert shape_campaign.validate(data)["max_last_event_us"] == 59000
    data["shape"]["width_us"] = 1001
    with pytest.raises(ValueError, match="TIM3 window"):
        shape_campaign.validate(data)
    data = example()
    data["axes"] = [
        {"field": "width_us", "first": 198, "step": 1, "choices": 32},
        {"field": "delta_code", "first": -331, "step": 1, "choices": 2},
    ]
    with pytest.raises(ValueError, match="RAM reserve"):
        shape_campaign.validate(data)


def test_point_event_and_anchor_dwell_limits() -> None:
    data = single_pulse("rectangle")
    data["shape"].update(
        width_us=40, pulse_count=16, gap_us=20, burst_count=4, interval_us=20
    )
    compiled = shape_campaign.compile_candidate(shape_campaign._shape(data["shape"]))
    assert compiled["point_count"] == 31
    assert compiled["event_count"] == 128
    data["shape"]["burst_count"] = 5
    with pytest.raises(ValueError, match="128 events"):
        shape_campaign.validate(data)
    data = single_pulse("ramp")
    data["shape"].update(
        delta_code=100, steps=8, width_us=160, pulse_count=4, gap_us=20
    )
    with pytest.raises(ValueError, match="32 points"):
        shape_campaign.validate(data)
    data = single_pulse("piecewise")
    data["shape"].update(
        anchor_count=2,
        anchors=[{"at_us": 0, "delta_code": 0}, {"at_us": 19, "delta_code": 0}],
    )
    with pytest.raises(ValueError, match="anchor spacing"):
        shape_campaign.validate(data)


def test_strict_json_rejects_duplicate_and_nonfinite() -> None:
    with pytest.raises(ValueError, match="duplicate"):
        strict_json('{"shape":1,"shape":2}')
    with pytest.raises(ValueError, match="non-JSON"):
        strict_json('{"shape":NaN}')
