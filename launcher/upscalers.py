"""The files the temporal upscalers and frame generation need next to the game (FSR temporal, DLSS, DLSS-G; docs/UPSCALING_AND_FRAME_GENERATION.md).

They are AMD's and NVIDIA's, so Liftoff does not ship them: setup downloads them from the vendors' own GitHub repositories to this PC, checks each against a
pinned SHA-256 and puts it beside the game (Tools > Upscaler files does it again). Nothing here is needed to play: without the files the game keeps its own
picture. LIFTOFF_NO_UPSCALER_FILES=1 turns the automatic download off.

Windows: AMD's FidelityFX SDK 2.4.0 `signedbin` (loader, upscaler, frame generation), NVIDIA's Streamline 2.14.16 plugins and DLSS / DLSS-G DLLs (read out of
the release zip with HTTP range requests, only the members needed). Linux: NVIDIA's DLSS and DLSS-G libraries for NGX (NVIDIA/DLSS). Liftoff's own modules
(`liftoff_dlss.dll`, `liftoff_dlss.so`, `libliftoff_fg.so`, MIT) come from the kit's `bin/upscalers/` when it has them.
"""
import hashlib
import io
import logging
import os
import shutil
import ssl
import tempfile
import urllib.request
import zipfile
from pathlib import Path

LOG = logging.getLogger("liftoff.upscalers")
AMD_COMMIT = "7539ae8"   # FidelityFX SDK 2.4.0
AMD_URL = f"https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/{AMD_COMMIT}/Kits/FidelityFX/signedbin/"
STREAMLINE_ZIP = "https://github.com/NVIDIA-RTX/Streamline/releases/download/v2.14.16/streamline-sdk-v2.14.16.zip"
DLSS_COMMIT = "9981c6350dc58c0ce21f024fd65e31e851c31689"
DLSS_URL = f"https://raw.githubusercontent.com/NVIDIA/DLSS/{DLSS_COMMIT}/lib/Linux_x86_64/rel/"

# name, size, sha256
AMD_FILES = (
    ("amd_fidelityfx_loader_vk.dll", 39184, "38a56a01fb3565c0757d9f5c1e4e69de4b65e5f2e5769b323b200dc1f142bab9"),
    ("amd_fidelityfx_upscaler_vk.dll", 36135696, "4a7e895af6e0b615d40a84d59eb8c2b1054ad91cdd0c739567940270d51bdab7"),
    ("amd_fidelityfx_framegeneration_vk.dll", 36806928, "d002dabff8c5e71eaa715fc99438cd4dc81230262a7897b16bc402efec3498b4"),
)
STREAMLINE_FILES = (   # members of bin/x64 in the Streamline release zip
    ("sl.interposer.dll", 652928, "b1d7395aebd7b9722841d64dcf7433680020b6a8e421f851c16d5ba0c2182edf"),
    ("sl.common.dll", 843904, "38eea3b4209afc455636ea372b5933d65fcc13becec6c84d101dcfc4d8648f75"),
    ("sl.dlss.dll", 422016, "18871eea87c90345da97d8109faa81ea7d5840e8d99b51b55b0e46cfa177f84e"),
    ("sl.dlss_g.dll", 637056, "3ed9538df724993bea8a050195a6a78b9c8c8a566d5b05ade477aab3c390e90f"),
    ("sl.reflex.dll", 388736, "443577e869352436ff7ec8f4d9c90418d3e95368436ce219261e0f4f07a38122"),
    ("sl.pcl.dll", 360064, "5698c38e722318681f215c9fe68e45b9bedd51378acc699d8eee26e961e57770"),
    ("nvngx_dlss.dll", 58956912, "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"),
    ("nvngx_dlssg.dll", 7506544, "8d59d49b36410dd6b62fef2503a5871d347415bd85d943fa0848563a95dd50c7"),
    ("NvLowLatencyVk.dll", 57840, "2a77dc3e1c724b7eea5755be0ae7423752e79a2459fae72181a9f00e3507e5d6"),
)
NGX_FILES = (
    ("libnvidia-ngx-dlss.so.310.9.16", 59481944, "30982c937afed85c96b8d313323de9a650a2eec6de1bb0f714b21750f4ce98f6"),
    ("libnvidia-ngx-dlssg.so.310.9.16", 7391232, "574839cae01c835de4d5845c36ca9cf75361f8160bd52397142c36a24e29e6f7"),
)
OWN_WINDOWS = ("liftoff_dlss.dll",)
OWN_LINUX = ("liftoff_dlss.so", "libliftoff_fg.so")
CHUNK = 1 << 20
BLOCK = 4 << 20


class FetchError(Exception):
    pass


def _open(url, opener, headers=None):
    request = urllib.request.Request(url, headers={"User-Agent": "Liftoff-launcher", **(headers or {})})
    return opener(request) if opener else urllib.request.urlopen(request, timeout=60)


def _sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for block in iter(lambda: stream.read(CHUNK), b""):
            digest.update(block)
    return digest.hexdigest()


def _present(path, size, sha):
    try:
        return path.stat().st_size == size and _sha256(path) == sha
    except OSError:
        return False


