"""Classify every path below the project root and bind offline evidence to sources."""

import argparse
import hashlib
import json
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEDGER = "passive/evidence/inventory.json"
PASSIVE = frozenset(
    {
        "passive/board-a/observation.c",
        "passive/board-a/observation.h",
        "passive/board-a/internal_temperature.c",
        "passive/board-a/internal_temperature.ld",
        "passive/board-a/idle.S",
        "passive/observation_report/__init__.py",
        "passive/observation_report/__main__.py",
    }
)


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def classify(name: str) -> tuple[str, str]:
    if name in PASSIVE:
        return "passive product", "P1 owned source"
    if name.startswith(("releases/", "qualification/")) or name == "STATUS.md":
        return "historical", "pre-P1 release or prior review evidence"
    if name.startswith("board-a/firmware/vendor/"):
        return "third-party", "archived CMSIS dependency outside P1"
    if name.startswith("other-dev-boards/pico2/third_party_licenses/"):
        return "third-party", "archived development board license"
    if name.startswith("passive/"):
        return "development", "P1 checks, fixtures, records or documentation"
    if name.startswith("other-dev-boards/"):
        return "development", "external bench project, excluded from P1"
    if name in {
        "PASSIVE_DIAGNOSTICS_PLAN.md",
        "README.md",
        "REVIEW.md",
        ".clang-format",
        ".gitignore",
    }:
        return "development", "project documentation or tooling"
    return "outside passive scope", "excluded by source allowlist, no P1 dependency"


def validate() -> None:
    evidence = json.loads((ROOT / "passive/evidence/checks.json").read_bytes())
    if {"passive/" + name for name in evidence["product"]} != PASSIVE:
        raise ValueError("Reviewed product changed")
    firmware = ROOT / "passive/evidence/internal-temperature.bin"
    bench = ROOT / "passive/evidence/bench.json"
    if evidence.get("matches_recorded_board_image") is not True:
        raise ValueError("Board image match is missing or false")
    if not (
        sha(firmware)
        == evidence["internal_temperature"]["sha256"]
        == json.loads(bench.read_bytes())["replacement_image_sha256"]
    ):
        raise ValueError("Sensor image differs from bench or checked firmware")
    inputs = evidence["staged_sha256"]
    if inputs.get("evidence/bench.json") != sha(bench):
        raise ValueError("Bench manifest missing or changed")
    if not set(evidence["product"]).issubset(inputs):
        raise ValueError("Missing product hash")
    for folder in ("board-a", "observation_report"):
        for path in (ROOT / "passive" / folder).rglob("*"):
            if path.is_file() and path.relative_to(ROOT).as_posix() not in PASSIVE:
                raise ValueError(f"Unreviewed product file {path}")
    for name, digest in inputs.items():
        if Path(name).is_absolute() or ".." in Path(name).parts:
            raise ValueError("Invalid staged path")
        if sha(ROOT / "passive" / name) != digest:
            raise ValueError(f"Evidence out of date for {name}")
    fixture = ROOT / "passive/tests/data/simulated_adc.txt"
    if sha(fixture) != sha(ROOT / "board_a_host/examples/diagnostics-adc.txt"):
        raise ValueError("Fixture differs from original")


def inventory() -> str:
    names = {LEDGER}
    for path in ROOT.rglob("*"):
        if path.is_symlink() or not (path.is_dir() or path.is_file()):
            raise ValueError(f"Review nonregular entry {path}")
        if path.is_file():
            names.add(path.relative_to(ROOT).as_posix())
    validate()
    counts: Counter[str] = Counter()
    files = []
    for name in sorted(names):
        category, reason = classify(name)
        counts[category] += 1
        files.append(
            {
                "file": name,
                "class": category,
                "basis": reason,
                "sha256": None if name == LEDGER else sha(ROOT / name),
            }
        )
    return (
        json.dumps(
            {
                "class_counts": dict(counts),
                "classified": len(names),
                "self_reference": LEDGER,
                "files": files,
            },
            indent=2,
            sort_keys=True,
        )
        + "\n"
    )


def main() -> None:
    """Check for drift by default. Deliberate updates require --write."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--write", action="store_true")
    args = parser.parse_args()
    data = inventory()
    ledger = ROOT / LEDGER
    if args.write:
        ledger.write_text(data, encoding="utf-8")
    elif ledger.read_text(encoding="utf-8") != data:
        raise ValueError("Inventory changed. Review the diff before accepting a new snapshot.")
    print(json.loads(data)["class_counts"])
    print("inventory.json SHA-256", sha(ledger))


if __name__ == "__main__":
    main()
