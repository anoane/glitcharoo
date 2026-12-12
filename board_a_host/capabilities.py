"""Authoritative host operation schema shared by CLI, GUI and dispatcher.

Embedded endpoints independently enforce their exported runtime bounds; the
host applies the conservative compiled profile and checks runtime identities.
"""

from copy import deepcopy

from .common import integer, number


def p(
    kind,
    default=None,
    required=False,
    unit="",
    minimum=None,
    maximum=None,
    choices=None,
    help="",
):
    out = {"type": kind, "required": required, "unit": unit, "help": help}
    if default is not None:
        out["default"] = default
    if minimum is not None:
        out["minimum"] = minimum
    if maximum is not None:
        out["maximum"] = maximum
    if choices is not None:
        out["choices"] = choices
    return out


def op(title, parameters, backend="offline", result="analysis"):
    return {
        "title": title,
        "backend": backend,
        "parameters": parameters,
        "result_kind": result,
        "physical_validation": False,
    }


OPERATIONS = {
    "waveform": op(
        "Render numerical waveform",
        {"definition": p("json", required=True)},
        result="trace",
    ),
    "compile-waveform": op(
        "Compile bounded standalone table/playlist",
        {
            "definition": p("json", required=True),
            "reference_v": p("number", 3.3, unit="V", minimum=1.8, maximum=3.6),
            "table_length": p("integer", 64, unit="samples", minimum=2, maximum=64),
        },
        result="profile",
    ),
    "compile-connected-hrtim": op(
        "Compile a numerical waveform into connected V4.3 HRTIM duty codes",
        {
            "definition": p("json", required=True),
            "input_low_v": p(
                "number", required=True, unit="numerical V", minimum=0, maximum=3.3
            ),
            "input_high_v": p(
                "number", required=True, unit="numerical V", minimum=0, maximum=3.3
            ),
            "duty_low_code": p(
                "integer",
                required=True,
                unit="12-bit duty code",
                minimum=128,
                maximum=3967,
            ),
            "duty_high_code": p(
                "integer",
                required=True,
                unit="12-bit duty code",
                minimum=128,
                maximum=3967,
            ),
            "carrier_period_counts": p(
                "integer", 8059, unit="HRTIM counts", minimum=256, maximum=65503
            ),
            "compare_min_counts": p("integer", 96, unit="HRTIM counts", minimum=96),
            "compare_max_counts": p("integer", unit="HRTIM counts", minimum=96),
            "table_length": p("integer", 64, unit="samples", minimum=2, maximum=64),
        },
        result="profile",
    ),
    "trace-to-waveform": op(
        "Copy a recorded interval into the numerical editor",
        {
            "trace": p("json", required=True),
            "channel": p("string", required=True),
            "start_s": p("number", 0.0, unit="s", minimum=0, maximum=1000000000),
            "period_s": p(
                "number", required=True, unit="s", minimum=0.000002, maximum=1000000
            ),
            "table_length": p("integer", 64, minimum=2, maximum=4096),
            "interpolation": p("enum", "linear", choices=["linear", "nearest", "hold"]),
        },
        result="waveform-definition",
    ),
    "reconstruct": op(
        "Segment, align and reconstruct recorded trace",
        {
            "trace": p("json", required=True),
            "configuration": p("json", {"operations": []}),
        },
        result="trace",
    ),
    "recognize": op(
        "Offline signal recognition annotations",
        {"trace": p("json", required=True), "configuration": p("json", required=True)},
        result="recognition",
    ),
    "compare": op(
        "Compare independent traces",
        {
            "reference": p("json", required=True),
            "observed": p("json", required=True),
            "configuration": p("json", {}),
        },
        result="comparison",
    ),
    "explore": op(
        "Offline numerical parameter exploration",
        {
            "configuration": p("json", required=True),
            "checkpoint": p("json"),
            "cancel": p("boolean", False),
        },
        result="exploration",
    ),
    "calibrate": op(
        "Fit and independently validate numerical calibration",
        {"dataset": p("json", required=True)},
        result="calibration",
    ),
    "review-recording": op(
        "Decode native multichannel recording",
        {
            "recording": p("binary", required=True),
            "classification": p(
                "enum",
                "instrument-recorded-unverified",
                choices=["simulated", "instrument-recorded-unverified"],
            ),
        },
        result="recording",
    ),
    "recording-trace": op(
        "Explicitly reconstruct native ADC samples",
        {
            "recording": p("json", required=True),
            "step_s": p("number", 0.01, unit="s", minimum=0.000001, maximum=10),
            "voltage_u_v": p("number", required=True, unit="V", minimum=0, maximum=3.3),
            "max_gap_s": p("number", 0.25, unit="s", minimum=0.000001, maximum=120),
        },
        result="trace",
    ),
    "import-board-a-adc": op(
        "Import actual Board A ADC diagnostic export",
        {
            "recording": p("binary", required=True),
            "configuration": p("json", required=True),
        },
        result="diagnostic",
    ),
    "import-board-a-edges": op(
        "Import actual Board A edge diagnostic export",
        {
            "recording": p("binary", required=True),
            "configuration": p("json", required=True),
        },
        result="diagnostic",
    ),
    "pico-timing": op(
        "Compare native and transport observation intervals",
        {"recording": p("json", required=True)},
        result="comparison",
    ),
    "trace-csv": op(
        "Export recorded/reconstructed trace as structured CSV",
        {"trace": p("json", required=True)},
        result="csv",
    ),
    "standalone-commands": op(
        "Export checked standalone configuration commands",
        {"profile": p("json", required=True)},
        result="commands",
    ),
    "connected-commands": op(
        "Export checked connected V4.3 HRTIM duty configuration commands",
        {"profile": p("json", required=True)},
        result="commands",
    ),
    "connected-b-plan": op(
        "Plan finite dual-mode Board B source commands for the V2 wiring",
        {"profile": p("json", required=True)},
        result="commands",
    ),
    "connected-b-dac-plan": op(
        "Plan a V6.1 DAC playlist on Board B PA4 to Board A SENSE",
        {"profile": p("json", required=True)},
        result="commands",
    ),
    "connected-b-run": op(
        "Run a finite dual-mode Board B source window with safe-state readback",
        {
            "port": p("string", required=True),
            "profile": p("json", required=True),
            "qualified_fixture": p("boolean", False),
        },
        backend="manual-connected",
        result="source-window",
    ),
    "connected-b-dac-run": op(
        "Run a finite Board B PA4 DAC playlist into Board A SENSE",
        {
            "port": p("string", required=True),
            "profile": p("json", required=True),
            "lease_ms": p("integer", unit="ms", minimum=100, maximum=30000),
            "qualified_fixture": p("boolean", False),
        },
        backend="manual-connected",
        result="source-window",
    ),
    "connected-b-v2-read": op(
        "Read one bounded V2 Board B diagnostic through the native dual profile",
        {
            "port": p("string", required=True),
            "request": p("json", required=True),
            "qualified_fixture": p("boolean", False),
        },
        backend="manual-connected",
        result="diagnostic",
    ),
    "connected-run-program": op(
        "Supervised connected HRTIM playlist with passive Board B recording",
        {
            "port": p("string", required=True),
            "profile": p("json", required=True),
            "acquisition": p(
                "json",
                {
                    "mask": 7,
                    "interval_ms": 100,
                    "oversample": 4,
                    "mode": "stream",
                    "frames": 0,
                    "duration_ms": 10000,
                },
            ),
            "lease_ms": p("integer", 1000, unit="ms", minimum=100, maximum=30000),
            "qualified_fixture": p("boolean", False),
            "ack_reduced_protection": p("boolean", required=True),
        },
        backend="manual-connected",
        result="recording",
    ),
    "connected-run-hrpwm": op(
        "Supervised constant connected HRTIM duty with passive Board B recording",
        {
            "port": p("string", required=True),
            "settings": p("json", required=True),
            "acquisition": p(
                "json",
                {
                    "mask": 7,
                    "interval_ms": 100,
                    "oversample": 4,
                    "mode": "stream",
                    "frames": 0,
                    "duration_ms": 10000,
                },
            ),
            "lease_ms": p("integer", 1000, unit="ms", minimum=100, maximum=30000),
            "qualified_fixture": p("boolean", False),
            "ack_reduced_protection": p("boolean", required=True),
        },
        backend="manual-connected",
        result="recording",
    ),
    "standalone-configure": op(
        "Upload an isolated standalone table/playlist",
        {
            "port": p("string", required=True),
            "profile": p("json", required=True),
            "qualified_fixture": p("boolean", False),
        },
        backend="manual-standalone",
        result="configuration",
    ),
    "standalone-play": op(
        "Manually play configured standalone waveform",
        {
            "port": p("string", required=True),
            "lease_ms": p("integer", 1000, unit="ms", minimum=100, maximum=30000),
            "monitor_low": p(
                "integer", required=True, unit="ADC code", minimum=0, maximum=4079
            ),
            "monitor_high": p(
                "integer", required=True, unit="ADC code", minimum=16, maximum=4095
            ),
            "qualified_fixture": p("boolean", False),
        },
        backend="manual-standalone",
    ),
    "standalone-pwm": op(
        "Manually run conventional isolated PWM",
        {
            "port": p("string", required=True),
            "frequency_hz": p("integer", 100, unit="Hz", minimum=2, maximum=1000),
            "duty_permille": p(
                "integer", 500, unit="permille", minimum=100, maximum=900
            ),
            "lease_ms": p("integer", 1000, unit="ms", minimum=100, maximum=30000),
            "monitor_low": p(
                "integer", required=True, unit="ADC code", minimum=0, maximum=4079
            ),
            "monitor_high": p(
                "integer", required=True, unit="ADC code", minimum=16, maximum=4095
            ),
            "qualified_fixture": p("boolean", False),
        },
        backend="manual-standalone",
    ),
    "standalone-stop": op(
        "Stop standalone output",
        {"port": p("string", required=True), "qualified_fixture": p("boolean", False)},
        backend="manual-standalone",
    ),
    "discover": op(
        "Identify the native Pico and selected measurement board",
        {
            "port": p("string", required=True),
            "device": p("enum", "B", choices=["A", "B"]),
            "qualified_fixture": p("boolean", False),
        },
        backend="passive-live",
        result="diagnostics",
    ),
    "acquire": op(
        "Record passive multichannel acquisition",
        {
            "port": p("string", required=True),
            "configuration": p(
                "json",
                {
                    "mask": 7,
                    "interval_ms": 100,
                    "oversample": 4,
                    "mode": "finite",
                    "frames": 20,
                    "duration_ms": 2500,
                },
            ),
            "include_a": p("boolean", False),
            "qualified_fixture": p("boolean", False),
        },
        backend="passive-live",
        result="recording",
    ),
    "simulate-acquisition": op(
        "Exercise native transport with synthetic data",
        {
            "configuration": p(
                "json",
                {
                    "mask": 7,
                    "interval_ms": 100,
                    "oversample": 4,
                    "mode": "finite",
                    "frames": 20,
                    "duration_ms": 2500,
                },
            )
        },
        backend="simulated",
        result="recording",
    ),
}

