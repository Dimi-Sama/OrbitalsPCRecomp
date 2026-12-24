"""switchrecomp.discover_entries: function starts the analysis did not reach, from the executable's own marks."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import switchrecomp  # noqa: E402

PACIASP, BTI_C, NOP, RET, ADD = 0xd503233f, 0xd503245f, 0xd503201f, 0xd65f03c0, 0x91000400


def module(words, base=0x8000000):
    image = struct.pack("<%dI" % len(words), *words)
    return SimpleNamespace(name="main", base=base, text=(0, len(image)), image=image, build_id=b"\x12" * 32)


def program(*spans):
    return SimpleNamespace(funcs={s: SimpleNamespace(start=s, addrs=list(range(s, e + 1, 4))) for s, e in spans})


class DiscoveryTest(unittest.TestCase):
    def test_marks_and_starts_after_known_code(self):
        words = [ADD, RET,                 # 0x00 known function
                 NOP, 0,                   # padding
                 ADD, ADD, RET,            # 0x10 start of uncovered code after a known end and padding
                 PACIASP, ADD, RET,        # 0x1c a signed function start inside uncovered code
                 BTI_C, RET,               # 0x28 a branch target
                 ADD, RET]                 # 0x30 known function
        b = 0x8000000
        found = switchrecomp.discover_entries(program((b, b + 4), (b + 0x30, b + 0x34)), [module(words)])
        self.assertEqual(found, [b + 0x10, b + 0x1c, b + 0x28])

    def test_marks_inside_known_functions_are_not_new(self):
        words = [PACIASP, ADD, BTI_C, RET]
        self.assertEqual(switchrecomp.discover_entries(program((0x8000000, 0x800000c)), [module(words)]), [])

    def test_linear_scan_matches_last_start_in_unsorted_modules(self):
        b = 0x8000000
        first = module([ADD, ADD, NOP, ADD, PACIASP], b)
        first._words = [ADD, ADD, NOP, ADD, PACIASP]
        second = module([ADD, RET, BTI_C], b + 0x100)
        prog = program((b, b + 16), (b + 4, b + 4), (b + 0x100, b + 0x104))
        self.assertEqual(switchrecomp.discover_entries(prog, [second, first]),
                         [b + 12, b + 16, b + 0x108])

    def test_cold_restart_matches_fresh_program_hint_order(self):
        prog = switchrecomp.DiscoveryProgram.__new__(switchrecomp.DiscoveryProgram)
        prog.funcs = {1: 'old'}
        prog.extra_entries = {2}
        prog.hints = set(range(11, 8000, 60))
        prog.cf = {12: 'decoded'}
        hints = sorted(prog.hints | set(range(3, 8000, 4)))
        prog.restart(hints)
        self.assertEqual(list(prog.hints), list(set(hints)))
        self.assertFalse(prog.discovering)
        self.assertFalse(prog.funcs or prog.extra_entries)
        self.assertEqual(prog.cf, {12: 'decoded'})

    def test_release_keeps_emission_inputs(self):
        mod = SimpleNamespace(_st=bytearray(3), _words=[ADD, RET])
        f = SimpleNamespace(aset={0, 4}, addrs=[0, 4], leaders={0})
        prog = SimpleNamespace(cf={4: RET}, funcs={0: f}, mods=[mod])
        switchrecomp.release_analysis_tables(prog)
        self.assertFalse(prog.cf)
        self.assertIsNone(f.aset)
        self.assertFalse(hasattr(mod, "_st"))
        self.assertEqual((mod._words, f.addrs, f.leaders), ([ADD, RET], [0, 4], {0}))

    def test_the_high_layout_keeps_the_usual_addresses_in_files(self):
        low, high = switchrecomp.LOW_CODE, switchrecomp.HIGH_CODE
        words = [ADD, RET, NOP, ADD, RET, PACIASP, RET]
        seen = []

        class Program:
            def __init__(self, mods, hints):
                seen.append(sorted(hints))
                self.funcs = {}

            def analyze(self, say):
                base = switchrecomp.nxloader.CODE_BASE
                self.funcs = program((base, base + 4)).funcs

            def restart(self, hints):
                seen.append(sorted(hints))

        results = []
        for base in (low, high):
            with (tempfile.TemporaryDirectory() as tmp, patch.object(switchrecomp.nxloader, "CODE_BASE", base),
                  patch.object(switchrecomp, "DiscoveryProgram", Program), patch.object(switchrecomp, "bundled_hints", return_value=[])):
                path = Path(tmp) / "Orbitals.discovered"
                hints, _ = switchrecomp.prepare_analysis([low + 4], [module(words, base)], str(path), lambda text: None)
                results.append((hints, path.read_text()))
                self.assertEqual(seen[-2:], [[base + 4], [h - low + base for h in hints]])
                self.assertEqual(switchrecomp.generation_environment(), {} if base == low else {"code_base": high})
        self.assertEqual(results[0], results[1])
        self.assertEqual(results[0][0], [low + 4, low + 12, low + 20])

    def test_a_module_of_the_high_layout_serves_every_pc(self):
        usual = {"compiler": {"driver": "gcc"}, "hints": [1]}
        high = usual | {"code_base": switchrecomp.HIGH_CODE}
        self.assertTrue(switchrecomp.compatible_inputs(high, usual))
        self.assertTrue(switchrecomp.compatible_inputs(high, high))
        self.assertFalse(switchrecomp.compatible_inputs(usual, high))
        self.assertFalse(switchrecomp.compatible_inputs(high | {"hints": []}, usual))

    def test_the_cache_belongs_to_one_executable(self):
        mods = [module([RET])]
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "Orbitals.discovered")
            key = switchrecomp.discovery_key(mods)
            switchrecomp.write_discovered(path, key, [0x8000010, 0x8000020])
            self.assertEqual(switchrecomp.read_discovered(path, key), [0x8000010, 0x8000020])
            other = [module([RET])]
            other[0].build_id = b"\x34" * 32
            self.assertIsNone(switchrecomp.read_discovered(path, switchrecomp.discovery_key(other)))


if __name__ == "__main__":
    unittest.main()
