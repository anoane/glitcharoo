"""Independent numerical vectors and bounded-model behavior for V6.1."""

import copy
import math
import shutil
import subprocess  # nosec B404
import tempfile
import threading
import unittest
from pathlib import Path

from board_a_host import comparison, exploration, recognition, reconstruction, waveform


def trace(values, name="signal", dt=0.001, instrument="fixture-record", uncertainty=0):
    return {
        "classification": "simulated",
        "instrument_id": instrument,
        "timebase_id": "controlled-test-grid",
        "channels": [
            {
                "name": name,
                "unit": "V",
                "sample_interval_s": dt,
                "time_tolerance_s": dt * 1e-8,
                "voltage_u_v": uncertainty,
                "samples": [[i, i * dt, v] for i, v in enumerate(values)],
            }
        ],
    }


def base(**changes):
    config = {
        "shape": "sine",
        "name": "signal",
        "baseline_v": 1.65,
        "amplitude_v": 1,
        "period_s": 0.2,
        "duration_s": 0.4,
        "repetitions": 2,
        "sample_interval_s": 0.001,
    }
    config.update(changes)
    return config


class WaveformTests(unittest.TestCase):
    def test_sine_quarter_cycle_and_duration(self):
        doc = waveform.render(base())
        values = [r[2] for r in doc["channels"][0]["samples"]]
        self.assertEqual(len(values), 401)
        for index, value in [
            (0, 1.65),
            (50, 2.65),
            (100, 1.65),
            (150, 0.65),
            (200, 1.65),
        ]:
            self.assertAlmostEqual(values[index], value)
        self.assertEqual(doc["classification"], "simulated")

    def test_phase_amplitude_baseline_offset(self):
        doc = waveform.render(
            base(baseline_v=1.5, amplitude_v=0.5, offset_v=-0.2, phase_turns=0.25)
        )
        self.assertAlmostEqual(doc["channels"][0]["samples"][0][2], 1.8)

    def test_geometric_values(self):
        for shape, expected in [
            ("triangle", [0.65, 1.65, 2.65, 1.65]),
            ("saw", [0.65, 1.15, 1.65, 2.15]),
            ("reverse_saw", [2.65, 2.15, 1.65, 1.15]),
            ("square", [2.65, 2.65, 0.65, 0.65]),
        ]:
            rows = waveform.render(base(shape=shape))["channels"][0]["samples"]
            self.assertEqual(
                [round(rows[i][2], 8) for i in [0, 50, 100, 150]], expected
            )

    def test_custom_table_interpolation(self):
        for method, expected in [("linear", 2.15), ("nearest", 2.65), ("hold", 1.65)]:
            doc = waveform.render(
                base(shape="table", table=[0, 1, 0, -1], interpolation=method)
            )
            self.assertAlmostEqual(doc["channels"][0]["samples"][25][2], expected)

    def test_duty_and_piecewise(self):
        sq = waveform.render(base(shape="square", duty_cycle=0.25))
        self.assertEqual(sq["channels"][0]["samples"][49][2], 2.65)
        self.assertAlmostEqual(sq["channels"][0]["samples"][50][2], 0.65)
        pieces = [
            {"start": 0, "end": 0.5, "expression": "2*u-1"},
            {"start": 0.5, "end": 1, "expression": "1-2*u"},
        ]
        tri = waveform.render(base(shape="piecewise", pieces=pieces))
        expected = waveform.render(base(shape="triangle"))
        for a, b in zip(
            tri["channels"][0]["samples"], expected["channels"][0]["samples"]
        ):
            self.assertAlmostEqual(a[2], b[2])

    def test_expression_rejects_code_and_bad_domains(self):
        for expression in [
            '__import__("os")',
            "x.__class__",
            "[x][0]",
            "lambda: x",
            "x if x else 1",
            "sin(x,y)",
            "True",
            "2**10000",
        ]:
            with self.assertRaises(ValueError):
                evaluate = waveform.compile_expression(expression)
                evaluate(0.2, 0.2, 0.2)
        with self.assertRaises(ValueError):
            waveform.compile_expression("1/0")(0, 0, 0)
        self.assertAlmostEqual(
            waveform.compile_expression("sin(pi*x) + max(u,t)")(0.5, 0.2, 0.1), 1.2
        )

    def test_invalid_space_and_unsupported_fields(self):
        cases = [
            base(amplitude_v=3),
            base(period_s=0.2, frequency_hz=6),
            base(repetitions=1),
            base(sample_interval_s=1e-6),
            base(shape="table", table=[0]),
            base(unknown=3),
            base(baseline_v=float("nan")),
        ]
        for case in cases:
            with self.assertRaises(ValueError):
                waveform.render(case)

    def test_concat(self):
        a = base(
            shape="constant", baseline_v=1, amplitude_v=0, repetitions=1, duration_s=0.2
        )
        b = base(
            shape="constant", baseline_v=2, amplitude_v=0, repetitions=1, duration_s=0.2
        )
        doc = waveform.render(
            {"shape": "concatenate", "segments": [a, b], "sample_interval_s": 0.001}
        )
        rows = doc["channels"][0]["samples"]
        self.assertEqual(rows[0][2], 1)
        self.assertEqual(rows[200][2], 2)
        compiled = waveform.compile_standalone(
            {"shape": "concatenate", "segments": [a, b], "sample_interval_s": 0.001}
        )
        self.assertEqual(compiled["total_duration_ms"], 400)
        self.assertEqual(len(compiled["segments"]), 2)
        self.assertEqual(len(compiled["tables"]), 1)  # normalized constant bank reused

    @unittest.skipUnless(shutil.which("gcc"), "native C compiler unavailable")
    def test_compiler_prediction_matches_embedded_integer_core(self):
        root = Path(__file__).resolve().parents[2]
        gcc_path = shutil.which("gcc")
        if gcc_path is None:
            self.skipTest("native C compiler unavailable")
        with tempfile.TemporaryDirectory() as temporary:
            executable = Path(temporary) / "wave-model"
            # The compiler path was resolved by shutil.which; all inputs are local test files.
            subprocess.run(  # nosec B603
                [
                    gcc_path,
                    "-std=c11",
                    "-O2",
                    "-I" + str(root / "board-a/firmware/waveform"),
                    str(root / "board_a_host/tests/waveform_model_driver.c"),
                    str(root / "board-a/firmware/waveform/playback.c"),
                    str(root / "board-a/firmware/waveform/lab.c"),
                    "-o",
                    str(executable),
                ],
                check=True,
                capture_output=True,
            )
            for shape in ("sine", "triangle", "saw", "square"):
                for method, enum_value in [("hold", 0), ("linear", 1), ("nearest", 2)]:
                    profile = waveform.compile_standalone(
                        base(shape=shape, interpolation=method, phase_turns=0.137),
                        table_length=31,
                    )
                    request = [
                        31,
                        profile["period_ms"],
                        profile["low_code"],
                        profile["high_code"],
                        enum_value,
                    ] + profile["table_values"]
                    # The executable was just built in this temporary directory.
                    result = subprocess.run(  # nosec B603
                        [str(executable)],
                        input=" ".join(map(str, request)),
                        text=True,
                        capture_output=True,
                        check=True,
                    )
                    codes = [int(value) for value in result.stdout.split()]
                    predicted = [
                        round(value * 4095 / profile["reference_v_declared"])
                        for value in profile["model"]["sampled_prediction_v"]
                    ]
                    self.assertEqual(codes, predicted, (shape, method))

    def test_standalone_integer_model_and_limits(self):
        c = waveform.compile_standalone(base())
        self.assertEqual(c["period_ms"], 200)
        self.assertEqual(c["duration_ms"], 400)
        self.assertEqual(len(c["table_values"]), 64)
        self.assertLess(c["model"]["maximum_abs_error_v"], 0.005)
        self.assertFalse(c["physical_qualification"])
        with self.assertRaises(ValueError):
            waveform.compile_standalone(base(period_s=0.002, repetitions=200))
        with self.assertRaises(ValueError):
            waveform.compile_standalone(base(baseline_v=1.65, amplitude_v=1.65))
        with self.assertRaises(ValueError):
            waveform.compile_standalone(base(period_s=0.2001, repetitions=2))


