"""The compilation units keep their boundaries when functions come and go, so the object cache stays valid."""
import unittest

import switchrecomp


class Fn:
    def __init__(self, start, size):
        self.start = start
        self.addrs = range(start, start + 4 * size, 4)


def layout(starts, size=40):
    funcs = {a: Fn(a, size) for a in starts}
    return [[f.start for f in unit] for unit in switchrecomp.split_units(funcs, sorted(funcs), 2000)]


class UnitSplitTest(unittest.TestCase):
    def test_every_function_lands_in_one_unit_in_order(self):
        starts = [0x1000 + 0x100 * i for i in range(3000)]
        flat = [a for unit in layout(starts) for a in unit]
        self.assertEqual(flat, starts)

    def test_units_are_about_the_target_size(self):
        units = layout([0x1000 + 0x100 * i for i in range(3000)])
        sizes = [len(unit) * 40 for unit in units[:-1]]
        self.assertTrue(all(2000 <= s <= 4000 + 40 for s in sizes), sizes)

    def test_adding_a_function_only_changes_its_own_unit(self):
        starts = [0x1000 + 0x100 * i for i in range(3000)]
        before = layout(starts)
        after = layout(starts + [0x1000 + 0x100 * 1500 + 0x40])
        kept = [unit for unit in after if unit in before]
        self.assertGreaterEqual(len(kept), len(before) - 3)

    def test_removing_a_function_only_changes_its_own_unit(self):
        starts = [0x1000 + 0x100 * i for i in range(3000)]
        before = layout(starts)
        after = layout([a for a in starts if a != starts[700]])
        kept = [unit for unit in after if unit in before]
        self.assertGreaterEqual(len(kept), len(before) - 3)


if __name__ == "__main__":
    unittest.main()
