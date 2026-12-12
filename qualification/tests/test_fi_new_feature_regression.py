"""Tamper checks for the pending three-case offline regression verifier."""

import copy
import tempfile
import unittest
from pathlib import Path
from typing import Any

from qualification.fi_new_feature_regression import (
    HERE,
    JOURNAL_OFFSET,
    OFFSET_KNOWN_POSTCHECK_ERROR,
    OFFSET_KNOWN_RAW_SHA256,
    PRIOR_SHA256,
    canonical_fingerprint,
    check_flash_claims,
    check_offset,
    check_safe,
    classify_runner_status,
    read_json,
    scan_flash,
    sha256,
)


class NewFeatureRegressionTests(unittest.TestCase):
    def test_archived_checkpoint_and_crc_tamper(self):
        prior = (HERE / "board-a-post-rule-run-read-a.bin").read_bytes()
        self.assertEqual(sha256(prior), PRIOR_SHA256)
        self.assertEqual(len(scan_flash(prior)), 1932)
        corrupt = bytearray(prior)
        corrupt[JOURNAL_OFFSET + 20] ^= 1
        with self.assertRaisesRegex(ValueError, "invalid journal slot 0"):
            scan_flash(bytes(corrupt))

    def test_non_erased_slot_after_first_empty_is_rejected(self):
        prior = bytearray((HERE / "board-a-post-rule-run-read-a.bin").read_bytes())
        prior[JOURNAL_OFFSET + 1933 * 32] = 0
        with self.assertRaisesRegex(ValueError, "non-erased slot"):
            scan_flash(bytes(prior))

    def test_changed_uart_flash_claim_is_rejected(self):
        prior = (HERE / "board-a-post-rule-run-read-a.bin").read_bytes()
        record = scan_flash(prior)[-1]
        claimed: dict[str, Any] = {"kind": "OK", **record}
        claimed["data1"] ^= 1
        with self.assertRaisesRegex(ValueError, r"flash\[0\].data1 differs"):
            check_flash_claims({"flash_new_records": [claimed]}, [record], "offset")

    def test_unsafe_cleanup_is_rejected(self):
        report: dict[str, Any] = {
            "cleanup_a": {"kind": "OK"},
            "cleanup_b_simulator": {"kind": "OK"},
            "final_a": {
                "kind": "OK",
                "armed": 0,
                "out": 0,
                "dac_on": 0,
                "flt": 0,
                "pa9": 1,
                "pa10": 1,
                "prot_state": 1,
                "unwired": 0,
            },
            "final_b": {
                "kind": "OK",
                "out": "Z",
                "dacs": "-1",
                "dacg": "-1",
                "passive": 1,
                "source_lease_active": 0,
                "target_sim": 0,
                "acq_busy": 0,
            },
        }
        check_safe(report, "offset")
        tampered = copy.deepcopy(report)
        tampered["final_a"]["out"] = 1
        with self.assertRaisesRegex(ValueError, "offset.final_a.out differs"):
            check_safe(tampered, "offset")

    def test_duplicate_json_key_and_fingerprint_order(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "tampered.json"
            path.write_text('{"passed":true,"passed":false}', encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "duplicate JSON key"):
                read_json(path)
        self.assertEqual(
            canonical_fingerprint({"a": 1, "b": [2, 3]}),
            canonical_fingerprint({"b": [2, 3], "a": 1}),
        )

    def test_pinned_offset_postcheck_requires_real_predicate_kind(self):
        raw, digest = read_json(HERE / "physical-offset-predicate-smoke.json")
        self.assertEqual(digest, OFFSET_KNOWN_RAW_SHA256)
        self.assertEqual(
            classify_runner_status("offset", raw, digest),
            (OFFSET_KNOWN_POSTCHECK_ERROR, True),
        )
        records = raw["flash_new_records"]
        check_offset(raw, records)
        check_safe(raw, "offset")
        wrong_kind = copy.deepcopy(records)
        wrong_kind[16]["data0"] = 1
        with self.assertRaisesRegex(ValueError, "predicate differs"):
            check_offset(raw, wrong_kind)
        wrong_error = copy.deepcopy(raw)
        wrong_error["error"] = "ValueError: another failure"
        with self.assertRaisesRegex(ValueError, "offset.error differs"):
            classify_runner_status("offset", wrong_error, digest)
        with self.assertRaisesRegex(ValueError, "SHA-256 differs"):
            classify_runner_status("offset", raw, "0" * 64)


if __name__ == "__main__":
    unittest.main()
