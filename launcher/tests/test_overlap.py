"""Scheduling checks without a compiler or game installation."""
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch

import switchrecomp as sw


class OverlapTests(unittest.TestCase):
    def test_budget(self):
        gib = 2**30
        for jobs, free, expected in [(16, None, 0), (2, 32*gib, 0), (3, 32*gib, 0), (8, 5*gib, 0),
                                     (16, 32*gib, 10), (4, 12*gib, 1), (8, 6*gib, 4)]:
            self.assertEqual(sw.overlap_jobs(jobs, free), expected)

    def test_disabled_or_low_memory(self):
        for enabled, available in [(False, 32*2**30), (True, 4*2**30)]:
            with patch.object(sw, 'available_memory', return_value=available), patch.object(sw, 'compiler_identity') as cc:
                with sw.overlap_codegen('zig', 2, '.', True, 8, print, None, enabled):
                    self.assertIsNone(sw._unit_ready.get())
                cc.assert_not_called()

    def test_every_written_unit_once_and_no_leaked_callback(self):
        with tempfile.TemporaryDirectory() as work:
            files = [Path(work) / f'code_{i:08X}.c' for i in range(40)]
            sw.write_if_changed(files[0], 'complete')
            seen, active, peak, lock = [], [0], [0], threading.Lock()
            generating = threading.Event(); generating.set()

            def compile_one(paths, cc, opt, build, win, jobs, say, **kw):
                with lock:
                    active[0] += 1
                    if generating.is_set(): peak[0] = max(peak[0], active[0])
                    seen.append((Path(paths[0]).name, Path(paths[0]).read_text(), len(paths), jobs, kw['object_cache']))
                threading.Event().wait(0.01)
                with lock:
                    active[0] -= 1
                raise SystemExit('the normal pass should retry')

            with patch.object(sw, 'available_memory', return_value=6*2**30), \
                 patch.object(sw, 'compiler_identity', return_value={}), patch.object(sw, 'compile_all', compile_one):
                with sw.overlap_codegen('zig', 2, work, True, 8, lambda _: None, 'cache', True):
                    sw.write_if_changed(Path(work) / 'module.c', 'excluded')
                    for path in files:
                        sw.write_if_changed(path, 'complete')
                    generating.clear()
                self.assertIsNone(sw._unit_ready.get())
                self.assertEqual(sorted(seen), [(p.name, 'complete', 1, 1, 'cache') for p in files])
                self.assertLessEqual(peak[0], 4)     # the generator's processes keep the others
                before = threading.active_count()
                with self.assertRaises(ValueError):
                    with sw.overlap_codegen('zig', 2, work, True, 8, print, None, True):
                        raise ValueError('generation failed')
                self.assertIsNone(sw._unit_ready.get())
                self.assertEqual(threading.active_count(), before)


if __name__ == '__main__':
    unittest.main()
