import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from compliance_preflight import assess, publish_summary, supervised


class BudgetChecks(unittest.TestCase):
    def test_separates_incumbent_simulation_and_budget(self):
        anytime = ["1", "0", "1", "0.01", "0.02"] + ["0"] * 6 + ["90"]
        sample = dict(exit_code=0, watchdog_reason=None, wall_seconds=0.5,
                      sampled_peak_rss_bytes=80, anytime=anytime, original_outcome=["0", "50"])
        self.assertTrue(assess(sample, True, 1, 100)["passed"])
        self.assertFalse(assess(sample, False, 1, 100)["passed"])
        self.assertFalse(assess(sample, True, 1, 89)["within_measured_budget"])
        self.assertFalse(assess(sample, True, 0.4, 100)["within_measured_budget"])
        anytime[2] = "0"
        state = assess(sample, True, 1, 100)
        self.assertTrue(state["validated_nonempty_checkpoint"])
        self.assertFalse(state["simulation_complete"])
        self.assertFalse(state["passed"])
        missing = assess(dict(sample, anytime=[]), True, 1, 100)
        self.assertTrue(missing["checkpoint_present"])
        self.assertFalse(missing["validated_nonempty_checkpoint"])

    def test_watchdog_terminates_children_on_both_limits(self):
        command = [sys.executable, "-c", "import time; time.sleep(10)"]
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "child.log"
            with patch("compliance_preflight.resident_bytes", return_value=0):
                timed = supervised(command, log, 0.15, 100)
            self.assertEqual(timed["watchdog_reason"], "wall_deadline")
            self.assertNotEqual(timed["exit_code"], 0)
            with patch("compliance_preflight.resident_bytes", return_value=101):
                memory = supervised(command, log, 5, 100)
            self.assertEqual(memory["watchdog_reason"], "sampled_rss_limit")
            self.assertNotEqual(memory["exit_code"], 0)

    def test_summary_replaces_previous_snapshot(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            publish_summary(root, {"completed": 1})
            publish_summary(root, {"completed": 2})
            self.assertEqual(list(root.iterdir()), [root / "summary.json"])
            self.assertIn('"completed": 2', (root / "summary.json").read_text())


if __name__ == "__main__":
    unittest.main()