class RangeFile(io.RawIOBase):
    """A remote file read with HTTP range requests (zipfile seeks inside it), in blocks of BLOCK bytes."""

    def __init__(self, url, opener=None):
        self.url, self.opener, self.position, self.cache = url, opener, 0, (0, b"")
        with _open(url, opener, {"Range": "bytes=0-0"}) as response:
            span = response.headers.get("Content-Range", "")
            self.size = int(span.rsplit("/", 1)[1]) if "/" in span else int(response.headers.get("Content-Length", 0))
            response.read()
        if not self.size:
            raise FetchError(f"{url}: the size is unknown")

    def seekable(self):
        return True

    def readable(self):
        return True

    def tell(self):
        return self.position

    def seek(self, offset, whence=0):
        self.position = {0: offset, 1: self.position + offset, 2: self.size + offset}[whence]
        return self.position

    def _block(self, start):
        base, data = self.cache
        if base <= start < base + len(data):
            return base, data
        end = min(start + BLOCK, self.size) - 1
        with _open(self.url, self.opener, {"Range": f"bytes={start}-{end}"}) as response:
            data = response.read()
        self.cache = (start, data)
        return self.cache

    def read(self, size=-1):
        if size < 0:
            size = self.size - self.position
        out = bytearray()
        while size > 0 and self.position < self.size:
            base, data = self._block(self.position)
            offset = self.position - base
            part = data[offset:offset + size]
            if not part:
                raise FetchError(f"{self.url}: short read")
            out += part
            self.position += len(part)
            size -= len(part)
        return bytes(out)

    def readinto(self, buffer):
        data = self.read(len(buffer))
        buffer[:len(data)] = data
        return len(data)


def _write_checked(destination, chunks, size, sha):
    temporary = destination.with_name(destination.name + ".part")
    digest, total = hashlib.sha256(), 0
    try:
        with open(temporary, "wb") as stream:
            for chunk in chunks:
                digest.update(chunk)
                total += len(chunk)
                stream.write(chunk)
        if total != size or digest.hexdigest() != sha:
            raise FetchError(f"{destination.name}: the download does not match what is expected")
        os.replace(temporary, destination)
    finally:
        if temporary.exists():
            temporary.unlink()


def _download(url, destination, size, sha, opener):
    def chunks():
        with _open(url, opener) as response:
            for block in iter(lambda: response.read(CHUNK), b""):
                yield block
    _write_checked(destination, chunks(), size, sha)


def plan(root, windows):
    """The files this PC wants and does not have yet: (name, size, source kind, source)."""
    root = Path(root)
    wanted = []
    if windows:
        wanted += [(n, s, h, "url", AMD_URL + n) for n, s, h in AMD_FILES]
        wanted += [(n, s, h, "zip", f"bin/x64/{n}") for n, s, h in STREAMLINE_FILES]
    else:
        wanted += [(n, s, h, "url", DLSS_URL + n) for n, s, h in NGX_FILES]
    return [item for item in wanted if not _present(root / item[0], item[1], item[2])]


def bundled(root, windows, kit=None):
    """Liftoff's own modules: copied from the kit's bin/upscalers when it has them; names copied."""
    source = Path(kit) / "bin/upscalers" if kit else None
    copied = []
    for name in (OWN_WINDOWS if windows else OWN_LINUX):
        if source and (source / name).is_file() and not (Path(root) / name).is_file():
            shutil.copy2(source / name, Path(root) / name)
            copied.append(name)
    return copied


def fetch(root, progress=None, *, opener=None, windows=None, kit=None):
    """Download what is missing into `root` (the game folder). Returns {"got": [...], "failed": [(name, why)]}; never raises for the network."""
    windows = (os.name == "nt") if windows is None else windows
    say = progress or (lambda fraction, text: None)
    root = Path(root)
    result = {"got": bundled(root, windows, kit), "failed": []}
    if os.environ.get("LIFTOFF_NO_UPSCALER_FILES") == "1":
        return result
    todo = plan(root, windows)
    total = sum(item[1] for item in todo) or 1
    done = 0
    archive = None
    for name, size, sha, kind, source in todo:
        say(done / total, f"Downloading {name} ({size >> 20} MB)" if size >> 20 else f"Downloading {name}")
        try:
            destination = root / name
            if kind == "url":
                _download(source, destination, size, sha, opener)
            else:
                if archive is None:
                    archive = zipfile.ZipFile(RangeFile(STREAMLINE_ZIP, opener))
                with archive.open(source) as member:
                    _write_checked(destination, iter(lambda: member.read(CHUNK), b""), size, sha)
            result["got"].append(name)
        except (OSError, FetchError, zipfile.BadZipFile, KeyError, ssl.SSLError, ValueError) as error:
            LOG.warning("event=upscaler_file_failed name=%s error=%s", name, error)
            result["failed"].append((name, str(error)))
            if kind == "zip":   # one broken archive read: the rest of its members will fail the same way
                archive = None
        done += size
    say(1.0, "Upscaler files ready" if not result["failed"] else "Some upscaler files could not be downloaded")
    return result
