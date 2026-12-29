# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""The version numbers and notes of the automatic betas (tools/release/beta.py)."""
import importlib.util
import tempfile
import unittest
from pathlib import Path

from launcher import core

PATH = Path(__file__).resolve().parents[2] / "tools/release/beta.py"
spec = importlib.util.spec_from_file_location("orbitals_beta", PATH)
beta = importlib.util.module_from_spec(spec)
spec.loader.exec_module(beta)


class BetaTest(unittest.TestCase):
    def test_the_next_beta_follows_the_tags(self):
        tags = ["v0.1.7.5", "v0.2.0", "v0.2.1"]
        self.assertEqual(beta.next_beta("0.2.2\n", tags), "0.2.2-beta.1")
        tags += ["v0.2.2-beta.1", "v0.2.2-beta.9", "v0.2.2-beta.10"]
        self.assertEqual(beta.next_beta("0.2.2", tags), "0.2.2-beta.11")
        self.assertEqual(beta.next_beta("0.3.0", tags), "0.3.0-beta.1")
        self.assertEqual(beta.next_beta("0.2.3", tags + ["v0.2.2"]), "0.2.3-beta.1")
        self.assertTrue(core.RELEASE_TAG.fullmatch("v" + beta.next_beta("0.2.2", tags)))

    def test_the_owner_chooses_the_version(self):
        for out in ("v0.2.2", "v0.2.2.1", "v0.3.0"):   # already out: no beta until the file names the next version
            with self.assertRaisesRegex(SystemExit, f"{out} is already out"):
                beta.next_beta("0.2.2", ["v0.2.1", "v0.2.2-beta.1", out])
        for wrong in ("", "v0.2.3", "0.2.3-beta.1", "next"):
            with self.assertRaisesRegex(SystemExit, "must hold a version"):
                beta.next_beta(wrong, ["v0.2.1"])

    def test_stamp_and_notes(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            (root / "launcher").mkdir()
            (root / "launcher/__init__.py").write_text('# note\n\nVERSION = "0.2.1"\n', encoding="utf-8")
            beta.stamp(root, "0.2.2-beta.1")
            self.assertEqual((root / "VERSION").read_text(encoding="utf-8"), "0.2.2-beta.1\n")
            self.assertEqual((root / "launcher/__init__.py").read_text(encoding="utf-8"), '# note\n\nVERSION = "0.2.2-beta.1"\n')
        text = beta.notes("# Log\r\n\r\n## Unreleased\r\n\r\n- New é\r\n\r\n## v0.2.1\r\n\r\n- Old\r\n")
        self.assertIn("- New é", text)
        self.assertNotIn("Old", text)
        self.assertNotIn("Old", beta.notes("## v0.2.1\n- Old\n"))


if __name__ == "__main__":
    unittest.main()
