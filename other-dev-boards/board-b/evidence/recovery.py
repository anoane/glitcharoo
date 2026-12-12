"""Review previously recorded recovery observations; does not induce faults or control devices."""

from collections import defaultdict
from typing import Any

from metrology import OBSERVED, nonnegative, required, rows


def recovery_report(path):
    fields = (
        "session",
        "scenario",
        "provenance",
        "time_s",
        "event",
        "output_state",
        "operator_ack",
    )
    groups: defaultdict[tuple[str, str, str], list[dict[str, Any]]] = defaultdict(list)
    for i, r in rows(path, fields):
        key = tuple(required(r[k], k) for k in ("session", "scenario", "provenance"))
        if key[2] not in OBSERVED:
            raise ValueError("not observation provenance")
        t = nonnegative(r["time_s"], "time_s")
        e = required(r["event"], "event")
        state = required(r["output_state"], "output_state")
        ack = required(r["operator_ack"], "operator_ack")
        if e not in (
            "start",
            "fault_reported",
            "reset_reported",
            "observation",
            "operator_clear",
            "end",
        ):
            raise ValueError(f"line {i}: unsupported event")
        if state not in ("safe", "active", "unknown") or ack not in ("yes", "no"):
            raise ValueError(f"line {i}: unsupported state/ack")
        if groups[key] and t <= groups[key][-1]["time_s"]:
            raise ValueError("nonmonotonic recovery log")
        groups[key].append(
            {
                "time_s": t,
                "event": e,
                "output_state": state,
                "operator_ack": ack,
                "line": i,
            }
        )
    if not groups:
        raise ValueError("no recovery observations")
    results = []
    for key, events in sorted(groups.items()):
        errors = []
        incomplete = []
        locked = False
        fault_count = 0
        observed_safe = False
        if events[0]["event"] != "start" or events[-1]["event"] != "end":
            incomplete.append("missing start/end")
        if events[0]["output_state"] != "safe":
            incomplete.append("safe initial state not observed")
        for j, r in enumerate(events):
            e = r["event"]
            state = r["output_state"]
            line = r["line"]
            if (e == "start" and j != 0) or (e == "end" and j != len(events) - 1):
                errors.append(f"line {line}: misplaced session boundary")
            if e in ("fault_reported", "reset_reported"):
                if locked and not observed_safe:
                    incomplete.append(f"line {line}: earlier recovery not observed")
                locked = True
                observed_safe = False
                fault_count += 1
            if locked and state == "safe":
                observed_safe = True
            if e == "operator_clear":
                if (
                    r["operator_ack"] != "yes"
                    or not locked
                    or not observed_safe
                    or state != "safe"
                ):
                    errors.append(
                        f"line {line}: clear without prior safe observation and operator acknowledgement"
                    )
                else:
                    locked = False
            if (
                locked
                and state == "active"
                and e not in ("fault_reported", "reset_reported")
            ):
                errors.append(
                    f"line {line}: active output reported without acknowledged recovery"
                )
            if locked and state == "unknown":
                incomplete.append(f"line {line}: output state unknown during recovery")
        if fault_count == 0:
            incomplete.append("no recovery event observed")
        if locked and not observed_safe:
            incomplete.append("safe recovery not observed")
        if events[-1]["output_state"] != "safe":
            incomplete.append("safe final state not observed")
        results.append(
            {
                "session": key[0],
                "scenario": key[1],
                "provenance": key[2],
                "events": len(events),
                "fault_or_reset_events": fault_count,
                "errors": errors,
                "evidence_gaps": incomplete,
                "decision": "FAIL"
                if errors
                else "INCOMPLETE"
                if incomplete
                else "CONSISTENT_OBSERVATIONS",
                "note": "Discrete logged states cannot exclude unobserved transients or independently establish watchdog operation.",
            }
        )
    return results
