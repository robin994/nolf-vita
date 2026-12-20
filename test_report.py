from io import StringIO
import unittest

from report import summarize


def run_csv(data):
    return summarize(StringIO("submit_us,swap_us,vblanks,affinity\n" + data))


class TimingTests(unittest.TestCase):
    def test_full_run(self):
        r = run_csv("200,16483,1,524288\n" * 3600)
        self.assertTrue(r["complete"] and r["core3"])
        self.assertAlmostEqual(r["loop_hz"], 59.94, places=2)
        self.assertEqual(r["extra_vblanks"], 0)

    def test_irregular_intervals(self):
        r = run_csv("50,950,0,-1\n100,49900,3,-1\n")
        self.assertFalse(r["complete"])
        self.assertFalse(r["core3"])
        self.assertEqual(r["intervals_without_vblank"], 1)
        self.assertEqual(r["intervals_over_one_vblank"], 1)
        self.assertEqual(r["extra_vblanks"], 2)
        self.assertEqual(r["total_us_p50_p95_p99_max"], [1000, 50000, 50000, 50000])

    def test_bad_runs(self):
        for data in ("", "1,2,3", "0,0,1,0", "-1,2,1,0",
                     "1,2,1,0\n1,2,1,1", "1,2,1,0\n" * 3601):
            with self.assertRaises(ValueError):
                run_csv(data)
