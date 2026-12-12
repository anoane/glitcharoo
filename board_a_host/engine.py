"""Shared registered-operation execution, persistent evidence and offline replay."""

import operator
import time
from pathlib import Path
from typing import Any

from . import (
    adapters,
    calibration,
    capabilities,
    comparison,
    connected_compile,
    connected_profile,
    editor,
    exploration,
    protocol,
    recognition,
    reconstruction,
    standalone,
    waveform,
)
from .common import decode, encode, read, sha


class ExecutionError(ValueError):
    def __init__(self, message, experiment_id):
        super().__init__(message)
        self.experiment_id = experiment_id


def acceptance(result, criteria):
    checks = []
    for c in criteria:
        if (
            type(c) is not dict
            or set(c) != {"path", "operator", "value"}
            or c["operator"] not in ("eq", "le", "ge", "lt", "gt")
        ):
            raise ValueError("acceptance criterion fields")
        value = result
        try:
            for k in c["path"].split("."):
                value = value[int(k)] if isinstance(value, list) else value[k]
            other = c["value"]
            passed = {
                "eq": operator.eq,
                "le": operator.le,
                "ge": operator.ge,
                "lt": operator.lt,
                "gt": operator.gt,
            }[c["operator"]](value, other)
            checks.append(dict(c, actual=value, passed=bool(passed)))
        except (KeyError, IndexError, ValueError, TypeError):
            checks.append(
                dict(
                    c,
                    actual=None,
                    passed=False,
                    error="unavailable or incompatible metric",
                )
            )
    return {
        "checks": checks,
        "passed": all(c["passed"] for c in checks) if checks else None,
    }


def implementation_fingerprint():
    return {
        p.name: sha(p.read_bytes()) for p in sorted(Path(__file__).parent.glob("*.py"))
    }