class ReconstructionTests(unittest.TestCase):
    def test_source_is_immutable(self):
        source = trace([0.5, 1, 1.5, 2])
        saved = copy.deepcopy(source)
        result = reconstruction.reconstruct(
            source,
            {"operations": [{"operation": "scale", "gain": 0.5, "offset_v": 0.25}]},
        )
        self.assertEqual(source, saved)
        self.assertEqual(
            [r[2] for r in result["channels"][0]["samples"]], [0.5, 0.75, 1, 1.25]
        )
        self.assertEqual(result["classification"], "calculated")

    def test_segment_resample_known_ramp(self):
        source = trace([0, 0.5, 1, 1.5, 2, 2.5])
        result = reconstruction.reconstruct(
            source,
            {
                "operations": [
                    {
                        "operation": "segment",
                        "start_s": 0.001,
                        "end_s": 0.004,
                        "zero_origin": True,
                    },
                    {
                        "operation": "resample",
                        "sample_interval_s": 0.0005,
                        "method": "linear",
                    },
                ]
            },
        )
        self.assertEqual(
            [r[2] for r in result["channels"][0]["samples"]],
            [0.5, 0.75, 1, 1.25, 1.5, 1.75, 2],
        )

    def test_explicit_decimation_filter(self):
        source = trace([0, 2, 0, 2, 0, 2, 0, 2])
        filtered = reconstruction.reconstruct(
            source,
            {
                "operations": [
                    {
                        "operation": "resample",
                        "sample_interval_s": 0.002,
                        "method": "boxcar",
                    }
                ]
            },
        )
        self.assertEqual(
            [r[2] for r in filtered["channels"][0]["samples"]], [1, 1, 1, 1]
        )
        self.assertAlmostEqual(filtered["channels"][0]["samples"][0][1], 0.0005)
        with self.assertRaises(ValueError):
            reconstruction.reconstruct(
                source,
                {"operations": [{"operation": "resample", "sample_interval_s": 0.002}]},
            )

    def test_baseline_normalize_invert(self):
        source = trace([0.5, 1, 1.5])
        result = reconstruction.reconstruct(
            source,
            {
                "operations": [
                    {"operation": "baseline", "method": "mean", "target_v": 1.5},
                    {"operation": "normalize", "low_v": 0.5, "high_v": 2.5},
                    {"operation": "invert", "baseline_v": 1.5},
                ]
            },
        )
        self.assertEqual(
            [r[2] for r in result["channels"][0]["samples"]], [2.5, 1.5, 0.5]
        )

    def test_alignment_known_delay(self):
        values = [
            1 + 0.3 * math.sin(i * 0.83) + 0.2 * math.cos(i * 0.37) for i in range(80)
        ]
        ref = trace(values)
        obs = trace([1, 1, 1] + values[:-3])
        fit = reconstruction.alignment(ref, obs, max_shift_samples=8)
        self.assertEqual(fit["lag_samples"], 3)
        self.assertAlmostEqual(fit["apply_timestamp_shift_s"], -0.003)
        result = reconstruction.reconstruct(
            obs,
            {
                "operations": [
                    {"operation": "align", "reference": ref, "max_shift_samples": 8}
                ]
            },
        )
        self.assertEqual(len(result["channels"][0]["samples"]), 77)
        self.assertEqual(result["channels"][0]["samples"][0][1], 0)

    def test_reject_bad_transforms_and_missing_samples(self):
        source = trace([0, 1, 2])
        with self.assertRaises(ValueError):
            reconstruction.reconstruct(
                source, {"operations": [{"operation": "scale", "gain": 2}]}
            )
        with self.assertRaises(ValueError):
            reconstruction.reconstruct(
                source, {"operations": [{"operation": "time_shift", "shift_s": -1}]}
            )
        source["channels"][0]["samples"][1][0] = 4
        with self.assertRaises(ValueError):
            waveform.validate_trace(source)


