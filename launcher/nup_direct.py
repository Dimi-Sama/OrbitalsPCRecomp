# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""Play from the NUP: the game's large files stay in the player's archive instead of being on the disk twice.

A NUP can hold a file as it is, without compression. Such a file can be read in place. romfs/.nup-files names the archive and says where
each one starts; the runtime (runtime/svc_fs.c) and the shader preparation read it. The small files are always extracted. A large file
that is in the folder too is read from the folder, so an interrupted change in either direction leaves a game that works."""

import ctypes
import hashlib
import mmap
import os
import random
import shutil
import time
from dataclasses import dataclass
from pathlib import Path

from . import nup

NAME = ".nup-files"
MARK = "LIFTOFF-NUP 1"   # also in the runtime that can read it
LEAST = 8 << 20          # smaller files are extracted: together they take little room
BLOCK = 256 << 10
WINDOWS = os.name == "nt"


class DirectError(nup.NupError):
    """The game cannot be read from this archive. Its text is for the player."""


@dataclass(frozen=True)
class Direct:
    archive: Path
    size: int
    header: str     # the archive's first bytes, with the checksum of its table of contents
    files: dict     # path below romfs: (offset, size)

    @property
    def bytes(self):
        return sum(size for _, size in self.files.values())


def header(archive):
    with archive.open("rb") as stream:
        return stream.read(nup.HEADER.size).hex()


def from_plan(archive, plan):
    """What can stay in the archive; its files are empty when nothing can."""
    files = {relative.relative_to("romfs").as_posix(): (extent.offset, extent.size) for relative, extent, copy in plan.entries
             if copy and not extent.codec and extent.size >= LEAST and relative.parts[0] == "romfs"}
    return Direct(Path(archive).resolve(), Path(archive).stat().st_size, header(archive), files)


def survey(archive):
    """(Direct, bytes of the whole extracted game) of an archive."""
    archive = Path(archive)
    with archive.open("rb") as stream:
        plan = nup.install_plan(stream)
    return from_plan(archive, plan), sum(extent.size for _, extent, copy in plan.entries if copy)


def write(romfs, direct):
    from .core import write_text

    if any(character in str(direct.archive) for character in "\r\n"):
        raise DirectError("The game cannot be read from a NUP whose path holds a line break.")
    lines = [MARK, f"archive {direct.archive.as_posix()}", f"size {direct.size}", f"header {direct.header}",
             *(f"file {offset} {size} {name}" for name, (offset, size) in sorted(direct.files.items()))]
    write_text(romfs / NAME, "\n".join(lines) + "\n")


def read(romfs):
    """The list of an installation, or None when all of its files are extracted."""
    try:
        lines = (romfs / NAME).read_text(encoding="utf-8").splitlines()
    except FileNotFoundError:
        return None
    try:
        if lines[0] != MARK:
            raise ValueError
        fields = dict(line.split(" ", 1) for line in lines[1:4])
        files = {}
        for line in lines[4:]:
            word, offset, size, name = line.split(" ", 3)
            if word != "file" or name.startswith("/") or ".." in name.split("/"):
                raise ValueError
            files[name] = int(offset), int(size)
        return Direct(Path(fields["archive"]), int(fields["size"]), fields["header"], files)
    except (IndexError, KeyError, ValueError) as error:
        raise DirectError("The list of the files read from the NUP is damaged. Set the game up again from your NUP.") from error


def lacking(romfs):
    """The files of the list that are not in the folder: what the archive is needed for."""
    direct = read(romfs)
    return [name for name in direct.files if not (romfs / name).is_file()] if direct else []


def present(romfs, relative):
    """Whether a file of the game is there, in the folder or in the list."""
    path = romfs / relative
    if path.is_file():
        return path.stat().st_size > 0
    direct = read(romfs)
    return bool(direct and Path(relative).as_posix() in direct.files)


def same_archive(direct, archive):
    try:
        return archive.stat().st_size == direct.size and header(archive) == direct.header
    except OSError:
        return False


def check(romfs):
    """Raise unless every file of the game can be read now."""
    if not lacking(romfs):
        return
    direct = read(romfs)
    if not direct.archive.is_file():
        raise DirectError(f"The game reads its data from your NUP file, which is not there any more:\n{direct.archive}\n\n"
                          "Put it back, connect its drive, or choose where it is now in GAME FILES.")
    if not same_archive(direct, direct.archive):
        raise DirectError(f"This NUP file is not the one the game was set up with any more:\n{direct.archive}\n\n"
                          "Choose the original file in GAME FILES, or set the game up again.")


def runtime_reads(exe):
    try:
        return MARK.encode() in exe.read_bytes()
    except OSError:
        return False


def relocate(romfs, archive):
    """The same archive is somewhere else now."""
    direct, archive = read(romfs), Path(archive).resolve()
    if direct is None:
        raise DirectError("This game does not read its data from a NUP.")
    if not same_archive(direct, archive):
        raise DirectError("This is not the NUP file the game was set up with. Choose the same file, or set the game up again.")
    write(romfs, Direct(archive, direct.size, direct.header, direct.files))


# ---- how fast the archive is

class Uncached:
    """Reads that come from the drive and not from the system's memory of the last extraction."""

    def __init__(self, path):
        self.buffer = mmap.mmap(-1, 4 << 20)   # page-aligned, as direct reads need
        self.handle = self.fd = None
        if WINDOWS:
            kernel = self.kernel = ctypes.WinDLL("kernel32", use_last_error=True)
            kernel.CreateFileW.restype = ctypes.c_void_p
            kernel.CreateFileW.argtypes = (ctypes.c_wchar_p, ctypes.c_uint32, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32,
                                           ctypes.c_uint32, ctypes.c_void_p)
            kernel.ReadFile.argtypes = (ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_void_p)
            kernel.SetFilePointerEx.argtypes = (ctypes.c_void_p, ctypes.c_longlong, ctypes.c_void_p, ctypes.c_uint32)
            kernel.CloseHandle.argtypes = (ctypes.c_void_p,)
            # GENERIC_READ, shared, OPEN_EXISTING, FILE_FLAG_NO_BUFFERING
            handle = kernel.CreateFileW(str(path), 0x80000000, 7, None, 3, 0x20000000, None)
            if handle in (None, ctypes.c_void_p(-1).value):
                self.buffer.close()
                raise ctypes.WinError(ctypes.get_last_error())
            self.handle = handle
            self.address = ctypes.addressof(ctypes.c_char.from_buffer(self.buffer))
        else:
            try:
                self.fd = os.open(path, os.O_RDONLY | os.O_DIRECT)
                os.preadv(self.fd, [memoryview(self.buffer)[:4096]], 0)
                self.direct = True
            except OSError:   # a file system without direct reads (FUSE, some network drives)
                if self.fd is not None:
                    os.close(self.fd)
                self.fd, self.direct = os.open(path, os.O_RDONLY), False

    def read(self, offset, size):
        """offset and size are multiples of 4096."""
        if WINDOWS:
            got = ctypes.c_uint32()
            if (not self.kernel.SetFilePointerEx(self.handle, offset, None, 0)
                    or not self.kernel.ReadFile(self.handle, self.address, size, ctypes.byref(got), None)):
                raise ctypes.WinError(ctypes.get_last_error())
            return got.value
        if not self.direct:
            os.posix_fadvise(self.fd, offset, size, os.POSIX_FADV_DONTNEED)
        return os.preadv(self.fd, [memoryview(self.buffer)[:size]], offset)

    def close(self):
        if self.handle is not None:
            self.kernel.CloseHandle(self.handle)
        if self.fd is not None:
            os.close(self.fd)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()


