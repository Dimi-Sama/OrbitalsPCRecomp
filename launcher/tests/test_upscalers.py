import hashlib
import io
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

from launcher import upscalers


def sha(data):
    return hashlib.sha256(data).hexdigest()


class Response(io.BytesIO):
    def __init__(self, data, headers=None):
        super().__init__(data)
        self.headers = headers or {}

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()


class FakeServer:
    """What the three kinds of source answer: a plain file, and a zip read with range requests."""

    def __init__(self, files, archive):
        self.files, self.archive, self.requests = files, archive, []

    def __call__(self, request):
        url, range_header = request.full_url, request.headers.get("Range")
        self.requests.append((url, range_header))
        data = self.archive if url == upscalers.STREAMLINE_ZIP else self.files[url.rsplit("/", 1)[1]]
        if range_header:
            start, end = (int(part) for part in range_header.split("=")[1].split("-"))
            return Response(data[start:end + 1], {"Content-Range": f"bytes {start}-{end}/{len(data)}"})
        return Response(data, {"Content-Length": str(len(data))})


class UpscalerFilesTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        env = mock.patch.dict("os.environ", {"LIFTOFF_NO_UPSCALER_FILES": "0"})
        env.start()
        self.addCleanup(env.stop)
        self.root = Path(self.dir.name) / "game"
        self.root.mkdir()
        self.amd = {"amd_a.dll": b"A" * 100, "amd_b.dll": b"B" * 50}
        self.sl = {"sl.one.dll": b"1" * 3000, "nvngx.dll": bytes(range(256)) * 40}
        self.ngx = {"libngx.so": b"N" * 70}
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("readme.txt", "x" * 10000)
            for name, data in self.sl.items():
                archive.writestr(f"bin/x64/{name}", data)
        self.server = FakeServer(self.amd | self.ngx, buffer.getvalue())
        rows = lambda files: tuple((name, len(data), sha(data)) for name, data in files.items())
        for name, value in (("AMD_FILES", rows(self.amd)), ("STREAMLINE_FILES", rows(self.sl)), ("NGX_FILES", rows(self.ngx))):
            patcher = mock.patch.object(upscalers, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)
        patcher = mock.patch.object(upscalers, "BLOCK", 1024)
        patcher.start()
        self.addCleanup(patcher.stop)

    def test_windows_files_are_downloaded_checked_and_not_downloaded_again(self):
        said = []
        result = upscalers.fetch(self.root, lambda fraction, text: said.append((fraction, text)), opener=self.server, windows=True)
        self.assertEqual(sorted(result["got"]), sorted(list(self.amd) + list(self.sl)))
        self.assertEqual(result["failed"], [])
        for name, data in (self.amd | self.sl).items():
            self.assertEqual((self.root / name).read_bytes(), data)
        self.assertEqual(said[-1][0], 1.0)
        self.assertFalse(list(self.root.glob("*.part")))
        self.server.requests.clear()
        again = upscalers.fetch(self.root, opener=self.server, windows=True)
        self.assertEqual((again["got"], again["failed"], self.server.requests), ([], [], []))

    def test_only_the_wanted_zip_members_are_read(self):
        upscalers.fetch(self.root, opener=self.server, windows=True)
        zip_reads = [r for r in self.server.requests if r[0] == upscalers.STREAMLINE_ZIP]
        self.assertTrue(zip_reads and all(r[1] for r in zip_reads))   # always a byte range, never the whole archive

    def test_linux_gets_the_ngx_libraries(self):
        result = upscalers.fetch(self.root, opener=self.server, windows=False)
        self.assertEqual(result["got"], list(self.ngx))
        self.assertFalse((self.root / "amd_a.dll").exists())

    def test_a_file_that_does_not_match_is_refused(self):
        self.amd["amd_a.dll"] = b"X" * 100   # the server's copy is not the pinned one
        self.server.files["amd_a.dll"] = self.amd["amd_a.dll"]
        result = upscalers.fetch(self.root, opener=self.server, windows=True)
        self.assertEqual([name for name, why in result["failed"]], ["amd_a.dll"])
        self.assertFalse((self.root / "amd_a.dll").exists())
        self.assertTrue((self.root / "amd_b.dll").is_file())   # the others still arrive

    def test_a_network_error_is_reported_not_raised(self):
        def broken(request):
            raise OSError("offline")
        result = upscalers.fetch(self.root, opener=broken, windows=True)
        self.assertEqual(result["got"], [])
        self.assertEqual(len(result["failed"]), len(self.amd) + len(self.sl))

    def test_the_automatic_download_can_be_turned_off(self):
        with mock.patch.dict("os.environ", {"LIFTOFF_NO_UPSCALER_FILES": "1"}):
            result = upscalers.fetch(self.root, opener=self.server, windows=True)
        self.assertEqual((result["got"], self.server.requests), ([], []))

    def test_the_kits_own_modules_are_copied(self):
        kit = Path(self.dir.name) / "kit"
        (kit / "bin/upscalers").mkdir(parents=True)
        (kit / "bin/upscalers/liftoff_dlss.dll").write_bytes(b"module")
        with mock.patch.dict("os.environ", {"LIFTOFF_NO_UPSCALER_FILES": "1"}):
            result = upscalers.fetch(self.root, windows=True, kit=kit)
        self.assertEqual(result["got"], ["liftoff_dlss.dll"])
        self.assertEqual((self.root / "liftoff_dlss.dll").read_bytes(), b"module")


if __name__ == "__main__":
    unittest.main()