class RecognitionTests(unittest.TestCase):
    def setUp(self):
        self.source = trace([0, 0, 3, 3] * 8)

    def run_rule(self, kind, **options):
        return recognition.recognize(
            self.source, {"rules": [{"kind": kind, "channel": "signal", **options}]}
        )

    def test_edges_retain_sample_intervals(self):
        result = self.run_rule("edge", direction="rising")
        self.assertEqual(len(result["annotations"]), 8)
        self.assertAlmostEqual(result["annotations"][0]["timestamp_s"], 0.0015)
        self.assertEqual(result["annotations"][0]["timing_interval_s"], 0.001)

    def test_unknown_band_preserved(self):
        source = trace([0, 1, 1.5, 2.2, 3], uncertainty=0.1)
        result = recognition.recognize(
            source, {"rules": [{"kind": "threshold", "channel": "signal"}]}
        )
        self.assertEqual(
            [a["state"] for a in result["annotations"]], ["low", "unknown", "high"]
        )
        edge = recognition.recognize(
            source, {"rules": [{"kind": "edge", "channel": "signal"}]}
        )["annotations"][0]
        self.assertEqual(edge["start_s"], 0)
        self.assertEqual(edge["end_s"], 0.003)

    def test_window_and_sequence(self):
        window = self.run_rule("window", low_v=1, high_v=2)
        self.assertTrue(all(a["state"] == "outside" for a in window["annotations"]))
        sequence = self.run_rule(
            "sequence", states=["low", "high", "low"], max_duration_s=0.01
        )
        self.assertEqual(len(sequence["annotations"]), 7)

    def test_reference_pattern(self):
        result = self.run_rule(
            "pattern", reference_values_v=[0, 0, 3, 3], rmse_tolerance_v=0.01
        )
        self.assertEqual(len(result["annotations"]), 8)
        self.assertTrue(all(a["rmse_v"] == 0 for a in result["annotations"]))

    def test_periodic_and_missing(self):
        result = self.run_rule("periodic", period_s=0.004, tolerance_s=0.0001)
        self.assertAlmostEqual(result["metrics"][0]["frequency_hz"], 250)
        missing = self.run_rule(
            "missing", expected_times_s=[0.0015, 0.0035, 0.0055], tolerance_s=0.0001
        )
        self.assertEqual(len(missing["annotations"]), 1)
        self.assertEqual(missing["annotations"][0]["timestamp_s"], 0.0035)

    def test_unexpected_and_multichannel_correlation(self):
        result = self.run_rule("unexpected", expected_directions=["rising", "falling"])
        self.assertEqual(len(result["annotations"]), 13)
        other = copy.deepcopy(self.source["channels"][0])
        other["name"] = "monitor"
        self.source["channels"].append(other)
        result = self.run_rule(
            "correlation",
            other_channel="monitor",
            window_samples=8,
            max_lag_samples=1,
            minimum_correlation=0.99,
        )
        self.assertEqual(len(result["annotations"]), 4)
        self.assertTrue(all(a["lag_samples"] == 0 for a in result["annotations"]))

    def test_robust_anomaly(self):
        source = trace([1] * 10 + [2, 1, 1])
        result = recognition.recognize(
            source,
            {
                "rules": [
                    {
                        "kind": "anomaly",
                        "channel": "signal",
                        "baseline_samples": 10,
                        "z_threshold": 4,
                    }
                ]
            },
        )
        self.assertEqual(len(result["annotations"]), 1)
        self.assertEqual(result["annotations"][0]["index"], 10)

    def test_invalid_recognition_config(self):
        for rule in [
            {"kind": "edge", "channel": "signal", "direction": "activate"},
            {"kind": "edge", "channel": "signal", "low_v": 2, "high_v": 1},
            {"kind": "pattern", "channel": "signal", "reference_values_v": [0]},
            {"kind": "missing", "channel": "signal", "expected_times_s": [1]},
        ]:
            with self.assertRaises(ValueError):
                recognition.recognize(self.source, {"rules": [rule]})


