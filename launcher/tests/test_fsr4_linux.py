"""FSR 4 for Linux made on the player's PC, and the offer to get the upscaler files (launcher/fsr4_linux.py, core.upscaler_files_missing)."""
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from launcher import core, fsr4_linux


class Fsr4LinuxTests(unittest.TestCase):
    def test_the_sources_and_the_pinned_dll_are_in_the_kit(self):
        for name in ("src/fsr4up.cpp", "src/assets.S", "tools/setup.py", "tools/carve.py", "tools/reflect.py", "data/model.json", "LICENSE"):
            self.assertTrue((fsr4_linux.SOURCE / name).is_file(), name)
        self.assertTrue(any(item[0] == fsr4_linux.DLL for item in fsr4_linux.upscalers.AMD_FILES))

    def test_no_compiler_is_an_error_not_a_crash(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaises(fsr4_linux.BuildError):
                fsr4_linux.build(folder, None, Path(folder) / "work")

    def test_a_library_made_from_these_sources_counts_as_current(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            self.assertFalse(fsr4_linux._current(root))
            (root / fsr4_linux.OUTPUT).write_bytes(b"x")
            (root / (fsr4_linux.OUTPUT + ".stamp")).write_text("other sources\n")
            self.assertFalse(fsr4_linux._current(root))
            (root / (fsr4_linux.OUTPUT + ".stamp")).write_text(fsr4_linux._tree_hash() + "\n")
            self.assertTrue(fsr4_linux._current(root))
            self.assertFalse(fsr4_linux.build(root, None, root / "work"))   # nothing to do: no compiler needed

    def test_files_missing_follows_the_opt_out(self):
        with tempfile.TemporaryDirectory() as folder, mock.patch.dict(os.environ, {"LIFTOFF_NO_UPSCALER_FILES": "1"}):
            self.assertFalse(core.upscaler_files_missing(folder))
        with tempfile.TemporaryDirectory() as folder, mock.patch.dict(os.environ, {"LIFTOFF_NO_UPSCALER_FILES": ""}):
            self.assertTrue(core.upscaler_files_missing(folder))   # an empty game folder lacks them all


if __name__ == "__main__":
    unittest.main()
