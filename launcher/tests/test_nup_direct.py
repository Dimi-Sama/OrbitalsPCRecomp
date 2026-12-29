# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""Playing from the NUP: the list the runtime reads, the change in both directions and what is refused. Fixtures hold only test bytes."""

import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from launcher import core, nup_direct, page_files, ui
from launcher.tests.test_launcher import build_fixture
from launcher.tests.test_nup import archive_bytes, zstd
from launcher.tests.test_ui import LauncherWindow

LARGE = ("Orbitals/Content/Paks/Orbitals-Switch2.ucas", "Orbitals/Content/Movies/film.bk2")


def fixture(root):
    """A game with two large files, extracted, and the NUP that holds all of it."""
    data = build_fixture(root / "game")
    (data / "romfs/Orbitals/Content/Movies").mkdir()
    for number, name in enumerate(LARGE):
        (data / "romfs" / name).write_bytes(bytes(range(256)) * (300 + number))
    with (root / "game" / core.EXE).open("ab") as exe:
        exe.write(b"dev unknown " + nup_direct.MARK.encode())
    files = {path.relative_to(data).parts: path.read_bytes() for path in data.rglob("*") if path.is_file()}
    archive = root / "Orbitals.nup"
    archive.write_bytes(archive_bytes(files))
    return core.installation(root / "game"), archive, files


class NupDirectTest(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory()
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name).resolve()
        small = patch.object(nup_direct, "LEAST", 50_000)
        small.start()
        self.addCleanup(small.stop)
        self.game, self.archive, self.files = fixture(self.root)

    def change(self, **options):
        return nup_direct.leave_in_archive(self.game, self.archive, lambda *_: None, **options)

    def content(self, name):
        direct = nup_direct.read(self.game.romfs)
        offset, size = direct.files[name]
        return direct.archive.read_bytes()[offset:offset + size]

    def test_large_files_leave_the_disk_and_come_back(self):
        size = sum((self.game.romfs / name).stat().st_size for name in LARGE)
        self.assertEqual(self.change(), size)
        for name in LARGE:
            self.assertFalse((self.game.romfs / name).exists())
            self.assertEqual(self.content(name), self.files[("romfs", *name.split("/"))])
        game = core.installation(self.game.root)
        core.check_nup_files(game)
        nup_direct.extract_all(game, lambda *_: None)
        self.assertFalse((game.romfs / nup_direct.NAME).exists())
        for name in LARGE:
            self.assertEqual((game.romfs / name).read_bytes(), self.files[("romfs", *name.split("/"))])

    def test_a_damaged_archive_or_another_version_removes_nothing(self):
        blob = self.archive.read_bytes()
        offset = nup_direct.survey(self.archive)[0].files[LARGE[0]][0]
        self.archive.write_bytes(blob[:offset] + b"X" + blob[offset + 1:])
        with self.assertRaisesRegex(nup_direct.DirectError, "damaged"):
            self.change()
        self.archive.write_bytes(archive_bytes(self.files | {("exefs", "sdk"): b"another"}))
        with self.assertRaisesRegex(nup_direct.DirectError, "another version"):
            self.change()
        self.assertTrue(all((self.game.romfs / name).is_file() for name in LARGE))
        self.assertIsNone(nup_direct.read(self.game.romfs))

    def test_refuses_an_old_runtime_a_linked_folder_and_an_archive_in_the_game(self):
        inside = self.game.root / "Orbitals.nup"
        inside.write_bytes(self.archive.read_bytes())
        with self.assertRaisesRegex(nup_direct.DirectError, "out of the game's folder"):
            nup_direct.leave_in_archive(self.game, inside, lambda *_: None)
        self.game.exe.write_bytes(b"MZ\0\0" if core.WINDOWS else b"\x7fELF")
        with self.assertRaisesRegex(nup_direct.DirectError, "Update the game"):
            self.change()
        with patch.object(nup_direct, "own_romfs", return_value=None), self.assertRaisesRegex(nup_direct.DirectError, "folder of yours"):
            self.change()

    def test_a_moved_archive_is_said_and_can_be_found_again(self):
        self.change()
        moved = self.archive.rename(self.root / "elsewhere.nup")
        with self.assertRaisesRegex(core.LauncherError, "not there any more"):
            core.check_nup_files(self.game)
        other = self.root / "other.nup"
        other.write_bytes(archive_bytes(self.files | {("romfs", "more"): b"more"}))
        with self.assertRaisesRegex(nup_direct.DirectError, "not the NUP"):
            nup_direct.relocate(self.game.romfs, other)
        nup_direct.relocate(self.game.romfs, moved)
        core.check_nup_files(self.game)
        self.game.exe.write_bytes(b"MZ\0\0")
        with self.assertRaisesRegex(core.LauncherError, "cannot read its data"):
            core.check_nup_files(self.game)

    def test_a_stop_changes_nothing_and_an_extraction_can_go_on(self):
        def stop():
            raise core.LauncherError("stop")

        with self.assertRaises(core.LauncherError):
            self.change(check_stop=stop)
        self.assertTrue((self.game.romfs / LARGE[0]).is_file())
        self.change()
        with self.assertRaises(core.LauncherError):
            nup_direct.extract_all(self.game, lambda *_: None, stop)
        self.assertEqual([path for path in self.game.romfs.rglob("*.partial")], [])
        core.check_nup_files(self.game)

    def test_setup_leaves_the_large_files_in_the_archive(self):
        for direct in (False, True):
            target = self.root / f"data{direct}"
            core.extract_install_data(self.archive, target, self.root, lambda _: None, direct=direct)
            self.assertEqual([(target / "romfs" / name).is_file() for name in LARGE], [not direct] * 2)
            self.assertEqual(sorted(nup_direct.lacking(target / "romfs")), sorted(LARGE) if direct else [])
            self.assertTrue((target / "exefs/main").is_file())

    @unittest.skipIf(zstd is None, "Zstandard is not installed")
    def test_a_compressed_file_is_not_read_in_place(self):
        name = ("romfs", *LARGE[0].split("/"))
        self.archive.write_bytes(archive_bytes(self.files, compressed={name: zstd.compress(self.files[name])}))
        self.assertEqual(list(nup_direct.survey(self.archive)[0].files), [LARGE[1]])

    def test_a_damaged_list_is_refused(self):
        (self.game.romfs / nup_direct.NAME).write_text(nup_direct.MARK + "\nfile 1 2 ../x\n", encoding="utf-8")
        with self.assertRaisesRegex(nup_direct.DirectError, "damaged"):
            nup_direct.read(self.game.romfs)

    def test_the_speed_is_measured_on_the_drive(self):
        speed = nup_direct.measure(nup_direct.survey(self.archive)[0], seconds=0.1)
        self.assertGreater(min(speed.steady, speed.loading, speed.slow), 0)
        self.assertTrue(nup_direct.Speed(100, 50, 10).good)
        self.assertFalse(nup_direct.Speed(20, 15, 10).good)

    def test_the_shader_preparation_finds_the_container(self):
        with patch.object(sys, "path", [str(core.REPO / "tools/nxshader"), *sys.path]):
            import nxs_iostore
            import nxs_prepare
        self.change()
        found = {name: (Path(file), within) for name, _, file, within in nxs_prepare.containers(str(self.game.romfs))}
        self.assertEqual(found["Orbitals-Switch2"], (self.archive, nup_direct.read(self.game.romfs).files[LARGE[0]]))
        self.assertIsNone(found["global"][1])
        offset, _ = found["Orbitals-Switch2"][1]
        with self.archive.open("rb") as stream:
            inside = nxs_iostore.Within(stream, offset)
            inside.seek(16)
            self.assertEqual(inside.read(8), self.files[("romfs", *LARGE[0].split("/"))][16:24])


