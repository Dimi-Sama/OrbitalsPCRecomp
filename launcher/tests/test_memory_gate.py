# Orbitals PC Recomp, based on SwitchRecomp by MZ Labs. AGPL-3.0 with NOTICE.txt terms.
import os
import sys
import threading
import time
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import switchrecomp  # noqa: E402


class MemoryGateTest(unittest.TestCase):
    def setUp(self):
        gate = switchrecomp.MemoryGate
        gate.running, gate.limit, gate.told = 0, None, 0.0
        gate.starts.clear()
        self.addCleanup(setattr, gate, "limit", None)

    def run_jobs(self, gate, count=8):
        active, peak, lock = [0], [0], threading.Lock()

        def job():
            with gate:
                with lock:
                    active[0] += 1; peak[0] = max(peak[0], active[0])
                time.sleep(0.02)
                with lock:
                    active[0] -= 1

        threads = [threading.Thread(target=job) for _ in range(count)]
        for thread in threads: thread.start()
        for thread in threads: thread.join(10)
        self.assertFalse(any(thread.is_alive() for thread in threads))
        return peak[0]

    def test_low_memory_runs_one_compiler_at_a_time_and_never_stalls(self):
        said = []
        with patch.object(switchrecomp, "available_memory", return_value=256 * 2**20):
            gate = switchrecomp.MemoryGate(said.append)
            self.assertEqual(self.run_jobs(gate), 1)
        self.assertGreater(gate.waits, 0)
        self.assertEqual(len(said), 1)

    def test_more_compilers_start_when_memory_comes_back(self):
        free = [256 * 2**20]
        with patch.object(switchrecomp, "available_memory", side_effect=lambda: free[0]):
            gate = switchrecomp.MemoryGate(lambda text: None)
            with gate:
                second = threading.Thread(target=lambda: gate.__enter__())
                second.start(); time.sleep(0.1)
                self.assertEqual(switchrecomp.MemoryGate.running, 1)
                free[0] = 64 * 2**30
                second.join(5)
                self.assertEqual(switchrecomp.MemoryGate.running, 2)
                gate.__exit__()

    def test_jobs_that_just_started_count_for_the_memory_they_will_take(self):
        gate = switchrecomp.MemoryGate(lambda text: None)
        with patch.object(switchrecomp, "available_memory", return_value=gate.floor + 3 * gate.JOB):
            for _ in range(4): gate.__enter__()
            fifth = threading.Thread(target=gate.__enter__, daemon=True)
            fifth.start(); fifth.join(0.3)
            self.assertTrue(fifth.is_alive())        # 4 jobs of 0.5 GB would not fit any more
            for _ in range(4): gate.__exit__()
            fifth.join(5); gate.__exit__()

    def test_a_failed_compiler_halves_the_count(self):
        gate = switchrecomp.MemoryGate(lambda text: None)
        with patch.object(switchrecomp, "available_memory", return_value=64 * 2**30):
            for _ in range(8): gate.__enter__()
            switchrecomp.MemoryGate.failed()
            for _ in range(8): gate.__exit__()
            self.assertEqual(self.run_jobs(gate, 12), 4)

    def test_enough_memory_or_unknown_memory_leaves_the_jobs_alone(self):
        for value in (64 * 2**30, None):
            with patch.object(switchrecomp, "available_memory", return_value=value):
                gate = switchrecomp.MemoryGate(lambda text: None)
                self.assertEqual(self.run_jobs(gate), 8)
                self.assertEqual(gate.waits, 0)

    def test_the_floor_can_be_turned_off(self):
        with patch.dict(os.environ, {"SWR_COMPILE_MEM_FLOOR_MB": "0"}), \
                patch.object(switchrecomp, "available_memory", return_value=0):
            self.assertEqual(self.run_jobs(switchrecomp.MemoryGate(lambda text: None)), 8)

    def test_available_memory_reads_this_system(self):
        value = switchrecomp.available_memory()
        self.assertTrue(value is None or value > 0)


if __name__ == "__main__":
    unittest.main()
