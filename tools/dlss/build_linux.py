#!/usr/bin/env python3
"""Build liftoff_dlss.so, the DLSS module for Linux (NVIDIA's NGX, see liftoff_dlss_ngx.cpp).

  python tools/dlss/build_linux.py --sdk <checkout of github.com/NVIDIA/DLSS> [--out <folder>] [--zig <zig>]

Needs the SDK's include/ and lib/Linux_x86_64/libnvsdk_ngx.a, and Vulkan headers (runtime/edenvk/deps/vulkan-headers or
VULKAN_INCLUDE). On Linux with g++ it builds natively; otherwise it cross-compiles with zig (Windows or macOS host).
The module is MIT; NVIDIA's libnvsdk_ngx.a and libnvidia-ngx-dlss.so.<version> stay NVIDIA's, under its licence.
At run time put liftoff_dlss.so and lib/Linux_x86_64/rel/libnvidia-ngx-dlss.so.<version> next to the executable (or NXRT_VK_DLSS_DIR).
"""
import argparse, os, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sdk", required=True, type=Path)
    ap.add_argument("--out", type=Path, default=ROOT / "build" / "dlss-linux")
    ap.add_argument("--zig", default=os.environ.get("ZIG") or shutil.which("zig"))
    a = ap.parse_args()
    include, lib = a.sdk / "include", a.sdk / "lib" / "Linux_x86_64" / "libnvsdk_ngx.a"
    for need in (include / "nvsdk_ngx_vk.h", lib):
        if not need.is_file():
            sys.exit(f"{need} not found: --sdk is a checkout of github.com/NVIDIA/DLSS")
    vulkan = Path(os.environ.get("VULKAN_INCLUDE", ROOT / "runtime/edenvk/deps/vulkan-headers/include"))
    if not (vulkan / "vulkan/vulkan.h").is_file():
        sys.exit(f"Vulkan headers not found in {vulkan} (set VULKAN_INCLUDE)")
    a.out.mkdir(parents=True, exist_ok=True)
    out = a.out / "liftoff_dlss.so"
    src = ROOT / "tools/dlss/liftoff_dlss_ngx.cpp"
    flags = ["-std=c++17", "-O2", "-fPIC", "-shared", "-fno-exceptions", "-fno-rtti", "-fvisibility=hidden",
             "-I", str(vulkan), "-I", str(include)]
    native = sys.platform.startswith("linux") and shutil.which("g++")
    if native:
        cmd = ["g++", *flags, str(src), str(lib), "-ldl", "-lstdc++", "-o", str(out)]
    else:
        if not a.zig:
            sys.exit("zig not found: install it or pass --zig")
        # libstdc++ is not on this host: link against an empty library of the same name so the module records it as needed, and the
        # real libstdc++.so.6 of the player's system supplies the few std::string functions NVIDIA's static library calls
        with tempfile.TemporaryDirectory() as tmp:
            stub_c = Path(tmp) / "stub.c"
            stub_c.write_text("void liftoff_dlss_stub(void){}\n")
            stub = Path(tmp) / "libstdc++.so.6"
            subprocess.run([a.zig, "cc", "-target", "x86_64-linux-gnu.2.28", "-shared", "-Wl,-soname,libstdc++.so.6", str(stub_c), "-o", str(stub)], check=True)
            cmd = [a.zig, "c++", "-target", "x86_64-linux-gnu.2.28", *flags, str(src), str(lib), "-Wl,--no-as-needed", str(stub), "-ldl", "-o", str(out)]
            subprocess.run(cmd, check=True)
            print(out)
            return
    subprocess.run(cmd, check=True)
    print(out)


if __name__ == "__main__":
    main()
