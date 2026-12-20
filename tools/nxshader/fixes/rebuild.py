"""Reproduce the isolated Ampere retry assembly from a local nxnative checkout."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tarfile
import tempfile

REVISION = '95f9a6a929ede91ab35177987aa8fa15a7dfa031'
HERE = Path(__file__).resolve().parent
PROJECT = 'Ryujinx.Graphics.Shader'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('nxnative', type=Path)
    parser.add_argument('--dotnet', default='dotnet')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        root = Path(work)
        archive = root / 'source.tar'
        subprocess.run(['git', '-C', args.nxnative, 'archive', '-o', archive, REVISION,
                        'dm/third_party/ryujinx', 'LICENSE'], check=True)
        with tarfile.open(archive) as source:
            source.extractall(root, filter='data')
        subprocess.run(['git', 'apply', '--no-index', HERE / 'ampere.patch'], cwd=root, check=True)
        source = root / 'dm/third_party/ryujinx/src' / PROJECT / (PROJECT + '.csproj')
        dest = root / 'build'
        subprocess.run([args.dotnet, 'build', source, '-c', 'Release', '-o', dest,
                        '-p:GeneratePackageOnBuild=false', '-p:UseSharedCompilation=false', '-m:2'], check=True)
        name = PROJECT + '.dll'
        digest = hashlib.sha256((dest / name).read_bytes()).hexdigest()
        print(digest)
        if digest != hashlib.sha256((HERE / name).read_bytes()).hexdigest():
            raise SystemExit('Assembly differs. Check SDK version and source line endings.')


if __name__ == '__main__':
    main()