class ComparisonTests(unittest.TestCase):
    def test_amplitude_bias_and_resolution(self):
        reference = trace([0.2, 1, 2, 1])
        observed = trace([0.3, 1.1, 2.1, 1.1], instrument="other")
        report = comparison.compare(
            reference,
            observed,
            {
                "calibration": {
                    "signal": {
                        "reference_voltage_u_v": 0.05,
                        "observed_voltage_u_v": 0.06,
                    }
                }
            },
        )
        ch = report["channels"][0]
        self.assertAlmostEqual(ch["amplitude_error_v"]["rms"], 0.1)
        self.assertFalse(ch["instrument_disagreement_resolved"])
        self.assertTrue(report["declared_instruments_differ"])
        self.assertEqual(ch["timing_discrepancy"]["status"], "unresolved")

    def test_period_phase_and_completeness(self):
        reference = trace([0, 0, 3, 3] * 8)
        observed = trace([0] + ([0, 0, 3, 3] * 8)[:-1], instrument="other")
        report = comparison.compare(
            reference,
            observed,
            {
                "expected_samples": {
                    "reference": {"signal": 32},
                    "observed": {"signal": 40},
                }
            },
        )
        ch = report["channels"][0]
        self.assertAlmostEqual(ch["timing_discrepancy"]["period_difference_s"], 0)
        self.assertAlmostEqual(ch["timing_discrepancy"]["phase_difference_degrees"], 90)
        self.assertEqual(ch["completeness"]["observed"]["fraction"], 0.8)
        self.assertFalse(ch["completeness"]["observed"]["complete"])

    def test_repeatability(self):
        reference = trace([0.5, 1, 1.5])
        reports = [
            trace([0.5 + delta, 1 + delta, 1.5 + delta], instrument="replicate")
            for delta in [0.01, 0.02, 0.03]
        ]
        result = comparison.compare(reference, reports[0], {"repeat_traces": reports})
        self.assertAlmostEqual(
            result["repeatability"][0]["mean_error_distribution_v"]["mean"], 0.02
        )