class NupDirectWindowTest(LauncherWindow):
    def prepare(self):
        small = patch.object(nup_direct, "LEAST", 50_000)
        small.start()
        self.addCleanup(small.stop)
        _, archive, _ = fixture(self.root)
        with patch.object(ui.Launcher, "old_game", return_value=None):
            app = self.window()
        for target, name, value in ((app, "old_game", None), (nup_direct, "measure", nup_direct.Speed(500, 200, 1))):
            p = patch.object(target, name, return_value=value)
            p.start()
            self.addCleanup(p.stop)
        app.set_source(archive, from_nup=True)
        app.profiles.update(shader_prep_declined=True)
        app.refresh()
        return app, archive

    def test_the_offer_the_change_and_the_way_back(self):
        app, _ = self.prepare()
        self.assertIn("GiB less", app.card().title)
        with patch.object(ui.dialogs, "choose", return_value=0) as ask:
            app.use_nup()
            self.until(lambda: app.job is None and nup_direct.lacking(app.game.romfs))
        self.assertIn("fast enough", ask.call_args.args[1])
        self.assertIsNone(app.card())
        app.show("Files")
        self.spin(0.05)
        app.extract_from_nup()
        self.until(lambda: app.job is None)
        self.assertEqual(nup_direct.lacking(app.game.romfs), [])

    def test_a_slow_drive_recommends_to_extract(self):
        app, _ = self.prepare()
        with (patch.object(nup_direct, "measure", return_value=nup_direct.Speed(20, 8, 90)),
              patch.object(nup_direct, "same_drive", return_value=False), patch.object(ui.dialogs, "choose", return_value=0) as ask):
            app.use_nup()
            self.until(lambda: app.job is None)
        self.assertIn("recommend extracting", ask.call_args.args[2])
        self.assertEqual(nup_direct.lacking(app.game.romfs), [])
        with (patch.object(nup_direct, "measure", return_value=nup_direct.Speed(20, 8, 90)),
              patch.object(ui.dialogs, "choose", return_value=1) as ask):
            app.use_nup()
            self.until(lambda: app.job is None)
        self.assertIn("does not help", ask.call_args.args[2])   # the NUP and the game are on one drive here
        app.skip_nup()
        self.assertIsNone(app.card())

    def test_a_first_setup_tests_the_nup_and_reads_from_it(self):
        app, archive = self.prepare()
        app.install_target = self.root / "New"
        app.setup_open = True
        app.show("Files")
        app.install_direct.set(True)
        with (patch.object(ui.dialogs, "choose", return_value=0), patch.object(ui, "stage_install", return_value=app.game) as setup):
            app.start_install()
            self.until(lambda: setup.called and app.job is None)
        self.assertTrue(setup.call_args.kwargs["direct"])
        self.assertEqual(page_files.nup_reading(archive)[0].archive, archive.resolve())


if __name__ == "__main__":
    unittest.main()
