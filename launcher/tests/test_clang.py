"""Clang (zig cc) as the optional game-code compiler: the driver, the setup switch and a module's compiler kept on recompilation."""
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
import switchrecomp  # noqa: E402
from launcher import code_update, core  # noqa: E402


class ClangTest(unittest.TestCase):
    def test_zig_runs_as_cc_for_the_host(self):
        self.assertEqual(switchrecomp.cc_cmd(["C:/t/zig.exe", "-O2", "-c", "a.c"])[:4], ["C:/t/zig.exe", "cc", "-target", switchrecomp.ZIG_TARGET])
        self.assertEqual(switchrecomp.cc_cmd(["gcc", "-O2"]), ["gcc", "-O2"])
        env = switchrecomp.cc_env("C:/t/zig.exe")
        self.assertIn("ZIG_GLOBAL_CACHE_DIR", env)
        self.assertNotIn("ZIG_GLOBAL_CACHE_DIR", switchrecomp.cc_env("C:/t/x86_64-w64-mingw32-gcc.exe"))

    def test_a_clang_module_is_recognized(self):
        clang = {"inputs": {"compiler": {"driver": "zig-cc", "version": "clang version 20"}}}
        gcc = {"inputs": {"compiler": {"version": "gcc 16"}}}
        self.assertTrue(code_update.module_clang(clang))   # Windows and Linux: the driver is what counts
        self.assertFalse(code_update.module_clang(gcc))
        self.assertFalse(code_update.module_clang(None))

    def test_linux_clang_needs_no_gcc(self):
        have = {"bash": "/bin/bash", "dotnet": "/usr/bin/dotnet", "spirv-val": "/usr/bin/spirv-val", "spirv-opt": "/usr/bin/spirv-opt"}
        runtimes = mock.Mock(returncode=0, stdout="Microsoft.NETCore.App 10.0.0 [/usr/share/dotnet]" + chr(10))
        with mock.patch.object(core.shutil, "which", side_effect=have.get), mock.patch.object(core.subprocess, "run", return_value=runtimes),                 tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(core.LauncherError):   # GCC is still required without Clang
                core.linux_install_command(Path(tmp), Path(tmp))
            command = core.linux_install_command(Path(tmp), Path(tmp), clang=True)
        self.assertEqual(command[0], "/bin/bash")

    @unittest.skipUnless(core.WINDOWS, "the Windows setup script")
    def test_setup_gets_the_switch_only_when_asked(self):
        seen = []

        def fake(command, **kw):
            seen.append("-Clang" in command)
            raise OSError("stop")
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(core.subprocess, "Popen", side_effect=fake), \
                mock.patch.object(core, "source_lacks", return_value=()), mock.patch.object(core, "check_game_version"), \
                mock.patch.object(core, "install_jobs", return_value=4):
            for clang in (False, True):
                with self.assertRaises(OSError):
                    core.install_from_files(tmp, Path(tmp) / "games", clang=clang)
        self.assertEqual(seen, [False, True])

    def test_linux_setup_passes_the_choice_to_the_build_script(self):
        command = ["bash", "build-orbitals-linux.sh", "data", "games", "4"]
        with (tempfile.TemporaryDirectory() as tmp, mock.patch.object(core, "WINDOWS", False),
              mock.patch.object(core.sys, "platform", "linux"), mock.patch.dict("os.environ", {"ORBITALS_CLANG": "1"}),
              mock.patch.object(core, "linux_install_command", return_value=command) as make_command,
              mock.patch.object(core, "source_lacks", return_value=()), mock.patch.object(core, "check_game_version"),
              mock.patch.object(core.subprocess, "Popen", side_effect=OSError("stop")) as spawn):
            for clang in (False, True):
                with self.subTest(clang=clang), self.assertRaises(OSError):
                    core.install_from_files(tmp, Path(tmp) / "games", clang=clang)
                self.assertEqual(make_command.call_args.kwargs["clang"], clang)
                self.assertEqual(spawn.call_args.kwargs["env"].get("ORBITALS_CLANG"), "1" if clang else None)


if __name__ == "__main__":
    unittest.main()
