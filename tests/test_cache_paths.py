"""Exercise the path conversion shared by shader and Vulkan caches (Windows)."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


@unittest.skipUnless(os.name == "nt", "Win32 environment")
class CachePaths(unittest.TestCase):
    def test_roundtrip(self):
        compiler = os.environ.get("CC", "x86_64-w64-mingw32-gcc")
        include = Path(__file__).resolve().parents[1] / "runtime/nvn/gfx"
        with tempfile.TemporaryDirectory() as work:
            source = Path(work) / "path.c"
            exe = Path(work) / "path.exe"
            source.write_text(r'''
#include <stdio.h>
#include "nvn_env_path.h"
int main(void) {
    NVN_ENV_PATH(path, "NXRT_SHADER_CACHE");
    if (path) fputs(path, stdout);
    return 0;
}
''', encoding="ascii")
            subprocess.run([compiler, "-I", include, source, "-o", exe], check=True)
            for path in ("", "cache", r"C:\Área de Trabalho\cache", r"C:\日本語\é\cache"):
                env = dict(os.environ, NXRT_SHADER_CACHE=path)
                self.assertEqual(subprocess.check_output([exe], env=env), path.encode("utf-8"))


if __name__ == "__main__":
    unittest.main()