WAVEFORM_PARAMETERS = {
    "name": p("string", "edited-waveform"),
    "shape": p(
        "enum",
        "sine",
        choices=[
            "sine",
            "triangle",
            "saw",
            "reverse_saw",
            "square",
            "constant",
            "table",
            "piecewise",
            "concatenate",
        ],
    ),
    "baseline_v": p("number", 1.65, unit="V", minimum=0, maximum=3.3),
    "amplitude_v": p("number", 1.0, unit="V", minimum=-3.3, maximum=3.3),
    "offset_v": p("number", 0.0, unit="V", minimum=-3.3, maximum=3.3),
    "frequency_hz": p("number", 5.0, unit="Hz", minimum=0.000001, maximum=500000),
    "period_s": p(
        "number",
        unit="s",
        minimum=0.000002,
        maximum=1000000,
        help="Optional period; editor uses this instead of frequency when set",
    ),
    "phase_turns": p("number", 0.0, unit="turns", minimum=-1000, maximum=1000),
    "duty_cycle": p("number", 0.5, unit="fraction", minimum=0.000001, maximum=0.999999),
    "duration_s": p("number", 0.4, unit="s", minimum=0.000001, maximum=1000000),
    "repetitions": p("integer", 2, unit="count", minimum=1, maximum=1000000),
    "sample_interval_s": p("number", 0.001, unit="s", minimum=0.000001, maximum=3600),
    "interpolation": p("enum", "linear", choices=["linear", "nearest", "hold"]),
    "table": p("json", [-1.0, 0.0, 1.0, 0.0]),
    "pieces": p("json", [{"start": 0, "end": 1, "expression": "sin(2*pi*x)"}]),
    "segments": p("json", []),
}


