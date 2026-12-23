# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""An update in the kit's own folder: only the kit's files change, and a cut at any step gives the old version back."""
import hashlib
import io
import json
import os
import shutil
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

from launcher import core, kit_update
from launcher.tests.test_update import FakeResponse

OLD = {"VERSION": "1.0\n", "launcher/__init__.py": "", "launcher/__main__.py": "print('old')\n", "launcher/gone/page.py": "old = 1\n",
       "bin/runtime.exe": "old runtime", "same.txt": "same", "README.md": "old readme", "portable.txt": "portable"}
NEW = {"VERSION": "1.1\n", "launcher/__init__.py": "", "launcher/__main__.py": "print('new')\n", "launcher/fresh.py": "new = 1\n",
       "bin/runtime.exe": "new runtime", "same.txt": "same", "README.md": "new readme", "portable.txt": "portable"}
PLAYER = {"games/Orbitals/save/slot0.sav": "progress", "portable-data/launcher.json": "{}", "my notes.txt": "mine", "python/python.exe": "tool"}


def kit(root, files):
    for name, text in files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode())
    names = {name: hashlib.sha256(text.encode()).hexdigest() for name, text in files.items()}
    (root / kit_update.LIST).write_text(json.dumps({"files": names}), encoding="utf-8")


def tree(root):
    return {path.relative_to(root).as_posix(): path.read_bytes().decode() for path in root.rglob("*") if path.is_file()
            and path.name not in (kit_update.LIST, kit_update.WORK + ".lock") and kit_update.WORK not in path.parts}


class Cut(BaseException):
    """The power goes: nothing of the update's own error handling runs."""


