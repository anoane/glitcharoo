#!/usr/bin/env python3
"""One schema-driven CLI for all V6.1 host operations."""

import argparse
import json
import sys
from pathlib import Path

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from board_a_host import capabilities
from board_a_host.common import decode, encode, read
from board_a_host.engine import ExecutionError, execute, replay
from board_a_host.store import Store


def parser():
    p = argparse.ArgumentParser(
        description="DemoTest V6.1 acquisition and offline waveform engineering"
    )
    p.add_argument("--db", default="demotest-v61.sqlite3")
    sub = p.add_subparsers(dest="operation", required=True)
    for name, spec in capabilities.OPERATIONS.items():
        c = sub.add_parser(name, help=spec["title"])
        c.add_argument("--name")
        c.add_argument("--criteria", help="JSON file with acceptance criterion list")
        c.add_argument("--output", help="write result JSON to a new file")
        for key, field in spec["parameters"].items():
            args = {
                "dest": key,
                "help": field.get("help", "")
                or (field.get("unit", "") + " " + field["type"]).strip(),
            }
            if field.get("required"):
                args["required"] = True
            if field["type"] == "boolean":
                args.update(
                    action=argparse.BooleanOptionalAction,
                    default=field.get("default"),
                )
            elif field["type"] == "integer":
                args["type"] = int
            elif field["type"] == "number":
                args["type"] = float
            if "choices" in field:
                args["choices"] = field["choices"]
            if field["type"] != "boolean" and "default" in field:
                args["default"] = field["default"]
            c.add_argument("--" + key.replace("_", "-"), **args)
    sub.add_parser("capabilities")
    sub.add_parser("ports")
    sub.add_parser("audit")
    sub.add_parser("gui")
    c = sub.add_parser("history")
    c.add_argument("--query", default="")
    c.add_argument("--status")
    c.add_argument("--limit", type=int, default=250)
    for name in ("show", "replay"):
        c = sub.add_parser(name)
        c.add_argument("experiment_id")
    c = sub.add_parser("compare-experiments")
    c.add_argument("left")
    c.add_argument("right")
    c = sub.add_parser("export")
    c.add_argument("experiment_id")
    c.add_argument("directory")
    c = sub.add_parser("export-artifact")
    c.add_argument("artifact_id")
    c.add_argument("file")
    return p


def main(argv=None):
    args = vars(parser().parse_args(argv))
    name = args.pop("operation")
    db = args.pop("db")
    try:
        if name == "capabilities":
            result = capabilities.inventory()
        elif name == "ports":
            from board_a_host.live import ports

            result = ports()
        elif name == "gui":
            from board_a_host.gui import launch

            launch(db)
            return 0
        else:
            with Store(db) as store:
                if name == "history":
                    result = store.history(**args)
                elif name == "show":
                    result = store.get(args["experiment_id"])
                elif name == "audit":
                    result = store.audit()
                elif name == "replay":
                    result = replay(store, args["experiment_id"])
                elif name == "compare-experiments":
                    result = store.side_by_side(**args)
                elif name == "export":
                    result = {
                        "directory": store.export(
                            args["experiment_id"], args["directory"]
                        )
                    }
                elif name == "export-artifact":
                    row = store.get_artifact(args["artifact_id"])
                    with Path(args["file"]).open("xb") as f:
                        f.write(row["content"])
                    result = {"file": args["file"], "sha256": row["sha256"]}
                else:
                    label = args.pop("name")
                    criteria = args.pop("criteria")
                    out = args.pop("output")
                    values = {k: v for k, v in args.items() if v is not None}
                    result = execute(
                        store,
                        name,
                        values,
                        label=label,
                        criteria=decode(read(criteria)) if criteria else None,
                    )
                    if out:
                        with Path(out).open("xb") as f:
                            f.write(encode(result["result"]))
        print(json.dumps(result, indent=2, allow_nan=False))
        if (
            isinstance(result, dict)
            and result.get("acceptance", {}).get("passed") is False
        ):
            return 3
        if isinstance(result, dict) and result.get("status") in (
            "failed",
            "incomplete",
            "cancelled",
        ):
            return 2
        return 0
    except (ValueError, OSError, TimeoutError, KeyError, TypeError) as exc:
        error = {"error": str(exc)}
        if isinstance(exc, ExecutionError):
            error["experiment_id"] = exc.experiment_id
        print(json.dumps(error), file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