@dataclass(frozen=True)
class Speed:
    steady: float   # MB/s, one long read
    loading: float  # MB/s, blocks from all over the game, as a level loads
    slow: float     # ms, 95 of 100 blocks take less

    @property
    def good(self):
        return self.steady >= STEADY and self.loading >= LOADING and self.slow <= SLOW

    @property
    def text(self):
        return f"{self.steady:.0f} MB/s in a row, {self.loading:.0f} MB/s while loading, {self.slow:.1f} ms for a slow read"


# From the co-op scene with imitated drives. A memory card (56 MB/s while loading): the longest frame of a level load goes from 0.8 to 1.4 s,
# pauses of 0.1 s in play. USB 2 (22 MB/s): 2.7 s and 0.2 s. A hard disk (16 MB/s): 6 s and 0.3 s.
STEADY, LOADING, SLOW = 60, 40, 15


def same_drive(archive, folder):
    """Whether extracting to the folder would leave the files on the archive's drive."""
    folder = next(path for path in (folder, *folder.parents) if path.exists())
    return archive.stat().st_dev == folder.stat().st_dev


def measure(direct, seconds=6.0, check_stop=lambda: None, clock=time.perf_counter):
    """The speed of the archive's drive, from its largest file. Reads only, about `seconds` long."""
    offset, size = max(direct.files.values(), key=lambda extent: extent[1])
    first, last = (offset + 4095) // 4096 * 4096, (offset + size) // 4096 * 4096
    with Uncached(direct.archive) as drive:
        step = min(4 << 20, last - first)
        start = clock()
        done, at = 0, first + (last - first) // 3 // 4096 * 4096
        while clock() - start < seconds / 2 and at + step <= last:
            check_stop()
            done += drive.read(at, step)
            at += step
        if not done:
            done = drive.read(first, step)
        steady = done / max(clock() - start, 1e-6) / 1e6
        chance, times = random.Random(), []
        block = min(BLOCK, last - first)
        start = clock()
        while clock() - start < seconds / 2 and len(times) < 4000:
            check_stop()
            at = first + chance.randrange((last - first - block) // 4096 + 1) * 4096
            begun = clock()
            drive.read(at, block)
            times.append(clock() - begun)
    times.sort()
    return Speed(steady, block * len(times) / max(sum(times), 1e-6) / 1e6, 1000 * times[int(len(times) * 0.95)])


# ---- changing an installed game

def verify(archive, entries, progress, check_stop=lambda: None):
    """Read the given (name, Extent) once and compare their checksums."""
    total = sum(extent.size for _, extent in entries)
    done = 0
    progress(0, total)
    with archive.open("rb") as stream:
        for name, extent in entries:
            digest = hashlib.sha256()
            for block in nup.file_blocks(stream, extent, None):
                check_stop()
                digest.update(block)
                done += len(block)
                progress(done, total)
            if digest.digest() != extent.digest:
                raise DirectError(f"The NUP file is damaged ({name} failed its checksum). Nothing was removed.")


def own_romfs(game):
    """The installation's own extracted folder, or None when it links to a folder of the player."""
    from .core import DATA

    return game.romfs if game.romfs == game.root / DATA / "romfs" else None


def removable(game):
    """Bytes the extracted large files of an installation take, when Liftoff may remove them and the game could do without; else 0."""
    from .core import shader_tools

    romfs = own_romfs(game)
    if romfs is None or not runtime_reads(game.exe):
        return 0
    tools = shader_tools(game)   # an older translator would not find the shaders in a NUP
    try:
        if tools is None or MARK not in (tools / "nxs_prepare.py").read_text(encoding="utf-8"):
            return 0
        return sum(size for path in romfs.rglob("*") if path.is_file() and (size := path.stat().st_size) >= LEAST)
    except (OSError, UnicodeError):
        return 0


def leave_in_archive(game, archive, progress, check_stop=lambda: None, finish=lambda: None):
    """An installed game reads its large files from the archive from now on; its extracted copies of them go. Returns the bytes freed."""
    romfs = own_romfs(game)
    if romfs is None:
        raise DirectError("This installation uses a folder of yours, which Liftoff never deletes from. Set the game up again from your NUP.")
    if not runtime_reads(game.exe):
        raise DirectError("Update the game first: its version cannot read from a NUP.")
    archive = Path(archive).resolve()
    if archive.is_relative_to(game.root):
        raise DirectError("Move the NUP file out of the game's folder first.")
    with archive.open("rb") as stream:
        plan = nup.install_plan(stream)
    direct = from_plan(archive, plan)
    if not direct.files:
        raise DirectError("This NUP is compressed, so the game cannot be read from it.")
    extents = {relative.as_posix(): extent for relative, extent, copy in plan.entries if copy}
    # The files that stay on the disk have to be this archive's: another version of the game would mix with its data.
    for name, extent in extents.items():
        path = game.exefs / name[6:] if name.startswith("exefs/") else romfs / name[6:]
        if name.startswith("romfs/") and name[6:] in direct.files:
            if path.is_file() and path.stat().st_size != extent.size:
                raise DirectError("This NUP holds another version of the game than the installed one.")
            continue
        check_stop()
        if not path.is_file() or path.stat().st_size != extent.size or digest_of(path) != extent.digest:
            raise DirectError("This NUP holds another version of the game than the installed one.")
    verify(archive, [(name, extents["romfs/" + name]) for name in direct.files], progress, check_stop)
    finish()
    write(romfs, direct)
    freed = 0
    for name in direct.files:
        path = romfs / name
        if path.is_file():
            size = path.stat().st_size
            path.unlink()
            freed += size
    return freed


def digest_of(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").digest()


def extract_all(game, progress, check_stop=lambda: None):
    """Put the files back on the disk: the game does not need the archive any more."""
    romfs = game.romfs
    check(romfs)
    missing = lacking(romfs)
    direct = read(romfs)
    if direct is None:
        return
    with direct.archive.open("rb") if missing else open(os.devnull, "rb") as stream:
        extents = {relative.as_posix()[6:]: extent for relative, extent, copy in nup.install_plan(stream).entries
                   if copy and relative.parts[0] == "romfs"} if missing else {}
        total = sum(extents[name].size for name in missing)
        if total + (256 << 20) > shutil.disk_usage(romfs).free:
            raise DirectError(f"Not enough disk space: {total / 2**30:.1f} GiB are needed.")
        done = 0
        progress(0, total)
        for name in missing:
            extent, target = extents[name], romfs / name
            target.parent.mkdir(parents=True, exist_ok=True)
            partial = target.with_name(target.name + ".partial")
            digest = hashlib.sha256()
            try:
                with partial.open("wb") as output:
                    for block in nup.file_blocks(stream, extent, None):
                        check_stop()
                        digest.update(block)
                        output.write(block)
                        done += len(block)
                        progress(done, total)
                if digest.digest() != extent.digest:
                    raise DirectError(f"The NUP file is damaged ({name} failed its checksum).")
                partial.replace(target)
            finally:
                partial.unlink(missing_ok=True)
    (romfs / NAME).unlink()