def validate(name, values):
    if name not in OPERATIONS:
        raise ValueError("unsupported operation: " + name)
    parameters = OPERATIONS[name]["parameters"]
    if type(values) is not dict or set(values) - set(parameters):
        raise ValueError("unknown parameters")
    out = {}
    for key, schema in parameters.items():
        value = values.get(key, deepcopy(schema.get("default")))
        if value is None:
            if schema.get("required"):
                raise ValueError("missing parameter " + key)
            continue
        kind = schema["type"]
        if kind == "integer":
            integer(
                value,
                schema.get("minimum", -(1 << 63)),
                schema.get("maximum", (1 << 63) - 1),
                key,
            )
        elif kind == "number":
            number(
                value, schema.get("minimum", -1e300), schema.get("maximum", 1e300), key
            )
        elif kind == "boolean":
            if type(value) is not bool:
                raise ValueError(key + " must be boolean")
        elif kind in ("string", "enum", "binary"):
            if type(value) is not str or not value or len(value) > 4096:
                raise ValueError(key + " must be a nonempty string")
            if kind == "enum" and value not in schema["choices"]:
                raise ValueError("unsupported " + key)
        elif kind == "json" and type(value) not in (dict, list, str):
            raise ValueError(key + " requires JSON value or a JSON filename")
        out[key] = value
    return out