def execute(
    store,
    name,
    parameters,
    label=None,
    criteria=None,
    progress=None,
    cancel=None,
    snapshots=None,
    replay_of=None,
):
    if name not in capabilities.OPERATIONS:
        raise ValueError("unknown operation")
    mode = capabilities.OPERATIONS[name]["backend"]
    cls = (
        "simulated"
        if mode == "simulated" or name == "waveform"
        else (
            "instrument-recorded-unverified"
            if mode in ("passive-live", "manual-standalone", "manual-connected")
            else "calculated"
        )
    )
    validation_error = None
    try:
        normalized = capabilities.validate(name, parameters)
    except (ValueError, TypeError) as exc:
        normalized = parameters
        validation_error = exc
    ident = store.begin(
        label or name,
        name,
        normalized,
        classification=cls,
        criteria=criteria or [],
        replay_of=replay_of,
    )
    started = time.perf_counter()
    parents: list[str] = []
    client: Any = None
    loaded_inputs: dict[str, Any] = {}

    def load(key, binary=False):
        value = args[key]
        if snapshots and key in snapshots:
            raw = snapshots[key]
        elif isinstance(value, str):
            raw = read(value)
        else:
            raw = encode(value)
        try:
            obj = raw if binary else decode(raw)
            if binary and name == "review-recording":
                review_class = protocol.review(raw, args["classification"])[
                    "classification"
                ]
        except Exception:
            store.artifact(
                ident,
                "unvalidated_input",
                key,
                raw,
                "simulated"
                if args.get("classification") == "simulated"
                else "instrument-recorded-unverified",
                "application/octet-stream",
            )
            raise
        source_class = (
            obj.get("classification", "calculated")
            if isinstance(obj, dict)
            else ("instrument-recorded-unverified" if binary else "calculated")
        )
        if binary and name == "review-recording":
            source_class = review_class
        if binary and name.startswith("import-board-a-"):
            source_class = loaded_inputs.get("configuration", {}).get(
                "classification", "instrument-recorded-unverified"
            )
        if source_class not in (
            "calculated",
            "simulated",
            "firmware-measured",
            "instrument-recorded-unverified",
        ):
            source_class = "calculated"
        parents.append(
            store.artifact(
                ident,
                "input",
                key,
                raw,
                source_class,
                "application/octet-stream" if binary else "application/json",
            )
        )
        loaded_inputs[key] = obj
        return obj

    try:
        if validation_error:
            raise validation_error
        args = normalized
        store.artifact(
            ident,
            "implementation",
            "host_source_hashes",
            encode(implementation_fingerprint()),
        )
        store.artifact(
            ident,
            "effective_parameters",
            "operation",
            encode(
                {
                    "release": "6.1",
                    "values": args,
                    "schema": capabilities.OPERATIONS[name],
                }
            ),
        )
        if name == "waveform":
            result = waveform.render(load("definition"))
        elif name == "compile-waveform":
            result = waveform.compile_standalone(
                load("definition"), args["reference_v"], args["table_length"]
            )
        elif name == "compile-connected-hrtim":
            result = connected_compile.compile_connected_hrtim(
                load("definition"),
                input_low_v=args["input_low_v"],
                input_high_v=args["input_high_v"],
                duty_low_code=args["duty_low_code"],
                duty_high_code=args["duty_high_code"],
                carrier_period_counts=args["carrier_period_counts"],
                compare_min_counts=args["compare_min_counts"],
                compare_max_counts=args.get("compare_max_counts"),
                table_length=args["table_length"],
            )
        elif name == "trace-to-waveform":
            result = editor.from_trace(
                load("trace"),
                args["channel"],
                args["start_s"],
                args["period_s"],
                args["table_length"],
                args["interpolation"],
            )
        elif name == "reconstruct":
            result = reconstruction.reconstruct(load("trace"), load("configuration"))
        elif name == "recognize":
            result = recognition.recognize(load("trace"), load("configuration"))
        elif name == "compare":
            result = comparison.compare(
                load("reference"), load("observed"), load("configuration")
            )
        elif name == "explore":
            result = exploration.run(
                load("configuration"),
                load("checkpoint") if "checkpoint" in args else None,
                args["cancel"] or (cancel if cancel is not None else False),
            )
            for iteration in result.get("results", result.get("iterations", [])):
                store.event(ident, "numerical_iteration", iteration)
        elif name == "calibrate":
            result = calibration.fit(load("dataset"))
        elif name == "review-recording":
            result = protocol.review(load("recording", True), args["classification"])
            cls = args["classification"]
        elif name == "recording-trace":
            result = protocol.recording_trace(
                load("recording"),
                args["step_s"],
                args["voltage_u_v"],
                args["max_gap_s"],
            )
        elif name == "import-board-a-adc":
            config = load("configuration")
            result = adapters.board_a_adc(load("recording", True), config)
        elif name == "import-board-a-edges":
            config = load("configuration")
            result = adapters.board_a_edges(load("recording", True), config)
        elif name == "pico-timing":
            result = adapters.pico_timing(load("recording"))
        elif name == "trace-csv":
            value = adapters.trace_csv(load("trace"))
            raw = value.encode("utf-8") if isinstance(value, str) else value
            csv_id = store.artifact(
                ident,
                "csv",
                "trace.csv",
                raw,
                "calculated",
                "text/csv",
                parents=parents,
            )
            result = {
                "artifact_id": csv_id,
                "format": "text/csv",
                "bytes": len(raw),
                "classification": "calculated",
            }
        elif name == "standalone-commands":
            result = standalone.commands(load("profile"))
        elif name == "connected-commands":
            result = connected_profile.connected_commands(load("profile"))
        elif name == "connected-b-plan":
            from . import connected_b_plan

            result = connected_b_plan.plan(load("profile"))
        elif name == "connected-b-dac-plan":
            from . import connected_b_dac

            result = connected_b_dac.plan(load("profile"))
        elif name == "connected-b-run":
            from . import connected_b_plan, connected_b_run, live

            if args["qualified_fixture"] is not True:
                raise ValueError("connected fixture qualification required")
            profile = load("profile")
            connected_b_plan.plan(profile)
            client = live.Client(args["port"])
            batch = connected_b_run.run(
                client,
                profile,
                qualified_fixture=True,
                cancel=cancel,
            )
            raw_id = store.artifact(
                ident,
                "raw_usb",
                "connected_B_source_window",
                batch["raw"],
                cls,
                "application/octet-stream",
            )
            parents.append(raw_id)
            store.artifact(
                ident,
                "transmissions",
                "USB_requests",
                encode(batch["transmissions"]),
                cls,
            )
            store.artifact(
                ident, "firmware", "identities", encode(batch["identities"]), cls
            )
            store.artifact(
                ident,
                "observations",
                "safe_state_readbacks",
                encode(batch["observations"]),
                cls,
            )
            result = {
                "schema": "demotest.connected-b-source-run/1",
                "classification": cls,
                "complete": batch["complete"],
                "physical_qualification": False,
                "waveform_verified": False,
                "source_off_verified": batch["source_off_verified"],
                "lease_ms": batch["lease_ms"],
                "duration_ms": batch["duration_ms"],
                "elapsed_ms": batch["elapsed_ms"],
                "cleanup_errors": batch["cleanup_errors"],
                "plan": batch["plan"],
            }
        elif name == "connected-b-dac-run":
            from . import connected_b_dac, connected_b_dac_run, live

            if args["qualified_fixture"] is not True:
                raise ValueError("connected fixture qualification required")
            profile = load("profile")
            connected_b_dac.plan(profile)
            client = live.Client(args["port"])
            batch = connected_b_dac_run.run(
                client,
                profile,
                lease_ms=args.get("lease_ms"),
                qualified_fixture=True,
                cancel=cancel,
            )
            raw_id = store.artifact(
                ident,
                "raw_usb",
                "connected_B_DAC_S_playlist",
                batch["raw"],
                cls,
                "application/octet-stream",
            )
            parents.append(raw_id)
            store.artifact(
                ident,
                "transmissions",
                "USB_requests",
                encode(batch["transmissions"]),
                cls,
            )
            store.artifact(
                ident, "firmware", "identities", encode(batch["identities"]), cls
            )
            store.artifact(
                ident,
                "observations",
                "safe_state_readbacks",
                encode(batch["observations"]),
                cls,
            )
            result = {
                "schema": "demotest.connected-b-dac-run/1",
                "classification": cls,
                "complete": batch["complete"],
                "physical_qualification": False,
                "waveform_verified": False,
                "line_waveform_verified": False,
                "dac_s_off_verified": batch["dac_s_off_verified"],
                "playback_complete": batch["playback_complete"],
                "lease_ms": batch["lease_ms"],
                "duration_ms": batch["duration_ms"],
                "cleanup_errors": batch["cleanup_errors"],
                "output_unit": batch["output_unit"],
                "output_pin": batch["output_pin"],
                "output_route": batch["output_route"],
                "plan": batch["plan"],
            }
        elif name == "connected-b-v2-read":
            from . import connected_b_v2_read, live

            if args["qualified_fixture"] is not True:
                raise ValueError("connected fixture qualification required")
            request_doc = load("request")
            connected_b_v2_read.validate(request_doc)
            client = live.Client(args["port"])
            batch = connected_b_v2_read.run(
                client,
                request_doc,
                qualified_fixture=True,
                cancel=cancel,
            )
            raw_id = store.artifact(
                ident,
                "raw_usb",
                "connected_B_V2_diagnostic",
                batch["raw"],
                cls,
                "application/octet-stream",
            )
            parents.append(raw_id)
            store.artifact(
                ident,
                "transmissions",
                "USB_requests",
                encode(batch["transmissions"]),
                cls,
            )
            store.artifact(
                ident, "firmware", "identities", encode(batch["identities"]), cls
            )
            store.artifact(
                ident,
                "observations",
                "safe_state_readbacks",
                encode(batch["observations"]),
                cls,
            )
            result = {
                "schema": "demotest.connected-b-v2-read/1",
                "classification": cls,
                "complete": batch["complete"],
                "physical_qualification": False,
                "waveform_verified": False,
                "request": batch["request"],
                "summary": batch["summary"],
                "samples": batch["samples"],
                "sample_count": batch["sample_count"],
                "sample_format": batch["sample_format"],
                "diagnostic_passed": batch["diagnostic_passed"],
                "cleanup_errors": batch["cleanup_errors"],
            }
        elif name in ("connected-run-program", "connected-run-hrpwm"):
            from . import connected_run, live

            if args["qualified_fixture"] is not True:
                raise ValueError("connected fixture qualification required")
            if args["ack_reduced_protection"] is not True:
                raise ValueError("explicit reduced-protection acknowledgement required")
            acquisition = load("acquisition")
            if name == "connected-run-program":
                profile = load("profile")
                connected_run.validate_run(profile, acquisition, args["lease_ms"])
            else:
                settings = load("settings")
                connected_run.validate_hrpwm(settings, acquisition, args["lease_ms"])
            client = live.Client(args["port"])
            if name == "connected-run-program":
                batch = connected_run.run_program(
                    client,
                    profile,
                    acquisition,
                    args["lease_ms"],
                    qualified_fixture=True,
                    ack_reduced_protection=True,
                    cancel=cancel,
                    progress=progress,
                )
            else:
                batch = connected_run.run_hrpwm(
                    client,
                    settings,
                    acquisition,
                    args["lease_ms"],
                    qualified_fixture=True,
                    ack_reduced_protection=True,
                    cancel=cancel,
                    progress=progress,
                )
            cls = batch["report"]["classification"]
            raw_id = store.artifact(
                ident,
                "raw_usb",
                "connected_recording",
                batch["raw"],
                cls,
                "application/octet-stream",
            )
            parents.append(raw_id)
            store.artifact(
                ident,
                "transmissions",
                "USB_requests",
                encode(batch["transmissions"]),
                cls,
            )
            store.artifact(
                ident, "firmware", "identities", encode(batch["identities"]), cls
            )
            store.artifact(
                ident,
                "runtime_capabilities",
                "connected_A_and_B",
                encode({"A": batch["a_capabilities"], "B": batch["b_capabilities"]}),
                cls,
            )
            store.artifact(
                ident,
                "channel_configuration",
                "Board_B",
                encode(batch["channel_snapshots"]),
                cls,
            )
            result = {
                "schema": "demotest.connected-run/1",
                "classification": cls,
                "complete": batch["complete"],
                "physical_qualification": False,
                "reduced_protection_acknowledged": True,
                "protection_mode": batch["protection_mode"],
                "stream_overlap_observed": batch["stream_overlap_observed"],
                "observation_basis": batch["observation_basis"],
                "waveform_verified": False,
                "recording": batch["report"],
                "mode": batch["mode"],
                "a_output": batch["a_output"],
                "a_stop": batch["a_stop"],
                "lease_ms": batch["lease_ms"],
                "b_records": batch["b_records"],
            }
            if batch["mode"] == "program":
                result["program_crc"] = batch["program_crc"]
                result["program_duration_ms"] = batch["program_duration_ms"]
            else:
                result["duty_code"] = batch["duty_code"]
                result["compare_counts"] = batch["compare_counts"]
        elif name.startswith("standalone-"):
            client = standalone.Standalone(args["port"], args["qualified_fixture"])
            if name == "standalone-configure":
                result = client.configure(load("profile"))
            elif name == "standalone-play":
                result = client.play(
                    args["lease_ms"], args["monitor_low"], args["monitor_high"]
                )
            elif name == "standalone-pwm":
                result = client.pwm(
                    args["frequency_hz"],
                    args["duty_permille"],
                    args["lease_ms"],
                    args["monitor_low"],
                    args["monitor_high"],
                )
            else:
                result = {"reply": client.stop(), "journal": client.journal}
        elif name in ("discover", "acquire", "simulate-acquisition"):
            from . import live

            if name == "simulate-acquisition":
                from .simulator import MockSerial

                config = live.validate_acquisition(load("configuration"))
                client = live.Client(MockSerial())
            else:
                if args["qualified_fixture"] is not True:
                    raise ValueError(
                        "live operation requires explicit qualified supervised isolated fixture"
                    )
                client = live.Client(args["port"])
            if name == "discover":
                hello = client.discover()
                sid, identity = client.open(args["device"])
                caps = client.request(sid, "query", query="capabilities")
                health = client.request(
                    sid, "query", query="health" if args["device"] == "B" else "status"
                )
                diag = client.request(0, "diagnostics")
                result = {
                    "Pico": hello,
                    "identity": identity,
                    "capabilities": caps,
                    "health": health,
                    "diagnostics": diag,
                    "physical_qualification": False,
                }
                store.artifact(
                    ident,
                    "raw_usb",
                    "discovery",
                    bytes(client.rx),
                    "instrument-recorded-unverified",
                    "application/octet-stream",
                )
            else:
                if name != "simulate-acquisition":
                    config = live.validate_acquisition(load("configuration"))
                batch = live.capture(
                    client,
                    config,
                    cancel=cancel,
                    progress=progress,
                    include_a=args.get("include_a", False),
                )
                result = batch["report"]
                cls = (
                    "simulated"
                    if name == "simulate-acquisition"
                    else "instrument-recorded-unverified"
                )
                raw_id = store.artifact(
                    ident,
                    "raw_usb",
                    "recording",
                    batch["raw"],
                    cls,
                    "application/octet-stream",
                )
                parents.append(raw_id)
                store.artifact(
                    ident,
                    "transmissions",
                    "USB_requests",
                    encode(batch["transmissions"]),
                    cls,
                )
                store.artifact(
                    ident, "firmware", "identities", encode(batch["identities"]), cls
                )
                store.artifact(
                    ident,
                    "runtime_capabilities",
                    "Board_B",
                    encode(batch["capabilities"]),
                    cls,
                )
                store.artifact(
                    ident,
                    "channel_configuration",
                    "Board_B",
                    encode(batch["channel_snapshots"]),
                    cls,
                )
        else:
            raise ValueError("unregistered implementation")
        result_cls = (
            result.get("classification", cls) if isinstance(result, dict) else cls
        )
        if mode == "simulated":
            result_cls = "simulated"
        # An analysis remains calculated even when its source is a real observation.
        if mode == "offline" and name not in ("review-recording", "waveform"):
            result_cls = "calculated"
        artifact = store.artifact(
            ident,
            "result",
            name,
            encode(result),
            result_cls,
            parents=parents if result_cls == "calculated" else (),
        )
        criteria_report = acceptance(result, criteria or [])
        store.artifact(ident, "acceptance", "criteria", encode(criteria_report))
        state = "completed"
        if (
            isinstance(result, dict)
            and result.get("complete") is False
            and name
            in (
                "acquire",
                "simulate-acquisition",
                "review-recording",
                "connected-run-program",
                "connected-run-hrpwm",
                "connected-b-run",
                "connected-b-dac-run",
                "connected-b-v2-read",
            )
        ):
            state = "incomplete"
        if cancel and cancel.is_set():
            state = "cancelled"
        store.finish(
            ident,
            state,
            statistics={
                "elapsed_s": time.perf_counter() - started,
                "result_bytes": len(encode(result)),
            },
        )
        return {
            "experiment_id": ident,
            "artifact_id": artifact,
            "status": state,
            "result": result,
            "acceptance": criteria_report,
        }
    except Exception as exc:
        retention_error = None
        if client is not None:
            try:
                failed_evidence = getattr(exc, "evidence", None)
                if isinstance(failed_evidence, dict):
                    store.artifact(
                        ident,
                        "partial_source_evidence",
                        "cleanup_and_readbacks",
                        encode(
                            {
                                key: value
                                for key, value in failed_evidence.items()
                                if key != "raw"
                            }
                        ),
                        cls,
                    )
                raw = bytes(getattr(client, "rx", b""))
                if raw:
                    store.artifact(
                        ident,
                        "partial_raw_usb",
                        "failed_capture",
                        raw,
                        cls,
                        "application/octet-stream",
                    )
                journal = getattr(client, "journal", getattr(client, "tx", []))
                store.artifact(
                    ident, "partial_journal", "failed_commands", encode(journal), cls
                )
            except Exception as retention_exc:  # noqa: BLE001 - retain original failure
                retention_error = f"{type(retention_exc).__name__}: {retention_exc}"
        failure_statistics: dict[str, Any] = {
            "elapsed_s": time.perf_counter() - started
        }
        if retention_error is not None:
            failure_statistics["partial_capture_retention_error"] = retention_error
        store.finish(ident, "failed", str(exc), failure_statistics)
        raise ExecutionError(str(exc), ident) from exc
    finally:
        if client is not None:
            client.close()


def replay(store, ident, progress=None):
    original = store.get(ident)
    name = original["operation"]
    if capabilities.OPERATIONS[name]["backend"] not in ("offline", "simulated"):
        raise ValueError(
            "hardware operations cannot be replayed automatically; replay the recorded raw data offline"
        )
    fingerprints = [a for a in original["artifacts"] if a["role"] == "implementation"]
    if (
        fingerprints
        and decode(store.get_artifact(fingerprints[0]["id"])["content"])
        != implementation_fingerprint()
    ):
        raise ValueError(
            "host implementation changed; restore the recorded release before reproducible replay"
        )
    snapshots = {
        a["name"]: store.get_artifact(a["id"])["content"]
        for a in original["artifacts"]
        if a["role"] == "input"
    }
    return execute(
        store,
        name,
        original["configuration"],
        label=original["label"] + " replay",
        criteria=original["acceptance"],
        snapshots=snapshots,
        replay_of=ident,
        progress=progress,
    )
