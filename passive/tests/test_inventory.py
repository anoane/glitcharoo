"""Verify the snapshot checker with an isolated fake project."""

import json
import shutil
from pathlib import Path
from unittest.mock import patch

import pytest

import inventory
import verify


def test_snapshot(tmp_path: Path) -> None:
    base = tmp_path / "passive"
    fixture = base / "tests/data/simulated_adc.txt"
    original = tmp_path / "board_a_host/examples/diagnostics-adc.txt"
    for path in (fixture, original):
        path.parent.mkdir(parents=True)
        path.write_bytes(b"fixture")
    sources = {}
    for name in inventory.PASSIVE:
        path = tmp_path / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(b"source")
        sources[str(path.relative_to(base))] = inventory.sha(path)
    checks = base / "evidence/checks.json"
    checks.parent.mkdir()
    firmware = checks.parent / "internal-temperature.bin"
    firmware.write_bytes(b"fixture image")
    bench = checks.parent / "bench.json"
    bench.write_text(
        json.dumps({"replacement_image_sha256": inventory.sha(firmware)}), encoding="utf-8"
    )
    product = list(sources)
    sources["evidence/bench.json"] = inventory.sha(bench)
    checks.write_text(
        json.dumps(
            {
                "product": product,
                "staged_sha256": sources,
                "matches_recorded_board_image": True,
                "internal_temperature": {"sha256": inventory.sha(firmware)},
            }
        ),
        encoding="utf-8",
    )
    with patch.object(inventory, "ROOT", tmp_path):
        clean = inventory.inventory()
        (tmp_path / inventory.LEDGER).write_text(clean, encoding="utf-8")
        assert inventory.inventory() == clean
        assert json.loads(clean)["class_counts"]["passive product"] == 7
        firmware.write_bytes(b"different firmware")
        with pytest.raises(ValueError, match="Sensor image"):
            inventory.inventory()
        firmware.write_bytes(b"fixture image")
        original_checks = checks.read_bytes()
        changed = json.loads(original_checks)
        changed["matches_recorded_board_image"] = False
        checks.write_text(json.dumps(changed), encoding="utf-8")
        with pytest.raises(ValueError, match="Board image match"):
            inventory.inventory()
        checks.write_bytes(original_checks)
        added = base / "observation_report/unexpected.py"
        added.write_text("", encoding="ascii")
        with pytest.raises(ValueError, match="Unreviewed"):
            inventory.inventory()
        added.unlink()
        fake_link = tmp_path / "alias"
        fake_link.symlink_to(fixture)
        with pytest.raises(ValueError, match="nonregular"):
            inventory.inventory()
        fake_link.unlink()
        fixture.write_bytes(b"different")
        with pytest.raises(ValueError, match="original"):
            inventory.inventory()
        fixture.write_bytes(original.read_bytes())
        (base / "board-a/observation.c").write_bytes(b"changed")
        with pytest.raises(ValueError, match="out of date"):
            inventory.inventory()


def test_different_build() -> None:
    root = Path(__file__).resolve().parents[1]
    bench = json.loads((root / "evidence/bench.json").read_bytes())
    verify.check_bench_snapshot(root, bench["replacement_image_sha256"], bench["image_bytes"])
    with pytest.raises(RuntimeError, match="Rebuilt image differs"):
        verify.check_bench_snapshot(root, bench["pre_flash_verified_sha256"], bench["image_bytes"])


@pytest.mark.parametrize(
    "field",
    [
        "phase",
        "recording_id",
        "samples",
        "mailbox_sha256",
        "recording_sha256",
        "paired_reads_identical",
        "readback",
    ],
)
def test_inconsistent_capture_summary(tmp_path: Path, field: str) -> None:
    root = Path(__file__).resolve().parents[1]
    shutil.copytree(root / verify.BENCH_DIR, tmp_path / verify.BENCH_DIR)
    manifest = json.loads((root / "evidence/bench.json").read_bytes())
    manifest["acquisitions"][1][field] = None
    (tmp_path / "evidence/bench.json").write_text(json.dumps(manifest), encoding="utf-8")
    with pytest.raises(RuntimeError, match="Inconsistent after acquisition"):
        verify.check_bench_snapshot(
            tmp_path, manifest["replacement_image_sha256"], manifest["image_bytes"]
        )