class KitUpdateTest(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="orbitals-kit-")).resolve()
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        self.start()

    def start(self):
        shutil.rmtree(self.root)
        self.root.mkdir()
        kit(self.root, OLD)
        for name, text in PLAYER.items():
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(text.encode())
        kit(self.root / kit_update.WORK / "new", NEW)

    def test_only_the_kits_files_change(self):
        self.assertTrue(kit_update.supported(self.root))
        self.assertTrue(kit_update.ready(self.root, "1.1"))
        cache = self.root / "launcher/__pycache__"
        cache.mkdir()
        (cache / "__main__.cpython-314.pyc").write_bytes(b"old bytecode")
        self.assertEqual(kit_update.apply(self.root), "1.1")
        self.assertEqual(tree(self.root), NEW | PLAYER)
        self.assertFalse((self.root / "launcher/gone").exists())
        self.assertFalse((self.root / kit_update.WORK).exists())
        self.assertEqual(kit_update.listed(self.root)["VERSION"], hashlib.sha256(b"1.1\n").hexdigest())

    def test_the_players_changes_are_kept(self):
        (self.root / "README.md").write_text("my readme")
        (self.root / "launcher/gone/page.py").write_text("my page")
        (self.root / "portable.txt").unlink()                     # left portable mode: it must not come back
        (self.root / "launcher/fresh.py").write_text("my file")   # a new name of the kit that the player already used
        kit_update.apply(self.root)
        now = tree(self.root)
        self.assertNotIn("portable.txt", now)
        self.assertEqual(now["launcher/gone/page.py"], "my page")
        self.assertEqual((now["README.md"], now["launcher/fresh.py"]), ("new readme", "new = 1\n"))
        self.assertEqual((now["kept-files/1.0/README.md"], now["kept-files/1.0/launcher/fresh.py"]), ("my readme", "my file"))

    def test_a_cut_at_any_step_gives_the_old_version_back(self):
        steps = 0
        for name in ("save", "put", "write_plan"):
            real, cut = getattr(kit_update, name), 0
            while True:
                for after in (False, True):
                    self.start()
                    count = 0

                    def step(*args, **options):
                        nonlocal count
                        count += 1
                        if count == cut + 1 and not after:
                            raise Cut
                        real(*args, **options)
                        if count == cut + 1:
                            raise Cut
                    finished = False
                    with patch.object(kit_update, name, step):
                        try:
                            kit_update.apply(self.root)
                            finished = True
                        except Cut:
                            pass
                    if finished:
                        break
                    steps += 1
                    # every file of the old or new launcher is there: Liftoff can start and undo
                    self.assertTrue((self.root / "launcher/__main__.py").is_file())
                    done = (kit_update.read_plan(self.root / kit_update.WORK) or {}).get("state") == "done"
                    kit_update.recover(self.root)
                    self.assertEqual(tree(self.root), (NEW if done else OLD) | PLAYER, (name, cut, after))
                    self.assertFalse(kit_update.recover(self.root))
                if finished:
                    break
                cut += 1
        self.assertGreater(steps, 25)

    def test_a_cut_during_the_recovery_is_recovered_too(self):
        def cut_launch(root):
            raise Cut
        with patch.object(kit_update, "starts", cut_launch), self.assertRaises(Cut):
            kit_update.apply(self.root)
        real, count = kit_update.put, 0

        def step(*args):
            nonlocal count
            count += 1
            if count == 3:
                raise Cut
            real(*args)
        with patch.object(kit_update, "put", step), self.assertRaises(Cut):
            kit_update.recover(self.root)
        self.assertTrue(kit_update.recover(self.root))
        self.assertEqual(tree(self.root), OLD | PLAYER)

    def test_a_version_that_does_not_start_is_undone(self):
        for body in ("import nothing_like_this\n", "raise SystemExit(3)\n"):
            self.start()
            kit(self.root / kit_update.WORK / "new", NEW | {"launcher/__main__.py": body})
            with self.assertRaisesRegex(kit_update.KitUpdateError, "version 1.0 was put back"):
                kit_update.apply(self.root)
            self.assertEqual(tree(self.root), OLD | PLAYER)

    def test_a_disk_error_is_undone(self):
        real, count = kit_update.put, 0

        def full(*args):
            nonlocal count
            count += 1
            if count == 4:
                raise OSError(28, "No space left on device")
            real(*args)
        with patch.object(kit_update, "put", full), self.assertRaisesRegex(kit_update.KitUpdateError, "was put back"):
            kit_update.apply(self.root)
        self.assertEqual(tree(self.root), OLD | PLAYER)

    def test_a_damaged_download_changes_nothing(self):
        (self.root / kit_update.WORK / "new/bin/runtime.exe").unlink()
        self.assertFalse(kit_update.ready(self.root, "1.1"))
        with self.assertRaisesRegex(kit_update.KitUpdateError, "Nothing was changed"):
            kit_update.apply(self.root)
        self.assertEqual(tree(self.root), OLD | PLAYER)

    @unittest.skipUnless(os.name == "nt", "Windows locks a program in use")
    def test_a_program_in_use_is_replaced(self):
        runtime = self.root / "bin/runtime.exe"
        shutil.copy2(Path(os.environ["SystemRoot"]) / "System32/ping.exe", runtime)
        with subprocess.Popen([str(runtime), "-n", "60", "127.0.0.1"], stdout=subprocess.DEVNULL) as process:
            try:
                kit_update.apply(self.root)
                self.assertEqual(runtime.read_bytes(), b"new runtime")
                self.assertIsNone(process.poll())
            finally:
                process.kill()
        kit_update.recover(self.root)
        self.assertFalse((self.root / kit_update.WORK).exists())

    @unittest.skipUnless(os.name == "nt", "junctions")
    def test_a_linked_folder_is_not_followed(self):
        outside = self.root / "games/elsewhere"
        shutil.move(self.root / "bin", outside)
        core.link_directory(self.root / "bin", outside)
        with self.assertRaisesRegex(kit_update.KitUpdateError, "is a link"):
            kit_update.apply(self.root)
        self.assertEqual((outside / "runtime.exe").read_bytes(), b"old runtime")

    def test_lists_with_unsafe_names_are_refused(self):
        for name in ("../evil", "/evil", "C:/evil", "a\\b", "games/Orbitals/save", "Portable-Data/x", "a/../b", ""):
            files = dict.fromkeys([*OLD, name], "0" * 64)
            (self.root / kit_update.LIST).write_text(json.dumps({"files": files}), encoding="utf-8")
            self.assertIsNone(kit_update.listed(self.root), name)

    def test_a_source_checkout_is_never_updated_in_place(self):
        (self.root / ".git").write_text("gitdir: elsewhere")
        self.assertFalse(kit_update.supported(self.root))

    def test_only_one_update_at_a_time(self):
        with kit_update.locked(self.root), self.assertRaisesRegex(kit_update.KitUpdateError, "Another Liftoff"):
            kit_update.apply(self.root)

    def test_download_waits_in_the_kit_and_is_reused(self):
        kit_update.forget(self.root)
        data = io.BytesIO()
        names = {name: hashlib.sha256(text.encode()).hexdigest() for name, text in NEW.items()}
        with zipfile.ZipFile(data, "w") as z:
            for name, text in (NEW | {kit_update.LIST: json.dumps({"files": names})}).items():
                z.writestr("OrbitalsPCRecomp-1.1/" + name, text)
        archive = core.kit_archive("1.1")
        files = {archive: data.getvalue(), "SHA256SUMS.txt": f"{hashlib.sha256(data.getvalue()).hexdigest()}  {archive}\n".encode()}
        info = {"latest": "v1.1", "assets": {name: "https://github.com/o/r/" + name for name in files}}
        opener = lambda request, timeout=0: FakeResponse(files[request.full_url.rsplit("/", 1)[1]])
        with patch.object(core, "REPO", self.root), patch.object(core, "unpack_kit", lambda a, d, n: zipfile.ZipFile(a).extractall(d)):
            new = core.download_update(info, opener=opener)
            self.assertEqual(new, self.root / kit_update.WORK / "new")
            self.assertEqual(core.download_update(info, opener=None), new)
        self.assertEqual(tree(self.root), OLD | PLAYER)
        kit_update.apply(self.root)
        self.assertEqual(tree(self.root), NEW | PLAYER)


if __name__ == "__main__":
    unittest.main()
