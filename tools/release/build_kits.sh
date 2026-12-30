#!/usr/bin/env bash
# Orbitals PC Recomp, a work based on SwitchRecomp by MZ Labs. GNU AGPL v3.0 with the additional terms of NOTICE.txt (LICENSE.txt).
#
# build_kits.sh OUTDIR UPSCALERS: both runtimes and the release archives of the commit checked out here, from a fresh clone on Windows
# (Git Bash, Python 3.14). Every tool is downloaded into this folder and checked against its pinned SHA-256.
# UPSCALERS: a folder with liftoff_dlss.dll, liftoff_dlss.so and libliftoff_fg.so.
set -euo pipefail
out=${1:?output folder}; upscalers=${2:?folder of the upscaler modules}
cd "$(dirname -- "${BASH_SOURCE[0]}")/../.."
version=$(tr -d '[:space:]' < VERSION); jobs=${JOBS:-$(nproc)}
for name in liftoff_dlss.dll liftoff_dlss.so libliftoff_fg.so; do [[ -s "$upscalers/$name" ]] || { echo "missing: $upscalers/$name" >&2; exit 1; }; done
[[ -z "$(git status --porcelain --untracked-files=no)" ]] || { echo "commit the changes first: the archives hold the commit" >&2; exit 1; }
tools=external/orbitals-toolchain
python -B tools/release/get_orbitals_deps.py --only gxx,spirv,glslang,sdl3 --toolchain $tools
python -B tools/linux-cross/fetch_zig.py
python -B tools/linux-cross/prepare-linux-sysroot.py
python -B tools/linux-cross/prepare-opus.py
export PATH="$PWD/gcc/Library/bin:$PWD/$tools/vulkan-bin:$PATH"
export SWR_RELEASE="$version $(git rev-parse --short=12 HEAD)"
export ORBITALS_LINUX_CROSS="$PWD/tools/linux-cross" ORBITALS_TOOLCHAIN="$PWD/$tools"
for lib in runtime/opus/win/libopus.a runtime/oh264/win/libopenh264.a; do [[ -s $lib ]] || { echo "missing: $lib (no sound or video)" >&2; exit 1; }; done
echo "== Windows runtime"
python -B tools/build_nvn.py --jobs "$jobs"
python -B switchrecomp.py --build-runtime --target win64 --backend win32 --cc gcc/Library/bin/x86_64-w64-mingw32-gcc.exe
# The compiler adds a manifest of 1 KB by itself: only a larger resource section holds the icon
resources=$(x86_64-w64-mingw32-objdump -h bin/runtime_win64_win32.exe | awk '$2 == ".rsrc" { print $3 }')
(( 16#${resources:-0} > 65536 )) || { echo "Orbitals.exe has no icon" >&2; exit 1; }
echo "== Linux runtime"
# The recording tells Clang which graphics code is busy (tools/release/recording/README.md)
python -B tools/steamdeck/cross/build.py runtime --strip --jobs "$jobs" --nvn-profile tools/release/recording/nvn-linux.profdata --out build/release-linux
echo "== Archives of $version"
python -B tools/release/package.py --ref HEAD --version "$version" --out "$out" --windows-runtime bin/runtime_win64_win32.exe \
  --linux-runtime build/release-linux/Orbitals --sdl3 $tools/SDL3.dll --upscalers "$upscalers"
