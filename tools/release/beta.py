# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
"""The version and notes of an automatic beta (.github/workflows/beta.yml).

  python -B tools/release/beta.py stamp   write the next beta version into VERSION and launcher/__init__.py, and print it
  python -B tools/release/beta.py notes   the release notes: the Unreleased part of CHANGELOG.md

The coming release is chosen by hand in .github/beta-version; only the beta number is counted, from the repository's tags. Once that
release is out, no beta is made until the file names the next one."""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def numbers(text):
    values = [int(n) for n in text.split(".")]
    return tuple(values + [0] * (4 - len(values)))


def next_beta(version, tags):
    stable = max((numbers(tag[1:]) for tag in tags if re.fullmatch(r"v\d+(\.\d+){1,3}", tag)), default=(0, 0, 0, 0))
    base = version.strip()
    if not re.fullmatch(r"\d+(\.\d+){1,3}", base):
        raise SystemExit(f"::error::.github/beta-version must hold a version such as 0.2.3, not {base!r}")
    if numbers(base) <= stable:
        latest = ".".join(map(str, stable if stable[3] else stable[:3]))
        raise SystemExit(f"::error::.github/beta-version says {base}, but v{latest} is already out: write the next version in it, then push again")
    betas = [int(found[1]) for tag in tags if (found := re.fullmatch(rf"v{re.escape(base)}-beta\.(\d+)", tag))]
    return f"{base}-beta.{max(betas, default=0) + 1}"


def stamp(root, version):
    (root / "VERSION").write_text(version + "\n", encoding="utf-8", newline="\n")
    path = root / "launcher/__init__.py"
    text, count = re.subn(r'(?m)^VERSION = ".*"', f'VERSION = "{version}"', path.read_text(encoding="utf-8"))
    if count != 1:
        raise SystemExit("launcher/__init__.py has no VERSION line")
    path.write_text(text, encoding="utf-8", newline="\n")


def notes(changelog):
    found = re.search(r"(?ms)^## Unreleased[^\n]*\n(.*?)(?=^## |\Z)", changelog.replace("\r\n", "\n"))
    return ("**This is a test version**, made automatically. It can have new problems: back up your saves first, and stay on the latest "
            "stable version if you just want to play. To get betas in Liftoff: Settings > Update channel > Beta.\n\n"
            + (found[1].strip() if found else "") + "\n")


if __name__ == "__main__":
    if sys.argv[1:] == ["stamp"]:
        tags = subprocess.check_output(["git", "tag", "--list", "v*"], cwd=ROOT, text=True).split()
        version = next_beta((ROOT / ".github/beta-version").read_text(encoding="utf-8"), tags)
        stamp(ROOT, version)
        print(version)
    elif sys.argv[1:] == ["notes"]:
        sys.stdout.reconfigure(encoding="utf-8", newline="\n")
        print(notes((ROOT / "CHANGELOG.md").read_text(encoding="utf-8")))
    else:
        raise SystemExit(__doc__)
