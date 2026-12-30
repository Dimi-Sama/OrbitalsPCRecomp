"""Windows: the player's NUP opens wherever it is, also with letters the system's code page does not have (win_file_path in runtime/plat.c)."""
import os
import subprocess
import tempfile
from pathlib import Path

if os.name != "nt":
    raise SystemExit("Windows only")
ROOT = Path(__file__).resolve().parents[1]
src = (ROOT / "runtime/plat.c").read_text(encoding="utf-8")
body = src[src.index("#define WIN_FILE_PATH_CAP"):src.index("int plat_mkdir(")]
with tempfile.TemporaryDirectory() as folder:
    game = Path(folder, "\u200e jogos \u6e38\u620f é")
    game.mkdir()
    (game / "Orbitals.nup").write_text("ok")
    source, exe = Path(folder, "t.c"), Path(folder, "t.exe")
    path = "".join(f"\\{byte:03o}" for byte in (game / "Orbitals.nup").as_posix().encode())
    source.write_text(f"""#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
{body}
int main(void){{ FILE* f=plat_fopen("utf8:{path}","rb"); FILE* plain=plat_fopen("{source.as_posix()}","rb");
  return !(f && fgetc(f)=='o' && plain && fgetc(plain)=='#'); }}
""", encoding="utf-8")
    subprocess.run([os.environ.get("CC", "gcc"), str(source), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("UTF-8 path OK")
