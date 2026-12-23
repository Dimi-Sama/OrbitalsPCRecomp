# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""Clang 23.1.8 for Windows from llvm-mingw 20261215 (github.com/mstorsjo/llvm-mingw; LLVM is under Apache-2.0 with LLVM exceptions): the
program that compiles the game's C on Windows, about 1.2 times as fast as the Clang inside zig because it was itself built with a profile
of its own work. zig still links, and compiles when this one is not there.

  python tools/linux-cross/fetch_clang.py     about 90 MB, once, into this folder

The release's zip is 191 MB, most of it for other targets: only the files below are read from it (HTTP ranges), and what was unpacked is
checked against one pinned SHA-256 over their names and contents before the folder gets its name."""
import concurrent.futures, hashlib, io, os, shutil, sys, tempfile, time, urllib.request, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
NAME = 'clang-23.1.8'
URL = 'https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/llvm-mingw-20261215-ucrt-x86_64.zip'
SIZE = 190743735
SHA = '39b85b5d216dc51814f275296be6de14b26fb2247415fe779cb5962058b18e7f'
BIN = ('clang.exe', 'clang-23.exe', 'libLLVM-23.dll', 'libclang-cpp.dll', 'libc++.dll', 'libunwind.dll', 'libwinpthread-1.dll',
       'x86_64-w64-windows-gnu.cfg', 'mingw32-common.cfg')


def wanted(path):
    return ((path.startswith('bin/') and path[4:] in BIN) or path.startswith('lib/clang/23/include/')
            or (path.startswith('include/') and not path.startswith('include/c++/')) or path == 'LICENSE.TXT')


class RemoteFile(io.RawIOBase):
    """A file on a web server, read in blocks of 4 MB and kept until the end (about 90 MB)."""
    BLOCK = 4 << 20

    def __init__(self, url, size):
        self.url, self.size, self.at, self.blocks = url, size, 0, {}

    def seekable(self): return True
    def readable(self): return True
    def tell(self): return self.at

    def seek(self, offset, whence=0):
        self.at = offset + (0, self.at, self.size)[whence]
        return self.at

    def block(self, n):
        if n not in self.blocks:
            first = n * self.BLOCK; last = min(self.size, first + self.BLOCK) - 1
            for attempt in range(4):
                try:
                    request = urllib.request.Request(self.url, headers={'Range': 'bytes=%d-%d' % (first, last)})
                    with urllib.request.urlopen(request, timeout=60) as r:
                        if r.status != 206: raise OSError('the server does not send parts of a file')
                        data = r.read()
                    if len(data) != last - first + 1: raise OSError('incomplete answer')
                    break
                except OSError:
                    if attempt == 3: raise
                    time.sleep(1 + attempt)
            self.blocks[n] = data
        return self.blocks[n]

    def prefetch(self, ranges):
        needed = sorted({n for first, last in ranges for n in range(first // self.BLOCK, min(last, self.size - 1) // self.BLOCK + 1)})
        with concurrent.futures.ThreadPoolExecutor(6) as pool:
            for done, _ in enumerate(pool.map(self.block, needed), 1):
                if done % 4 == 0 or done == len(needed): print('  Clang: %d of %d MB' % (done * 4, len(needed) * 4), flush=True)

    def readinto(self, buffer):
        n = min(len(buffer), self.size - self.at)
        if n <= 0: return 0
        index, skip = divmod(self.at, self.BLOCK)
        part = self.block(index)[skip:skip + n]
        buffer[:len(part)] = part
        self.at += len(part)
        return len(part)


def tree_hash(folder):
    total = hashlib.sha256()
    names = sorted(os.path.relpath(os.path.join(root, f), folder).replace(os.sep, '/') for root, _, files in os.walk(folder) for f in files)
    for name in names:
        with open(os.path.join(folder, name), 'rb') as f:
            total.update(('%s %s\n' % (name, hashlib.sha256(f.read()).hexdigest())).encode())
    return total.hexdigest()


def fetch(dest, source=None):
    work = tempfile.mkdtemp(prefix='.clang-', dir=os.path.dirname(dest))
    try:
        remote = None if source else RemoteFile(URL, SIZE)
        with zipfile.ZipFile(source or io.BufferedReader(remote, 1 << 20)) as z:
            files = [i for i in z.infolist() if not i.is_dir() and wanted(i.filename.split('/', 1)[-1])]
            if remote:   # (a local header: 30 bytes, the name and an extra field)
                remote.prefetch([(i.header_offset, i.header_offset + i.compress_size + 1024) for i in files])
            for i in sorted(files, key=lambda i: i.header_offset):
                path = os.path.normpath(os.path.join(work, i.filename.split('/', 1)[-1]))
                if not path.startswith(work + os.sep): raise SystemExit('unexpected path in the archive')
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with z.open(i) as src, open(path, 'wb') as out: shutil.copyfileobj(src, out, 1 << 20)
        found = tree_hash(work)
        if found != SHA: raise SystemExit('the download is damaged or changed (SHA-256 %s)' % found)
        for attempt in range(20):    # an antivirus may still hold the new programs
            try:
                os.replace(work, dest); break
            except PermissionError:
                if attempt == 19: raise
                time.sleep(0.5)
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == '__main__':
    dest = os.path.join(HERE, NAME)
    if os.path.isfile(os.path.join(dest, 'bin', 'clang.exe')): raise SystemExit(0)
    print('downloading Clang 23.1.8 from %s (about 90 MB of it)' % URL, flush=True)
    try:
        fetch(dest, sys.argv[1] if len(sys.argv) > 1 else None)
    except (OSError, zipfile.BadZipFile) as error:
        raise SystemExit('Clang 23.1.8 could not be downloaded: %s' % error)
    print('Clang in %s' % dest)
