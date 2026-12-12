"""Compile bounded PMBus voltage-command timelines without opening hardware.

The pulse grammar adapts the voltage-step timing in dalzyu/pico-ga100vfi and
darkmaniac7/cmp170hx-8gb-vfi-tools. Their board-specific reset, unlock and
mode registers are deliberately separate from this planner. See
docs/UPSTREAM_PORT.md for provenance and the connected-hardware boundary.
"""

from __future__ import annotations

from dataclasses import asdict, dataclass

from .common import encode, integer, sha

SCHEMA = "glitcharoo.pmbus-timeline/1"
MAX_EVENTS = 128
MAX_PULSES = 16
MAX_BURSTS = 8
MAX_WINDOW_US = 600_000_000


@dataclass(frozen=True)
class TargetProfile:
    """Target-specific measured limits; values here never configure a device."""

    identity: str
    calibration_sha256: str
    controller: str
    address_7bit: int
    nominal_mv: int
    minimum_mv: int
    maximum_mv: int
    maximum_step_mv: int
    vout_lsb_uv: int
    maximum_quantization_error_uv: int
    write_worst_us: int
    trigger_worst_us: int
    rail_lag_min_us: int
    rail_lag_max_us: int
    trigger_guard_us: int
    maximum_window_us: int


@dataclass(frozen=True)
class DipTrain:
    """A pulse train in microseconds relative to a controlled or observed event."""

    v_dip_mv: int
    v_restore_mv: int
    t_dip_us: int
    pulse_width_us: int
    gap_us: int
    pulse_count: int
    burst_count: int
    interval_us: int
    delay_us: int
    final_nominal_gap_us: int
    owns_trigger: bool


@dataclass(frozen=True)
class VoltageWrite:
    """Scheduled START of one VOUT_COMMAND write, not a measured rail edge."""

    at_us: int
    kind: str
    setpoint_mv: int
    code: int
    quantized_uv: int
    planned_rail_at_us: int


@dataclass(frozen=True)
class Timeline:
    schema: str
    profile_identity: str
    profile_calibration_sha256: str
    controller: str
    address_7bit: int
    command_register: int
    owns_trigger: bool
    write_worst_us: int
    events: tuple[VoltageWrite, ...]
    command_window_us: int
    fingerprint_sha256: str


def _profile(profile: TargetProfile) -> None:
    if not isinstance(profile, TargetProfile):
        raise TypeError("PMBus target profile required")
    if (
        not profile.identity
        or len(profile.identity) > 128
        or any(ord(char) < 33 or ord(char) > 126 for char in profile.identity)
    ):
        raise ValueError("invalid target identity")
    digest = profile.calibration_sha256
    if len(digest) != 64 or any(char not in "0123456789abcdef" for char in digest):
        raise ValueError("measured calibration digest required")
    if profile.controller not in ("MP2888B_GA100", "direct_code_pmbus"):
        raise ValueError("unsupported PMBus controller label")
    integer(profile.address_7bit, 8, 119, "seven-bit PMBus address")
    integer(profile.minimum_mv, 1, 5000, "minimum millivolts")
    integer(profile.nominal_mv, profile.minimum_mv, 5000, "nominal millivolts")
    integer(profile.maximum_mv, profile.nominal_mv, 5000, "maximum millivolts")
    integer(profile.maximum_step_mv, 1, 1000, "maximum step millivolts")
    integer(profile.vout_lsb_uv, 1, 100000, "VOUT code quantum")
    integer(
        profile.maximum_quantization_error_uv,
        0,
        50000,
        "maximum quantization error",
    )
    if profile.maximum_quantization_error_uv > profile.vout_lsb_uv // 2:
        raise ValueError("quantization error exceeds half a VOUT code")
    integer(profile.write_worst_us, 1, 100000, "measured worst write time")
    integer(profile.trigger_worst_us, 1, 100000, "measured worst trigger release time")
    integer(profile.rail_lag_min_us, 0, 100000, "minimum rail lag")
    integer(
        profile.rail_lag_max_us,
        profile.rail_lag_min_us,
        100000,
        "maximum rail lag",
    )
    integer(profile.trigger_guard_us, 0, 10000, "trigger guard")
    integer(profile.maximum_window_us, 1, MAX_WINDOW_US, "command window")
    if profile.controller == "MP2888B_GA100" and profile.vout_lsb_uv != 6250:
        raise ValueError("GA100 MP2888B profile differs from referenced code quantum")


