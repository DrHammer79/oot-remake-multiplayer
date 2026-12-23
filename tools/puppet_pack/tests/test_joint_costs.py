"""joint_costs.py: the .tsv is read strictly, and the checked-in .inc is what it writes from the checked-in .tsv."""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", ".."))

from puppet_pack import joint_costs  # noqa: E402


class JointCosts(unittest.TestCase):
    def test_checked_in_table_is_current(self):
        with open(joint_costs.TSV, encoding="utf-8") as f:
            rows = joint_costs.read_tsv(f.read())
        with open(joint_costs.OUT, encoding="utf-8") as f:
            self.assertEqual(f.read(), joint_costs.inc_text(rows))
        self.assertEqual(dict(rows)["Enemy_DeadHand"], 117)
        self.assertEqual(dict(rows)["Enemy_Dekubaba"], 78)

    def test_bad_rows_are_refused(self):
        self.assertEqual(joint_costs.read_tsv("# c\nEnemy_B\t2\nEnemy_A\t0\n"), [("Enemy_A", 0), ("Enemy_B", 2)])
        for bad in ("Enemy_A 2", "Enemy_A\t-1", "Enemy_A\t1\nEnemy_A\t1", 'Enemy_"\t1', "Enemy_A\t70000"):
            with self.assertRaises(ValueError):
                joint_costs.read_tsv(bad)

    def test_kinds_json(self):
        text = joint_costs.tsv_text({"Enemy_B": {"joint_count": 3}, "Enemy_A": {"joint_count": 0}}, "abc")
        self.assertEqual(joint_costs.read_tsv(text), [("Enemy_A", 0), ("Enemy_B", 3)])
        self.assertIn("commit abc", text)


if __name__ == "__main__":
    unittest.main()