def inventory():
    return {
        "release": "6.1",
        "operations": deepcopy(OPERATIONS),
        "waveform_parameters": deepcopy(WAVEFORM_PARAMETERS),
        "firmware": {
            "A": {
                "identity": "lab_v61",
                "role": "isolated standalone laboratory fixture",
                "uart": "USART2 PA2/PA3 115200",
                "waveform_output": "PA4 DAC / PA6 conventional PWM",
                "pin_map": "V6.0 standalone fixture; not connected Board A target path",
                "update_ms": 1,
                "period_ms": [20, 10000],
                "code": [128, 3967],
                "table_points": [2, 64],
                "table_banks": 4,
                "program_segments": 8,
                "lease_ms": [100, 30000],
            },
            "A_connected": {
                "identity": "dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim",
                "role": "connected V4.3 target-facing HRTIM duty playlist",
                "uart": "USART3 PB10/PB11 921600",
                "waveform_output": "HRTIM TA1 PA8 duty, TA2 PA9 active-low arm",
                "output_unit": "duty_code_12bit",
                "carrier_period_counts": [256, 65503],
                "compare_guard_counts": 96,
                "update_ms": 1,
                "period_ms": [20, 10000],
                "code_endpoints": [128, 3967],
                "table_points": [2, 64],
                "table_banks": 4,
                "program_segments": 8,
                "lease_ms": [100, 30000],
                "line_voltage_prediction": False,
                "physical_qualification": False,
            },
            "B": {
                "identity": "monitor_v61",
                "role": "passive sequential acquisition",
                "channels": ["LINE PA7 ADC2/4", "OUT PA1 ADC1/2", "SENSE PA4 ADC2/17"],
                "uart": "USART3 PC10/PC11 921600",
                "interval_ms": [10, 10000],
                "oversample": [1, 16],
                "duration_ms_max": 120000,
                "ring_records": 64,
                "wire_budget_bytes_s": 55296,
                "timestamp_hz_nominal": 1000000,
                "simultaneous": False,
                "dma": False,
            },
            "B_connected_dual": {
                "identity": "tester ver=3 ext=connected_b_v61 profile=dual_mode acq=1",
                "role": "connected V2 generator or V6.1 passive acquisition",
                "uart": "USART3 PC10/PC11 921600",
                "generator_and_acquisition_simultaneous": False,
                "sense_pa4_source_and_sample_simultaneous": False,
                "v2_typed_board_b_diagnostics": True,
                "v2_ascii_bridge": False,
                "physical_qualification": False,
            },
            "Pico": {
                "identity": "pico_v61",
                "native": "RP2350 Cortex-M33",
                "USB": "CDC binary framing + CRC32",
                "uart_a": "UART0 GP0/GP1; 115200 standalone or 921600 connected",
                "uart_b": "UART1 GP4/GP5 921600",
                "a_profiles": {
                    "standalone": {
                        "a_identity": "lab_v61 ver=61",
                        "a_control": False,
                        "measurement_only": True,
                    },
                    "connected_v43_legacy": {
                        "a_identity": "dutbus ver=3",
                        "a_control": False,
                        "measurement_only": True,
                    },
                    "connected_v43_v61": {
                        "a_identity": "dutbus ver=3 ext=connected_a_v61 profile=connected_hrtim",
                        "a_control": True,
                        "measurement_only": False,
                        "requires_running_b_observation_before_a_start": True,
                    },
                },
                "b_profiles": {
                    "monitor_v61": "passive monitor only",
                    "connected_b_v61": (
                        "exact dual-mode tester identity; typed V2 Board B "
                        "diagnostics and mutually exclusive generator/acquisition"
                    ),
                },
                "queue_packets": 32,
                "lease_ms": 5000,
            },
        },
        "physical_qualification": False,
        "source_of_parameters": "This module is shared by host validation, CLI and GUI. Firmware runtime CAPS independently validates attached device bounds.",
    }
