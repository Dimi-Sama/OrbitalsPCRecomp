"""Parallel C emission must keep the serial source and unit order."""
import array
from pathlib import Path
import tempfile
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

    def test_a_module_stays_valid_when_the_faster_clang_comes_or_goes(self):
        plain = self.expected_inputs()
        fast = plain | dict(compiler=plain['compiler'] | {'units': 'fast'}, compiler_environment='fast key')
        self.assertTrue(sw.compatible_inputs(plain, plain))
        self.assertTrue(sw.compatible_inputs(fast, plain))
        self.assertTrue(sw.compatible_inputs(plain, fast))
        self.assertTrue(sw.compatible_inputs(fast, plain | dict(compiler=plain['compiler'] | {'units': 'newer'}, compiler_environment='new')))
        for change in (dict(hints=[2]), dict(contract='other'), dict(options=plain['options'] | dict(recipe='other')),
                       dict(compiler=plain['compiler'] | {'version': '0.16'})):
            self.assertFalse(sw.compatible_inputs(fast | change, plain))
        self.assertFalse(sw.compatible_inputs(plain | dict(compiler_environment='other'), plain))
        gcc = plain | dict(compiler={'driver': 'gcc'})
        self.assertFalse(sw.compatible_inputs(gcc, plain))

    def test_objects_of_020_are_reused_under_the_reviewed_headers_only(self):
        contract, (headers, recipe) = next(iter(sw.REUSABLE_OBJECTS.items()))
        self.assertEqual(sw.module_build.source_hash(sw.OBJECT_HEADERS), headers)     # a header changed: the old objects are stale
        saved = {'inputs': dict(contract=contract, options=dict(recipe=recipe, target='win64'), chunk=sw.DEFAULT_CHUNK, hints=[1],
                                compiler=dict(driver='zig-cc', driver_sha256='z'), compiler_environment='old key', game='g')}
        with tempfile.TemporaryDirectory() as temp:
            cache = Path(temp) / 'Orbitals_build/objects-v1'
            cache.mkdir(parents=True)
            self.assertIsNone(sw.reusable_objects(saved, cache))        # the objects were deleted
            for i in range(500):
                (cache / f'{i}.o').touch()
            self.assertEqual(sw.reusable_objects(saved, cache), 'old key')
            for change in (dict(contract='other'), dict(options=dict(recipe='other')), dict(compiler=dict(driver='gcc')), dict(chunk=1)):
                self.assertIsNone(sw.reusable_objects({'inputs': saved['inputs'] | change}, cache))
            with patch.object(sw.module_build, 'source_hash', return_value='changed'):
                self.assertIsNone(sw.reusable_objects(saved, cache))
            with patch.object(sw.module_build, 'read_manifest', return_value=saved):
                self.assertEqual(sw.installed_objects(cache, True, 'g', {'driver_sha256': 'z'}), ('old key', [1]))
                for args in ((cache, True, 'other game', {'driver_sha256': 'z'}), (cache, False, 'g', {'driver_sha256': 'z'}),
                             (cache, True, 'g', {'driver_sha256': 'y'}), (None, True, 'g', {'driver_sha256': 'z'})):
                    self.assertEqual(sw.installed_objects(*args), (None, None))

    @unittest.skipUnless(sw.os.name == 'nt', 'Windows only')
    def test_the_faster_clang_uses_its_own_headers_or_is_left_out(self):
        with tempfile.TemporaryDirectory() as temp:
            clang = Path(temp) / 'clang-23.1.8/bin/clang.exe'
            clang.parent.mkdir(parents=True)
            zig = Path(temp) / 'zig-0/zig.exe'
            zig.parent.mkdir()
            zig.touch()
            clang.touch()                                       # damaged: it can't start
            self.assertIsNone(sw.fast_clang(str(zig)))
            with patch.object(sw, '_clang_works', return_value=True):
                command = sw.fast_clang_command([str(zig), '-O2', '-c', 'a.c'], str(zig))
            self.assertIn('--sysroot=' + str(clang.parent.parent), command)

    def wait_heads(self, *words):
        start = 0x8000000
        prog = SimpleNamespace(word=lambda a: words[(a - start) // 4],
                               decode=lambda a: (words[(a - start) // 4], sw.codegen.a64.emit_static(words[(a - start) // 4], a)))
        s = [start + 4 * i for i in range(len(words))]
        return [(a - start) // 4 for a in sorted(sw.codegen.wait_heads(prog, s, set(s)))]

    def test_wait_loops_read_memory_again(self):
        ldrb, ret = 0x39400269, 0xD65F03C0                      # ldrb w9,[x19]
        self.assertEqual(self.wait_heads(0xD503203F, ldrb, 0x3707FFC9, ret), [0])            # yield; ldrb; tbnz w9,#0 (#83)
        self.assertEqual(self.wait_heads(0x39410408, 0x7100051F, 0x54FFFFC1, ret), [0])      # ldrb w8,[x0,#65]; cmp w8,#1; b.ne
        self.assertEqual(self.wait_heads(0xF9400000, 0xB5FFFFE0, ret), [])                   # a list: ldr x0,[x0]; cbnz x0
        self.assertEqual(self.wait_heads(ldrb, 0x71000508, 0x54FFFFC1, ret), [])             # it counts: ldrb; subs w8,w8,#1; b.ne
        self.assertEqual(self.wait_heads(ldrb, 0x94000100, 0x3707FFC9, ret), [])             # a call in the loop
        self.assertEqual(self.wait_heads(0xB4000000, ret), [])                               # cbz x0 to itself: the game's own trap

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
