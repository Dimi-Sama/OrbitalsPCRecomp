"""Parallel C emission must keep the serial source and unit order."""
import array
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import codegen
import switchrecomp as sw


class EmissionTests(unittest.TestCase):
    def test_budget(self):
        for jobs, units, gib, expected in [(8, 32, None, 1), (8, 31, 16, 1),
                                            (8, 32, 4, 1), (8, 32, 5, 2),
                                            (2, 32, 16, 2), (12, 32, 16, 6)]:
            self.assertEqual(sw.emission_workers(jobs, units, gib and gib * 2**30), expected)

    @staticmethod
    def program():
        base = 0x8000000
        # Each BL targets the following unit. Exercise both static and dynamic calls.
        words = array.array('I', [0x94000002, 0xd65f03c0] * 32)
        mod = SimpleNamespace(_t0=base, _t1=base + 4 * len(words), _words=words)
        prog = object.__new__(codegen.Program)
        prog.mods, prog._lastm = [mod], None
        prog.dyn_calls, prog.host_routines, prog.funcs = {base + 16}, {}, {}
        for addr in range(base, mod._t1, 8):
            f = codegen.Func(addr, range(addr, addr + 8, 4), mod)
            f.leaders = {addr, addr + 4}
            prog.funcs[addr] = f
        return prog

    def sources(self, jobs):
        prog = self.program()
        chunks = [[f] for f in prog.funcs.values()]
        return list(sw.unit_sources(prog, chunks, list(prog.funcs), jobs, lambda _: None))

    @patch.object(sw, 'available_memory', return_value=8 * 2**30)
    def test_spawn_matches_serial(self, memory):
        ref = self.sources(1)
        self.assertEqual(len(ref), 32)
        self.assertEqual(self.sources(2), ref)

    @patch.object(sw, 'available_memory', return_value=8 * 2**30)
    def test_spawn_failure(self, memory):
        with patch.object(sw, 'ProcessPoolExecutor', side_effect=OSError('no resources')) as pool:
            self.assertEqual(self.sources(2), self.sources(1))
            pool.assert_called_once()

    def test_windows_zig_only(self):
        self.assertIn('-g0', sw.module_cflags('zig.exe', '2', True))
        self.assertNotIn('-g0', sw.module_cflags('zig', '2', False))
        self.assertNotIn('-g0', sw.module_cflags('gcc', '2', True))

    def test_only_reviewed_recipe_can_reuse_codeview_build(self):
        old = '4a892e95c919ef60454e6536271579c3e915bbc6e336f87a523b6b82550ec6cf'
        opts = sw.module_options('zig.exe', '2', True, [])
        expected = dict(contract=sw.module_build.runtime_contract(), options=opts,
                        compiler={'driver': 'zig-cc'}, compiler_environment='current', hints=[1])
        legacy = expected | dict(options=opts | dict(recipe=old, compile=[
            f for f in opts['compile'] if f != '-g0']), compiler_environment='old')
        # a kit just unpacked: no zig.exe, so the caller hands over the module's own key and nothing may be run
        with patch.object(sw, 'object_cache_context', side_effect=FileNotFoundError):
            fresh = expected | dict(compiler_environment='old')
            self.assertTrue(sw.compatible_inputs(legacy, fresh, 'missing/zig.exe'))
            self.assertFalse(sw.compatible_inputs(legacy | dict(hints=[2]), fresh, 'missing/zig.exe'))
        with patch.object(sw, 'object_cache_context', return_value='old') as context, patch.object(sw.os.path, 'isfile', return_value=True):
            self.assertTrue(sw.compatible_inputs(legacy, expected, 'zig.exe'))
            self.assertNotIn('-g0', context.call_args.args[1])
            self.assertIn('-g0', expected['options']['compile'])
            for change in (dict(hints=[2]), dict(compiler_environment='other'), dict(contract='other'),
                           dict(compiler={'driver': 'different'}), dict(options=opts | dict(recipe='unknown'))):
                self.assertFalse(sw.compatible_inputs(legacy | change, expected, 'zig.exe'))
            self.assertFalse(sw.compatible_inputs(legacy, expected | dict(options=opts | dict(recipe='future')), 'zig.exe'))

    def test_changed_emitter_invalidates_contract(self):
        build = sw.module_build
        def changed(name):
            data = build.source_bytes(name)
            if name == 'switchrecomp.py':
                data = data.replace(b'def _unit_source(', b'def _unit_source_changed(')
            return data
        self.assertNotEqual(build.runtime_contract(), build.runtime_contract(changed))
