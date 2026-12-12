"""Independent arithmetic checks for targetless RULE-to-TIM3 campaign captures.

Board B period and high-time pairs use its 170 MHz TIM2 clock. These checks
describe LINE PWM only; they cannot infer a target rail voltage or a common
electrical trigger-to-LINE latency.
"""

from __future__ import annotations

import statistics
from typing import Any

WATCH_NODES = (
    (1, 70, 95, 240, 260, 0),
    (2, 900, 1100, 0, 0, 1),
    (5, 0, 0, 0, 0, 0),
)
SWEEP_NODES = ((2, 900, 1100, 0, 0, 0),)
NO_MATCH_NODES = (
    (2, 0, 7200, 0, 0, 0),
    (7, 0, 0, 0, 0, 0),
    (2, 0, 7200, 0, 0, 0),
    (5, 0, 0, 0, 0, 0),
)
ELAPSED_NODES = ((4, 5, 10, 0, 0, 0),)


def fnv_hash(words: list[int]) -> int:
    """Return the firmware's unsigned 32-bit word-wise FNV hash."""
    value = 2166136261
    for word in words:
        value = ((value ^ (word & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return value


def rule_hash(nodes: tuple[tuple[int, ...], ...]) -> int:
    words = [len(nodes), 1, 900]
    for node in nodes:
        words.extend(node)
    words.extend((0, len(nodes), 0, 800))
    return fnv_hash(words)


def response_hash(lower: int = 1200, upper: int = 1400) -> int:
    return fnv_hash([1, 0, 50, 100, 1, lower, upper, 0, 0])


def expected_config_words(*, watch: bool, delta_code: int) -> list[int]:
    """Encode FI_CONFIG schema 1 words, retaining signed field bit patterns."""
    if delta_code not in (-331, 331):
        raise ValueError("unreviewed duty shift")
    words = [0] * 40
    words[:18] = [
        1,
        20261212,
        1 if watch else 4,
        1,
        1,
        1,
        8,
        2048,
        (-60000) & 0xFFFFFFFF,
        351000,
        198000,
        150000 if watch else 0,
        3 if watch else 1,
        100000000,
        1,
        0,
        delta_code & 0xFFFFFFFF,
        0 if watch else 2,
    ]
    if not watch:
        words[18:32] = [
            2,
            0,
            2,
            351000,
            0,
            10000,
            0,
            4,
            0,
            2,
            198000,
            0,
            10000,
            0,
        ]
    words[32:39] = [5, 1 << 26, 1 << 26, 0, 0, 1, 500]
    return words


def expected_extra_records(
    nodes: tuple[tuple[int, ...], ...],
    lower: int = 1200,
    upper: int = 1400,
) -> list[tuple[int, int, int]]:
    """Encode the US, response, and RULE metadata after the 20 base records."""
    records = [
        (0xFD00, 1000, 1),
        (0xFE70, 1, 50 | (100 << 16)),
        (0xFE71, response_hash(lower, upper), 1),
        (0xFE00, 1, lower),
        (0xFE01, upper, 0),
        (0xFE02, 0, 0),
        (0xFF70, len(nodes) | (1 << 16), 900),
        (0xFF71, rule_hash(nodes), 1),
    ]
    for index, (kind, lo, hi, aux_lo, aux_hi, age_ms) in enumerate(nodes):
        records.extend(
            (
                (0xFF00 + 3 * index, kind, lo),
                (0xFF01 + 3 * index, hi, aux_lo),
                (0xFF02 + 3 * index, aux_hi, age_ms),
            )
        )
    records.extend(((0xFF60, 0, len(nodes)), (0xFF61, 0, 800)))
    return records


def analyze_watch(
    pairs: list[tuple[int, int]], trigger_position: int, delta_code: int
) -> dict[str, Any]:
    """Resolve three bounded duty excursions from a complete WATCH snapshot."""
    if len(pairs) != 2048 or not 900 <= trigger_position <= 1100:
        raise ValueError("incomplete 2048-pair WATCH snapshot")
    if delta_code not in (-331, 331):
        raise ValueError("unreviewed duty shift")
    prefix = [0]
    outliers: list[int] = []
    for index, (period, high) in enumerate(pairs):
        if not 0 < high < period < 1000:
            raise ValueError("invalid period/high pair")
        if not 240 <= period <= 265:
            outliers.append(index)
        prefix.append(prefix[-1] + period)
    passive = int(
        statistics.median(
            high for _, high in pairs[trigger_position - 160 : trigger_position - 32]
        )
    )
    baseline = int(
        statistics.median(
            high for _, high in pairs[trigger_position + 32 : trigger_position + 128]
        )
    )
    selected: list[tuple[int, int]] = []
    active = -1
    for index in range(trigger_position + 128, len(pairs)):
        high = pairs[index][1]
        excursion = (
            baseline + 11 <= high <= baseline + 35
            if delta_code > 0
            else baseline - 35 <= high <= baseline - 11
        )
        if excursion and active < 0:
            active = index
        elif not excursion and active >= 0:
            selected.append((active, index))
            active = -1
    if active >= 0:
        selected.append((active, len(pairs)))
    merged: list[tuple[int, int]] = []
    for first, last in selected:
        if merged and first - merged[-1][1] <= 2:
            merged[-1] = (merged[-1][0], last)
        else:
            merged.append((first, last))
    runs = [(first, last) for first, last in merged if last - first >= 70]
    if len(merged) != 3 or len(runs) != 3:
        raise ValueError("Board B did not resolve exactly three LINE pulses")

    def elapsed_us(first: int, last: int) -> float:
        return (prefix[last] - prefix[first]) / 170.0

    widths = [round(elapsed_us(first, last), 3) for first, last in runs]
    gaps = [
        round(elapsed_us(runs[index][1], runs[index + 1][0]), 3) for index in range(2)
    ]
    end = runs[-1][1]
    if end + 16 >= len(pairs):
        raise ValueError("Board B WATCH has no postaction tail")
    tail = int(statistics.median(high for _, high in pairs[end + 16 :]))
    anomalous_outliers = [
        index
        for index in outliers
        if abs(index - trigger_position) > 8 and not end - 8 <= index <= end + 24
    ]
    result = {
        "timer_hz": 170_000_000,
        "watch_trigger": "passive_to_board_a_baseline_handoff",
        "passive_high_ticks": passive,
        "baseline_high_ticks": baseline,
        "pulse_runs": runs,
        "widths_us": widths,
        "gaps_us": gaps,
        "tail_high_ticks": tail,
        "period_outlier_indices": outliers,
        "anomalous_period_outlier_indices": anomalous_outliers,
        "limits": (
            "Widths and gaps are quantized by complete PWM carrier periods. "
            "WATCH is not a shared electrical trigger-to-TIM3 origin."
        ),
    }
    if (
        not 65 <= passive <= 90
        or not 110 <= baseline <= 140
        or any(not 183 <= width <= 213 for width in widths)
        or any(not 135 <= gap <= 165 for gap in gaps)
        or end > 1968
        or not 65 <= tail <= 100
        or len(outliers) > 4
        or anomalous_outliers
    ):
        raise ValueError("Board B WATCH failed bounded LINE-pulse oracle")
    return result


def verify_ram_records(
    records: list[dict[str, Any]],
    *,
    config_count: int,
    matched: bool,
    attempts: int,
    delta_code: int,
) -> dict[str, Any]:
    """Check every RAM record and independently decode response observations."""
    watch = attempts == 1
    if attempts not in (1, 4) or config_count != (39 if watch else 33):
        raise ValueError("unreviewed RAM campaign geometry")
    if watch and matched:
        raise ValueError("watch case must exhaust")
    expected_events = [1]
    for _ in range(attempts):
        expected_events.extend((2, 3))
    expected_events.append(5)
    if len(records) != config_count + len(expected_events):
        raise ValueError("RAM record count mismatch")
    if any(record.get("seq") != index for index, record in enumerate(records)):
        raise ValueError("RAM sequence gap")
    if any(record.get("event") != 6 for record in records[:config_count]):
        raise ValueError("RAM configuration prefix incomplete")
    base_words = expected_config_words(watch=watch, delta_code=delta_code)
    for index, record in enumerate(records[:20]):
        data0 = record.get("data0")
        data1 = record.get("data1")
        expected0 = base_words[index * 2]
        expected1 = base_words[index * 2 + 1]
        if (
            record.get("flags") != index
            or record.get("attempt") != 0
            or data0 != expected0
            or (
                (type(data1) is not int or not 1800 <= data1 <= 3600)
                if index == 19
                else data1 != expected1
            )
        ):
            raise ValueError("RAM base plan/configuration word mismatch")
    nodes = WATCH_NODES if watch else SWEEP_NODES
    extra = expected_extra_records(nodes)
    if len(extra) != config_count - 20:
        raise ValueError("RAM configuration geometry mismatch")
    for record, (flags, data0, data1) in zip(records[20:config_count], extra):
        if (
            record.get("flags") != flags
            or record.get("attempt") != 0
            or record.get("data0") != data0
            or record.get("data1") != data1
        ):
            raise ValueError("RAM US/RULE/response metadata mismatch")
    active = records[config_count:]
    if [record.get("event") for record in active] != expected_events:
        raise ValueError("RAM attempt/terminal event order")
    campaign = active[0]
    if (
        campaign.get("attempt") != 0
        or campaign.get("flags") != 0
        or campaign.get("data0") != attempts
        or campaign.get("data1") != 1
    ):
        raise ValueError("RAM campaign start mismatch")
    observations: list[dict[str, int]] = []
    for index in range(attempts):
        start = active[1 + 2 * index]
        result = active[2 + 2 * index]
        expected_match = matched and index == attempts - 1
        if (
            start.get("attempt") != index
            or result.get("attempt") != index
            or start.get("flags") != 0
            or start.get("data0") != index
            or start.get("data1") != 1
            or result.get("data0") != 5
            or result.get("flags") != (3 if expected_match else 2)
        ):
            raise ValueError("RAM attempt result or index mismatch")
        value = result.get("data1")
        if type(value) is not int or value < 0 or value & ~((1 << 27) - 1):
            raise ValueError("malformed packed SENSE response")
        baseline = value & 0x1FFF
        measured = (value >> 13) & 0x1FFF
        bit = (value >> 26) & 1
        if (
            not 900 <= baseline <= 1100
            or not (
                1200 <= measured <= 1400 if expected_match else 900 <= measured <= 1100
            )
            or bit != int(expected_match)
        ):
            raise ValueError("RAM SENSE response does not match external emulator")
        observations.append(
            {
                "attempt": index,
                "baseline_mv": baseline,
                "response_mv": measured,
                "matched": bit,
            }
        )
    terminal = active[-1]
    expected_state = 3 if matched else 4
    if (
        terminal.get("attempt") != (attempts - 1 if matched else attempts)
        or terminal.get("flags") != expected_state
        or terminal.get("data0") != (attempts - 1 if matched else attempts)
        or terminal.get("data1") != 0
    ):
        raise ValueError("RAM terminal result mismatch")
    return {
        "config_records": config_count,
        "attempts": attempts,
        "responses": observations,
    }


def verify_no_match_records(records: list[dict[str, Any]]) -> dict[str, int]:
    """Check a tautologically false RULE timeout before any attempt or action."""
    if len(records) != 44 or any(
        row.get("seq") != index for index, row in enumerate(records)
    ):
        raise ValueError("no-match RAM record count or sequence mismatch")
    base = expected_config_words(watch=False, delta_code=331)
    base[2] = 1  # one candidate, with the three-pulse staged action never executed
    base[11] = 150000
    base[12] = 3
    base[17] = 0
    base[18:32] = [0] * 14
    for index, row in enumerate(records[:20]):
        if (
            row.get("event") != 6
            or row.get("flags") != index
            or row.get("attempt") != 0
            or row.get("data0") != base[index * 2]
            or (
                not 1800 <= row.get("data1", -1) <= 3600
                if index == 19
                else row.get("data1") != base[index * 2 + 1]
            )
        ):
            raise ValueError("no-match base configuration mismatch")
    for row, (flags, data0, data1) in zip(
        records[20:42], expected_extra_records(NO_MATCH_NODES)
    ):
        if (
            row.get("event") != 6
            or row.get("flags") != flags
            or row.get("attempt") != 0
            or row.get("data0") != data0
            or row.get("data1") != data1
        ):
            raise ValueError("no-match RULE/response metadata mismatch")
    campaign, terminal = records[42:]
    if (
        campaign.get("event"),
        campaign.get("flags"),
        campaign.get("attempt"),
        campaign.get("data0"),
        campaign.get("data1"),
    ) != (1, 0, 0, 1, 1) or (
        terminal.get("event"),
        terminal.get("flags"),
        terminal.get("attempt"),
        terminal.get("data0"),
        terminal.get("data1"),
    ) != (5, 6, 0, 0, 7):
        raise ValueError("no-match timeout or no-action terminal mismatch")
    return {"config_records": 42, "attempts": 0, "timeout_error": 7}


def verify_elapsed_records(records: list[dict[str, Any]]) -> dict[str, int]:
    """Check one elapsed-triggered action and its unmet external SENSE rule."""
    if len(records) != 37 or any(
        row.get("seq") != index for index, row in enumerate(records)
    ):
        raise ValueError("elapsed RAM record count or sequence mismatch")
    words = expected_config_words(watch=True, delta_code=331)
    for index, row in enumerate(records[:20]):
        if (
            row.get("event") != 6
            or row.get("flags") != index
            or row.get("attempt") != 0
            or row.get("data0") != words[index * 2]
            or (
                not 1800 <= row.get("data1", -1) <= 3600
                if index == 19
                else row.get("data1") != words[index * 2 + 1]
            )
        ):
            raise ValueError("elapsed base configuration mismatch")
    for row, (flags, data0, data1) in zip(
        records[20:33], expected_extra_records(ELAPSED_NODES, 7100, 7200)
    ):
        if (
            row.get("event") != 6
            or row.get("flags") != flags
            or row.get("attempt") != 0
            or row.get("data0") != data0
            or row.get("data1") != data1
        ):
            raise ValueError("elapsed RULE/response metadata mismatch")
    campaign, start, result, terminal = records[33:]
    if (
        (
            campaign.get("event"),
            campaign.get("flags"),
            campaign.get("attempt"),
            campaign.get("data0"),
            campaign.get("data1"),
        )
        != (1, 0, 0, 1, 1)
        or (
            start.get("event"),
            start.get("flags"),
            start.get("attempt"),
            start.get("data0"),
            start.get("data1"),
        )
        != (2, 0, 0, 0, 1)
        or (
            result.get("event"),
            result.get("flags"),
            result.get("attempt"),
            result.get("data0"),
        )
        != (3, 2, 0, 5)
        or (
            terminal.get("event"),
            terminal.get("flags"),
            terminal.get("attempt"),
            terminal.get("data0"),
            terminal.get("data1"),
        )
        != (5, 4, 1, 1, 0)
    ):
        raise ValueError("elapsed attempt/terminal mismatch")
    packed = result.get("data1")
    if type(packed) is not int or packed < 0 or packed >= 1 << 27:
        raise ValueError("elapsed packed SENSE response malformed")
    baseline = packed & 0x1FFF
    observed = (packed >> 13) & 0x1FFF
    if baseline > 7200 or observed >= 7100 or (packed >> 26) != 0:
        raise ValueError("elapsed response unexpectedly matched")
    return {
        "config_records": 33,
        "attempts": 1,
        "baseline_mv": baseline,
        "response_mv": observed,
    }
