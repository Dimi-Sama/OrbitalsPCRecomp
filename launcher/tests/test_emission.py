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

    def expected_inputs(self, **changes):
        return dict(contract=sw.module_build.runtime_contract(), options=sw.module_options('zig.exe', '2', True, []),
                    compiler={'driver': 'zig-cc', 'version': '0.15.2'}, compiler_environment='zig', hints=[1]) | changes

    def legacy_inputs(self, expected):
        opts = expected['options']
        return expected | dict(options=opts | dict(recipe='4a892e95c919ef60454e6536271579c3e915bbc6e336f87a523b6b82550ec6cf', compile=[
            f for f in opts['compile'] if f not in ('-g0', '-fno-slp-vectorize')]), compiler_environment='old',
            compiler={'driver': 'zig-cc', 'version': '0.15.2'})

    def test_only_reviewed_recipe_can_reuse_a_020_build(self):
        # a kit just unpacked: no zig.exe, so the caller hands over the module's own key and nothing may be run
        with patch.object(sw, 'object_cache_context', side_effect=FileNotFoundError):
            fresh = self.expected_inputs(compiler_environment='old')
            legacy = self.legacy_inputs(fresh)
            self.assertTrue(sw.compatible_inputs(legacy, fresh, 'missing/zig.exe'))
            self.assertTrue(sw.compatible_inputs(legacy, fresh, None))
            self.assertFalse(sw.compatible_inputs(legacy | dict(hints=[2]), fresh, 'missing/zig.exe'))
        for units in ({}, {'units': 'fast'}):       # the kit with zig alone, and with the faster Clang beside it
            expected = self.expected_inputs()
            expected['compiler'] = expected['compiler'] | units
            legacy = self.legacy_inputs(expected)
            with patch.object(sw, 'object_cache_context', return_value='old') as context, patch.object(sw.shutil, 'which', return_value='z'):
                self.assertTrue(sw.compatible_inputs(legacy, expected, 'zig.exe'))
                self.assertNotIn('-g0', context.call_args.args[1])
                self.assertNotIn('-fno-slp-vectorize', context.call_args.args[1])
                self.assertNotIn('units', context.call_args.args[2])     # 0.2.0 compiled with zig itself
                self.assertIn('-g0', expected['options']['compile'])
                for change in (dict(hints=[2]), dict(compiler_environment='other'), dict(contract='other'),
                               dict(compiler={'driver': 'different'}), dict(options=expected['options'] | dict(recipe='unknown'))):
                    self.assertFalse(sw.compatible_inputs(legacy | change, expected, 'zig.exe'))
                self.assertFalse(sw.compatible_inputs(
                    legacy, expected | dict(options=expected['options'] | dict(recipe='future')), 'zig.exe'))

    def test_a_module_stays_valid_when_the_faster_clang_comes_or_goes(self):
        plain = self.expected_inputs()
        fast = plain | dict(compiler=plain['compiler'] | {'units': 'fast'}, compiler_environment='fast key')
        with patch.object(sw, 'object_cache_context', return_value='zig'), patch.object(sw.shutil, 'which', return_value='zig.exe'):
            self.assertTrue(sw.compatible_inputs(fast, plain, 'zig.exe'))
            self.assertTrue(sw.compatible_inputs(plain, fast, 'zig.exe'))
            self.assertFalse(sw.compatible_inputs(fast | dict(hints=[2]), plain, 'zig.exe'))
            self.assertFalse(sw.compatible_inputs(plain | dict(compiler=plain['compiler'] | {'version': '0.16'}), fast, 'zig.exe'))

    def test_direct_commands_need_the_exact_shape(self):
        cmd = ['zig.exe', '-O2', '-c', 'b/code_08000000.c', '-o', 'x.o']
        inner = ('"zig.exe" "-cc1" "-emit-obj" "-main-file-name" "code_08000000.c" "-object-file-name=t.obj" "-O2" "-faddrsig" '
                 '"-o" "t.obj" "-x" "c" "b/code_08000000.c"')
        for text, ok in ((inner, True), (inner.replace('"-x" "c" ', ''), False), (inner + '\n' + inner, False), ('', False)):
            with patch.dict(sw._cc1, clear=True), patch.object(sw.subprocess, 'run') as run, patch.object(sw, 'cc_env', return_value={}):
                run.return_value.stderr, run.return_value.returncode = text, 0
                first = sw.cc1_command(cmd, 'zig.exe')
                second = sw.cc1_command(cmd[:-3] + ['b/code_08000010.c', '-o', 'y.o'], 'zig.exe')
                self.assertEqual(run.call_count, 1)
                if not ok:
                    self.assertIsNone(first); self.assertIsNone(second); continue
                self.assertEqual(second[-5:], ['-o', 'y.o', '-x', 'c', 'b/code_08000010.c'])
                self.assertEqual(second[second.index('-main-file-name') + 1], 'code_08000010.c')
                self.assertFalse([a for a in second if a.startswith('-object-file-name')])

    def test_changed_emitter_invalidates_contract(self):
        build = sw.module_build
        def changed(name):
            data = build.source_bytes(name)
            if name == 'switchrecomp.py':
                data = data.replace(b'def _unit_source(', b'def _unit_source_changed(')
            return data
        self.assertNotEqual(build.runtime_contract(), build.runtime_contract(changed))