def _code(profile: TargetProfile, millivolts: int) -> tuple[int, int]:
    integer(millivolts, profile.minimum_mv, profile.maximum_mv, "setpoint millivolts")
    requested_uv = millivolts * 1000
    code = (requested_uv + profile.vout_lsb_uv // 2) // profile.vout_lsb_uv
    quantized_uv = code * profile.vout_lsb_uv
    if code > 65535 or abs(quantized_uv - requested_uv) > (
        profile.maximum_quantization_error_uv
    ):
        raise ValueError("setpoint cannot be represented within calibration")
    if not profile.minimum_mv * 1000 <= quantized_uv <= profile.maximum_mv * 1000:
        raise ValueError("quantized setpoint leaves target limits")
    return code, quantized_uv


def _train(profile: TargetProfile, train: DipTrain) -> None:
    if not isinstance(train, DipTrain):
        raise TypeError("PMBus dip train required")
    _code(profile, train.v_dip_mv)
    _code(profile, train.v_restore_mv)
    _code(profile, profile.nominal_mv)
    integer(train.t_dip_us, -MAX_WINDOW_US, MAX_WINDOW_US, "dip time")
    integer(train.pulse_width_us, profile.write_worst_us, MAX_WINDOW_US, "pulse width")
    integer(train.pulse_count, 1, MAX_PULSES, "pulse count")
    integer(train.burst_count, 1, MAX_BURSTS, "burst count")
    integer(
        train.delay_us,
        profile.rail_lag_min_us,
        profile.rail_lag_max_us,
        "rail-delay compensation",
    )
    integer(
        train.final_nominal_gap_us,
        profile.write_worst_us,
        MAX_WINDOW_US,
        "final nominal gap",
    )
    if type(train.owns_trigger) is not bool:
        raise ValueError("owns_trigger must be boolean")
    if train.pulse_count == 1:
        if train.gap_us != 0:
            raise ValueError("one pulse must have zero gap")
    else:
        integer(train.gap_us, profile.write_worst_us, MAX_WINDOW_US, "pulse gap")
    if train.burst_count == 1:
        if train.interval_us != 0:
            raise ValueError("one burst must have zero interval")
    else:
        integer(
            train.interval_us,
            profile.write_worst_us,
            MAX_WINDOW_US,
            "burst interval",
        )
    quantized = [
        _code(profile, profile.nominal_mv)[1],
        _code(profile, train.v_dip_mv)[1],
        _code(profile, train.v_restore_mv)[1],
    ]
    for left, right in zip(quantized, quantized[1:]):
        if abs(right - left) > profile.maximum_step_mv * 1000:
            raise ValueError("PMBus voltage step exceeds target limit")
    if abs(quantized[2] - quantized[0]) > profile.maximum_step_mv * 1000:
        raise ValueError("final nominal step exceeds target limit")


def compile_timeline(profile: TargetProfile, train: DipTrain) -> Timeline:
    """Return a deterministic command plan with no bus or GPIO side effects."""
    _profile(profile)
    _train(profile, train)
    pulse_span = train.pulse_count * train.pulse_width_us
    pulse_span += (train.pulse_count - 1) * train.gap_us
    events = []
    for burst in range(train.burst_count):
        burst_start = burst * (pulse_span + train.interval_us)
        for pulse in range(train.pulse_count):
            logical_start = train.t_dip_us + burst_start
            logical_start += pulse * (train.pulse_width_us + train.gap_us)
            command_start = logical_start - train.delay_us
            for kind, at_us, millivolts in (
                ("dip", command_start, train.v_dip_mv),
                (
                    "pulse_restore",
                    command_start + train.pulse_width_us,
                    train.v_restore_mv,
                ),
            ):
                code, quantized_uv = _code(profile, millivolts)
                events.append(
                    VoltageWrite(
                        at_us,
                        kind,
                        millivolts,
                        code,
                        quantized_uv,
                        at_us + train.delay_us,
                    )
                )
    final_at = events[-1].at_us + train.final_nominal_gap_us
    code, quantized_uv = _code(profile, profile.nominal_mv)
    events.append(
        VoltageWrite(
            final_at,
            "final_nominal",
            profile.nominal_mv,
            code,
            quantized_uv,
            final_at + train.delay_us,
        )
    )
    if len(events) > MAX_EVENTS:
        raise ValueError("PMBus command count exceeds bounded timeline")
    events.sort(key=lambda event: event.at_us)
    for index, event in enumerate(events):
        if not train.owns_trigger and event.at_us < 0:
            raise ValueError("observed trigger cannot schedule a prior write")
        if train.owns_trigger and (
            event.at_us < profile.trigger_worst_us + profile.trigger_guard_us
            and event.at_us + profile.write_worst_us > -profile.trigger_guard_us
        ):
            raise ValueError("PMBus write overlaps controlled trigger release")
        if index and (event.at_us - events[index - 1].at_us < profile.write_worst_us):
            raise ValueError("PMBus commands overlap at measured worst write time")
    command_window_us = events[-1].at_us + profile.write_worst_us - events[0].at_us
    if (
        command_window_us > profile.maximum_window_us
        or events[0].at_us < -profile.maximum_window_us
        or events[-1].at_us + profile.write_worst_us > profile.maximum_window_us
    ):
        raise ValueError("PMBus timeline exceeds target lease")
    body = {
        "schema": SCHEMA,
        "profile": asdict(profile),
        "train": asdict(train),
        "events": [asdict(event) for event in events],
        "command_window_us": command_window_us,
    }
    return Timeline(
        schema=SCHEMA,
        profile_identity=profile.identity,
        profile_calibration_sha256=profile.calibration_sha256,
        controller=profile.controller,
        address_7bit=profile.address_7bit,
        command_register=0x21,
        owns_trigger=train.owns_trigger,
        write_worst_us=profile.write_worst_us,
        events=tuple(events),
        command_window_us=command_window_us,
        fingerprint_sha256=sha(encode(body)),
    )
