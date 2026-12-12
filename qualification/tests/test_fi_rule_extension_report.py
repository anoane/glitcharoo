"""Regression checks for the retained physical rule-run evidence."""

import copy
import json
import unittest

from qualification.fi_rule_extension_report import (
    CASE_SPECS,
    DEFAULT_BASE,
    build_report,
    verify_case_data,
)


class RuleExtensionReportTests(unittest.TestCase):
    """Check both the physical chain and semantic tamper detection."""

    def test_retained_physical_chain(self):
        report = build_report(DEFAULT_BASE)
        self.assertEqual(report["result"], "pass")
        self.assertEqual(report["journal_chain"], [1810, 1841, 1872, 1903, 1932])
        self.assertTrue(report["archive"]["double_read_match"])

    def test_changed_node_readback_is_rejected(self):
        source = DEFAULT_BASE / "physical-sense-run-match-fixed.json"
        evidence = json.loads(source.read_text(encoding="utf-8"))
        tampered = copy.deepcopy(evidence)
        node_readback = next(
            item
            for item in tampered["operations"]
            if item["operation"] == "a_campaign_rule_node_readback"
        )
        node_readback["reply"]["hi"] = 1101
        with self.assertRaisesRegex(ValueError, "node_readback"):
            verify_case_data(tampered, CASE_SPECS[0])


if __name__ == "__main__":
    unittest.main()
