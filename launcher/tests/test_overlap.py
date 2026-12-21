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
        for jobs, free, expected in [(16, None, 0), (2, 32*gib, 0), (8, 6*gib, 0),
                                     (4, 12*gib, 2), (16, 8*gib, 2), (16, 32*gib, 6)]:
            self.assertEqual(sw.overlap_jobs(jobs, free), expected)

    def test_disabled_or_low_memory(self):
        for enabled, available in [(False, 32*2**30), (True, 4*2**30)]:
            with patch.object(sw, 'available_memory', return_value=available), patch.object(sw, 'compiler_identity') as cc:
                with sw.overlap_codegen('zig', 2, '.', True, 8, print, None, enabled):
                    self.assertIsNone(sw._unit_ready.get())
                cc.assert_not_called()

    def test_only_completed_units_and_no_leaked_callback(self):
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            files = [folder / f'code_{i:08X}.c' for i in range(12)]
            sw.write_if_changed(files[0], 'complete')
            checked = threading.Event()
            seen = []

            def compile_batch(paths, cc, opt, build, win, jobs, say, **kw):
                seen.append((paths, jobs, kw['object_cache'], [p.read_text() for p in paths]))
                checked.set()
                raise SystemExit('normal pass should retry')

            with patch.object(sw, 'available_memory', return_value=8*2**30), \
                 patch.object(sw, 'compiler_identity', return_value={}), patch.object(sw, 'compile_all', compile_batch):
                with sw.overlap_codegen('zig', 2, work, True, 8, lambda _: None, 'cache', True):
                    sw.write_if_changed(folder / 'module.c', 'excluded')
                    for path in files:
                        sw.write_if_changed(path, 'complete')
                    self.assertTrue(checked.wait(5))
                self.assertIsNone(sw._unit_ready.get())
                self.assertEqual(seen, [(files, 2, 'cache', ['complete'] * len(files))])
                with self.assertRaises(ValueError):
                    with sw.overlap_codegen('zig', 2, work, True, 8, print, None, True):
                        raise ValueError('generation failed')
                self.assertIsNone(sw._unit_ready.get())


if __name__ == '__main__':
    unittest.main()
