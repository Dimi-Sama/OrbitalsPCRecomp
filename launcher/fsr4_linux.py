"""FSR 4.1.2 for Linux, made on the player's PC (docs/UPSCALING_AND_FRAME_GENERATION.md).

AMD ships FSR 4 only as a Windows DLL. fsr4up-vk (MIT, tools/fsr4up-vk, by auz466) is a native Linux Vulkan implementation of it that takes AMD's
shaders and network data out of AMD's own DLL at build time: nothing of AMD's is shipped here. So this module downloads that DLL from AMD's repository
(the pinned file of launcher/upscalers.py, checked by SHA-256), has tools/fsr4up-vk/tools/setup.py read the shaders out of it, and compiles the library
with the Zig C++ compiler the launcher already uses for the game code. The result, amd_fidelityfx_upscaler_vk.so (about 72 MB), goes beside the game,
where the runtime looks for it. A failure only leaves FSR temporal on Linux without it.
"""
import hashlib
import logging
import os
import shutil
import subprocess
import sys
from pathlib import Path

from . import upscalers

LOG = logging.getLogger("liftoff.fsr4")
REPO = Path(__file__).resolve().parent.parent
SOURCE = REPO / "tools/fsr4up-vk"
VULKAN_HEADERS = REPO / "runtime/edenvk/deps/vulkan-headers/include"
OUTPUT = "amd_fidelityfx_upscaler_vk.so"
DLL = "amd_fidelityfx_upscaler_vk.dll"
TARGET = "x86_64-linux-gnu.2.28"
CXXFLAGS = ("-std=c++20", "-O2", "-fPIC", "-fvisibility=hidden", "-ffp-contract=off", "-w", "-DNDEBUG")   # (the constants are computed on the CPU as AMD's: no fused multiply-adds)


class BuildError(Exception):
    pass


def _tree_hash():
    digest = hashlib.sha256()
    for path in sorted(p for p in SOURCE.rglob("*") if p.is_file()):
        digest.update(str(path.relative_to(SOURCE)).encode())
        digest.update(path.read_bytes())
    return digest.hexdigest()


def _run(command, step, cwd=None):
    result = subprocess.run([str(part) for part in command], cwd=cwd, capture_output=True, text=True, errors="replace")
    if result.returncode:
        raise BuildError(f"{step} failed: {(result.stderr or result.stdout).strip()[-1500:]}")


def wanted(game_root):
    """True when this PC is Linux and the library is not beside the game yet (or was made from other sources)."""
    return not sys.platform.startswith("win") and not _current(Path(game_root))


def _current(game_root):
    stamp = game_root / (OUTPUT + ".stamp")
    return (game_root / OUTPUT).is_file() and stamp.is_file() and stamp.read_text().strip() == _tree_hash()


def build(game_root, zig, work, progress=None, *, opener=None, force=False):
    """Make amd_fidelityfx_upscaler_vk.so in `game_root` with the Zig compiler `zig`, keeping its intermediate files in `work`. Returns True if it was made."""
    game_root, work = Path(game_root), Path(work)
    say = progress or (lambda text: None)
    if not (SOURCE / "src/fsr4up.cpp").is_file():
        raise BuildError("the fsr4up-vk sources are not in this kit")
    if not force and _current(game_root):
        return False
    if not zig or not Path(zig).exists():
        raise BuildError("the Zig compiler is not available")
    entry = next(item for item in upscalers.AMD_FILES if item[0] == DLL)
    work.mkdir(parents=True, exist_ok=True)
    dll = work / DLL
    if not upscalers._present(dll, entry[1], entry[2]):
        say(f"Downloading AMD's {DLL} (36 MB)")
        try:
            upscalers._download(upscalers.AMD_URL + DLL, dll, entry[1], entry[2], opener)
        except (OSError, upscalers.FetchError) as error:
            raise BuildError(f"AMD's {DLL} could not be downloaded: {error}") from error
    gen = work / "gen"
    shutil.rmtree(gen, ignore_errors=True)
    say("Reading AMD's shaders out of its DLL")
    _run([sys.executable, "-I", SOURCE / "tools/setup.py", "--dll", dll, "--out", gen], "reading AMD's DLL")
    include = ["-I", SOURCE / "third_party/amd-fidelityfx-api", "-I", gen]
    if VULKAN_HEADERS.is_dir():
        include += ["-isystem", VULKAN_HEADERS]
    say("Building FSR 4 for Linux (about a minute)")
    code, assets = work / "fsr4up.o", work / "assets.o"
    _run([zig, "c++", "-target", TARGET, *CXXFLAGS, *include, "-c", SOURCE / "src/fsr4up.cpp", "-o", code], "compiling fsr4up.cpp")
    _run([zig, "cc", "-target", TARGET, "-c", SOURCE / "src/assets.S", f"-Wa,-I,{gen}", "-o", assets], "packing AMD's data")
    library = work / OUTPUT
    _run([zig, "c++", "-target", TARGET, "-shared", code, assets, "-o", library, "-lm", "-ldl"], "linking")
    partial = game_root / (OUTPUT + ".part")
    shutil.copy2(library, partial)
    os.replace(partial, game_root / OUTPUT)
    (game_root / (OUTPUT + ".stamp")).write_text(_tree_hash() + "\n")
    LOG.info("event=fsr4_linux_built")
    return True
