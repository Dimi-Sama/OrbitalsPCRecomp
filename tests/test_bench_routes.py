"""Synthetic tests for the co-op benchmark. No game files needed."""
from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools/bench'))
import compare_versions as bench
import use_trace


class BenchTests(unittest.TestCase):
    installs = [(x, Path('same')) for x in 'ABC']

    def test_orders(self):
        plan = bench.run_plan(self.installs, 1, 3, True)
        self.assertEqual(''.join(x[0] for x in plan), 'ABC' + 'ABC' + 'BCA' + 'CAB')
        self.assertEqual([x[2] for x in plan], [True]*3 + [False]*9)
        self.assertEqual([x[3] for x in plan[3:]], [0]*3 + [1]*3 + [2]*3)
        self.assertEqual(bench.run_plan(self.installs, 0, 2, False)[3][0], 'A')

    def test_overrides(self):
        self.assertEqual(bench.label_settings(self.installs, ['B:VAR=2', 'C:VAR=X:=Z']),
                         {'A': {}, 'B': {'VAR': '2'}, 'C': {'VAR': 'X:=Z'}})
        for bad in ['D:VAR=0', 'A:VAR', 'A:=1', 'A=5']:
            with self.assertRaises(ValueError):
                bench.label_settings(self.installs, [bad])

    def test_trace(self):
        with tempfile.TemporaryDirectory() as work:
            path = Path(work) / 'trace'
            path.write_bytes(struct.pack('<QQ', 4095, 2)*2 + struct.pack('<QQ', 0, 4097))
            self.assertEqual(use_trace.summarize(path), dict(calls=3, cold_or_conflict=2,
                             small=2, small_misses=1, small_crossing_page=2, crossing_misses=1))

    def test_window(self):
        with tempfile.TemporaryDirectory() as work:
            root = Path(work)
            (root / 'frames.csv').write_text('n,ms\n' + ''.join(f'{i},{20*i}\n' for i in range(201)))
            (root / 'Orbitals.log').write_text(
                '[ 2.00] [vk] present: 100 shown\n'
                '[ 1.99] [vk] replay calls per frame: memory uses 17 (fast 13, synced 4)\n'
                '[ 2.00] [vk] replay up to frame 120, per frame: 500 draws (0 skipped), 23 passes,\n'
                '[ 2.00] [vk] GPU time up to frame 120: 4.1 ms per frame (1 ms per submission, 4.1 submissions per frame)\n'
                '[ 2.00] [vk] memory uses per frame whose table slot held another range: 6; answered by the page memo (page_memo): 8\n'
                '[ 6.00] [vk] replay calls per frame: memory uses 99 (fast 10, synced 89)\n')
            m = bench.metrics(root, 0, 4)
            self.assertEqual([m[k] for k in ('fps', 'memory_uses', 'memory_synced', 'page_memo_hits',
                                            'passes', 'submissions')], [50, 17, 4, 8, 23, 4.1])


if __name__ == '__main__':
    unittest.main()