class ExplorationTests(unittest.TestCase):
    def config(self, **kw):
        config = {
            "axes": [
                {"name": "offset", "path": "offset_v", "values": [0, 0.1, 0.2, 0.3]}
            ],
            "objective": {
                "kind": "calibration_rmse",
                "gain": 1.0,
                "offset_v": 0,
                "points": [
                    {"measured_v": 1, "reference_v": 1.2},
                    {"measured_v": 2, "reference_v": 2.2},
                ],
            },
            "stopping": {"batch_size": 2, "max_evaluations": 16},
        }
        config.update(kw)
        return config

    def test_checkpoint_resume_ranking(self):
        config = self.config()
        checkpoint = exploration.run(config)
        self.assertEqual(checkpoint["status"], "paused")
        checkpoint = exploration.run(config, checkpoint)
        checkpoint = exploration.run(config, checkpoint)
        self.assertEqual(checkpoint["status"], "completed")
        self.assertEqual(checkpoint["ranking"][0]["parameters"]["offset"], 0.2)
        self.assertLess(checkpoint["ranking"][0]["score"], 1e-12)
        self.assertEqual(len(checkpoint["iterations"]), 4)
        self.assertGreater(checkpoint["sensitivity"][0]["pair_count"], 0)

    def test_cancel_resume_and_tamper(self):
        config = self.config()
        checkpoint = exploration.run(config, cancel_requested=True)
        self.assertEqual(checkpoint["status"], "cancelled")
        self.assertEqual(checkpoint["iterations"], [])
        resumed = exploration.run(config, checkpoint)
        self.assertEqual(len(resumed["iterations"]), 2)
        checkpoint["cursor"] = 999
        with self.assertRaises(ValueError):
            exploration.run(config, checkpoint)

    def test_adaptive_numerical_refinement(self):
        config = self.config(
            axes=[
                {
                    "name": "offset",
                    "path": "offset_v",
                    "start": 0,
                    "stop": 0.4,
                    "count": 3,
                }
            ],
            mode="adaptive",
            stopping={"batch_size": 64, "max_evaluations": 64, "target_score": 1e-12},
        )
        result = exploration.run(config)
        self.assertEqual(result["status"], "stopped")
        self.assertEqual(result["reason"], "target score reached")
        self.assertEqual(result["ranking"][0]["parameters"]["offset"], 0.2)

    def test_adaptive_refinement_and_discrete_axes(self):
        config = self.config(
            axes=[
                {
                    "name": "offset",
                    "path": "offset_v",
                    "start": 0,
                    "stop": 0.4,
                    "count": 3,
                }
            ],
            mode="adaptive",
            stopping={
                "batch_size": 256,
                "max_evaluations": 256,
                "target_score": 0.0001,
            },
        )
        config["objective"]["points"] = [
            {"measured_v": 1, "reference_v": 1.213},
            {"measured_v": 2, "reference_v": 2.213},
        ]
        result = exploration.run(config)
        self.assertLess(result["best_score"], 0.0001)
        self.assertGreater(len(result["iterations"]), 3)
        discrete = self.config(
            mode="adaptive", stopping={"batch_size": 64, "max_evaluations": 64}
        )
        result = exploration.run(discrete)
        self.assertTrue(
            all(
                r["parameters"]["offset"] in [0, 0.1, 0.2, 0.3]
                for r in result["iterations"]
            )
        )
        event = threading.Event()
        event.set()
        cancelled = exploration.run(discrete, cancel_requested=event)
        self.assertEqual(cancelled["status"], "cancelled")
        event.clear()
        self.assertNotEqual(
            exploration.run(discrete, cancelled, event)["status"], "cancelled"
        )

    def test_dependencies_multidimensional_and_log(self):
        config = self.config(
            axes=[
                {
                    "name": "gain",
                    "path": "gain",
                    "start": 0.5,
                    "stop": 2,
                    "count": 3,
                    "scale": "log",
                },
                {
                    "name": "offset",
                    "path": "offset_v",
                    "start": 0,
                    "stop": 0.2,
                    "step": 0.1,
                },
            ],
            constraints=[{"left": "gain", "operator": "le", "right": 1}],
            stopping={"batch_size": 16, "max_evaluations": 16},
        )
        result = exploration.run(config)
        self.assertEqual(result["summary"]["filtered"], 3)
        self.assertEqual(result["summary"]["successful"], 6)
        self.assertEqual(result["ranking"][0]["parameters"], {"gain": 1, "offset": 0.2})

    def test_score_convergence_and_failed_analysis_logging(self):
        config = self.config(
            stopping={
                "batch_size": 16,
                "max_evaluations": 16,
                "convergence_window": 3,
                "score_std_tolerance": 1,
            }
        )
        result = exploration.run(config)
        self.assertEqual(
            result["reason"], "recent objective-score standard deviation converged"
        )
        config = {
            "axes": [
                {"name": "gain", "path": "waveform.amplitude_v", "values": [10, 20]}
            ],
            "objective": {
                "kind": "waveform_rmse",
                "waveform": base(),
                "reference": waveform.render(base()),
            },
            "stopping": {"batch_size": 4, "max_evaluations": 2},
        }
        result = exploration.run(config)
        self.assertEqual(result["summary"]["errors"], 2)
        self.assertEqual(result["status"], "failed")
        self.assertIsNotNone(result["iterations"][0]["error"])

    def test_reference_waveform_and_recognition_objectives(self):
        config = {
            "axes": [
                {
                    "name": "amplitude",
                    "path": "waveform.amplitude_v",
                    "values": [0.5, 1],
                }
            ],
            "objective": {
                "kind": "waveform_rmse",
                "waveform": base(),
                "reference": waveform.render(base()),
            },
        }
        result = exploration.run(config)
        self.assertEqual(result["ranking"][0]["score"], 0)
        source = trace([0, 0, 3, 3, 0, 0, 3, 3])
        config = {
            "axes": [
                {
                    "name": "threshold",
                    "path": "recognition.rules.0.high_v",
                    "values": [2, 3.2],
                }
            ],
            "objective": {
                "kind": "recognition_error",
                "trace": source,
                "recognition": {
                    "rules": [
                        {
                            "kind": "edge",
                            "channel": "signal",
                            "direction": "rising",
                            "high_v": 2,
                        }
                    ]
                },
                "expected_events": [
                    {"kind": "edge", "channel": "signal", "timestamp_s": t}
                    for t in [0.0015, 0.0055]
                ],
                "tolerance_s": 0.00001,
            },
        }
        result = exploration.run(config)
        self.assertEqual(result["ranking"][0]["parameters"]["threshold"], 2)
        self.assertEqual(result["ranking"][0]["score"], 0)

    def test_configuration_rejects_live_callbacks(self):
        config = self.config()
        config["objective"]["device"] = "/dev/ttyACM0"
        with self.assertRaises(ValueError):
            exploration.run(config)
        config = self.config(
            axes=[{"name": "x", "path": "__import__.os", "values": [1]}]
        )
        with self.assertRaises(ValueError):
            exploration.run(config)


if __name__ == "__main__":
    unittest.main()
